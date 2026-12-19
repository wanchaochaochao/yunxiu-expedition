// Part of Scene. A small single-sample post pass per eye. Only the source
// patch is copied, and all reads are from that immutable copy for this slot.
struct EdgeSlot {
    VkImage patch{};
    VkDescriptorSet set{};
    VkFramebuffer fb[2]{};
};
vector<EdgeSlot> edgeSlots;
VkPipeline edgePipeline{};
VkPipelineLayout edgeLayout{};
VkRenderPass edgePass{};
VkExtent2D edgeSize{};
static constexpr int edgeHalo=20; // Includes the shader's 18-pixel tangent search.
struct EdgePush {
    int32_t origin[2],layer;
    float pad,center[2],inverseRadius[2];
};
static_assert(sizeof(EdgePush)==32);

void makeEdgePipeline(){
    VkAttachmentDescription color{};
    color.format=g.format;color.samples=VK_SAMPLE_COUNT_1_BIT;
    color.loadOp=VK_ATTACHMENT_LOAD_OP_LOAD;color.storeOp=VK_ATTACHMENT_STORE_OP_STORE;
    color.stencilLoadOp=VK_ATTACHMENT_LOAD_OP_DONT_CARE;color.stencilStoreOp=VK_ATTACHMENT_STORE_OP_DONT_CARE;
    color.initialLayout=color.finalLayout=VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    VkAttachmentReference ref{0,color.finalLayout};
    VkSubpassDescription sub{};
    sub.pipelineBindPoint=VK_PIPELINE_BIND_POINT_GRAPHICS;
    sub.colorAttachmentCount=1;sub.pColorAttachments=&ref;
    VkRenderPassCreateInfo rp{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
    rp.attachmentCount=1;rp.pAttachments=&color;rp.subpassCount=1;rp.pSubpasses=&sub;
    CHECK(vkCreateRenderPass(dev,&rp,nullptr,&edgePass));
    cleanup.emplace_back([this]{vkDestroyRenderPass(dev,edgePass,nullptr);});

    VkSamplerCreateInfo sampler{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    sampler.addressModeU=sampler.addressModeV=sampler.addressModeW=VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    VkSampler nearest{};
    CHECK(vkCreateSampler(dev,&sampler,nullptr,&nearest));
    cleanup.emplace_back([=]{vkDestroySampler(dev,nearest,nullptr);});
    VkDescriptorSetLayoutBinding binding{0,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1,VK_SHADER_STAGE_FRAGMENT_BIT,&nearest};
    VkDescriptorSetLayoutCreateInfo setInfo{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    setInfo.bindingCount=1;setInfo.pBindings=&binding;
    VkDescriptorSetLayout setLayout{};
    CHECK(vkCreateDescriptorSetLayout(dev,&setInfo,nullptr,&setLayout));
    cleanup.emplace_back([=]{vkDestroyDescriptorSetLayout(dev,setLayout,nullptr);});
    VkPushConstantRange range{VK_SHADER_STAGE_FRAGMENT_BIT,0,sizeof(EdgePush)};
    VkPipelineLayoutCreateInfo li{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    li.setLayoutCount=1;li.pSetLayouts=&setLayout;li.pushConstantRangeCount=1;li.pPushConstantRanges=&range;
    CHECK(vkCreatePipelineLayout(dev,&li,nullptr,&edgeLayout));
    cleanup.emplace_back([this]{vkDestroyPipelineLayout(dev,edgeLayout,nullptr);});

    VkPipelineShaderStageCreateInfo sh[2]{};
    for(unsigned i=0;i<2;i++){
        sh[i].sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;sh[i].pName="main";
        sh[i].stage=i?VK_SHADER_STAGE_FRAGMENT_BIT:VK_SHADER_STAGE_VERTEX_BIT;
        sh[i].module=module(i?"edge.frag.spv":"edge.vert.spv");
    }
    VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
    ia.topology=VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
    vp.viewportCount=vp.scissorCount=1;
    VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
    rs.lineWidth=1.f;
    VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
    ms.rasterizationSamples=VK_SAMPLE_COUNT_1_BIT;
    VkPipelineColorBlendAttachmentState att{};
    att.colorWriteMask=VK_COLOR_COMPONENT_R_BIT|VK_COLOR_COMPONENT_G_BIT|VK_COLOR_COMPONENT_B_BIT;
    VkPipelineColorBlendStateCreateInfo blend{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    blend.attachmentCount=1;blend.pAttachments=&att;
    VkDynamicState modes[]={VK_DYNAMIC_STATE_VIEWPORT,VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dyn{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
    dyn.dynamicStateCount=2;dyn.pDynamicStates=modes;
    VkGraphicsPipelineCreateInfo ci{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
    ci.stageCount=2;ci.pStages=sh;ci.pVertexInputState=&vi;ci.pInputAssemblyState=&ia;
    ci.pViewportState=&vp;ci.pRasterizationState=&rs;ci.pMultisampleState=&ms;
    ci.pColorBlendState=&blend;ci.pDynamicState=&dyn;ci.layout=edgeLayout;ci.renderPass=edgePass;
    CHECK(vkCreateGraphicsPipelines(dev,VK_NULL_HANDLE,1,&ci,nullptr,&edgePipeline));
    cleanup.emplace_back([this]{vkDestroyPipeline(dev,edgePipeline,nullptr);});

    VkDescriptorPoolSize size{binding.descriptorType,g.count};
    VkDescriptorPoolCreateInfo poolInfo{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    poolInfo.maxSets=g.count;poolInfo.poolSizeCount=1;poolInfo.pPoolSizes=&size;
    VkDescriptorPool descriptors{};
    CHECK(vkCreateDescriptorPool(dev,&poolInfo,nullptr,&descriptors));
    cleanup.emplace_back([=]{vkDestroyDescriptorPool(dev,descriptors,nullptr);});
    for(unsigned i=0;i<g.count;i++)makeEdgeSlot(i,setLayout,descriptors);
}

void makeEdgeSlot(unsigned i,VkDescriptorSetLayout sl,VkDescriptorPool dp){
    auto& dst=edgeSlots[i];
    VkImageCreateInfo im{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    im.imageType=VK_IMAGE_TYPE_2D;im.format=g.format;im.extent={edgeSize.width,edgeSize.height,1};
    im.mipLevels=1;im.arrayLayers=2;im.samples=VK_SAMPLE_COUNT_1_BIT;
    im.usage=VK_IMAGE_USAGE_TRANSFER_DST_BIT|VK_IMAGE_USAGE_SAMPLED_BIT;
    CHECK(vkCreateImage(dev,&im,nullptr,&dst.patch));
    bool allocated=false;
    VkDeviceMemory memory{};
    try{
        VkMemoryRequirements req{};vkGetImageMemoryRequirements(dev,dst.patch,&req);
        VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        ai.allocationSize=req.size;ai.memoryTypeIndex=type(req.memoryTypeBits,VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        CHECK(vkAllocateMemory(dev,&ai,nullptr,&memory));allocated=true;
        CHECK(vkBindImageMemory(dev,dst.patch,memory,0));
        cleanup.emplace_back([this,image=dst.patch,memory]{vkDestroyImage(dev,image,nullptr);vkFreeMemory(dev,memory,nullptr);});
    }catch(...){
        vkDestroyImage(dev,dst.patch,nullptr);
        if(allocated)vkFreeMemory(dev,memory,nullptr);
        throw;
    }
    VkDescriptorSetAllocateInfo alloc{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    alloc.descriptorPool=dp;alloc.descriptorSetCount=1;alloc.pSetLayouts=&sl;
    CHECK(vkAllocateDescriptorSets(dev,&alloc,&dst.set));
    VkDescriptorImageInfo sampled{VK_NULL_HANDLE,view(dst.patch,g.format,VK_IMAGE_ASPECT_COLOR_BIT),
                                  VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    w.dstSet=dst.set;w.descriptorCount=1;w.descriptorType=VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    w.pImageInfo=&sampled;vkUpdateDescriptorSets(dev,1,&w,0,nullptr);
    for(unsigned e=0;e<2;e++){
        VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        vi.image=g.images[i];vi.viewType=VK_IMAGE_VIEW_TYPE_2D;vi.format=g.format;
        vi.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,e,1};
        VkImageView target{};
        CHECK(vkCreateImageView(dev,&vi,nullptr,&target));
        cleanup.emplace_back([=]{vkDestroyImageView(dev,target,nullptr);});
        VkFramebufferCreateInfo fi{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
        fi.renderPass=edgePass;fi.attachmentCount=1;fi.pAttachments=&target;
        fi.width=g.width;fi.height=g.height;fi.layers=1;
        CHECK(vkCreateFramebuffer(dev,&fi,nullptr,&dst.fb[e]));
        cleanup.emplace_back([this,fb=dst.fb[e]]{vkDestroyFramebuffer(dev,fb,nullptr);});
    }
}

void prepareEdge(){
    if(!g.edgeAA)return;
    const size_t mark=cleanup.size();
    try{
        // Wider than tall for long eaves spanning the binocular field.
        edgeSize={min(1440u,(g.width*11/32)&~31u),min(960u,(g.height*9/32)&~31u)};
        if(sceneSamples!=VK_SAMPLE_COUNT_1_BIT || !g.canCopy || min(edgeSize.width,edgeSize.height)<128)
            throw runtime_error("edge source unavailable");
        VkFormatProperties caps{};vkGetPhysicalDeviceFormatProperties(g.physical,g.format,&caps);
        constexpr auto needed=VK_FORMAT_FEATURE_TRANSFER_DST_BIT|VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT;
        if((caps.optimalTilingFeatures&needed)!=needed)throw runtime_error("edge format unsupported");
        edgeSlots.resize(g.count);
        makeEdgePipeline();
    }catch(const runtime_error& e){
        while(cleanup.size()>mark){cleanup.back()();cleanup.pop_back();}
        edgeSlots.clear();edgePipeline=VK_NULL_HANDLE;
        LOG("Edge AA disabled: %s",e.what());
    }
    LOG("Edge AA active=%d patch=%ux%u halo=%d",int(edgePipeline!=VK_NULL_HANDLE),edgeSize.width,edgeSize.height,edgeHalo);
#ifdef YX_OFFSCREEN
    printf("Edge AA active=%d patch=%ux%u halo=%d\n",int(edgePipeline!=VK_NULL_HANDLE),edgeSize.width,edgeSize.height,edgeHalo);
#endif
}

unsigned edgeFrames=0,trackedFrames=0;
void recordEdge(VkCommandBuffer cmd,unsigned index,const XrView* views,const FlightInput& input){
    // Log only aggregate usage, never eye coordinates.
    trackedFrames+=input.trackedFocus;
    if(++edgeFrames==120){
        LOG("Edge AA frames=%u tracked=%u fallback=%u",edgeFrames,trackedFrames,edgeFrames-trackedFrames);
        edgeFrames=trackedFrames=0;
    }
    auto& slot=edgeSlots[index];
    VkImageCopy copies[2]{};
    EdgePush focus[2]{};
    VkRect2D areas[2]{};
    for(int e=0;e<2;++e){
        const auto& f=views[e].fov;
        float l=tanf(f.angleLeft),r=tanf(f.angleRight),t=tanf(f.angleUp),b=tanf(f.angleDown);
        float u=clamp(-l/(r-l),.38f,.62f),v=clamp(t/(t-b),.38f,.62f);
        if(input.trackedFocus){u=input.focus[e].x;v=input.focus[e].y;}
        EdgePush& pc=focus[e];pc.layer=e;
        pc.center[0]=u*g.width;pc.center[1]=v*g.height;
        for(int k=0;k<2;k++){
            int extentPx=int(k?edgeSize.height:edgeSize.width);
            int limit=int(k?g.height:g.width)-extentPx;
            pc.inverseRadius[k]=1.f/(.5f*extentPx-edgeHalo);
            pc.origin[k]=clamp(int(roundf(pc.center[k]))-extentPx/2,0,limit);
        }
        // Exclude the filter footprint from writes, including at display borders.
        areas[e]={{pc.origin[0]+edgeHalo,pc.origin[1]+edgeHalo},
                  {edgeSize.width-2*edgeHalo,edgeSize.height-2*edgeHalo}};
        auto& c=copies[e];
        c.srcSubresource=c.dstSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,unsigned(e),1};
        c.srcOffset={pc.origin[0],pc.origin[1],0};c.extent={edgeSize.width,edgeSize.height,1};
    }
    VkImageMemoryBarrier barriers[2]{};
    for(auto& bar:barriers){
        bar.sType=VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        bar.srcQueueFamilyIndex=bar.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
        bar.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,2};
    }
    auto& out=barriers[0];auto& src=barriers[1];
    out.image=g.images[index];out.oldLayout=VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    out.newLayout=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    out.srcAccessMask=VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;out.dstAccessMask=VK_ACCESS_TRANSFER_READ_BIT;
    // The fence for this slot has completed. Discard the entire previous patch.
    src.image=slot.patch;src.oldLayout=VK_IMAGE_LAYOUT_UNDEFINED;src.newLayout=VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    src.dstAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;
    vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,
                         0,0,nullptr,0,nullptr,2,barriers);
    vkCmdCopyImage(cmd,out.image,out.newLayout,src.image,src.newLayout,2,copies);
    swap(out.newLayout,out.oldLayout);
    out.srcAccessMask=VK_ACCESS_TRANSFER_READ_BIT;
    out.dstAccessMask=VK_ACCESS_COLOR_ATTACHMENT_READ_BIT|VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    src.oldLayout=src.newLayout;src.newLayout=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    src.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;src.dstAccessMask=VK_ACCESS_SHADER_READ_BIT;
    vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,
        VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT|VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
        0,0,nullptr,0,nullptr,2,barriers);
    for(int e=0;e<2;++e){
        VkRenderPassBeginInfo rp{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
        rp.renderPass=edgePass;rp.framebuffer=slot.fb[e];rp.renderArea=areas[e];
        vkCmdBeginRenderPass(cmd,&rp,VK_SUBPASS_CONTENTS_INLINE);
        vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,edgePipeline);
        vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,edgeLayout,0,1,&slot.set,0,nullptr);
        vkCmdPushConstants(cmd,edgeLayout,VK_SHADER_STAGE_FRAGMENT_BIT,0,sizeof(EdgePush),&focus[e]);
        auto& rect=areas[e];
        VkViewport vp{float(rect.offset.x),float(rect.offset.y),float(rect.extent.width),float(rect.extent.height),0,1};
        vkCmdSetViewport(cmd,0,1,&vp);vkCmdSetScissor(cmd,0,1,&rect);
        vkCmdDraw(cmd,3,1,0,0);
        vkCmdEndRenderPass(cmd);
    }
}
