// Members of Scene. Resolve in the multiview subpass, directly to the
// single-sampled OpenXR image. Never depend on the runtime creating swapchain
// images with VK_IMAGE_CREATE_MULTISAMPLED_RENDER_TO_SINGLE_SAMPLED_BIT_EXT.
VkSampleCountFlags supportedMsaa(VkFormat format,VkImageUsageFlags usage) const {
    VkImageFormatProperties caps{};
    auto result=vkGetPhysicalDeviceImageFormatProperties(g.physical,format,VK_IMAGE_TYPE_2D,
        VK_IMAGE_TILING_OPTIMAL,usage|VK_IMAGE_USAGE_TRANSIENT_ATTACHMENT_BIT,0,&caps);
    if(result!=VK_SUCCESS || caps.maxExtent.width<g.width || caps.maxExtent.height<g.height ||
       caps.maxArrayLayers<2)return 0;
    return caps.sampleCounts;
}

// Use lazily allocated attachments only. At full size, backing three 2x
// stereo color+depth pairs with ordinary device memory could cost >1 GiB.
VkImageView msTarget(unsigned slot,bool color,VkSampleCountFlagBits samples){
    VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    ci.imageType=VK_IMAGE_TYPE_2D;ci.format=color?g.format:VK_FORMAT_D32_SFLOAT;
    ci.extent={g.width,g.height,1};ci.mipLevels=1;ci.arrayLayers=2;ci.samples=samples;
    ci.usage=VK_IMAGE_USAGE_TRANSIENT_ATTACHMENT_BIT |
        (color?VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT:VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT);
    VkImage image{};
    CHECK(vkCreateImage(dev,&ci,nullptr,&image));
    VkDeviceMemory memory{};
    bool allocated=false;
    try{
        VkMemoryRequirements req{};
        vkGetImageMemoryRequirements(dev,image,&req);
        VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        ai.allocationSize=req.size;
        ai.memoryTypeIndex=type(req.memoryTypeBits,VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT |
                                                  VK_MEMORY_PROPERTY_LAZILY_ALLOCATED_BIT);
        CHECK(vkAllocateMemory(dev,&ai,nullptr,&memory));
        allocated=true;
        CHECK(vkBindImageMemory(dev,image,memory,0));
        cleanup.emplace_back([=]{vkDestroyImage(dev,image,nullptr);vkFreeMemory(dev,memory,nullptr);});
    }catch(...){
        vkDestroyImage(dev,image,nullptr);
        if(allocated)vkFreeMemory(dev,memory,nullptr);
        throw;
    }
#ifdef YX_OFFSCREEN
    (color?slots[slot].lazyColor:slots[slot].lazyDepth)=memory;
#else
    (void)slot;
#endif
    return view(image,ci.format,color?VK_IMAGE_ASPECT_COLOR_BIT:VK_IMAGE_ASPECT_DEPTH_BIT);
}

void prepareMsaa(){
    if(g.msaa>1){
        const auto& limits=props.limits;
        const auto supported=limits.framebufferColorSampleCounts & limits.framebufferDepthSampleCounts &
            supportedMsaa(g.format,VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT) &
            supportedMsaa(VK_FORMAT_D32_SFLOAT,VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT);
        constexpr auto count=VK_SAMPLE_COUNT_2_BIT;
        if(supported&count){
            const auto mark=cleanup.size();
            try{
                for(unsigned i=0;i<g.count;i++){
                    slots[i].msColor=msTarget(i,true,count);
                    slots[i].msDepth=msTarget(i,false,count);
                }
                sceneSamples=count;
            }catch(const runtime_error& e){
                LOG("MSAA %u unavailable, releasing partial attachments: %s",unsigned(count),e.what());
                while(cleanup.size()>mark){cleanup.back()();cleanup.pop_back();}
                for(auto& slot:slots)slot=Slot{};
            }
        }
    }
    LOG("MSAA requested=%u actual=%u lazy=%d eye=%ux%u",g.msaa,unsigned(sceneSamples),
        int(sceneSamples!=VK_SAMPLE_COUNT_1_BIT),g.width,g.height);
#ifdef YX_OFFSCREEN
    printf("MSAA requested=%u actual=%u lazy=%d eye=%ux%u\n",g.msaa,unsigned(sceneSamples),
        int(sceneSamples!=VK_SAMPLE_COUNT_1_BIT),g.width,g.height);
#endif
}
