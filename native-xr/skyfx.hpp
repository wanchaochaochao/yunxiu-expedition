#pragma once
#include "bridge.hpp"
#include "camera.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>

// Static flight parameters. Only two 128-byte push blocks change per frame.
// Each draw is multiview, so there is one sky clock and no per-eye simulation.
struct SkyFx {
    uint32_t sceneSubpass=0;
    SkyFx()=default;
    SkyFx(const SkyFx&)=delete;
    SkyFx& operator=(const SkyFx&)=delete;
    void init(const XrGpu& g,VkRenderPass pass,const std::string& dir,VkSampleCountFlagBits samples) {
        device=g.device;sceneSubpass=g.grove==2;
        try {
            VkPushConstantRange range{VK_SHADER_STAGE_VERTEX_BIT,0,128};
            VkPipelineLayoutCreateInfo li{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
            li.pushConstantRangeCount=1;li.pPushConstantRanges=&range;
            check(vkCreatePipelineLayout(device,&li,nullptr,&layout),"sky layout");
            std::string root=dir+(dir.empty() || dir.back()=='/'?"":"/");
            bool encoded=g.format!=VK_FORMAT_R8G8B8A8_SRGB && g.format!=VK_FORMAT_B8G8R8A8_SRGB;
            curtain=pipeline(root+"skyfx_aurora",pass,false,encoded,samples);
            trails=pipeline(root+"skyfx_meteor",pass,true,encoded,samples);
            upload(g.physical);
        } catch (...) {
            destroy();
            throw;
        }
    }

    // Caller sets the dynamic viewport and scissor, then restores its scene
    // pipeline, vertex stream 0 and original push constants after this pass.
    void record(VkCommandBuffer cmd,uint32_t /*slot*/,const Camera& camera,float seconds) const {
        if (!device) return;
        const float t=std::fmod(seconds,34.f);
        auto project=[&](float radius) {
            float clip[32];
            std::memcpy(clip,camera.vp,sizeof(clip));
            for (unsigned i=0;i<2;++i) {
                float *m=clip+i*16;
                // VP * (eye + unitRay*radius,1) / radius. Preserve physical
                // stereo offsets. The unused reverse-Z row carries sky time.
                for (int r : {0,1,3})
                    m[12+r]=(m[r]*camera.eye.x+m[4+r]*camera.eye.y+
                             m[8+r]*camera.eye.z+m[12+r])/radius;
                m[14]/=radius;
                m[2]=t;
            }
            vkCmdPushConstants(cmd,layout,VK_SHADER_STAGE_VERTEX_BIT,0,sizeof(clip),clip);
        };
        // Dusk sphere 8000, Mars 7050, Moon 6300. Behind the planets for
        // aurora, in front for burning meteors. Both are occluded by terrain.
        project(7550.f);
        vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,curtain);
        vkCmdDraw(cmd,2*(1536+1),6,0,0);
        project(4800.f);
        VkDeviceSize offset=0;
        vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,trails);
        vkCmdBindVertexBuffers(cmd,0,1,&flights,&offset);
        vkCmdDraw(cmd,66,primary,0,0);                        // long plasma wakes
        vkCmdDraw(cmd,14,heads-primary,0,primary);           // curved shorter trails
        vkCmdDraw(cmd,4,count-heads,0,heads);                // narrow sparks
        vkCmdDraw(cmd,4,heads,1000,0);                       // compact core & halo
    }

    // Called after the load thread has joined and all frame fences are done.
    void destroy() {
        if (!device) return;
        if (curtain) vkDestroyPipeline(device,curtain,nullptr);
        if (trails) vkDestroyPipeline(device,trails,nullptr);
        if (layout) vkDestroyPipelineLayout(device,layout,nullptr);
        if (flights) vkDestroyBuffer(device,flights,nullptr);
        if (memory) vkFreeMemory(device,memory,nullptr);
        curtain=trails=VK_NULL_HANDLE;
        layout=VK_NULL_HANDLE;flights=VK_NULL_HANDLE;memory=VK_NULL_HANDLE;
        device=VK_NULL_HANDLE;
    }
