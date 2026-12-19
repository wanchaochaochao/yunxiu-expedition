// Part of Scene. Own the fixed fallback, borrow per-slot OpenXR density images.
// Both paths use the same full-sized color and depth attachments.
VkImage rateImage{};
VkImageView rateView{};
Buffer rateUpload{};
uint32_t tilesX=0,tilesY=0;
bool rateReady=false;
bool runtimeReady=false, useRuntime=false;
unsigned runtimeSamples=0;
bool compatibleRuntimeDensity() const {
    if(!g.useRate || !g.runtimeDensity || !g.count)return false;
    // The runtime's tile size need not be the fallback's 32 pixels.
    VkPhysicalDeviceFragmentDensityMapPropertiesEXT limits{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FRAGMENT_DENSITY_MAP_PROPERTIES_EXT};
    VkPhysicalDeviceProperties2 info{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2,&limits};
    vkGetPhysicalDeviceProperties2(g.physical,&info);
    const auto tile=limits.maxFragmentDensityTexelSize;
    if(uint64_t(g.densityWidth)*tile.width<g.width ||
       uint64_t(g.densityHeight)*tile.height<g.height)return false;
    for(unsigned i=0;i<g.count;i++)if(!g.runtimeDensity[i])return false;
    return true;
}
void makeMultiviewPass(){
    // 0 scene color, 1 depth, optional 2 single-sample resolve, optional density last.
    const bool resolve=sceneSamples!=VK_SAMPLE_COUNT_1_BIT;
    const bool visibility=g.grove==2;
    const unsigned densityIndex=(resolve||visibility)?3:2;
    VkAttachmentDescription2 a[4]{};
    for(int i=0;i<2;i++){
        a[i].sType=VK_STRUCTURE_TYPE_ATTACHMENT_DESCRIPTION_2;
        a[i].format=i==0?g.format:VK_FORMAT_D32_SFLOAT;
        a[i].samples=sceneSamples;
        a[i].loadOp=VK_ATTACHMENT_LOAD_OP_CLEAR;
        a[i].storeOp=(i!=0 || resolve)?VK_ATTACHMENT_STORE_OP_DONT_CARE:VK_ATTACHMENT_STORE_OP_STORE;
        a[i].stencilLoadOp=VK_ATTACHMENT_LOAD_OP_DONT_CARE;a[i].stencilStoreOp=VK_ATTACHMENT_STORE_OP_DONT_CARE;
        a[i].finalLayout=i==0?VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL:VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    }
    if(resolve){
        a[2]=a[0];a[2].samples=VK_SAMPLE_COUNT_1_BIT;
        a[2].loadOp=VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        a[2].storeOp=VK_ATTACHMENT_STORE_OP_STORE;
    }
    if(visibility){
        a[2]=a[1];a[2].format=VK_FORMAT_R32_UINT;
        a[2].finalLayout=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    }
    if(g.useRate){
        auto& rate=a[densityIndex];
        rate=a[1];rate.samples=VK_SAMPLE_COUNT_1_BIT;rate.format=VK_FORMAT_R8G8_UNORM;
        rate.loadOp=VK_ATTACHMENT_LOAD_OP_LOAD;
        rate.initialLayout=rate.finalLayout=VK_IMAGE_LAYOUT_FRAGMENT_DENSITY_MAP_OPTIMAL_EXT;
    }
    VkAttachmentReference2 color{VK_STRUCTURE_TYPE_ATTACHMENT_REFERENCE_2,nullptr,0,a[0].finalLayout,VK_IMAGE_ASPECT_COLOR_BIT};
    VkAttachmentReference2 depthRef{VK_STRUCTURE_TYPE_ATTACHMENT_REFERENCE_2,nullptr,1,a[1].finalLayout,VK_IMAGE_ASPECT_DEPTH_BIT};
    VkAttachmentReference2 output=color;output.attachment=2;
    VkRenderPassFragmentDensityMapCreateInfoEXT density{VK_STRUCTURE_TYPE_RENDER_PASS_FRAGMENT_DENSITY_MAP_CREATE_INFO_EXT,nullptr,{densityIndex,a[densityIndex].finalLayout}};
    VkSubpassDescription2 sp{VK_STRUCTURE_TYPE_SUBPASS_DESCRIPTION_2};

    sp.pipelineBindPoint=VK_PIPELINE_BIND_POINT_GRAPHICS;
    sp.colorAttachmentCount=1;sp.pColorAttachments=&color;sp.pDepthStencilAttachment=&depthRef;
    if(resolve)sp.pResolveAttachments=&output;
    sp.viewMask=3;
    VkRenderPassCreateInfo2 rp{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO_2};
    if(g.useRate)rp.pNext=&density;
    rp.attachmentCount=densityIndex+unsigned(g.useRate);rp.pAttachments=a;rp.subpassCount=1;rp.pSubpasses=&sp;
    rp.correlatedViewMaskCount=1;rp.pCorrelatedViewMasks=&sp.viewMask;
    // Tile-local ID buffer, no intermediate full-image store or sampling.
    VkSubpassDescription2 stages[2]={sp,sp};
    VkAttachmentReference2 id=color;id.attachment=2;
    VkAttachmentReference2 readId=id;readId.layout=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    VkSubpassDependency2 dep{VK_STRUCTURE_TYPE_SUBPASS_DEPENDENCY_2};
    if(visibility){
        stages[0].pColorAttachments=&id;
        stages[1].inputAttachmentCount=1;stages[1].pInputAttachments=&readId;
        dep.srcSubpass=0;dep.dstSubpass=1;
        auto tests=VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT|VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
        dep.srcStageMask=tests|VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        dep.dstStageMask=tests|VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
        dep.srcAccessMask=VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT|VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
        dep.dstAccessMask=VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT|VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT|VK_ACCESS_INPUT_ATTACHMENT_READ_BIT;
        dep.dependencyFlags=VK_DEPENDENCY_BY_REGION_BIT|VK_DEPENDENCY_VIEW_LOCAL_BIT;
        rp.dependencyCount=1;rp.pDependencies=&dep;rp.subpassCount=2;rp.pSubpasses=stages;
    }
    auto create=(PFN_vkCreateRenderPass2)vkGetDeviceProcAddr(dev,"vkCreateRenderPass2");
    if(!create)throw runtime_error("Missing Vulkan 1.2 render pass entry point");
    CHECK(create(dev,&rp,nullptr,&pass));
    cleanup.emplace_back([this]{vkDestroyRenderPass(dev,pass,nullptr);});
#ifdef YX_OFFSCREEN
    if(wants(10)){
        // Compatible pass with one changed storeOp, using the same ordinary
        // ID allocation for BOTH arms of this bandwidth sensitivity test.
        a[2].storeOp=VK_ATTACHMENT_STORE_OP_STORE;
        CHECK(create(dev,&rp,nullptr,&storePass));
        cleanup.emplace_back([this]{vkDestroyRenderPass(dev,storePass,nullptr);});
    }
#endif
    if(!g.useRate)return;
    tilesX=(g.width+31)/32;tilesY=(g.height+31)/32;
    VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    ci.imageType=VK_IMAGE_TYPE_2D;ci.extent={tilesX,tilesY,1};ci.format=VK_FORMAT_R8G8_UNORM;
    ci.arrayLayers=2;ci.mipLevels=1;ci.samples=VK_SAMPLE_COUNT_1_BIT;
    ci.usage=VK_IMAGE_USAGE_FRAGMENT_DENSITY_MAP_BIT_EXT|VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    CHECK(vkCreateImage(dev,&ci,nullptr,&rateImage));
    VkMemoryRequirements req{};vkGetImageMemoryRequirements(dev,rateImage,&req);
    VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};ai.allocationSize=req.size;
    ai.memoryTypeIndex=type(req.memoryTypeBits,VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    VkDeviceMemory m{};CHECK(vkAllocateMemory(dev,&ai,nullptr,&m));
    cleanup.emplace_back([this,m]{vkDestroyImage(dev,rateImage,nullptr);vkFreeMemory(dev,m,nullptr);});
    CHECK(vkBindImageMemory(dev,rateImage,m,0));
    rateView=view(rateImage,ci.format,VK_IMAGE_ASPECT_COLOR_BIT);
    rateUpload=buffer(4*tilesX*tilesY,VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
}
void uploadRates(VkCommandBuffer cmd,const XrView* views){
    if(!g.useRate||rateReady)return;
    float center=.42f,outer=.63f;
#ifdef YX_OFFSCREEN
    const char* test=std::getenv("YX_RATE");
    if(test&&!strcmp(test,"full"))center=outer=2;
    if(test&&!strcmp(test,"wide")){center=.68f;outer=.85f;}
    if(test&&!strcmp(test,"balanced")){center=.55f;outer=.78f;}
#endif
    auto* dst=(uint8_t*)rateUpload.ptr;
    for(uint32_t i=0;i<2;i++){
        const auto& f=views[i].fov;
        float l=tanf(f.angleLeft),r=tanf(f.angleRight),b=tanf(f.angleDown),t=tanf(f.angleUp);
        float u=clamp(-l/(r-l),.38f,.62f),v=clamp(t/(t-b),.38f,.62f);
        unsigned full=0,half=0;
        for(unsigned y=0;y<tilesY;y++)for(unsigned x=0;x<tilesX;x++){
            float dx=2*((32*x+16.f)/g.width-u),dy=2*((32*y+16.f)/g.height-v);
            float rr=dx*dx+dy*dy;
            // In the shoulder, preserve detail along the tangent.
            uint8_t value=rr<=center*center?0:rr<outer*outer?(fabsf(dx)>fabsf(dy)?4:1):5;
            *dst++=(value&4)?127:255;
            *dst++=(value&1)?127:255;
            full+=value==0;half+=value==1||value==4;
        }
        LOG("FDM eye=%u center=(%.3f,%.3f) full=%u half=%u quarter=%u",i,u,v,full,half,tilesX*tilesY-full-half);
    }
    // Static density data must be available before recording the first render
    // pass. This one-time copy runs before loading the world, never per frame.
    VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    begin.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    CHECK(vkBeginCommandBuffer(cmd,&begin));
    VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    b.srcQueueFamilyIndex=b.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
    b.image=rateImage;b.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,2};
    b.oldLayout=VK_IMAGE_LAYOUT_UNDEFINED;b.newLayout=VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    b.dstAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;
    vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,0,0,nullptr,0,nullptr,1,&b);
    VkBufferImageCopy copy{};copy.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,2};copy.imageExtent={tilesX,tilesY,1};
    vkCmdCopyBufferToImage(cmd,rateUpload.handle,rateImage,b.newLayout,1,&copy);
    b.oldLayout=b.newLayout;b.newLayout=VK_IMAGE_LAYOUT_FRAGMENT_DENSITY_MAP_OPTIMAL_EXT;
    b.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;b.dstAccessMask=VK_ACCESS_FRAGMENT_DENSITY_MAP_READ_BIT_EXT;
    vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_FRAGMENT_DENSITY_PROCESS_BIT_EXT,0,0,nullptr,0,nullptr,1,&b);
    CHECK(vkEndCommandBuffer(cmd));
    VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};submit.commandBufferCount=1;submit.pCommandBuffers=&cmd;
    VkFenceCreateInfo fc{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
    VkFence initial{};CHECK(vkCreateFence(dev,&fc,nullptr,&initial));
    VkResult status=vkQueueSubmit(g.queue,1,&submit,initial);
    if(status==VK_SUCCESS)status=vkWaitForFences(dev,1,&initial,VK_TRUE,UINT64_MAX);
    vkDestroyFence(dev,initial,nullptr);
    CHECK(status);
    CHECK(vkResetCommandBuffer(cmd,0));
    rateReady=true;
}
