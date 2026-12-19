// Members of Scene. All dispatch and draw counts are produced on the same
// Vulkan queue. Only telemetry is read back, after the existing slot fence.
struct GpuObject {V3 center;float radius;uint32_t bin,first,foliage,pad;};
struct GroveConfig {float clip[32],prev[32];V3 eye;float focal,detail,options,width,height;};
struct GroveStats {uint32_t dispatch[64][4];uint32_t tris,rejected,recovered,emitted;};
static_assert(sizeof(GroveConfig)==288 && sizeof(GpuObject)==32 && sizeof(GroveStats)==1040);
struct GroveBin {uint32_t key,base,limit;};
struct GroveSlot {
    Buffer config,stats,commands,instances;
    VkDescriptorSet compute[2]{},graphics{};
    bool pending=false;
#ifdef YX_OFFSCREEN
    Buffer debugMask{};
    uint32_t frame=0;
#endif
};
vector<GroveBin> bins;
vector<GroveSlot> groveSlots;
Buffer staticDraws,hierarchy[2],leafMask;
uint32_t maskWords=0,templates=0;
VkPipelineLayout walkLayout{},visLayout{};
VkPipeline seedPipe{},reducePipe{},walkPipe{},compactPipe{},idPipes[2]{},resolvePipes[2]{};
PFN_vkCmdDrawIndexedIndirectCount countedDraw{};
uint32_t groveRoot=0,groveSteps=0;
float lastClip[32]{};
bool useHistory=true,useHiZ=true;
unsigned lastStaticTris=0;
uint64_t groveFrames=0,groveTriangles=0,groveRejected=0,groveRetries=0,groveRecovered=0,groveLeaves=0,groveDraws=0;

