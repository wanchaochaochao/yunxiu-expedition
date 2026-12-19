// Members of Scene. Main-view depth has no reader after the render pass.
// Keep one image per fenced swapchain slot, shared only by that slot's
// alternative fixed and runtime FDM framebuffers. Never apply this policy
// to color, the density attachments or the reusable sampled shadow cache.
bool requestLazyDepth() const {
#ifdef YX_OFFSCREEN
    const char* option=std::getenv("YX_LAZY_DEPTH");
    return option && !strcmp(option,"1");
#elif defined(YX_LAZY_DEPTH) && YX_LAZY_DEPTH
    return true;
#else
    return false;
#endif
}

VkImageView depth(uint32_t slot,bool visibility=false){
    VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    ci.imageType=VK_IMAGE_TYPE_2D;ci.format=visibility?VK_FORMAT_R32_UINT:VK_FORMAT_D32_SFLOAT;
    ci.extent={g.width,g.height,1};ci.mipLevels=1;ci.arrayLayers=2;ci.samples=VK_SAMPLE_COUNT_1_BIT;
    ci.usage=VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT|VK_IMAGE_USAGE_TRANSIENT_ATTACHMENT_BIT;
    if(visibility)ci.usage=VK_IMAGE_USAGE_TRANSIENT_ATTACHMENT_BIT|VK_IMAGE_USAGE_INPUT_ATTACHMENT_BIT|VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    bool wantLazy=visibility||requestLazyDepth();
#ifdef YX_OFFSCREEN
    if(visibility && wants(10)){
        ci.usage&=~VK_IMAGE_USAGE_TRANSIENT_ATTACHMENT_BIT;
        wantLazy=false;
    }
#endif
    constexpr auto lazy=VK_MEMORY_PROPERTY_LAZILY_ALLOCATED_BIT;
    constexpr auto local=VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
    bool retry=false;
    for(;;){
        VkImage im{};
        CHECK(vkCreateImage(dev,&ci,nullptr,&im));
        VkMemoryRequirements req{};
        vkGetImageMemoryRequirements(dev,im,&req);
        // Preserve the original device-local choice for the control run.
        // A retry always uses an ordinary compatible heap. Recreate the
        // image on a failed bind rather than reusing an indeterminate handle.
        uint32_t first=UINT32_MAX,ordinary=UINT32_MAX,onDemand=UINT32_MAX;
        for(uint32_t i=0;i<mem.memoryTypeCount;++i){
            const auto props=mem.memoryTypes[i].propertyFlags;
            if(!(req.memoryTypeBits&(1u<<i)) || !(props&local) ||
               (props&VK_MEMORY_PROPERTY_PROTECTED_BIT))continue;
            if(first==UINT32_MAX)first=i;
            auto& pick=(props&lazy)?onDemand:ordinary;
            if(pick==UINT32_MAX)pick=i;
        }
        const bool attempt=wantLazy && !retry && onDemand!=UINT32_MAX;
        uint32_t selected=attempt?onDemand:(retry?ordinary:first);
        if(selected==UINT32_MAX){
            vkDestroyImage(dev,im,nullptr);
            throw runtime_error("No compatible Vulkan depth memory");
        }
        VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        ai.allocationSize=req.size;ai.memoryTypeIndex=selected;
        VkDeviceMemory m{};
        VkResult result=vkAllocateMemory(dev,&ai,nullptr,&m);
        const bool allocated=result==VK_SUCCESS;
        if(allocated)result=vkBindImageMemory(dev,im,m,0);
        if(result!=VK_SUCCESS){
            vkDestroyImage(dev,im,nullptr);
            if(allocated)vkFreeMemory(dev,m,nullptr);
            if(!attempt || ordinary==UINT32_MAX || result==VK_ERROR_DEVICE_LOST)
                throw runtime_error("Depth allocation or bind failed "+to_string(result));
            LOG("depth lazy failed slot=%u result=%d, retrying ordinary memory",slot,int(result));
            retry=true;
            continue;
        }
        cleanup.emplace_back([=]{vkDestroyImage(dev,im,nullptr);vkFreeMemory(dev,m,nullptr);});
        const bool isLazy=selected==onDemand;
        LOG("depth slot=%u requested=%d available=%d lazy=%d retry=%d type=%u bytes=%llu",
            slot,int(wantLazy),int(onDemand!=UINT32_MAX),int(isLazy),int(retry),selected,
            static_cast<unsigned long long>(req.size));
#ifdef YX_OFFSCREEN
        printf("depth slot=%u requested=%d available=%d lazy=%d retry=%d type=%u bytes=%llu\n",
               slot,int(wantLazy),int(onDemand!=UINT32_MAX),int(isLazy),int(retry),selected,
               static_cast<unsigned long long>(req.size));
        if(isLazy && !visibility)slots[slot].lazyDepth=m;
#endif
        return view(im,ci.format,visibility?VK_IMAGE_ASPECT_COLOR_BIT:VK_IMAGE_ASPECT_DEPTH_BIT);
    }
}
