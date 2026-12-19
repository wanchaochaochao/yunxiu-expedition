// Members of Scene. One light-space depth image shared by both eyes.
// Only re-render when changing precinct or leaving the inner shadow footprint.
static constexpr unsigned sunSize=3072;
static constexpr float sunRadius=198.f;
VkRenderPass sunPass{};
VkFramebuffer sunFb{};
VkDescriptorSetLayout lightLayout{};
VkPipeline casterPipes[2]{};
Buffer castInstances;
struct CastGroup {unsigned first,count,prim,slot;};
vector<CastGroup> castGroups;
V3 anchor{};
Daylight light{};
float previousDay=-1.f,previousCliff=-1.f;
unsigned shadowUpdates=0;
void createSun(){
    VkFormat format=VK_FORMAT_D16_UNORM;
    VkFormatProperties fp{};
    vkGetPhysicalDeviceFormatProperties(g.physical,format,&fp);
    auto required=VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT|VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT;
    if((fp.optimalTilingFeatures&required)!=required){
        format=VK_FORMAT_D32_SFLOAT;
        vkGetPhysicalDeviceFormatProperties(g.physical,format,&fp);
        if((fp.optimalTilingFeatures&required)!=required)throw runtime_error("No sampled depth format");
    }
    VkImageCreateInfo ic{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    ic.imageType=VK_IMAGE_TYPE_2D;ic.format=format;ic.extent={sunSize,sunSize,1};
    ic.mipLevels=ic.arrayLayers=1;ic.samples=VK_SAMPLE_COUNT_1_BIT;
    ic.usage=VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT|VK_IMAGE_USAGE_SAMPLED_BIT;
    VkImage im{}; CHECK(vkCreateImage(dev,&ic,nullptr,&im));
    VkMemoryRequirements req{};vkGetImageMemoryRequirements(dev,im,&req);
    VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO}; ai.allocationSize=req.size;
    ai.memoryTypeIndex=type(req.memoryTypeBits,VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    VkDeviceMemory m{};CHECK(vkAllocateMemory(dev,&ai,nullptr,&m));
    assets.emplace_back([=]{vkDestroyImage(dev,im,nullptr);vkFreeMemory(dev,m,nullptr);});
    CHECK(vkBindImageMemory(dev,im,m,0));
    VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    vi.image=im;vi.viewType=VK_IMAGE_VIEW_TYPE_2D;vi.format=format;
    vi.subresourceRange={VK_IMAGE_ASPECT_DEPTH_BIT,0,1,0,1};
    VkImageView depthView{};CHECK(vkCreateImageView(dev,&vi,nullptr,&depthView));
    assets.emplace_back([=]{vkDestroyImageView(dev,depthView,nullptr);});
    VkSamplerCreateInfo si{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    si.magFilter=si.minFilter=(fp.optimalTilingFeatures&VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT)?VK_FILTER_LINEAR:VK_FILTER_NEAREST;
    si.addressModeU=si.addressModeV=si.addressModeW=VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    si.compareEnable=true;si.compareOp=VK_COMPARE_OP_LESS_OR_EQUAL;
    VkSampler sampler{};CHECK(vkCreateSampler(dev,&si,nullptr,&sampler));
    assets.emplace_back([=]{vkDestroySampler(dev,sampler,nullptr);});
    VkAttachmentDescription da{}; da.format=format; da.samples=VK_SAMPLE_COUNT_1_BIT;
    da.loadOp=VK_ATTACHMENT_LOAD_OP_CLEAR;da.storeOp=VK_ATTACHMENT_STORE_OP_STORE;
    da.stencilLoadOp=VK_ATTACHMENT_LOAD_OP_DONT_CARE;da.stencilStoreOp=VK_ATTACHMENT_STORE_OP_DONT_CARE;
    da.initialLayout=VK_IMAGE_LAYOUT_UNDEFINED;da.finalLayout=VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
    VkAttachmentReference ref{0,VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};
    VkSubpassDescription sp{};sp.pDepthStencilAttachment=&ref;
    const VkPipelineStageFlags depthStages=VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT|VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
    VkSubpassDependency deps[2]={
        {VK_SUBPASS_EXTERNAL,0,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,depthStages,VK_ACCESS_SHADER_READ_BIT,VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,0},
        {0,VK_SUBPASS_EXTERNAL,depthStages,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,VK_ACCESS_SHADER_READ_BIT,0}};
    VkRenderPassCreateInfo rp{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
    rp.attachmentCount=1;rp.pAttachments=&da;rp.subpassCount=1;rp.pSubpasses=&sp;
    rp.dependencyCount=2;rp.pDependencies=deps;
    CHECK(vkCreateRenderPass(dev,&rp,nullptr,&sunPass));
    assets.emplace_back([this]{vkDestroyRenderPass(dev,sunPass,nullptr);});
    VkFramebufferCreateInfo fb{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
    fb.renderPass=sunPass;fb.attachmentCount=1;fb.pAttachments=&depthView;fb.width=fb.height=sunSize;fb.layers=1;
    CHECK(vkCreateFramebuffer(dev,&fb,nullptr,&sunFb));
    assets.emplace_back([this]{vkDestroyFramebuffer(dev,sunFb,nullptr);});
    VkDescriptorSetLayoutBinding bindings[3]={
        {0,VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,1,VK_SHADER_STAGE_VERTEX_BIT|VK_SHADER_STAGE_FRAGMENT_BIT,nullptr},
        {1,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1,VK_SHADER_STAGE_FRAGMENT_BIT,nullptr},
        {2,VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,1,VK_SHADER_STAGE_VERTEX_BIT|VK_SHADER_STAGE_FRAGMENT_BIT,nullptr}};
    VkDescriptorSetLayoutCreateInfo li{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    li.bindingCount=3;li.pBindings=bindings;
    CHECK(vkCreateDescriptorSetLayout(dev,&li,nullptr,&lightLayout));
    assets.emplace_back([this]{vkDestroyDescriptorSetLayout(dev,lightLayout,nullptr);});
    uint32_t n=slots.size();
    VkDescriptorPoolSize sizes[3]={{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,n},{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,n},{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,n}};
    VkDescriptorPoolCreateInfo pi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    pi.maxSets=n;pi.poolSizeCount=3;pi.pPoolSizes=sizes;
    VkDescriptorPool descriptors{};CHECK(vkCreateDescriptorPool(dev,&pi,nullptr,&descriptors));
    assets.emplace_back([=]{vkDestroyDescriptorPool(dev,descriptors,nullptr);});
    const size_t secondaryBytes=textures.secondary.size()*sizeof(float);
    auto uvBuffer=buffer(std::max<size_t>(8,secondaryBytes),VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    if(secondaryBytes)memcpy(uvBuffer.ptr,textures.secondary.data(),secondaryBytes);
    VkDescriptorBufferInfo uvInfo{uvBuffer.handle,0,VK_WHOLE_SIZE};
    for(auto& s:slots){
        s.uniform=buffer(sizeof(Daylight),VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT);
#ifndef YX_ORIGINAL_SHADOW
        // A subset of a group may become several disjoint instance runs.
        // In the worst case each command still consumes at least one part.
        s.casts=buffer(sizeof(VkDrawIndexedIndirectCommand)*world.parts.size(),VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT);
#else
        s.casts=buffer(sizeof(VkDrawIndexedIndirectCommand)*world.prim.size(),VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT);
#endif
        VkDescriptorSetAllocateInfo di{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
        di.descriptorPool=descriptors;di.descriptorSetCount=1;di.pSetLayouts=&lightLayout;
        CHECK(vkAllocateDescriptorSets(dev,&di,&s.lights));
        VkDescriptorBufferInfo bi{s.uniform.handle,0,sizeof(Daylight)};
        VkDescriptorImageInfo ii{sampler,depthView,da.finalLayout};
        VkWriteDescriptorSet w[3]{};
        for(unsigned k=0;k<3;k++){
            w[k].sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;w[k].dstSet=s.lights;w[k].dstBinding=k;
            w[k].descriptorType=bindings[k].descriptorType;w[k].descriptorCount=1;
        }
        w[0].pBufferInfo=&bi;w[1].pImageInfo=&ii;w[2].pBufferInfo=&uvInfo;vkUpdateDescriptorSets(dev,3,w,0,nullptr);
    }
    // Separate static caster lists. Objects behind the viewer still cast shadows.
    // slot 0 means solid. Masked leaves use their actual texture and cutoff.
    castInstances=buffer(world.parts.size()*sizeof(Draw),VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
    unsigned index=0;
    for(unsigned id=0;id<world.prim.size();++id){
        const auto& p=world.prim[id];const auto& mat=world.mats[p.mat];
        if(!p.copies||mat.mode==2||mat.unlit||p.mat==990)continue; // moving cranes, sky, water
        castGroups.push_back({index,p.copies,id,mat.mode?mat.tex+1:0});
        for(unsigned i=0;i<p.copies;i++)
            ((Draw*)castInstances.ptr)[index++]={world.models[p.first+i],mat};
    }
    sort(castGroups.begin(),castGroups.end(),[](auto a,auto b){return a.slot<b.slot;});
    LOG("sun depth=%u format=%d PCF=%d instances=%u",sunSize,format,si.magFilter,index);
}
void updateSun(Slot& s,float seconds){
    float cliff=0.f,day=Daylight::weight(camera.lightFocus,cliff);
    light.update(camera.eye,seconds,day,camera.lightFocus);
    // viewer.js interpolates toward cliffSun only within hangingDaylight.
    cliff=cliff>.5f?day:0.f;
    // The landing area is static. Keep its shadows stable until the pilot
    // arrives instead of following the empty kilometres above the cloud bank.
    const V3 focus=landingPass?camera.lightFocus:camera.eye;
    bool refresh=!shadowUpdates||dist(anchor,focus)>74.f||fabsf(day-previousDay)>.24f||fabsf(cliff-previousCliff)>.24f;
#ifdef YX_OFFSCREEN
    if(benchShadow && sample)refresh=true;
#endif
    if(!refresh){memcpy(s.uniform.ptr,&light,sizeof(light));return;}
#ifdef YX_OFFSCREEN
    const auto shadowStart=Clock::now();
    unsigned candidates=0,submitted=0,maskTris=0;
#endif
    anchor=focus;previousDay=day;previousCliff=cliff;
    auto unit=[](V3 a){float r=1.f/sqrtf(a.x*a.x+a.y*a.y+a.z*a.z);return V3{a.x*r,a.y*r,a.z*r};};
    auto dot=[](V3 a,V3 b){return a.x*b.x+a.y*b.y+a.z*b.z;};
    V3 sun=unit({-344+126*day+256*cliff,132+191*day-31*cliff,148-63*day+159*cliff});
    light.sun[0]=sun.x;light.sun[1]=sun.y;light.sun[2]=sun.z;
    V3 u=unit({sun.z,0,-sun.x});
    V3 v={sun.y*u.z,sun.z*u.x-sun.x*u.z,-sun.y*u.x};
    float texel=2*sunRadius/sunSize;
    float cx=roundf(dot(anchor,u)/texel)*texel,cy=roundf(dot(anchor,v)/texel)*texel;
    float cz=dot(anchor,sun);
    auto row=[&](unsigned i,V3 n,float scale,float bias){
        light.vp[i]=n.x*scale;light.vp[i+4]=n.y*scale;light.vp[i+8]=n.z*scale;light.vp[i+12]=bias;
    };
    row(0,u,1.f/sunRadius,-cx/sunRadius);row(1,v,1.f/sunRadius,-cy/sunRadius);
    row(2,sun,-1.f/960.f,.5f+cz/960.f);light.vp[15]=1.f;
    memcpy(s.uniform.ptr,&light,sizeof(light));
    auto cmd=s.cmd;
    VkClearValue clear{};clear.depthStencil.depth=1;
    VkRenderPassBeginInfo rp{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
    rp.renderPass=sunPass;rp.framebuffer=sunFb;rp.renderArea.extent={sunSize,sunSize};
    rp.clearValueCount=1;rp.pClearValues=&clear;
    vkCmdBeginRenderPass(cmd,&rp,VK_SUBPASS_CONTENTS_INLINE);
    VkViewport vp{0,0,float(sunSize),float(sunSize),0,1};
    vkCmdSetViewport(cmd,0,1,&vp);vkCmdSetScissor(cmd,0,1,&rp.renderArea);
    vkCmdPushConstants(cmd,layout,VK_SHADER_STAGE_VERTEX_BIT,0,sizeof(light.vp),light.vp);
    VkDeviceSize offsets[2]={};
    VkBuffer buffers[2]={world.vertices.handle,castInstances.handle};
    vkCmdBindVertexBuffers(cmd,0,2,buffers,offsets);
    vkCmdBindIndexBuffer(cmd,world.indices.handle,0,VK_INDEX_TYPE_UINT32);
    auto* commands=(VkDrawIndexedIndirectCommand*)s.casts.ptr;
    unsigned k=0,begin=0,n=0,total=0;
    while(k<castGroups.size()){
        unsigned slot=castGroups[k].slot;
        do{
            auto& group=castGroups[k++];auto& p=world.prim[group.prim];
            auto range=p.lod[2];
            if(!range.count)range=p.lod[0];
#ifdef YX_OFFSCREEN
            candidates+=group.count;
#endif
            auto emit=[&](unsigned start,unsigned count){
                commands[n++]={range.count,count,range.start,int32_t(p.vertex),group.first+start};
                total+=range.count/3*count;
#ifdef YX_OFFSCREEN
                submitted+=count;
                if(slot)maskTris+=range.count/3*count;
#endif
            };
#ifndef YX_ORIGINAL_SHADOW
            // The light box is independent of both eye frusta. Use the
            // exact support radius r*|M^T axis| of the transformed local
            // sphere, including nonuniform scale, reflection and shear.
            auto overlaps=[&](unsigned instance){
                const auto& m=world.models[p.first+instance].m;
                auto axis=[&](int j){return m[j][0]*p.center.x+m[j][1]*p.center.y+m[j][2]*p.center.z+m[j][3];};
                V3 c={axis(0),axis(1),axis(2)};
                auto outside=[&](V3 a,float origin,float halfSpan){
                    float gap=fabsf(dot(c,a)-origin)-halfSpan-.025f;
                    if(!(gap>0.f))return false;
                    auto col=[&](int j){return a.x*m[0][j]+a.y*m[1][j]+a.z*m[2][j];};
                    V3 t={col(0),col(1),col(2)};
                    return gap*gap > p.radius*p.radius*dot(t,t)*1.00001f;
                };
                return !outside(u,cx,sunRadius) && !outside(v,cy,sunRadius) && !outside(sun,cz,480.f);
            };
            // Preserve primitive and instance order without moving matrices
            // or rewriting the shared static instance buffer mid-flight.
            unsigned start=0;
            for(unsigned i=0;i<group.count;++i){
                if(overlaps(i))continue;
                if(start<i)emit(start,i-start);
                start=i+1;
            }
            if(start<group.count)emit(start,group.count-start);
#else
            // Use a conservative sphere test for singletons, including large roofs.
            if(group.count==1){
                const auto& m=world.models[p.first].m;
                auto axis=[&](int j){return m[j][0]*p.center.x+m[j][1]*p.center.y+m[j][2]*p.center.z+m[j][3];};
                V3 c={axis(0),axis(1),axis(2)};
                float ss=0;
                for(int j=0;j<3;j++)for(int l=0;l<3;l++)ss+=m[j][l]*m[j][l];
                float r=p.radius*sqrtf(ss);
                if(abs(dot(c,u)-cx)>sunRadius+r||abs(dot(c,v)-cy)>sunRadius+r||abs(dot(c,sun)-cz)>480+r)continue;
            }
            emit(0,group.count);
#endif
        }while(k<castGroups.size()&&castGroups[k].slot==slot&&n-begin<props.limits.maxDrawIndirectCount);
        if(n==begin)continue;
        vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,casterPipes[slot?1:0]);
        if(slot)vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,layout,0,1,&textures.sets[slot-1],0,nullptr);
        while(begin<n){
            unsigned count=min(n-begin,props.limits.maxDrawIndirectCount);
            vkCmdDrawIndexedIndirect(cmd,s.casts.handle,begin*sizeof(*commands),count,sizeof(*commands));
            begin+=count;
        }
    }
    vkCmdEndRenderPass(cmd);
    ++shadowUpdates;
#ifdef YX_OFFSCREEN
    printf("shadow refresh=%u frame=%u pose=%d tris=%u maskTris=%u instances=%u culled=%u commands=%u cpuMs=%.3f\n",
           shadowUpdates,frames,camera.pose,total,maskTris,submitted,candidates-submitted,n,elapsed(shadowStart));
#endif
    LOG("shadow cache refresh=%u tris=%u day=%.2f",shadowUpdates,total,day);
}