void createGrove(){
    if(!g.grove)return;
    auto startTime=Clock::now();
    const bool deferred=g.grove==2;
    countedDraw=(PFN_vkCmdDrawIndexedIndirectCount)vkGetDeviceProcAddr(dev,"vkCmdDrawIndexedIndirectCount");
    if(!countedDraw)throw runtime_error("Vulkan indirect count unavailable");
    // Read the same validated YVR1 bytes from the file cache instead of
    // walking uncacheable device memory. No mesh copies persist after build.
    Grove tree;
    {
        int fd=open((dir+"world.bin").c_str(),O_RDONLY);
        if(fd<0)throw runtime_error("Cannot open world for hierarchy");
        size_t bytes=24+24ull*world.vertexCount+4ull*worldIndexCount;
        void* mapped=mmap(nullptr,bytes,PROT_READ,MAP_PRIVATE,fd,0);
        close(fd);
        if(mapped==MAP_FAILED)throw runtime_error("Cannot map world for hierarchy");
        auto unmap=[bytes](void* addr){munmap(addr,bytes);};
        unique_ptr<void,decltype(unmap)> guard(mapped,unmap);
        auto* vertices=(const char*)mapped+24;
        tree.build(world,vertices,(const uint32_t*)(vertices+24ull*world.vertexCount));
    }
    groveRoot=tree.root;groveSteps=tree.maxSteps;
    const uint32_t size=tree.nodes.size(),n=world.parts.size();
    if(!size || size>=1u<<22 || groveSteps>=32 ||
       (size+63)/64>props.limits.maxComputeWorkGroupCount[0] ||
       size*sizeof(Grove::Node)>props.limits.maxStorageBufferRange)
        throw runtime_error("Unsupported scene hierarchy size");
    VkPhysicalDeviceMultiviewProperties mv{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MULTIVIEW_PROPERTIES};
    VkPhysicalDeviceProperties2 info{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2,&mv};
    vkGetPhysicalDeviceProperties2(g.physical,&info);
    if((deferred?size:n)-1>mv.maxMultiviewInstanceIndex)throw runtime_error("Hierarchy instance index too large");
    constexpr auto storage=VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
    constexpr auto indirect=storage|VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT;
    Buffer nodes=buffer(size*sizeof(Grove::Node),storage);

    staticDraws=buffer(n*sizeof(Draw),storage|VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
    Buffer objects=buffer(n*sizeof(GpuObject),storage);
    auto* obj=(GpuObject*)objects.ptr;
    map<uint32_t,uint32_t> groupsByKey;
    for(unsigned i:tree.staticParts){
        const auto& part=world.parts[i];
        const auto& p=world.prim[part.prim];
        auto mat=world.mats[p.mat];
        unsigned key=materialKey[p.mat]|(part.mirrored?1024u:0);
        if(deferred)key=(key>>10)&1u;
        auto& count=groupsByKey[key];
        const bool protect=mat.tex==0 && (mat.both&1u) && p.lod[3].count*8<p.lod[2].count;
        mat.tex=textures.slots[p.mat];
        ((Draw*)staticDraws.ptr)[i]={world.models[part.instance],mat,textures.materials[p.mat].params};
        obj[i]={part.center,part.radius,key,0,uint32_t(protect),0};
        uint32_t maxIndices=0;
        for(auto range:p.lod)maxIndices=max(maxIndices,range.count);
        count+=(maxIndices+Grove::clusterIndices-1)/Grove::clusterIndices;
    }
    uint32_t capacity=0;
    for(auto& pair:groupsByKey){
        if(pair.second>props.limits.maxDrawIndirectCount)throw runtime_error("Indirect bin too large");
        bins.push_back({pair.first,capacity,pair.second});
        capacity+=pair.second;
        pair.second=bins.size()-1;
    }
    for(unsigned i:tree.staticParts){
        obj[i].bin=groupsByKey.at(obj[i].bin);
        obj[i].first=bins[obj[i].bin].base;
    }
    // A shared instance packet is legal only for a complete visible range
    // of the same primitive, LOD, winding, and material. Partial ranges stay
    // separate; never fill a hole just to reduce the draw count.
    vector<array<uint32_t,4>> packets;
    map<array<uint32_t,3>,unsigned> byRange;
    uint32_t slotsNeeded=n;
    for(uint32_t id=0;id<size;id++){
        auto& leaf=tree.nodes[id];
        if(leaf.kind!=2)continue;
        auto& part=world.parts[leaf.owner];auto& p=world.prim[part.prim];
        if(p.copies<2)continue;
        for(Range r:p.lod)if(leaf.a==r.start){
            auto& group=byRange[{part.prim,r.start,obj[leaf.owner].bin}];
            if(!group){
                packets.push_back({r.count,id,slotsNeeded,uint32_t(bins.size()+packets.size())});
                group=packets.size();slotsNeeded+=p.copies;
            }
            leaf.d=group;break;
        }
    }
    templates=packets.size();
#ifdef YX_OFFSCREEN
    if(wants(13))slotsNeeded+=capacity;
#endif
    if(uint64_t(size)+slotsNeeded>mv.maxMultiviewInstanceIndex)throw runtime_error("Grove packet capacity");
    memcpy(nodes.ptr,tree.nodes.data(),size*sizeof(Grove::Node));
    Buffer packetData=buffer(max(size_t(16),packets.size()*16),storage);
    if(templates)memcpy(packetData.ptr,packets.data(),templates*16);
    maskWords=(size+31)/32;
    leafMask=buffer(maskWords*4,storage|VK_BUFFER_USAGE_TRANSFER_DST_BIT|VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
    Buffer work=buffer(3ull*size*4,storage),lod=buffer(4*n,storage);
    memset(lod.ptr,255,4*n);

    for(auto& b:hierarchy)b=buffer(2*87381*4,storage|VK_BUFFER_USAGE_TRANSFER_DST_BIT);
    size_t bytes=sizeof(StereoCover::Face)*cover.faces.size();
    Buffer faces=buffer(max(bytes,size_t(64)),storage);
    if(bytes)memcpy(faces.ptr,cover.faces.data(),bytes);
    useHiZ=!cover.faces.empty();
#ifdef YX_OFFSCREEN
    if(auto* opt=getenv("YX_GROVE_HIZ"))useHiZ=useHiZ && atoi(opt);
    if(auto* opt=getenv("YX_GROVE_HISTORY"))useHistory=atoi(opt);
#endif
    auto makeLayout=[&](VkDescriptorSetLayoutBinding* bindings,uint32_t count,bool graphics){
        VkDescriptorSetLayoutCreateInfo ci{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        ci.bindingCount=count;ci.pBindings=bindings;
        VkDescriptorSetLayout l{};
        CHECK(vkCreateDescriptorSetLayout(dev,&ci,nullptr,&l));
        assets.emplace_back([=]{vkDestroyDescriptorSetLayout(dev,l,nullptr);});
        VkDescriptorSetLayout sets[]={l,lightLayout};
        VkPushConstantRange range{VK_SHADER_STAGE_COMPUTE_BIT,0,16};
        VkPipelineLayoutCreateInfo li{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        li.setLayoutCount=graphics?2:1;li.pSetLayouts=sets;
        if(!graphics){li.pushConstantRangeCount=1;li.pPushConstantRanges=&range;}
        VkPipelineLayout layout{};
        CHECK(vkCreatePipelineLayout(dev,&li,nullptr,&layout));
        assets.emplace_back([=]{vkDestroyPipelineLayout(dev,layout,nullptr);});
        (graphics?visLayout:walkLayout)=layout;
        return l;
    };
    constexpr auto ssbo=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    constexpr auto sampler=VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    constexpr auto input=VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT;
    VkDescriptorSetLayoutBinding bindings[13]{};
    for(unsigned i=0;i<13;i++)bindings[i]={i,ssbo,1,VK_SHADER_STAGE_COMPUTE_BIT,nullptr};
    auto computeSet=makeLayout(bindings,13,false);
    VkDescriptorSetLayout visSet{};
    if(deferred){
        for(unsigned i=0;i<8;i++){
            bindings[i]={i,(i==0?input:i==5||i==6?sampler:ssbo),i==5?4096u:1u,VK_SHADER_STAGE_FRAGMENT_BIT,nullptr};
            if(i==1 || i==2 || i==7)bindings[i].stageFlags|=VK_SHADER_STAGE_VERTEX_BIT;
        }
        bindings[8]={8,ssbo,1,VK_SHADER_STAGE_VERTEX_BIT,nullptr};
        visSet=makeLayout(bindings,9,true);
    }
    VkDescriptorPoolSize sizes[]={{ssbo,g.count*32},{sampler,g.count*4097},{input,g.count}};
    VkDescriptorPoolCreateInfo pci{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    pci.maxSets=g.count*3;pci.poolSizeCount=deferred?3:1;pci.pPoolSizes=sizes;
    VkDescriptorPool pool{};
    CHECK(vkCreateDescriptorPool(dev,&pci,nullptr,&pool));
    assets.emplace_back([=]{vkDestroyDescriptorPool(dev,pool,nullptr);});
    auto allocate=[&](VkDescriptorSetLayout& l,VkDescriptorSet& set){
        VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
        ai.descriptorPool=pool;ai.descriptorSetCount=1;ai.pSetLayouts=&l;
        CHECK(vkAllocateDescriptorSets(dev,&ai,&set));
    };
    auto bind=[&](VkDescriptorSet set,unsigned i,Buffer b){
        VkDescriptorBufferInfo range{b.handle,0,VK_WHOLE_SIZE};
        VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        w.dstSet=set;w.dstBinding=i;w.descriptorCount=1;w.descriptorType=ssbo;w.pBufferInfo=&range;
        vkUpdateDescriptorSets(dev,1,&w,0,nullptr);
    };
    vector<VkDescriptorImageInfo> maps;
    if(deferred)for(auto& row:textures.indexed){
        const auto& r=row[0].imageView?row:textures.indexed[0];
        maps.insert(maps.end(),r.begin(),r.end());
    }
    groveSlots.resize(slots.size());
    for(unsigned i=0;i<slots.size();++i){
        auto& gs=groveSlots[i];
#ifdef YX_OFFSCREEN
        if(getenv("YX_GROVE_TRACE"))gs.debugMask=buffer(maskWords*4,VK_BUFFER_USAGE_TRANSFER_DST_BIT);
#endif
        gs.config=buffer(sizeof(GroveConfig),storage);
        gs.stats=buffer(sizeof(GroveStats)+(bins.size()+templates)*4,indirect|VK_BUFFER_USAGE_TRANSFER_DST_BIT);
        gs.instances=buffer(slotsNeeded*sizeof(Draw),storage|VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
        memcpy(gs.instances.ptr,staticDraws.ptr,n*sizeof(Draw));
        gs.commands=buffer(sizeof(VkDrawIndexedIndirectCommand)*capacity,indirect);
        for(unsigned k=0;k<2;k++){
            auto& set=gs.compute[k];
            allocate(computeSet,set);
            Buffer all[]={gs.config,hierarchy[k],hierarchy[1-k],faces,nodes,objects,work,gs.stats,gs.commands,lod,leafMask,gs.instances,packetData};
            for(unsigned j=0;j<13;j++)bind(set,j,all[j]);
        }
        if(!deferred)continue;
        auto& set=gs.graphics;
        allocate(visSet,set);
        bind(set,1,nodes);bind(set,2,staticDraws);bind(set,3,world.indices);bind(set,4,world.vertices);bind(set,7,gs.config);bind(set,8,gs.instances);
        VkDescriptorImageInfo vis{VK_NULL_HANDLE,slots[i].visibility,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        auto image=[&](uint32_t index,VkDescriptorImageInfo* p,uint32_t count){
            VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
            w.dstSet=set;w.dstBinding=index;w.descriptorCount=count;w.descriptorType=index?sampler:input;w.pImageInfo=p;
            vkUpdateDescriptorSets(dev,1,&w,0,nullptr);
        };
        image(0,&vis,1);image(5,maps.data(),maps.size());image(6,&textures.indexedProbe,1);
    }
    auto compute=[&](const char* file,VkPipeline& pipeline){
        VkComputePipelineCreateInfo ci{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
        ci.stage.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        ci.stage.stage=VK_SHADER_STAGE_COMPUTE_BIT;
        ci.stage.module=module(file);ci.stage.pName="main";ci.layout=walkLayout;
        CHECK(vkCreateComputePipelines(dev,VK_NULL_HANDLE,1,&ci,nullptr,&pipeline));
        assets.emplace_back([=]{vkDestroyPipeline(dev,pipeline,nullptr);});
    };
    compute("grove_seed.comp.spv",seedPipe);compute("grove_reduce.comp.spv",reducePipe);
    compute("grove_walk.comp.spv",walkPipe);
    compute("grove_compact.comp.spv",compactPipe);
#ifdef YX_OFFSCREEN
    if(wants(13))compute("tile_stream.comp.spv",streamPipe);
#endif
    LOG("grove=%u parts=%zu nodes=%u steps=%u bins=%zu capacity=%u hiz=%d history=%d buildMs=%.1f",
        g.grove,tree.staticParts.size(),size,groveSteps,bins.size(),capacity,useHiZ,useHistory,elapsed(startTime));
#ifdef YX_OFFSCREEN
    printf("grove=%u parts=%zu nodes=%u steps=%u bins=%zu capacity=%u hiz=%d history=%d buildMs=%.1f\n",
        g.grove,tree.staticParts.size(),size,groveSteps,bins.size(),capacity,useHiZ,useHistory,elapsed(startTime));
#endif
}

void makeVisibilityPipelines(VkGraphicsPipelineCreateInfo ci){
    // Keep the main pass vertex format for positions and the same clip math.
    // Only static opaque geometry enters subpass 0.
    auto vi=*ci.pVertexInputState;vi.vertexBindingDescriptionCount=vi.vertexAttributeDescriptionCount=1;
    auto ds=*ci.pDepthStencilState;ds.depthWriteEnable=VK_TRUE;
    auto rs=*ci.pRasterizationState;
    VkPipelineShaderStageCreateInfo shaders[2]={ci.pStages[0],ci.pStages[1]};
    shaders[0].module=module("grove_id.vert.spv");shaders[1].module=module("grove_id.frag.spv");
    shaders[1].pSpecializationInfo=nullptr;
    ci.pVertexInputState=&vi;ci.pDepthStencilState=&ds;ci.pRasterizationState=&rs;
    ci.layout=visLayout;ci.pStages=shaders;ci.subpass=0;
    auto make=[&](VkPipeline& out){
        CHECK(vkCreateGraphicsPipelines(dev,VK_NULL_HANDLE,1,&ci,nullptr,&out));
        assets.emplace_back([=]{vkDestroyPipeline(dev,out,nullptr);});
    };
    rs.cullMode=VK_CULL_MODE_BACK_BIT;make(idPipes[0]);
    rs.cullMode=VK_CULL_MODE_NONE;make(idPipes[1]);
#ifdef YX_OFFSCREEN
    makeTileId(vi,rs,shaders,make);
#endif
    ci.subpass=1;
    const char* fragment="grove_resolve.frag.spv";
#ifdef YX_OFFSCREEN
    if(!probes.empty())fragment="tile0.frag.spv";
#endif
    shaders[0].module=module("grove_resolve.vert.spv");shaders[1].module=module(fragment);
    uint32_t opts[]={g.format!=VK_FORMAT_R8G8B8A8_SRGB && g.format!=VK_FORMAT_B8G8R8A8_SRGB,0};
    VkSpecializationMapEntry entries[]={{1,0,4},{3,4,4}};
    VkSpecializationInfo info{2,entries,sizeof(opts),opts};shaders[1].pSpecializationInfo=&info;
    vi.vertexBindingDescriptionCount=vi.vertexAttributeDescriptionCount=0;
    ds.depthWriteEnable=ds.depthTestEnable=VK_FALSE;
    make(resolvePipes[0]);opts[1]=1;make(resolvePipes[1]);
#ifdef YX_OFFSCREEN
    makeTileResolve(ds,shaders,opts,make);
#endif
}

void walkGrove(unsigned i){
    const unsigned k=frames&1;
    auto cmd=slots[i].cmd;auto& gs=groveSlots[i];
    auto& c=*(GroveConfig*)gs.config.ptr;
    memcpy(c.clip,camera.vp,sizeof(c.clip));memcpy(c.prev,lastClip,sizeof(c.prev));
    memcpy(lastClip,c.clip,sizeof(c.clip));c.eye=camera.eye;
    auto focal=[&](int j){
        return .5f*extent.width*sqrtf(c.clip[j]*c.clip[j]+c.clip[j+4]*c.clip[j+4]+c.clip[j+8]*c.clip[j+8]);
    };
    c.focal=max(focal(0),focal(16));
    c.detail=camera.full?-1.f:(mode==2?1.f:detail);
    // During fast atmospheric motion the previous view contributes few
    // rejections. Still build and test the current stereo pyramid every frame.
    const bool history=useHiZ && useHistory && frames && !landingPass;
    c.options=(useHiZ?1:0)+(history?2:0)+(g.grove==2?4:0);
    c.width=extent.width;c.height=extent.height;
    constexpr auto compute=VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
    constexpr auto transfer=VK_PIPELINE_STAGE_TRANSFER_BIT;
    constexpr auto indirect=VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT;
    auto sync=[&](VkPipelineStageFlags src,VkAccessFlags from,VkPipelineStageFlags dst,VkAccessFlags to){
        VkMemoryBarrier b{VK_STRUCTURE_TYPE_MEMORY_BARRIER};b.srcAccessMask=from;b.dstAccessMask=to;
        vkCmdPipelineBarrier(cmd,src,dst,0,1,&b,0,nullptr,0,nullptr);
    };
    constexpr auto read=VK_ACCESS_SHADER_READ_BIT,write=VK_ACCESS_SHADER_WRITE_BIT;
    // Work and LOD are shared on this queue. Never use the swapchain index
    // for history: OpenXR can reacquire the same slot on consecutive frames.
    sync(compute|transfer,write|VK_ACCESS_TRANSFER_WRITE_BIT,compute|transfer,read|write|VK_ACCESS_TRANSFER_WRITE_BIT);
    GroveStats counters{};
    for(auto& d:counters.dispatch)d[1]=d[2]=1;
    counters.dispatch[0][0]=counters.dispatch[0][3]=1;
    vkCmdUpdateBuffer(cmd,gs.stats.handle,0,sizeof(counters),&counters);
    vkCmdFillBuffer(cmd,gs.stats.handle,sizeof(counters),VK_WHOLE_SIZE,0);
    vkCmdFillBuffer(cmd,leafMask.handle,0,VK_WHOLE_SIZE,0);
    if(useHiZ)vkCmdFillBuffer(cmd,hierarchy[k].handle,0,VK_WHOLE_SIZE,0x7f7fffff);
    sync(transfer,VK_ACCESS_TRANSFER_WRITE_BIT,compute|indirect,read|write|VK_ACCESS_INDIRECT_COMMAND_READ_BIT);
    vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,walkLayout,0,1,&gs.compute[k],0,nullptr);
    auto push=[&](uint32_t level,uint32_t phase){
        uint32_t values[]={level,phase,uint32_t(cover.faces.size()),groveRoot};
        vkCmdPushConstants(cmd,walkLayout,VK_SHADER_STAGE_COMPUTE_BIT,0,sizeof(values),values);
    };
    if(useHiZ){
        vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,seedPipe);
        push(0,0);vkCmdDispatch(cmd,cover.faces.size(),2,1);
        sync(compute,write,compute,read|write);
        vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,reducePipe);
        for(uint32_t l=1;l<=8;l++){
            push(l,0);uint32_t width=((256u>>l)+7)/8;
            vkCmdDispatch(cmd,width,width,2);
            sync(compute,write,compute,read|write);
        }
    }
#ifdef YX_OFFSCREEN
    stamp(slots[i],3);
#endif
    vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,walkPipe);
    for(unsigned phase=0;phase<1u+history;phase++)for(unsigned l=0;l<groveSteps;l++){
        push(l,phase);
        vkCmdDispatchIndirect(cmd,gs.stats.handle,16*(l+32*phase));
        sync(compute,write,compute|indirect,read|write|VK_ACCESS_INDIRECT_COMMAND_READ_BIT);
    }
#ifdef YX_OFFSCREEN
    stamp(slots[i],4);
#endif
    auto compactor=compactPipe;
    unsigned packetMode=g.grove==2;
#ifdef YX_OFFSCREEN
    if(probe==13){compactor=streamPipe;packetMode=2;}
#endif
    vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,compactor);
    push(0,packetMode);
    vkCmdDispatch(cmd,(maskWords+63)/64,1,1);
    if(templates){
        sync(compute,write,compute,read|write);
        push(templates,packetMode);
        vkCmdDispatch(cmd,(templates+63)/64,1,1);
    }
    sync(compute|transfer,write|VK_ACCESS_TRANSFER_WRITE_BIT,
         indirect|VK_PIPELINE_STAGE_HOST_BIT|VK_PIPELINE_STAGE_VERTEX_INPUT_BIT|VK_PIPELINE_STAGE_VERTEX_SHADER_BIT,
         VK_ACCESS_INDIRECT_COMMAND_READ_BIT|VK_ACCESS_HOST_READ_BIT|VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT|read);
#ifdef YX_OFFSCREEN
    if(gs.debugMask.handle){
        gs.frame=frames;
        sync(compute|transfer,write|VK_ACCESS_TRANSFER_WRITE_BIT,transfer,VK_ACCESS_TRANSFER_READ_BIT);
        VkBufferCopy copy{0,0,4ull*maskWords};
        vkCmdCopyBuffer(cmd,leafMask.handle,gs.debugMask.handle,1,&copy);
        sync(transfer,VK_ACCESS_TRANSFER_WRITE_BIT,VK_PIPELINE_STAGE_HOST_BIT,VK_ACCESS_HOST_READ_BIT);
    }
#endif
    gs.pending=true;
}

void recordGrove(unsigned i,bool deferred){
    auto cmd=slots[i].cmd;auto& gs=groveSlots[i];
    VkViewport vp{0,0,float(extent.width),float(extent.height),0,1};
    VkRect2D rect{{0,0},extent};VkDeviceSize offset=0;
    vkCmdSetViewport(cmd,0,1,&vp);vkCmdSetScissor(cmd,0,1,&rect);
    vkCmdBindVertexBuffers(cmd,0,1,&world.vertices.handle,&offset);
    vkCmdBindIndexBuffer(cmd,world.indices.handle,0,VK_INDEX_TYPE_UINT32);
    VkDescriptorSet sets[]={gs.graphics,slots[i].lights};
    if(deferred)vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,visLayout,0,2,sets,0,nullptr);
    else vkCmdBindVertexBuffers(cmd,1,1,&gs.instances.handle,&offset);
    auto* raster=idPipes;
#ifdef YX_OFFSCREEN
    if(probe==13){
        raster=streamId;
        vkCmdBindVertexBuffers(cmd,1,1,&gs.instances.handle,&offset);
    }
    if(probe==8 || probe==12)raster=testId;
#endif
    for(unsigned j=0;j<bins.size();++j){
        auto b=bins[j];
#ifdef YX_OFFSCREEN
        if(probe==5)break;
#endif
        if(deferred)vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,raster[b.key]);
        else{
            unsigned p=selectPipeline(b.key);
            vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,farLighting && outdoor[p]?outdoor[p]:pipelines[p]);
            vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,layout,0,1,&textures.sets[b.key&1023u],0,nullptr);
        }
        constexpr auto stride=sizeof(VkDrawIndexedIndirectCommand);
        countedDraw(cmd,gs.commands.handle,b.base*stride,gs.stats.handle,sizeof(GroveStats)+4*j,b.limit,stride);
    }
    if(!deferred)return;
    vkCmdNextSubpass(cmd,VK_SUBPASS_CONTENTS_INLINE);
    // Dynamic state and bindings do not carry across multiview subpasses.
    vkCmdSetViewport(cmd,0,1,&vp);vkCmdSetScissor(cmd,0,1,&rect);
    vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,visLayout,0,2,sets,0,nullptr);
    VkPipeline resolve=resolvePipes[farLighting];
