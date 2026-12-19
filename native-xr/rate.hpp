#pragma once
#include "bridge.hpp"
#include <algorithm>
#include <cstring>
#include <vector>

// Only use ordinary (non-subsampled) OpenXR color attachments. The compositor
// must be able to sample the submitted image with its normal distortion shader.
struct RateDevice {
    VkPhysicalDeviceFragmentDensityMapFeaturesEXT feature{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FRAGMENT_DENSITY_MAP_FEATURES_EXT};
    const char* name=VK_EXT_FRAGMENT_DENSITY_MAP_EXTENSION_NAME;
    void configure(XrGpu& gpu,VkDeviceCreateInfo& dc) {
        auto d=gpu.physical;
        uint32_t n=0;
        if(vkEnumerateDeviceExtensionProperties(d,nullptr,&n,nullptr)!=VK_SUCCESS)return;
        std::vector<VkExtensionProperties> ext(n);
        if(vkEnumerateDeviceExtensionProperties(d,nullptr,&n,ext.data())!=VK_SUCCESS)return;
        if(std::none_of(ext.begin(),ext.end(),[this](auto& e){return !strcmp(name,e.extensionName);} ))return;
        VkPhysicalDeviceFeatures2 supported{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2,&feature};
        vkGetPhysicalDeviceFeatures2(d,&supported);
        if(!feature.fragmentDensityMap||!feature.fragmentDensityMapNonSubsampledImages)return;
        VkPhysicalDeviceFragmentDensityMapPropertiesEXT limits{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FRAGMENT_DENSITY_MAP_PROPERTIES_EXT};
        VkPhysicalDeviceProperties2 props{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2,&limits};
        vkGetPhysicalDeviceProperties2(d,&props);
        auto lo=limits.minFragmentDensityTexelSize,hi=limits.maxFragmentDensityTexelSize;
        if(lo.width>32||lo.height>32||hi.width<32||hi.height<32)return;
        VkFormatProperties fp{};vkGetPhysicalDeviceFormatProperties(d,VK_FORMAT_R8G8_UNORM,&fp);
        constexpr VkFormatFeatureFlags needed=VK_FORMAT_FEATURE_FRAGMENT_DENSITY_MAP_BIT_EXT|VK_FORMAT_FEATURE_TRANSFER_DST_BIT;
        if((fp.optimalTilingFeatures&needed)!=needed)return;
        feature.fragmentDensityMapDynamic=VK_FALSE;
        feature.pNext=const_cast<void*>(dc.pNext);
        dc.pNext=&feature;
        dc.enabledExtensionCount=1;
        dc.ppEnabledExtensionNames=&name;
        gpu.useRate=true;
    }
};
