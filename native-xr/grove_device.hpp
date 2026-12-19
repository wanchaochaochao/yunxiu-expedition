#pragma once
#include "bridge.hpp"
// App and benchmark must negotiate the same optional Vulkan 1.2 features.
// 0 = existing renderer, 1 = GPU indirect forward, 2 = visibility buffer.
struct GroveDevice {
    VkPhysicalDeviceVulkan12Features enabled{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES};
    void configure(XrGpu& g, VkPhysicalDeviceFeatures& features, VkPhysicalDeviceMultiviewFeatures& mv){
        if(!g.grove)return;
        VkPhysicalDeviceVulkan12Features f{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES};
        VkPhysicalDeviceFeatures2 caps{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2,&f};
        vkGetPhysicalDeviceFeatures2(g.physical,&caps);
        VkPhysicalDeviceMultiviewProperties mp{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MULTIVIEW_PROPERTIES};
        VkPhysicalDeviceProperties2 props{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2,&mp};
        vkGetPhysicalDeviceProperties2(g.physical,&props);
        auto& lim=props.properties.limits;
        if(!f.drawIndirectCount || lim.maxPerStageDescriptorStorageBuffers<13 ||
           lim.maxStorageBufferRange<16000000 || mp.maxMultiviewInstanceIndex<262143){
            g.grove=0;return;
        }
        mv.pNext=&enabled;
        enabled.drawIndirectCount=VK_TRUE;
        if(g.grove!=2)return;
        VkFormatProperties format;
        vkGetPhysicalDeviceFormatProperties(g.physical,VK_FORMAT_R32_UINT,&format);
        if(!caps.features.geometryShader || !f.shaderSampledImageArrayNonUniformIndexing ||
            !(format.optimalTilingFeatures&VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT) ||
            lim.maxPerStageDescriptorSampledImages<4098 || lim.maxPerStageDescriptorSamplers<4098 ||
            lim.maxDescriptorSetSampledImages<4098 || lim.maxDescriptorSetSamplers<4098 ||
            lim.maxPerStageResources<4112 || lim.maxStorageBufferRange<855093260){
            g.grove=1;return;
        }
        features.geometryShader=VK_TRUE; // fragment gl_PrimitiveID, no geometry stage
        enabled.shaderSampledImageArrayNonUniformIndexing=VK_TRUE;
    }
};
