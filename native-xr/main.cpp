// Android NativeActivity owns the worker. Only the worker calls OpenXR/Vulkan.
// XR supplies both render targets and camera poses; no Android window surface.
#include <jni.h>
#include <unistd.h>
#include <cstdio>
#include <android/native_activity.h>
#include <android/input.h>
#include <android/looper.h>
#include <android/window.h>
#include <android/log.h>
#include <vulkan/vulkan.h>
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>
#include "bridge.hpp"
#include "grove_device.hpp"
#include "rate.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstring>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

namespace {
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, "YunxiuXR", __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, "YunxiuXR", __VA_ARGS__)
void check(XrResult r, const char *fn) {
    if (XR_FAILED(r)) throw std::runtime_error(std::string(fn) + " XR=" + std::to_string(r));
}
void check(VkResult r, const char *fn) {
    if (r != VK_SUCCESS) throw std::runtime_error(std::string(fn) + " Vk=" + std::to_string(r));
}
#define XR(expr) check((expr), #expr)
#define VK(expr) check((expr), #expr)
#include "controls.hpp"
#include "eye_profile.hpp"

using Clock = std::chrono::steady_clock;
double millis(Clock::time_point a, Clock::time_point b) {
    return std::chrono::duration<double, std::milli>(b - a).count();
}

// End-to-end intervals on the submitting thread. Predicted-time gaps are
// opportunities missed by the app, not the compositor's physical drop counter.
struct FrameStats {
    struct Sample {
        XrQuaternionf orientation{};
        double imageWait=0, slotWait=0, poseToQueue=0;
        float stick=0;
        bool acquired=false;
    };
    Clock::time_point start{}, previous{};
    XrQuaternionf lastOrientation{};
    bool hadPose=false;
    unsigned acquired=0, headTurns=0, stickTurns=0, moving=0;
    double imageWait=0, slotWait=0, poseAge=0;
    double imageMax=0, slotMax=0, poseMax=0, turnSpacing[512]{};
    XrTime previousPredicted{};
    double spacing[512]{}, wait=0, acquire=0, draw=0, end=0, maximum=0;
    unsigned n=0, drawn=0, gaps=0, late=0, discarded=0;
    void record(const XrFrameState &frame, bool projection, bool discard,
                Clock::time_point before, Clock::time_point waited,
                Clock::time_point ready, Clock::time_point rendered,
                Clock::time_point submitted, Clock::time_point now, const Sample &sample) {
        if (!previousPredicted) {
            lastOrientation=sample.orientation;
            hadPose=projection;
            start = previous = now;
            previousPredicted = frame.predictedDisplayTime;
            return;
        }
        const double period = frame.predictedDisplayPeriod * 1.e-6;
        const double dt = millis(previous, now);
        if (period > 0) {
            auto cycles = std::llround(double(frame.predictedDisplayTime-previousPredicted)
                                        /frame.predictedDisplayPeriod);
            if (cycles > 1) gaps += unsigned(cycles - 1);
            if (dt > period * 1.5) ++late;
        }
        if (sample.acquired) {
            ++acquired;
            imageWait+=sample.imageWait;
            slotWait+=sample.slotWait;
            imageMax=std::max(imageMax,sample.imageWait);
            slotMax=std::max(slotMax,sample.slotWait);
        }
        if (projection) {
            poseAge+=sample.poseToQueue;
            poseMax=std::max(poseMax,sample.poseToQueue);
            // A fixed eye cant cancels in the angular delta. q and -q denote
            // the same pose. A joystick turn need not move the tracking pose.
            if (hadPose && frame.predictedDisplayTime>previousPredicted) {
                const auto &a=lastOrientation, &b=sample.orientation;
                double dot=std::abs(double(a.x)*b.x+double(a.y)*b.y+double(a.z)*b.z+double(a.w)*b.w);
                double seconds=(frame.predictedDisplayTime-previousPredicted)*1.e-9;
                bool head=dot<std::cos(std::min(1.57,seconds*.1745329252)); // >20 degrees/s
                bool stick=std::abs(sample.stick)>.20f;
                headTurns+=head;
                stickTurns+=stick;
                if (head||stick) turnSpacing[moving++]=dt;
            }
            lastOrientation=sample.orientation;
        }
        hadPose=projection;
        previous = now;
        previousPredicted = frame.predictedDisplayTime;
        spacing[n++] = dt;
        maximum = std::max(maximum, dt);
        drawn += projection;
        discarded += discard;
        wait += millis(before, waited);
        acquire += millis(waited, ready);
        draw += millis(ready, rendered);
        end += millis(submitted, now);
        double elapsed = millis(start, now);
        if (elapsed < 3000 && n < 512) return;
        std::sort(spacing, spacing + n);
        std::sort(turnSpacing, turnSpacing+moving);
        const double turnP95=moving?turnSpacing[(moving*95+99)/100-1]:0.;
        const double waits=std::max(1u,acquired), projections=std::max(1u,drawn);
        LOGI("endFrame n=%u rendered=%u appHz=%.2f projectionHz=%.2f avgMs=%.2f p95Ms=%.2f "
             "maxMs=%.2f periodMs=%.2f predictedGaps=%u lateIntervals=%u discarded=%u "
             "waitMs=%.2f beginLocateAcquireMs=%.2f drawMs=%.2f endMs=%.2f "
             "imageWaitMs=%.3f imageMaxMs=%.3f slotWaitMs=%.3f slotMaxMs=%.3f "
             "poseToQueueMs=%.3f poseMaxMs=%.3f headTurns=%u stickTurns=%u turnFrames=%u turnP95Ms=%.2f",
             n, drawn, n*1000./elapsed, drawn*1000./elapsed, elapsed/n,
             spacing[(n*95+99)/100-1], maximum, period, gaps, late, discarded,
             wait/n, acquire/n, draw/n, end/n,
             imageWait/waits, imageMax, slotWait/waits, slotMax, poseAge/projections, poseMax,
             headTurns, stickTurns, moving, turnP95);
        start = now;
        wait = acquire = draw = end = maximum = 0;
        n = drawn = gaps = late = discarded = 0;
        acquired=headTurns=stickTurns=moving=0;
        imageWait=slotWait=poseAge=imageMax=slotMax=poseMax=0;
    }
};

