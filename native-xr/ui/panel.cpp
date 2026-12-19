#include "panel.hpp"
#include "compose.hpp"
#include <android/asset_manager.h>
#include <zlib.h>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

namespace yxui {
namespace {
void check(VkResult code) {
    if(code!=VK_SUCCESS) throw std::runtime_error("Panel Vulkan error "+std::to_string(code));
}
struct Asset {
    std::unique_ptr<AAsset,decltype(&AAsset_close)> data;
    size_t size;
    Asset(AAssetManager* mgr,const char* path)
        : data(AAssetManager_open(mgr,path,AASSET_MODE_BUFFER),AAsset_close),
          size(data ? AAsset_getLength64(data.get()) : 0) {
        if(!size || size>16*1024*1024 || !AAsset_getBuffer(data.get()))
            throw std::runtime_error(std::string("Missing or invalid panel asset ")+path);
    }
    const uint8_t* ptr() const {return static_cast<const uint8_t*>(AAsset_getBuffer(data.get()));}
};
struct Allocation {
    VkBuffer buffer{};
    VkDeviceMemory memory{};
    void* mapped{};
    void release(VkDevice dev) {
        if(mapped) vkUnmapMemory(dev,memory);
        vkDestroyBuffer(dev,buffer,nullptr);
        vkFreeMemory(dev,memory,nullptr);
        *this={};
    }
};


}

struct Panel::Impl {
    VkDevice dev{};
    VkPhysicalDeviceMemoryProperties memory{};
    VkImage sheet{};
    VkDeviceMemory allocation{};
    VkImageView view{};
    VkSampler sampler{};
    VkDescriptorSetLayout bindings{};
    VkDescriptorPool pool{};
    VkDescriptorSet set{};
    VkShaderModule shaders[2]{};
    VkPipelineLayout layout{};
    VkPipeline pipeline{};
    VkExtent2D extent{};
    Allocation staging, instances;
    uint32_t retireSlot=UINT32_MAX;
    bool uploaded=false;
    ~Impl() {
        if(!dev) return;
        vkDestroyPipeline(dev,pipeline,nullptr);
        for(auto mod:shaders) vkDestroyShaderModule(dev,mod,nullptr);
        vkDestroyPipelineLayout(dev,layout,nullptr);
        vkDestroyDescriptorPool(dev,pool,nullptr);
        vkDestroyDescriptorSetLayout(dev,bindings,nullptr);
        vkDestroySampler(dev,sampler,nullptr);
        vkDestroyImageView(dev,view,nullptr);
        vkDestroyImage(dev,sheet,nullptr);
        vkFreeMemory(dev,allocation,nullptr);
        staging.release(dev);
        instances.release(dev);
    }
    void allocate(VkMemoryRequirements req,VkMemoryPropertyFlags flags,VkDeviceMemory& mem) {
        for(uint32_t i=0;i<memory.memoryTypeCount;i++) {
            if((req.memoryTypeBits&(1u<<i)) && (memory.memoryTypes[i].propertyFlags&flags)==flags) {
                VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
                ai.allocationSize=req.size;
                ai.memoryTypeIndex=i;
                check(vkAllocateMemory(dev,&ai,nullptr,&mem));
                return;
            }
        }
        throw std::runtime_error("No suitable panel memory");
    }
    void buffer(Allocation& a,VkDeviceSize bytes,VkBufferUsageFlags usage) {
        VkBufferCreateInfo ci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        ci.size=bytes;
        ci.usage=usage;
        check(vkCreateBuffer(dev,&ci,nullptr,&a.buffer));
        VkMemoryRequirements req;
        vkGetBufferMemoryRequirements(dev,a.buffer,&req);
        allocate(req,VK_MEMORY_PROPERTY_HOST_COHERENT_BIT|VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT,a.memory);
        check(vkBindBufferMemory(dev,a.buffer,a.memory,0));
        check(vkMapMemory(dev,a.memory,0,bytes,0,&a.mapped));
    }
    void texture(AAssetManager* mgr) {
        Asset asset(mgr,"ui/panel.yxa");
        buffer(staging,art::bytes,VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
        auto pixels=static_cast<Bytef*>(staging.mapped);
        uLongf bytes=art::bytes;
        if(uncompress(pixels,&bytes,asset.ptr(),asset.size)!=Z_OK || bytes!=art::bytes ||
           crc32(0,pixels,bytes)!=art::crc) throw std::runtime_error("Stale or damaged panel.yxa");
        VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
        ci.imageType=VK_IMAGE_TYPE_2D;
        ci.extent={art::width,art::height,1};
        ci.format=VK_FORMAT_R8_UNORM;
        ci.mipLevels=art::levels;
        ci.arrayLayers=1;
        ci.samples=VK_SAMPLE_COUNT_1_BIT;
        ci.usage=VK_IMAGE_USAGE_TRANSFER_DST_BIT|VK_IMAGE_USAGE_SAMPLED_BIT;
        check(vkCreateImage(dev,&ci,nullptr,&sheet));
        VkMemoryRequirements req;
        vkGetImageMemoryRequirements(dev,sheet,&req);
        allocate(req,VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,allocation);
        check(vkBindImageMemory(dev,sheet,allocation,0));
        VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        vi.viewType=VK_IMAGE_VIEW_TYPE_2D;
        vi.image=sheet;
        vi.format=ci.format;
        vi.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,art::levels,0,1};
        check(vkCreateImageView(dev,&vi,nullptr,&view));
        VkSamplerCreateInfo si{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
        si.magFilter=si.minFilter=VK_FILTER_LINEAR;
        si.mipmapMode=VK_SAMPLER_MIPMAP_MODE_LINEAR;
        si.maxLod=float(art::levels-1);
        si.addressModeU=si.addressModeV=si.addressModeW=VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        check(vkCreateSampler(dev,&si,nullptr,&sampler));
        constexpr auto type=VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        VkDescriptorSetLayoutBinding entry{0,type,1,VK_SHADER_STAGE_FRAGMENT_BIT,nullptr};
        VkDescriptorSetLayoutCreateInfo info{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        info.bindingCount=1;
        info.pBindings=&entry;
        check(vkCreateDescriptorSetLayout(dev,&info,nullptr,&bindings));
        VkDescriptorPoolSize size{type,1};
        VkDescriptorPoolCreateInfo pi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
        pi.maxSets=pi.poolSizeCount=1;
        pi.pPoolSizes=&size;
        check(vkCreateDescriptorPool(dev,&pi,nullptr,&pool));
        VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
        ai.descriptorPool=pool;
        ai.descriptorSetCount=1;
        ai.pSetLayouts=&bindings;
        check(vkAllocateDescriptorSets(dev,&ai,&set));
        VkDescriptorImageInfo image{sampler,view,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        write.dstSet=set;
        write.descriptorCount=1;
        write.descriptorType=type;
        write.pImageInfo=&image;
        vkUpdateDescriptorSets(dev,1,&write,0,nullptr);
    }
    void upload(VkCommandBuffer cmd) {
        if(uploaded) return;
        VkBufferImageCopy regions[art::levels]{};
        VkDeviceSize offset=0;
        for(unsigned i=0;i<art::levels;++i) {
            auto& region=regions[i];
            region.bufferOffset=offset;
            region.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,i,0,1};
            region.imageExtent={art::width>>i,art::height>>i,1};
            offset+=region.imageExtent.width*region.imageExtent.height;
        }
        VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        b.srcQueueFamilyIndex=b.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
        b.image=sheet;
        b.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,art::levels,0,1};
        b.newLayout=VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        b.dstAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;
        vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,
            0,0,nullptr,0,nullptr,1,&b);
        vkCmdCopyBufferToImage(cmd,staging.buffer,sheet,b.newLayout,art::levels,regions);
        b.oldLayout=b.newLayout;
        b.newLayout=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        b.srcAccessMask=b.dstAccessMask;
        b.dstAccessMask=VK_ACCESS_SHADER_READ_BIT;
        vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
            0,0,nullptr,0,nullptr,1,&b);
        uploaded=true;
    }
    void init(const XrGpu& g,VkRenderPass pass,unsigned subpass,VkSampleCountFlagBits samples) {
        dev=g.device;
        extent={g.width,g.height};
        vkGetPhysicalDeviceMemoryProperties(g.physical,&memory);
        auto mgr=g.activity->assetManager;
        texture(mgr);
        buffer(instances,g.count*Canvas::capacity*sizeof(Stamp),VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
        VkPipelineShaderStageCreateInfo stages[2]{};
        for(int i=0;i<2;i++) {
            Asset asset(mgr,i?"ui/panel.frag.spv":"ui/panel.vert.spv");
            if(asset.size%4) throw std::runtime_error("Invalid panel shader");
            std::vector<uint32_t> words(asset.size/4);
            std::memcpy(words.data(),asset.ptr(),asset.size);
            VkShaderModuleCreateInfo ci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
            ci.codeSize=asset.size;
            ci.pCode=words.data();
            check(vkCreateShaderModule(dev,&ci,nullptr,&shaders[i]));
            stages[i].sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
            stages[i].module=shaders[i];
            stages[i].stage=i?VK_SHADER_STAGE_FRAGMENT_BIT:VK_SHADER_STAGE_VERTEX_BIT;
            stages[i].pName="main";
        }
        VkBool32 srgb=g.format==VK_FORMAT_R8G8B8A8_SRGB || g.format==VK_FORMAT_B8G8R8A8_SRGB;
        struct Options { VkBool32 srgb; float stride; } options{srgb,art::portraitStride};
        VkSpecializationMapEntry entries[]={{0,0,sizeof(srgb)},{1,offsetof(Options,stride),sizeof(float)}};
        VkSpecializationInfo vertex{1,entries,sizeof(options),&options};
        VkSpecializationInfo fragment{2,entries,sizeof(options),&options};
        stages[0].pSpecializationInfo=&vertex;
        stages[1].pSpecializationInfo=&fragment;
        VkPushConstantRange eyes{VK_SHADER_STAGE_VERTEX_BIT,0,128};
        VkPipelineLayoutCreateInfo li{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        li.setLayoutCount=li.pushConstantRangeCount=1;
        li.pSetLayouts=&bindings;
        li.pPushConstantRanges=&eyes;
        check(vkCreatePipelineLayout(dev,&li,nullptr,&layout));
        VkVertexInputBindingDescription binding{0,sizeof(Stamp),VK_VERTEX_INPUT_RATE_INSTANCE};
        VkVertexInputAttributeDescription attributes[]={
            {0,0,VK_FORMAT_R32G32B32A32_SFLOAT,0}, {1,0,VK_FORMAT_R32G32B32A32_SFLOAT,16},
            {2,0,VK_FORMAT_R8G8B8A8_UNORM,32}, {3,0,VK_FORMAT_R8G8B8A8_UNORM,36}};
        VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
        vi.vertexBindingDescriptionCount=1;
        vi.pVertexBindingDescriptions=&binding;
        vi.vertexAttributeDescriptionCount=4;
        vi.pVertexAttributeDescriptions=attributes;
        VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
        ia.topology=VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP;
        VkPipelineViewportStateCreateInfo vs{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
        vs.viewportCount=vs.scissorCount=1;
        VkDynamicState states[]={VK_DYNAMIC_STATE_VIEWPORT,VK_DYNAMIC_STATE_SCISSOR};
        VkPipelineDynamicStateCreateInfo dyn{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
        dyn.dynamicStateCount=2;
        dyn.pDynamicStates=states;
        VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
        rs.lineWidth=1;
        VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
        ms.rasterizationSamples=samples;
        // Keep stereo depth and near clipping in the projection. Menus must
        // remain operable even inside the cockpit or beside a wall.
        VkPipelineDepthStencilStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
        ds.depthCompareOp=VK_COMPARE_OP_GREATER_OR_EQUAL;
        VkPipelineColorBlendAttachmentState blend{};
        blend.blendEnable=VK_TRUE;
        blend.colorWriteMask=15;
        blend.srcColorBlendFactor=VK_BLEND_FACTOR_SRC_ALPHA;
        blend.dstColorBlendFactor=blend.dstAlphaBlendFactor=VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        blend.srcAlphaBlendFactor=VK_BLEND_FACTOR_ONE;
        VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
        cb.attachmentCount=1;
        cb.pAttachments=&blend;
        VkGraphicsPipelineCreateInfo ci{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
        ci.stageCount=2;
        ci.pStages=stages;
        ci.pVertexInputState=&vi;
        ci.pInputAssemblyState=&ia;
        ci.pViewportState=&vs;
        ci.pRasterizationState=&rs;
        ci.pMultisampleState=&ms;
        ci.pDepthStencilState=&ds;
        ci.pColorBlendState=&cb;
        ci.pDynamicState=&dyn;
        ci.layout=layout;
        ci.renderPass=pass;
        ci.subpass=subpass;
        check(vkCreateGraphicsPipelines(dev,VK_NULL_HANDLE,1,&ci,nullptr,&pipeline));
    }
    void draw(VkCommandBuffer cmd,unsigned slot,const GameFrame& f) {
        if(!uploaded) return;
        // The renderer fences every slot before reuse. Reclaim staging on
        // the second visit, with no queue wait on the render thread.
        if(retireSlot==slot && staging.buffer) staging.release(dev);
        if(retireSlot==UINT32_MAX) retireSlot=slot;
        const size_t start=slot*Canvas::capacity;
        Canvas canvas{static_cast<Stamp*>(instances.mapped)+start};
        canvas.compose(f);
        if(!canvas.size) return;
        float matrices[32];
        planeTransform(f,matrices);
        VkViewport viewport{0,0,float(extent.width),float(extent.height),0,1};
        VkRect2D rect{{0,0},extent};
        vkCmdSetViewport(cmd,0,1,&viewport);
        vkCmdSetScissor(cmd,0,1,&rect);
        vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,pipeline);
        vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,layout,0,1,&set,0,nullptr);
        VkDeviceSize offset=start*sizeof(Stamp);
        vkCmdBindVertexBuffers(cmd,0,1,&instances.buffer,&offset);
        vkCmdPushConstants(cmd,layout,VK_SHADER_STAGE_VERTEX_BIT,0,sizeof(matrices),matrices);
        vkCmdDraw(cmd,4,canvas.size,0,0);
    }
};
Panel::Panel()=default;
Panel::~Panel()=default;
void Panel::init(const XrGpu& g,VkRenderPass pass,unsigned subpass,VkSampleCountFlagBits samples) {
    impl=std::make_unique<Impl>();
    impl->init(g,pass,subpass,samples);
}
void Panel::upload(VkCommandBuffer cmd) {if(impl) impl->upload(cmd);}
void Panel::draw(VkCommandBuffer cmd,unsigned slot,const GameFrame& frame) {if(impl) impl->draw(cmd,slot,frame);}
void Panel::destroy() {impl.reset();}
} // namespace yxui
