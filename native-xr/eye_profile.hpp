#pragma once

// OpenXR-side owner, called only by the XR worker. Include after the OpenXR
// platform headers and LOGI. The session and the swapchain belong to Runtime.
struct EyeProfile {
    bool valid = false;    // Valid tracking state for the most recent update.
    bool applied = false;  // The runtime accepted the most recent profile update.

    EyeProfile() = default;
    EyeProfile(const EyeProfile&) = delete;
    EyeProfile& operator=(const EyeProfile&) = delete;

    bool enable(const std::vector<XrExtensionProperties>& available,
                std::vector<const char*>& enabled) {
        const char* const required[] = {
            XR_FB_SWAPCHAIN_UPDATE_STATE_EXTENSION_NAME,
            XR_FB_FOVEATION_EXTENSION_NAME,
            XR_FB_FOVEATION_CONFIGURATION_EXTENSION_NAME,
            XR_FB_FOVEATION_VULKAN_EXTENSION_NAME,
            XR_META_FOVEATION_EYE_TRACKED_EXTENSION_NAME
        };
        // Leave the original instance configuration intact on partial support.
        for (const char* name : required) {
            bool found = false;
            for (const auto& ext : available)
                if (!std::strcmp(ext.extensionName, name)) { found = true; break; }
            if (!found) {
                LOGI("ETFR missing extension %s", name);
                return false;
            }
        }
        for (const char* name : required) {
            bool present = false;
            for (const char* ext : enabled)
                if (!std::strcmp(ext, name)) { present = true; break; }
            if (!present) enabled.push_back(name);
        }
        return true;
    }

    bool probe(XrInstance instance, XrSystemId system) {
        destroy();
        if (!instance || system == XR_NULL_SYSTEM_ID) return false;
        XrSystemFoveationEyeTrackedPropertiesMETA support{
            XR_TYPE_SYSTEM_FOVEATION_EYE_TRACKED_PROPERTIES_META};
        XrSystemProperties props{XR_TYPE_SYSTEM_PROPERTIES};
        props.next = &support;
        const XrResult r = xrGetSystemProperties(instance, system, &props);
        LOGI("ETFR system result=%d supportsFoveationEyeTracked=%u",
             int(r), unsigned(support.supportsFoveationEyeTracked));
        if (r != XR_SUCCESS || !support.supportsFoveationEyeTracked) return false;
        ready = load(instance, "xrCreateFoveationProfileFB", createProfile) &&
                load(instance, "xrDestroyFoveationProfileFB", destroyProfile) &&
                load(instance, "xrUpdateSwapchainFB", applyState) &&
                load(instance, "xrGetFoveationEyeTrackedStateMETA", getTracking);
        return ready;
    }

    bool create(XrSession owner) {
        if (!owner || !ready) return false;
        if (profile && session == owner) return true;
        release();
        XrFoveationEyeTrackedProfileCreateInfoMETA tracked{
            XR_TYPE_FOVEATION_EYE_TRACKED_PROFILE_CREATE_INFO_META};
        XrFoveationLevelProfileCreateInfoFB level{XR_TYPE_FOVEATION_LEVEL_PROFILE_CREATE_INFO_FB};
        level.next = &tracked;
        level.level = XR_FOVEATION_LEVEL_HIGH_FB;
        // Only the strength stays fixed. The runtime moves the foveal region.
        level.dynamic = XR_FOVEATION_DYNAMIC_DISABLED_FB;
        XrFoveationProfileCreateInfoFB info{XR_TYPE_FOVEATION_PROFILE_CREATE_INFO_FB};
        info.next = &level;
        XrFoveationProfileFB handle = XR_NULL_HANDLE;
        const XrResult r = createProfile(owner, &info, &handle);
        LOGI("ETFR profile high result=%d created=%d", int(r), int(handle != XR_NULL_HANDLE));
        if (r != XR_SUCCESS || !handle) return false;
        session = owner;
        profile = handle;
        return true;
    }

    bool update(XrSwapchain target, XrFoveationEyeTrackedStateMETA& tracking) {
        valid = applied = false;
        if (!target || !profile || !session) return false;
        XrSwapchainStateFoveationFB state{XR_TYPE_SWAPCHAIN_STATE_FOVEATION_FB};
        state.profile = profile;
        const XrResult r = applyState(target, reinterpret_cast<const XrSwapchainStateBaseHeaderFB*>(&state));
        if (r != XR_SUCCESS) {
            if (lastApply != r) LOGI("ETFR xrUpdateSwapchainFB result=%d", int(r));
            lastApply = r;
            return false;
        }
        // XR_META_foveation_eye_tracked recommends querying immediately after
        // the update. The caller keeps centers frame-local. Never log them.
        const XrResult q = getTracking(session, &tracking);
        lastApply = r;
        applied = true;
        valid = q == XR_SUCCESS && (tracking.flags & XR_FOVEATION_EYE_TRACKED_STATE_VALID_BIT_META);
        ++samples;
        validSamples += valid;
        errors += q != XR_SUCCESS;
        if (!reported || (valid && !seenValid) || q != lastQuery) {
            LOGI("ETFR applied=1 query=%d valid=%d", int(q), int(valid));
            reported = true;
        }
        lastQuery = q;
        seenValid |= valid;
        if (samples == 180) report();
        return true;
    }

    // Call before the owning session is destroyed, including partial startup.
    void destroy() {
        release();
        ready = false;
        createProfile = nullptr;
        destroyProfile = nullptr;
        applyState = nullptr;
        getTracking = nullptr;
    }

private:
    XrSession session = XR_NULL_HANDLE;
    XrFoveationProfileFB profile = XR_NULL_HANDLE;
    PFN_xrCreateFoveationProfileFB createProfile = nullptr;
    PFN_xrDestroyFoveationProfileFB destroyProfile = nullptr;
    PFN_xrUpdateSwapchainFB applyState = nullptr;
    PFN_xrGetFoveationEyeTrackedStateMETA getTracking = nullptr;
    unsigned samples = 0, validSamples = 0, errors = 0;
    bool ready = false, reported = false, seenValid = false;
    XrResult lastApply = XR_SUCCESS, lastQuery = XR_SUCCESS;

    template<class T>
    static bool load(XrInstance instance, const char* name, T& fn) {
        PFN_xrVoidFunction raw = nullptr;
        const XrResult r = xrGetInstanceProcAddr(instance, name, &raw);
        if (r != XR_SUCCESS || !raw) {
            LOGI("ETFR missing function %s result=%d", name, int(r));
            return false;
        }
        fn = reinterpret_cast<T>(raw);
        return true;
    }

    void report() {
        if (samples) LOGI("ETFR samples=%u valid=%u queryErrors=%u", samples, validSamples, errors);
        samples = validSamples = errors = 0;
    }

    void release() {
        report();
        if (profile && destroyProfile) {
            const XrResult r = destroyProfile(profile);
            if (r != XR_SUCCESS) LOGI("ETFR destroy result=%d", int(r));
        }
        profile = XR_NULL_HANDLE;
        session = XR_NULL_HANDLE;
        valid = applied = reported = seenValid = false;
        lastApply = lastQuery = XR_SUCCESS;
    }
};