struct App {
    ANativeActivity *activity;
    std::atomic<bool> resumed{false}, stop{false};
    unsigned msaa=1,grove=0;
    bool edgeAA=true,game=false,askHands=false,qaStairs=false;
    unsigned qaIntro=0;
    std::atomic<bool> handPermission{false};
    bool clusters=true,occlusion=true,fastClouds=false;
    int fovea=1; // 0 fixed, 1 eye tracked when valid, 2 timed ABBA study
    std::atomic<bool> eyePermission{false};
    bool askPermission=false;
    std::atomic<bool> pendingPrompt{false};
    std::thread worker;
    explicit App(ANativeActivity *a):activity(a) {}
};

struct Runtime {
    App &app;
    XrInstance instance{};
    XrSystemId system{};
    XrSession session{};
    XrSessionState state=XR_SESSION_STATE_UNKNOWN;
    XrSpace local{};
    XrSwapchain swap{};
    XrEnvironmentBlendMode blend=XR_ENVIRONMENT_BLEND_MODE_OPAQUE;
    VkInstance vk{};
    XrGpu gpu{};
    std::vector<VkImage> images, density;
    EyeProfile eye;
    bool eyeReady=false;
    unsigned eyeFrames=0, validFrames=0, usedFrames=0, retryIn=0;
    XrTime eyeStart=0;
    int lastPhase=-1;
    Scene *scene=nullptr;
    FlightActions controls;
    FrameStats stats;
    bool enable2=false, refresh=false, running=false, exiting=false;
    explicit Runtime(App &a):app(a) { gpu.activity=a.activity; }

    ~Runtime() {
        if (gpu.device) vkDeviceWaitIdle(gpu.device);
        if (scene) destroyScene(scene);
        if (swap) xrDestroySwapchain(swap);
        eye.destroy();
        controls.destroyTracking();
        if (local) xrDestroySpace(local);
        if (session) xrDestroySession(session);
        if (controls.set) xrDestroyActionSet(controls.set);
        if (gpu.device) vkDestroyDevice(gpu.device, nullptr);
        if (vk) vkDestroyInstance(vk, nullptr);
        if (instance) xrDestroyInstance(instance);
        LOGI("XR worker released");
    }
    template<class T> T proc(const char *name) {
        PFN_xrVoidFunction fn=nullptr;
        XR(xrGetInstanceProcAddr(instance, name, &fn));
        if (!fn) throw std::runtime_error(name);
        return reinterpret_cast<T>(fn);
    }
#define PROC(name) proc<PFN_##name>(#name)

    void init() {
        XrLoaderInitInfoAndroidKHR loader{XR_TYPE_LOADER_INIT_INFO_ANDROID_KHR};
        loader.applicationVM=app.activity->vm;
        loader.applicationContext=app.activity->clazz;
        XR(PROC(xrInitializeLoaderKHR)(reinterpret_cast<XrLoaderInitInfoBaseHeaderKHR*>(&loader)));
        uint32_t n=0;
        XR(xrEnumerateInstanceExtensionProperties(nullptr, 0, &n, nullptr));
        std::vector<XrExtensionProperties> extensions(n, {XR_TYPE_EXTENSION_PROPERTIES});
        XR(xrEnumerateInstanceExtensionProperties(nullptr, n, &n, extensions.data()));
        for(const auto& e:extensions)
            if(strstr(e.extensionName,"swapchain_update_state")||strstr(e.extensionName,"visibility_mask")||strstr(e.extensionName,"foveation")||
                strstr(e.extensionName,"performance_settings")||strstr(e.extensionName,"space_warp"))
                LOGI("Runtime offers %s",e.extensionName);
        std::vector<const char*> enabled;
        auto add = [&](const char *name) {
            for (auto &extension : extensions) if (!strcmp(name, extension.extensionName)) {
                enabled.push_back(name);
                return true;
            }
            return false;
        };
        bool android=add(XR_KHR_ANDROID_CREATE_INSTANCE_EXTENSION_NAME);
        enable2=add(XR_KHR_VULKAN_ENABLE2_EXTENSION_NAME);
        if (!enable2 && !add(XR_KHR_VULKAN_ENABLE_EXTENSION_NAME))
            throw std::runtime_error("Runtime does not expose a Vulkan binding");
        add("XR_BD_controller_interaction");
        add("XR_BD_ultra_controller_interaction");
        refresh=add(XR_FB_DISPLAY_REFRESH_RATE_EXTENSION_NAME);
        const size_t baseCount=enabled.size();
        bool hands=app.game && app.handPermission.load() && add(XR_EXT_HAND_TRACKING_EXTENSION_NAME);
        eyeReady=app.fovea!=0 && enable2 && eye.enable(extensions,enabled);
        XrInstanceCreateInfoAndroidKHR platform{XR_TYPE_INSTANCE_CREATE_INFO_ANDROID_KHR};
        platform.applicationVM=app.activity->vm;
        platform.applicationActivity=app.activity->clazz;
        XrInstanceCreateInfo ci{XR_TYPE_INSTANCE_CREATE_INFO};
        if (android) ci.next=&platform;
        strcpy(ci.applicationInfo.applicationName, "Yunxiu Vulkan");
        ci.applicationInfo.applicationVersion=1;
        ci.applicationInfo.apiVersion=XR_MAKE_VERSION(1,0,0);
        ci.enabledExtensionCount=uint32_t(enabled.size());
        ci.enabledExtensionNames=enabled.data();
        auto instanceResult=xrCreateInstance(&ci,&instance);
        if(XR_FAILED(instanceResult) && (eyeReady || hands)){
            LOGI("ETFR instance result=%d; retry without optional extensions",instanceResult);
            eyeReady=hands=false;
            ci.enabledExtensionCount=uint32_t(baseCount);
            instanceResult=xrCreateInstance(&ci,&instance);
        }
        XR(instanceResult);
        XrInstanceProperties properties{XR_TYPE_INSTANCE_PROPERTIES};
        XR(xrGetInstanceProperties(instance, &properties));
        LOGI("OpenXR runtime=%s Vulkan enable%d", properties.runtimeName,
             enable2 ? 2 : 1);
        XrSystemGetInfo request{XR_TYPE_SYSTEM_GET_INFO};
        request.formFactor=XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY;
        XR(xrGetSystem(instance, &request, &system));
        eyeReady=eyeReady && eye.probe(instance,system);
        initVulkan();
        XrGraphicsBindingVulkanKHR binding{XR_TYPE_GRAPHICS_BINDING_VULKAN_KHR};
        binding.instance=vk;
        binding.physicalDevice=gpu.physical;
        binding.device=gpu.device;
        binding.queueFamilyIndex=gpu.family;
        binding.queueIndex=0;
        XrSessionCreateInfo sci{XR_TYPE_SESSION_CREATE_INFO};
        sci.next=&binding;
        sci.systemId=system;
        XR(xrCreateSession(instance, &sci, &session));
        XrReferenceSpaceCreateInfo space{XR_TYPE_REFERENCE_SPACE_CREATE_INFO};
        space.referenceSpaceType=XR_REFERENCE_SPACE_TYPE_LOCAL;
        space.poseInReferenceSpace.orientation.w=1;
        XR(xrCreateReferenceSpace(session, &space, &local));
        controls.init(instance,session,app.game,hands);
        gpu.play=app.game;
        gpu.qaStairs=app.qaStairs;
        gpu.qaIntro=app.qaIntro;
        eyeReady=eyeReady && gpu.useRate && app.eyePermission.load() && eye.create(session);
        LOGI("ETFR mode=%d permission=%d profileReady=%d",app.fovea,int(app.eyePermission.load()),int(eyeReady));
        initSwap();
        if (app.stop) return;
        gpu.msaa=app.msaa;
        gpu.edgeAA=app.edgeAA;
        gpu.clusters=app.clusters;
        gpu.occlusion=app.occlusion;
        gpu.fastClouds=app.fastClouds;
        scene=createScene(gpu);
        if (!scene) throw std::runtime_error("createScene returned null");
        eyeReady=eyeReady && runtimeDensityReady(scene);
        LOGI("ETFR runtime density ready=%d",int(eyeReady));
    }