private:
    VkDevice device{};
    VkPipelineLayout layout{};
    VkPipeline curtain{},trails{};
    VkBuffer flights{};
    VkDeviceMemory memory{};
    uint32_t primary=0,heads=0,count=0;
    struct Flight { float orbit[4],extent[4],tint[4],parcel[4]; };
    static_assert(sizeof(Flight)==64);

    static void check(VkResult result,const char* where) {
        if(result!=VK_SUCCESS) throw std::runtime_error(std::string(where)+" VkResult="+std::to_string(result));
    }
    VkShaderModule module(const std::string& path) {
        std::ifstream f(path,std::ios::binary|std::ios::ate);
        if(!f) throw std::runtime_error("Missing "+path);
        size_t length=size_t(f.tellg());
        if(length<20 || length>2000000 || length%4) throw std::runtime_error("Invalid SPIR-V "+path);
        std::vector<uint32_t> data(length/4);
        f.seekg(0);
        if(!f.read(reinterpret_cast<char*>(data.data()),length)) throw std::runtime_error("Short "+path);
        VkShaderModuleCreateInfo ci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
        ci.codeSize=length;ci.pCode=data.data();
        VkShaderModule result{};
        check(vkCreateShaderModule(device,&ci,nullptr,&result),path.c_str());
        return result;
    }
    VkPipeline pipeline(const std::string& prefix,VkRenderPass pass,bool meteor,bool encoded,VkSampleCountFlagBits samples) {
        VkPipelineShaderStageCreateInfo sh[2]{};
        VkPipeline result{};
        try {
            for(int i=0;i<2;++i) {
                sh[i].sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
                sh[i].stage=i?VK_SHADER_STAGE_FRAGMENT_BIT:VK_SHADER_STAGE_VERTEX_BIT;
                sh[i].pName="main";
                sh[i].module=module(prefix+(i?".frag.spv":".vert.spv"));
            }
            uint32_t raw=encoded;
            VkSpecializationMapEntry flag{0,0,4};
            VkSpecializationInfo spec{1,&flag,4,&raw};
            sh[1].pSpecializationInfo=&spec;
            VkVertexInputBindingDescription binding{0,sizeof(Flight),VK_VERTEX_INPUT_RATE_INSTANCE};
            VkVertexInputAttributeDescription attrib[4]{};
            for(unsigned i=0;i<4;++i) attrib[i]={i,0,VK_FORMAT_R32G32B32A32_SFLOAT,i*16};
            VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
            if(meteor) {
                vi.vertexBindingDescriptionCount=1;vi.pVertexBindingDescriptions=&binding;
                vi.vertexAttributeDescriptionCount=4;vi.pVertexAttributeDescriptions=attrib;
            }
            VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
            ia.topology=VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP;
            VkPipelineViewportStateCreateInfo vs{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
            vs.viewportCount=vs.scissorCount=1;
            VkDynamicState modes[]={VK_DYNAMIC_STATE_VIEWPORT,VK_DYNAMIC_STATE_SCISSOR};
            VkPipelineDynamicStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
            ds.dynamicStateCount=2;ds.pDynamicStates=modes;
            VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
            rs.lineWidth=1;
            VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
            ms.rasterizationSamples=samples;
            VkPipelineDepthStencilStateCreateInfo depth{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
            depth.depthTestEnable=VK_TRUE;depth.depthCompareOp=VK_COMPARE_OP_GREATER_OR_EQUAL;
            VkPipelineColorBlendAttachmentState blend{};
            blend.colorWriteMask=VK_COLOR_COMPONENT_R_BIT|VK_COLOR_COMPONENT_G_BIT|VK_COLOR_COMPONENT_B_BIT;
            blend.blendEnable=VK_TRUE;
            blend.srcColorBlendFactor=encoded?VK_BLEND_FACTOR_ONE_MINUS_DST_COLOR:VK_BLEND_FACTOR_ONE;
            blend.dstColorBlendFactor=VK_BLEND_FACTOR_ONE;
            VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
            cb.attachmentCount=1;cb.pAttachments=&blend;
            VkGraphicsPipelineCreateInfo ci{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
            ci.layout=layout;ci.renderPass=pass;ci.subpass=sceneSubpass;ci.stageCount=2;ci.pStages=sh;
            ci.pVertexInputState=&vi;ci.pInputAssemblyState=&ia;ci.pViewportState=&vs;
            ci.pRasterizationState=&rs;ci.pMultisampleState=&ms;ci.pDepthStencilState=&depth;
            ci.pDynamicState=&ds;ci.pColorBlendState=&cb;
            check(vkCreateGraphicsPipelines(device,VK_NULL_HANDLE,1,&ci,nullptr,&result),prefix.c_str());
        } catch (...) {
            for(auto& s:sh) if(s.module) vkDestroyShaderModule(device,s.module,nullptr);
            throw;
        }
        for(auto& s:sh) vkDestroyShaderModule(device,s.module,nullptr);
        return result;
    }
    void upload(VkPhysicalDevice physical) {
        auto data=sequence();
        count=uint32_t(data.size());
        VkBufferCreateInfo ci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        ci.size=data.size()*sizeof(Flight);
        ci.usage=VK_BUFFER_USAGE_VERTEX_BUFFER_BIT;
        check(vkCreateBuffer(device,&ci,nullptr,&flights),"sky input");
        VkMemoryRequirements req{};
        vkGetBufferMemoryRequirements(device,flights,&req);
        VkPhysicalDeviceMemoryProperties mem{};
        vkGetPhysicalDeviceMemoryProperties(physical,&mem);
        constexpr VkMemoryPropertyFlags mask=VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
        uint32_t i=0;
        for(;i<mem.memoryTypeCount;++i)
            if((req.memoryTypeBits&(1u<<i)) && (mem.memoryTypes[i].propertyFlags&mask)==mask) break;
        if(i==mem.memoryTypeCount) throw std::runtime_error("No host-visible sky memory");
        VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        ai.allocationSize=req.size;ai.memoryTypeIndex=i;
        check(vkAllocateMemory(device,&ai,nullptr,&memory),"sky allocation");
        check(vkBindBufferMemory(device,flights,memory,0),"bind sky");
        void *p=nullptr;
        check(vkMapMemory(device,memory,0,ci.size,0,&p),"map sky");
        std::memcpy(p,data.data(),ci.size);
        vkUnmapMemory(device,memory);
    }

    std::vector<Flight> sequence() {
        // Authored train schedule from cloud-sect/src/meteors.js. One complete
        // 34 s shower divides the 102 s planetary cycle exactly three times.
        static constexpr float trains[][4]={
          {-1.66f,37,8.4f,1.04f},{.16f,-57,8.46f,.65f},{.82f,68,8.79f,.43f},
          {2.5f,-19,8.98f,.83f},{3.23f,19,8.54f,.55f},{4.05f,-71,8.84f,.31f},
          {5.21f,54,9.1f,.73f},{6.45f,-39,8.3f,.91f},{7.6f,9,8.76f,.38f},
          {8.03f,-62,8.69f,.42f},{9.5f,41,8.5f,1.15f},{10.72f,-26,8.85f,.68f},
          {11.01f,70,8.84f,.46f},{12.63f,-49,8.99f,.46f},{13.58f,22,8.37f,.64f},
          {14.61f,-11,8.67f,.49f},{15.05f,56,8.52f,.51f},{16.5f,-65,8.71f,.83f},
          {17.55f,33,8.73f,.94f},{19.04f,-34,8.46f,1.08f},{19.6f,64,8.85f,.44f},
          {21.53f,15,8.93f,.42f},{22.4f,-52,8.71f,.6f},{23.75f,48,8.64f,.54f},
          {24.23f,-17,8.52f,.7f},{25.7f,30,8.6f,1.09f},{26.49f,-67,8.69f,.5f},
          {27.91f,62,8.83f,.71f},{29.14f,-43,8.48f,.97f},{30.22f,11,8.34f,.58f},
          {31.26f,-25,8.64f,.36f},{31.96f,53,9.1f,.41f}
        };
        uint32_t seed=0xca57c0de;
        auto random=[&](float a=0,float b=1) {
            seed=1664525u*seed+1013904223u;
            return a+(b-a)*float(double(seed)/4294967296.);
        };
        auto make=[&](float t,float lane,float speed,float mass,float length,float kind){
            if(std::abs(lane)<1) lane=lane<0?-1:1;
            return Flight{{t,lane,speed,mass},{random(-94,-43),random(9,24),random(74,108),length},
                          {1,.585f,.164f,kind},{random(0,6.28f),random(1.81f,5.4f),0,0}};
        };
        std::vector<Flight> data;
        data.reserve(4400);
        for(auto &a:trains){
            float k=std::clamp((std::abs(a[1])-22)/47,0.f,1.f);
            float length=(20+28*a[3])*(1-.26f*k*k*(3-2*k));
            data.push_back(make(a[0],a[1],a[2],a[3],length,0));
        }
        primary=uint32_t(data.size());
        auto fragment=[&](Flight p) {
            float hue=random();
            if(hue<.32f) {p.tint[1]=.29f;p.tint[2]=.041f;}
            else if(hue<.46f) {p.tint[0]=.68f;p.tint[1]=.87f;p.tint[2]=1.f;}
            else if(hue<.61f) {p.tint[1]=.85f;p.tint[2]=.57f;}
            data.push_back(p);
        };
        for(auto &a:trains) for(int i=0;i<int(std::ceil(32*a[3]));++i){
            float lane=a[1]+(random(-1,1)+random(-1,1))*(i<4?4.6f:8.7f);
            if(std::abs(lane)>82) continue;
            float m=a[3]*(i<4?random(.29f,.62f):i<12?random(.1f,.31f):random(.05f,.18f));
            float span=a[3]*(i<4?random(12,28):i<12?random(4,15):random(1.5f,7.1f));
            float t=a[0]+random(-1.4f,4.3f),speed=a[2]+random(-.53f,.31f);
            fragment(make(t,lane,speed,m,span,1));
        }
        for(int i=0;i<360;++i) {
            float t=random(0,34),lane=random(-80,80),speed=random(7.65f,9.4f),k=random();k*=k;
            fragment(make(t,lane,speed,.054f+.17f*k,random(2,9)+9*k,1));
        }
        heads=uint32_t(data.size());
        for(unsigned g=0;g<primary;++g) for(int i=0;i<int(std::ceil(62*data[g].orbit[3]));++i) {
            Flight p=data[g];
            p.extent[3]=random(.24f,1.9f);
            p.tint[1]=random(.21f,.57f);p.tint[2]=.05f;p.tint[3]=2;
            p.parcel[0]=random();p.parcel[1]=random(3.6f,10.8f);
            p.parcel[2]=random(.18f,.36f);p.parcel[3]=(random(-1,1)+random(-1,1))*1.28f;
            data.push_back(p);
        }
        for(int i=0;i<1450;++i) {
            float t=random(0,34),lane=random(-80,80),speed=random(7.65f,9.4f);
            float size=random(.033f,.137f),span=random(.32f,2.48f);
            Flight p=make(t,lane,speed,size,span,3);
            p.parcel[2]=random(.06f,.6f);
            data.push_back(p);
        }
        return data;
    }
};