#ifdef YX_OFFSCREEN
    unsigned variant=probe;
    if(probe==5)variant=4;
    if(probe==12 || probe==13)variant=1;
    if(auto p=testResolve[variant][farLighting])resolve=p;
#endif
    vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,resolve);
    vkCmdDraw(cmd,3,1,0,0);
}
void readGrove(unsigned i){
    auto& gs=groveSlots[i];
    if(!gs.pending)return;
    gs.pending=false;
    auto& c=*(const GroveStats*)gs.stats.ptr;
    lastStaticTris=c.tris;
    if(frames%60==0 || frames==1){
        LOG("grove mode=%u tris=%u culled=%u retries=%u recovered=%u clusters=%u",g.grove,c.tris,c.rejected,c.dispatch[32][3],c.recovered,c.emitted);
    }
#ifdef YX_OFFSCREEN
    if(sample){
        auto counts=(const uint32_t*)(&c+1);
        for(unsigned j=0;j<bins.size();j++)groveDraws+=counts[j];
        if(gs.debugMask.handle)
            printf("mask frame=%u crc=%08x tris=%u draws=%u recovered=%u\n",gs.frame,
                   uint32_t(crc32(0,(const Bytef*)gs.debugMask.ptr,4*maskWords)),c.tris,
                   accumulate(counts,counts+bins.size(),0u),c.recovered);
        groveFrames++;groveTriangles+=c.tris;groveRejected+=c.rejected;
        groveRetries+=c.dispatch[32][3];groveRecovered+=c.recovered;groveLeaves+=c.emitted;
    }
#endif
}