    // With enable1 the runtime supplies a space-separated list of extensions.
    // The two backing buffers stay alive until the corresponding vkCreate call.
    void initVulkan() {
        XrGraphicsRequirementsVulkanKHR req{XR_TYPE_GRAPHICS_REQUIREMENTS_VULKAN_KHR};
        if (enable2) XR(PROC(xrGetVulkanGraphicsRequirements2KHR)(instance, system, &req));
        else XR(PROC(xrGetVulkanGraphicsRequirementsKHR)(instance, system, &req));
        auto api=XR_MAKE_VERSION(1,2,0);
        if (api < req.minApiVersionSupported || api > req.maxApiVersionSupported)
            LOGI("Vulkan 1.2 outside runtime preferred range %u.%u..%u.%u",
                 XR_VERSION_MAJOR(req.minApiVersionSupported), XR_VERSION_MINOR(req.minApiVersionSupported),
                 XR_VERSION_MAJOR(req.maxApiVersionSupported), XR_VERSION_MINOR(req.maxApiVersionSupported));
        std::vector<char> storage;
        std::vector<const char*> names;
        auto legacyExtensions = [&](auto get, auto &ci) {
            uint32_t n=0;
            XR(get(instance, system, 0, &n, nullptr));
            storage.resize(n+1);
            XR(get(instance, system, n, &n, storage.data()));
            names.clear();
            char *save=nullptr;
            for (char *s=strtok_r(storage.data(), " ", &save); s; s=strtok_r(nullptr, " ", &save))
                names.push_back(s);
            ci.enabledExtensionCount=uint32_t(names.size());
            ci.ppEnabledExtensionNames=names.data();
        };
        VkApplicationInfo info{VK_STRUCTURE_TYPE_APPLICATION_INFO};
        info.pApplicationName="Yunxiu Vulkan";
        info.apiVersion=VK_API_VERSION_1_2;
        VkInstanceCreateInfo ci{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
        ci.pApplicationInfo=&info;
        if (enable2) {
            XrVulkanInstanceCreateInfoKHR vci{XR_TYPE_VULKAN_INSTANCE_CREATE_INFO_KHR};
            vci.systemId=system;
            vci.pfnGetInstanceProcAddr=vkGetInstanceProcAddr;
            vci.vulkanCreateInfo=&ci;
            VkResult vr=VK_ERROR_INITIALIZATION_FAILED;
            XR(PROC(xrCreateVulkanInstanceKHR)(instance, &vci, &vk, &vr));
            VK(vr);
            XrVulkanGraphicsDeviceGetInfoKHR get{XR_TYPE_VULKAN_GRAPHICS_DEVICE_GET_INFO_KHR};
            get.systemId=system;
            get.vulkanInstance=vk;
            XR(PROC(xrGetVulkanGraphicsDevice2KHR)(instance, &get, &gpu.physical));
        } else {
            legacyExtensions(PROC(xrGetVulkanInstanceExtensionsKHR), ci);
            VK(vkCreateInstance(&ci, nullptr, &vk));
            XR(PROC(xrGetVulkanGraphicsDeviceKHR)(instance, system, vk, &gpu.physical));
        }
        VkPhysicalDeviceProperties props{};
        vkGetPhysicalDeviceProperties(gpu.physical, &props);
        LOGI("GPU=%s Vulkan=%u.%u maxStorageBufferRange=%u maxDrawIndirectCount=%u",
             props.deviceName, VK_VERSION_MAJOR(props.apiVersion), VK_VERSION_MINOR(props.apiVersion),
             props.limits.maxStorageBufferRange, props.limits.maxDrawIndirectCount);
        if (props.apiVersion < VK_API_VERSION_1_2) throw std::runtime_error("Vulkan 1.2 required");
        uint32_t count=0;
        vkGetPhysicalDeviceQueueFamilyProperties(gpu.physical, &count, nullptr);
        std::vector<VkQueueFamilyProperties> queues(count);
        vkGetPhysicalDeviceQueueFamilyProperties(gpu.physical, &count, queues.data());
        const auto flags = VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT;
        for (gpu.family=0; gpu.family<count; ++gpu.family)
            if ((queues[gpu.family].queueFlags & flags) == flags) break;
        if (gpu.family == count) throw std::runtime_error("No graphics+compute queue");
        float priority=1;
        VkDeviceQueueCreateInfo queue{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
        queue.queueFamilyIndex=gpu.family;
        queue.queueCount=1;
        queue.pQueuePriorities=&priority;
        VkPhysicalDeviceMultiviewFeatures mv{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MULTIVIEW_FEATURES};
        VkPhysicalDeviceFeatures2 supported{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};
        supported.pNext=&mv;
        vkGetPhysicalDeviceFeatures2(gpu.physical, &supported);
        if (!mv.multiview || !supported.features.multiDrawIndirect ||
            !supported.features.drawIndirectFirstInstance)
            throw std::runtime_error("multiview and indirect first-instance draws are required");
        mv.multiviewGeometryShader=mv.multiviewTessellationShader=VK_FALSE;
        VkPhysicalDeviceFeatures features{};
        features.multiDrawIndirect=features.drawIndirectFirstInstance=VK_TRUE;
        features.samplerAnisotropy=supported.features.samplerAnisotropy;
        gpu.grove=app.grove;
        GroveDevice groveDevice;
        groveDevice.configure(gpu,features,mv);
        LOGI("GPU hierarchy request=%u actual=%u",app.grove,gpu.grove);
        VkDeviceCreateInfo dc{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
        dc.pNext=&mv;
        dc.pEnabledFeatures=&features;
        dc.queueCreateInfoCount=1;
        dc.pQueueCreateInfos=&queue;
        if (enable2) {
            RateDevice rates;
            rates.configure(gpu,dc);
            XrVulkanDeviceCreateInfoKHR create{XR_TYPE_VULKAN_DEVICE_CREATE_INFO_KHR};
            create.systemId=system;
            create.pfnGetInstanceProcAddr=vkGetInstanceProcAddr;
            create.vulkanPhysicalDevice=gpu.physical;
            create.vulkanCreateInfo=&dc;
            VkResult vr=VK_ERROR_INITIALIZATION_FAILED;
            auto createDevice=PROC(xrCreateVulkanDeviceKHR);
            auto xr=createDevice(instance,&create,&gpu.device,&vr);
            if(gpu.useRate && !gpu.device && (XR_FAILED(xr)||vr!=VK_SUCCESS)){
                LOGI("Density map refused XR=%d Vk=%d, retrying uniform shading",int(xr),int(vr));
                gpu.useRate=false;dc.pNext=&mv;
                dc.enabledExtensionCount=0;dc.ppEnabledExtensionNames=nullptr;
                xr=createDevice(instance,&create,&gpu.device,&vr);
            }
            XR(xr);
            VK(vr);
        } else {
            legacyExtensions(PROC(xrGetVulkanDeviceExtensionsKHR), dc);
            VK(vkCreateDevice(gpu.physical, &dc, nullptr, &gpu.device));
        }
        LOGI("fragment density enabled=%d",gpu.useRate);
        vkGetDeviceQueue(gpu.device, gpu.family, 0, &gpu.queue);
    }

    void initSwap() {
        constexpr auto stereo=XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
        uint32_t n=0;
        XR(xrEnumerateEnvironmentBlendModes(instance,system,stereo,0,&n,nullptr));
        if (!n) throw std::runtime_error("No stereo environment blend mode");
        std::vector<XrEnvironmentBlendMode> modes(n);
        XR(xrEnumerateEnvironmentBlendModes(instance,system,stereo,n,&n,modes.data()));
        if (std::find(modes.begin(),modes.end(),blend)==modes.end()) blend=modes[0];

        XrViewConfigurationView eyes[2]={{XR_TYPE_VIEW_CONFIGURATION_VIEW},
                                         {XR_TYPE_VIEW_CONFIGURATION_VIEW}};
        XR(xrEnumerateViewConfigurationViews(instance,system,stereo,2,&n,eyes));
        if (n!=2) throw std::runtime_error("Expected two stereo views");
        XrSystemProperties systemProps{XR_TYPE_SYSTEM_PROPERTIES};
        XR(xrGetSystemProperties(instance,system,&systemProps));
        VkPhysicalDeviceProperties vkProps{};
        vkGetPhysicalDeviceProperties(gpu.physical,&vkProps);
        const auto& limit=vkProps.limits;
        const auto& surface=systemProps.graphicsProperties;
        const uint32_t maxWidth=std::min({eyes[0].maxImageRectWidth,eyes[1].maxImageRectWidth,
            surface.maxSwapchainImageWidth,limit.maxFramebufferWidth,limit.maxImageDimension2D,limit.maxViewportDimensions[0]});
        const uint32_t maxHeight=std::min({eyes[0].maxImageRectHeight,eyes[1].maxImageRectHeight,
            surface.maxSwapchainImageHeight,limit.maxFramebufferHeight,limit.maxImageDimension2D,limit.maxViewportDimensions[1]});
        gpu.width=maxWidth;
        gpu.height=maxHeight;
        LOGI("per-eye limit=%ux%u recommended=%ux%u requested=%ux%u",maxWidth,maxHeight,
             eyes[0].recommendedImageRectWidth,eyes[0].recommendedImageRectHeight,gpu.width,gpu.height);
        XR(xrEnumerateSwapchainFormats(session,0,&n,nullptr));
        std::vector<int64_t> formats(n);
        XR(xrEnumerateSwapchainFormats(session,n,&n,formats.data()));
        XrSwapchainCreateInfo ci{XR_TYPE_SWAPCHAIN_CREATE_INFO};
        ci.width=gpu.width;
        ci.height=gpu.height;
        ci.arraySize=2;
        ci.mipCount=ci.faceCount=ci.sampleCount=1;
        // The runtime owns each density image. Pair it with its own color slot.
        // Do not request subsampled swapchains: the fixed fallback needs ordinary color.
        auto create=[&](bool runtime) {
            XrSwapchainCreateInfoFoveationFB fov{XR_TYPE_SWAPCHAIN_CREATE_INFO_FOVEATION_FB};
            fov.flags=XR_SWAPCHAIN_CREATE_FOVEATION_FRAGMENT_DENSITY_MAP_BIT_FB;
            ci.next=runtime?&fov:nullptr;
            for (auto fmt : {VK_FORMAT_R8G8B8A8_SRGB,VK_FORMAT_B8G8R8A8_SRGB,
                             VK_FORMAT_R8G8B8A8_UNORM,VK_FORMAT_B8G8R8A8_UNORM}) {
                if (std::find(formats.begin(),formats.end(),fmt)==formats.end()) continue;
                ci.format=fmt;
                for (bool copy : {true,false}) {
                    ci.usageFlags=XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT |
                        (copy ? XR_SWAPCHAIN_USAGE_TRANSFER_SRC_BIT : 0);
                    XrSwapchain candidate{};
                    XrResult r=xrCreateSwapchain(session,&ci,&candidate);
                    if (XR_SUCCEEDED(r) && candidate) {
                        gpu.format=fmt;
                        gpu.canCopy=copy;
                        swap=candidate;
                        break;
                    }
                    LOGI("swapchain format=%d copy=%d eye=%d result=%d",fmt,copy,runtime,r);
                }
                if (swap) break;
            }
            if (!swap) return false;
            auto reject=[&](){
                xrDestroySwapchain(swap);
                swap=XR_NULL_HANDLE;
                images.clear();density.clear();
                return false;
            };
            if(XR_FAILED(xrEnumerateSwapchainImages(swap,0,&n,nullptr)) || !n) return reject();
            std::vector<XrSwapchainImageVulkanKHR> targets(n,{XR_TYPE_SWAPCHAIN_IMAGE_VULKAN_KHR});
            std::vector<XrSwapchainImageFoveationVulkanFB> maps(n,{XR_TYPE_SWAPCHAIN_IMAGE_FOVEATION_VULKAN_FB});
            if(runtime)for(uint32_t i=0;i<n;++i)targets[i].next=&maps[i];
            auto r=xrEnumerateSwapchainImages(swap,n,&n,reinterpret_cast<XrSwapchainImageBaseHeader*>(targets.data()));
            if(XR_FAILED(r) || !n || n!=targets.size())return reject();
            for(uint32_t i=0;i<n;++i){
                if(!targets[i].image)return reject();
                images.push_back(targets[i].image);
                if(!runtime)continue;
                const auto& m=maps[i];
                LOGI("ETFR density slot=%u size=%ux%u image=%d",i,m.width,m.height,int(m.image!=VK_NULL_HANDLE));
                if(!m.image || m.image==targets[i].image || !m.width || !m.height ||
                    m.width!=maps[0].width || m.height!=maps[0].height ||
                    m.width>gpu.width || m.height>gpu.height) return reject();
                density.push_back(m.image);
            }
            if(runtime){
                gpu.runtimeDensity=density.data();
                gpu.densityWidth=maps[0].width;gpu.densityHeight=maps[0].height;
            }
            gpu.count=n;
            gpu.images=images.data();
            return true;
        };
        if(eyeReady && !create(true)){
            LOGI("ETFR swapchain unavailable; using application density map");
            eyeReady=false;
            eye.destroy();
        }
        if(!eyeReady && !create(false))throw std::runtime_error("No compatible two-layer color swapchain");
        LOGI("stereo recommended=%ux%u actual=%ux%u images=%u format=%d canCopy=%d",
             eyes[0].recommendedImageRectWidth,eyes[0].recommendedImageRectHeight,
             gpu.width,gpu.height,n,gpu.format,gpu.canCopy);
    }

    // One refresh target for the launcher, campaign, tours and diagnostics.
    // Legacy intents with an explicit "hz" cannot override this session policy.
    static constexpr float targetHz=72.f;
    void requestRate() {
        if (!refresh) {
            LOGI("refresh control unavailable, using runtime rate");
            return;
        }
        auto enumerate=PROC(xrEnumerateDisplayRefreshRatesFB);
        uint32_t n=0;
        if (XR_FAILED(enumerate(session,0,&n,nullptr))) return;
        std::vector<float> rates(n);
        if (XR_FAILED(enumerate(session,n,&n,rates.data()))) return;
        for(float rate:rates) LOGI("available refresh=%.2f",rate);
        const auto match=std::find_if(rates.begin(),rates.end(),[](float rate){
            return std::abs(rate-targetHz)<.1f;
        });
        if (match!=rates.end()) {
            auto r=PROC(xrRequestDisplayRefreshRateFB)(session,*match);
            LOGI("refresh request=%.2f result=%d",*match,r);
        } else {
            LOGI("refresh target=%.2f unavailable, using runtime rate",targetHz);
        }
        float actual=0;
        if (XR_SUCCEEDED(PROC(xrGetDisplayRefreshRateFB)(session,&actual)))
            LOGI("current display refresh=%.2f",actual);
    }

    void events() {
        for (;;) {
            XrEventDataBuffer buffer{XR_TYPE_EVENT_DATA_BUFFER};
            XrResult r=xrPollEvent(instance,&buffer);
            if (r==XR_EVENT_UNAVAILABLE) break;
            XR(r);
            if (buffer.type==XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED) {
                const auto &changed=reinterpret_cast<const XrEventDataSessionStateChanged&>(buffer);
                if (changed.session!=session) continue;
                if(state!=changed.state)controls.resetSticks();
                state=changed.state;
                LOGI("state=%d resumed=%d",state,app.resumed.load());
                if (state==XR_SESSION_STATE_FOCUSED && running && refresh) {
                    // A system overlay can change the rate without ending the session.
                    float actual=0;
                    if (XR_SUCCEEDED(PROC(xrGetDisplayRefreshRateFB)(session,&actual)) &&
                        std::abs(actual-targetHz)>=.1f) requestRate();
                } else if (state==XR_SESSION_STATE_STOPPING && running) {
                    XR(xrEndSession(session));
                    running=false;
                } else if (state==XR_SESSION_STATE_EXITING || state==XR_SESSION_STATE_LOSS_PENDING) {
                    exiting=true;
                    return;
                }
            } else if (buffer.type==XR_TYPE_EVENT_DATA_INSTANCE_LOSS_PENDING) {
                exiting=true;
                return;
            } else if (buffer.type==XR_TYPE_EVENT_DATA_INTERACTION_PROFILE_CHANGED) {
                controls.resetSticks();
                controls.describe(instance,session);
            } else if (buffer.type==XR_TYPE_EVENT_DATA_DISPLAY_REFRESH_RATE_CHANGED_FB) {
                LOGI("refresh=%.2f",reinterpret_cast<const XrEventDataDisplayRefreshRateChangedFB&>(buffer).toDisplayRefreshRate);
            } else if (buffer.type==XR_TYPE_EVENT_DATA_EVENTS_LOST) {
                LOGI("lost XR events=%u",reinterpret_cast<const XrEventDataEventsLost&>(buffer).lostEventCount);
            }
        }
        if (!running && state==XR_SESSION_STATE_READY && app.resumed && !app.stop) {
            XrSessionBeginInfo info{XR_TYPE_SESSION_BEGIN_INFO};
            info.primaryViewConfigurationType=XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
            XR(xrBeginSession(session,&info));
            running=true;
            stats={};
            requestRate();
        }
    }

    bool selectDensity(XrTime predicted, XrVector2f (&focus)[2]) {
        if(!eyeReady) return false;
        const bool focused=state==XR_SESSION_STATE_FOCUSED && app.eyePermission.load();
        if(!focused){
            setRuntimeDensity(scene,false);
            eyeStart=0;lastPhase=-1;eyeFrames=validFrames=usedFrames=retryIn=0;
            return false;
        }
        if(!eyeStart) eyeStart=predicted;
        // The diagnostic run changes neither the camera nor the display size.
        // Discard initial loading, then four 9-second windows, fixed/eye/eye/fixed.
        const int phase=app.fovea==2?std::clamp(int((predicted-eyeStart)/9000000000LL),0,5):5;
        if(phase!=lastPhase){
            LOGI("ETFR phase=%d",phase);
            lastPhase=phase;
        }
        XrFoveationEyeTrackedStateMETA tracking{XR_TYPE_FOVEATION_EYE_TRACKED_STATE_META};
        bool ok=false;
        if(retryIn) --retryIn;
        else {
            ok=eye.update(swap,tracking);
            if(!ok) retryIn=60;
        }
        // Validate the pair before selecting the density map, even with AA off.
        bool valid=ok && eye.valid;
        for(const auto& p:tracking.foveationCenter)
            valid=valid && std::isfinite(p.x) && std::isfinite(p.y) &&
                  std::abs(p.x)<=1.f && std::abs(p.y)<=1.f;
        const bool use=valid && (phase==2 || phase==3 || phase==5);
        setRuntimeDensity(scene,use);
        validFrames+=valid; usedFrames+=use;
        if(++eyeFrames==120){
            LOGI("ETFR interval phase=%d frames=%u valid=%u renderedEye=%u",phase,eyeFrames,validFrames,usedFrames);
            eyeFrames=validFrames=usedFrames=0;
        }
        if(!use || !gpu.edgeAA) return false;
        for(int i=0;i<2;++i){
            const auto& p=tracking.foveationCenter[i];
            // The Vulkan viewport has positive height, so NDC -1 is the top.
            focus[i]={0.5f+0.5f*p.x,0.5f+0.5f*p.y};
        }
        return true;
    }

    void frame() {
        XrFrameWaitInfo waitInfo{XR_TYPE_FRAME_WAIT_INFO};
        XrFrameState fs{XR_TYPE_FRAME_STATE};
        auto before=Clock::now();
        XR(xrWaitFrame(session,&waitInfo,&fs));
        auto waited=Clock::now();
        XrFrameBeginInfo begin{XR_TYPE_FRAME_BEGIN_INFO};
        XrResult r=xrBeginFrame(session,&begin);
        XR(r);
        XrCompositionLayerProjection layer{XR_TYPE_COMPOSITION_LAYER_PROJECTION};
        XrCompositionLayerProjectionView out[2]={{XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW},
                                                {XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW}};
        const auto *header=reinterpret_cast<const XrCompositionLayerBaseHeader*>(&layer);
        XrFrameEndInfo end{XR_TYPE_FRAME_END_INFO};
        end.displayTime=fs.predictedDisplayTime;
        end.environmentBlendMode=blend;
        auto ready=Clock::now(), rendered=ready;
        FrameStats::Sample sample{};
        if (fs.shouldRender && app.resumed && !app.stop) {
            // Wait for image ownership and the matching Vulkan slot before
            // sampling either eye. No extra wait for unrelated in-flight images.
            uint32_t index=0;
            XrSwapchainImageAcquireInfo acquire{XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO};
            XR(xrAcquireSwapchainImage(swap,&acquire,&index));
            XrSwapchainImageWaitInfo waitImage{XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO};
            waitImage.timeout=XR_INFINITE_DURATION;
            auto waitStart=Clock::now();
            XR(xrWaitSwapchainImage(swap,&waitImage));
            auto imageReady=Clock::now();
            prepareSceneSlot(scene,index);
            auto slotReady=Clock::now();
            sample.acquired=true;
            sample.imageWait=millis(waitStart,imageReady);
            sample.slotWait=millis(imageReady,slotReady);

            XrVector2f focus[2]{};
            const bool trackedFocus=selectDensity(fs.predictedDisplayTime,focus);
            XrViewLocateInfo locate{XR_TYPE_VIEW_LOCATE_INFO};
            locate.viewConfigurationType=XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
            locate.displayTime=fs.predictedDisplayTime;
            locate.space=local;
            XrViewState validity{XR_TYPE_VIEW_STATE};
            XrView views[2]={{XR_TYPE_VIEW},{XR_TYPE_VIEW}};
            uint32_t n=0;
            auto located=xrLocateViews(session,&locate,&validity,2,&n,views);
            auto sampled=Clock::now();
            constexpr XrViewStateFlags valid=XR_VIEW_STATE_ORIENTATION_VALID_BIT |
                                             XR_VIEW_STATE_POSITION_VALID_BIT;
            const bool usable=XR_SUCCEEDED(located) && n==2 && (validity.viewStateFlags & valid)==valid;
            ready=rendered=sampled;
            if (usable) {
                // Sync only on a frame that consumes the input, so an invalid
                // tracking frame cannot silently eat a rising button edge.
                FlightInput input{};
                input.focused=state==XR_SESSION_STATE_FOCUSED;
                if(input.focused)input=controls.read(session,local,fs.predictedDisplayTime);
                if(trackedFocus){
                    input.trackedFocus=true;
                    input.focus[0]=focus[0];
                    input.focus[1]=focus[1];
                }
                ready=Clock::now();
                drawScene(scene,index,views,fs.predictedDisplayTime,input);
                rendered=Clock::now();
                sample.orientation=views[0].pose.orientation;
                sample.stick=input.rx;
                sample.poseToQueue=millis(sampled,rendered);
            }
            // Return the acquired image even if tracking was temporarily lost.
            XrSwapchainImageReleaseInfo release{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
            XR(xrReleaseSwapchainImage(swap,&release));
            check(located,"xrLocateViews");
            if (usable) {
                for (uint32_t i=0;i<2;++i) {
                    // Submit tracking-space poses, not the virtual flight transform.
                    out[i].pose=views[i].pose;
                    out[i].fov=views[i].fov;
                    out[i].subImage.swapchain=swap;
                    out[i].subImage.imageArrayIndex=i;
                    auto size=renderExtent(scene);
                    out[i].subImage.imageRect.extent={int32_t(size.width),int32_t(size.height)};
                }
                layer.space=local;
                layer.views=out;
                layer.viewCount=2;
                end.layers=&header;
                end.layerCount=1;
            }
        }
        auto submitted=Clock::now();
        XR(xrEndFrame(session,&end));
        if(exitRequested(scene)){
            xrRequestExitSession(session);
            exiting=true;
        }
        stats.record(fs,end.layerCount!=0,r==XR_FRAME_DISCARDED,before,waited,
                     ready,rendered,submitted,Clock::now(),sample);
    }

    void run() {
        // NativeActivity receives the permission result by leaving and
        // re-entering the foreground. Defer swapchain choice through that
        // first dialog, without blocking the Android UI thread.
        const auto limit=Clock::now()+std::chrono::seconds(60);
        while (!app.stop && (!app.resumed || (app.pendingPrompt && Clock::now()<limit)))
            std::this_thread::sleep_for(std::chrono::milliseconds(8));
        if (app.stop) return;
        init();
        while (!app.stop && !exiting) {
            events();
            if (exiting || app.stop) break;
            if (running) frame();
            else std::this_thread::sleep_for(std::chrono::milliseconds(8));
        }
        if (running && !exiting) xrRequestExitSession(session);
    }
};

void worker(App &app) {
    JNIEnv *env=nullptr;
    auto vm=app.activity->vm;
    if (vm->AttachCurrentThread(&env,nullptr)!=JNI_OK) {
        LOGE("Failed attaching OpenXR worker to VM");
        ANativeActivity_finish(app.activity);
        return;
    }
    try {
        Runtime runtime(app);
        runtime.run();
    } catch (const std::exception &e) {
        LOGE("OpenXR stopped: %s",e.what());
    } catch (...) {
        LOGE("OpenXR stopped: unknown failure");
    }
    if (!app.stop) ANativeActivity_finish(app.activity);
    vm->DetachCurrentThread();
}

float extra(ANativeActivity *activity, const char *key, float fallback) {
    JNIEnv *env=activity->env; // onCreate runs on the Android main thread
    env->PushLocalFrame(8);
    auto cls=env->GetObjectClass(activity->clazz);
    auto getter=env->GetMethodID(cls,"getIntent","()Landroid/content/Intent;");
    auto intent=env->CallObjectMethod(activity->clazz,getter);
    float value=fallback;
    if (intent) {
        auto method=env->GetMethodID(env->GetObjectClass(intent),"getFloatExtra","(Ljava/lang/String;F)F");
        value=env->CallFloatMethod(intent,method,env->NewStringUTF(key),jfloat(fallback));
    }
    if (env->ExceptionCheck()) { env->ExceptionClear(); value=fallback; }
    env->PopLocalFrame(nullptr);
    return std::isfinite(value)?value:fallback;
}

// The OS owns the eye permission dialog. Denial leaves the local density
// map active. No eye rays or coordinates cross into telemetry or storage.
void eyePermission(App &app){
    if(!app.fovea && !app.game)return;
    auto a=app.activity;
    auto env=a->env;
    if(env->PushLocalFrame(12)<0){env->ExceptionClear();return;}
    auto cls=env->GetObjectClass(a->clazz);
    auto permission=env->NewStringUTF("com.picovr.permission.EYE_TRACKING");
    auto check=env->GetMethodID(cls,"checkSelfPermission","(Ljava/lang/String;)I");
    bool granted=check && env->CallIntMethod(a->clazz,check,permission)==0;
    if(env->ExceptionCheck()){env->ExceptionClear();granted=false;}
    app.eyePermission=granted;
    app.pendingPrompt=false;
    auto hand=env->NewStringUTF("com.picovr.permission.HAND_TRACKING");
    bool hands=check && env->CallIntMethod(a->clazz,check,hand)==0;
    if(env->ExceptionCheck()){env->ExceptionClear();hands=false;}
    app.handPermission=hands;
    bool wantEye=!granted && app.askPermission;
    bool wantHand=!hands && app.askHands;
    if(wantEye || wantHand){
        app.askPermission=app.askHands=false;
        auto request=env->GetMethodID(cls,"requestPermissions","([Ljava/lang/String;I)V");
        if(request){
            auto perms=env->NewObjectArray(int(wantEye)+int(wantHand),env->FindClass("java/lang/String"),permission);
            if(perms && wantHand)env->SetObjectArrayElement(perms,int(wantEye),hand);
            if(perms){
                app.pendingPrompt=true;
                env->CallVoidMethod(a->clazz,request,perms,jint(72));
            }
        }
        if(env->ExceptionCheck()){env->ExceptionClear();app.pendingPrompt=false;LOGI("ETFR permission dialog unavailable");}
    }
    LOGI("ETFR permission granted=%d",int(granted));
    env->PopLocalFrame(nullptr);
}

App *owner(ANativeActivity *a) { return static_cast<App*>(a->instance); }
int drainInput(int, int, void *data) {
    auto queue=static_cast<AInputQueue*>(data);
    AInputEvent *event=nullptr;
    while (AInputQueue_getEvent(queue,&event)>=0) {
        if (AInputQueue_preDispatchEvent(queue,event)) continue;
        // Let Android handle Back. XR actions are the sole source of locomotion.
        AInputQueue_finishEvent(queue,event,0);
    }
    return 1;
}
} // namespace

extern "C" __attribute__((visibility("default")))
void ANativeActivity_onCreate(ANativeActivity *a, void*, size_t) {
    ANativeActivity_setWindowFlags(a,AWINDOW_FLAG_KEEP_SCREEN_ON|AWINDOW_FLAG_FULLSCREEN,0);
    auto app=new App(a);
    a->instance=app;

    // Default to selective AA. Explicit MSAA requests are comparison runs.
    const float aa=extra(a,"msaa",-1.f);
    app->edgeAA=extra(a,"edge",aa<0.f ? 1.f : 0.f)>0.f;
    app->msaa=!app->edgeAA && aa>=2.f ? 2u : 1u;
    app->fovea=int(std::clamp(extra(a,"fovea",1),0.f,2.f));
    // Prompt once on a new install. An explicit test launch can request
    // the OS dialog again. A refusal never prevents the fixed path.
    const std::string asked=std::string(a->internalDataPath)+"/.eye-requested";
    app->askPermission=app->fovea && extra(a,"askEye",access(asked.c_str(),F_OK)==0?0.f:1.f)>0.f;
    if(app->askPermission) if(auto* f=std::fopen(asked.c_str(),"w"))std::fclose(f);
    const float explicitMode=extra(a,"grove",-1);
    app->game=app->msaa==1 && extra(a,"game",explicitMode<0 && aa<0 ? 1.f:0.f)>0;
    const std::string askedHands=std::string(a->internalDataPath)+"/.hands-requested";
    app->askHands=app->game && extra(a,"askHands",access(askedHands.c_str(),F_OK)==0?0.f:1.f)>0;
    if(app->askHands) if(auto* f=std::fopen(askedHands.c_str(),"w"))std::fclose(f);
    float path=explicitMode<0?(app->game?2.f:0.f):explicitMode;
    app->grove=path==2 && app->msaa==1?2:(path==1 || path==2?1:0);
    app->qaStairs=app->game && extra(a,"qaStairs",0.f)>0.f;
    if(app->game && !app->qaStairs){
        const float mode=extra(a,"qaIntro",0.f);
        if(mode==1.f || mode==2.f || mode==3.f || mode==4.f || mode==5.f || mode==6.f || mode==7.f || mode==8.f)app->qaIntro=unsigned(mode);
    }
    app->clusters=extra(a,"clusters",1)>0.f;
    app->occlusion=extra(a,"occlusion",1)>0.f;
    app->fastClouds=extra(a,"fastClouds",0)>0.f;
    a->callbacks->onResume=[](ANativeActivity *a){ eyePermission(*owner(a)); owner(a)->resumed=true; };
    a->callbacks->onPause=[](ANativeActivity *a){ owner(a)->resumed=false; };
    a->callbacks->onStop=[](ANativeActivity *a){ owner(a)->resumed=false; };
    a->callbacks->onInputQueueCreated=[](ANativeActivity*, AInputQueue *queue) {
        AInputQueue_attachLooper(queue,ALooper_forThread(),ALOOPER_POLL_CALLBACK,drainInput,queue);
    };
    a->callbacks->onInputQueueDestroyed=[](ANativeActivity*, AInputQueue *queue) {
        AInputQueue_detachLooper(queue);
    };
    a->callbacks->onDestroy=[](ANativeActivity *a) {
        auto app=owner(a);
        app->stop=true;
        if (app->worker.joinable()) app->worker.join();
        a->instance=nullptr;
        delete app;
    };
    app->worker=std::thread(worker,std::ref(*app));
}
