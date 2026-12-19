// Adapted from Titan SDK src/renderer.cpp. The host owns the pass, depth,
// viewport and frame fences. Keep the SDK's staging, texture and material
// layouts, with a stereo header in the skin buffer for all three pipelines.
#pragma once
#include <titan/renderer.hpp>
#include "../boarding.hpp"
#include "ride.hpp"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <stdexcept>
#include <utility>

namespace {
using namespace titan;
using Id = uint32_t;
struct Stereo {
    float vp[32], model[16], fx[4];
    std::array<float,16> ride;
};
static_assert(sizeof(Stereo)==272 && offsetof(Stereo,ride)==208);
constexpr uint32_t actorVS[] = {
#include "actor.vert.inc"
};
constexpr uint32_t actorFS[] = {
#include "actor.frag.inc"
};
constexpr uint32_t fireVS[] = {
#include "fire.vert.inc"
};
constexpr uint32_t fireFS[] = {
#include "fire.frag.inc"
};

constexpr uint32_t ribbonVS[] = {
#include "ribbon.vert.inc"
};
constexpr uint32_t ribbonFS[] = {
#include "ribbon.frag.inc"
};

void check(VkResult r) {
    if (r != VK_SUCCESS) throw std::runtime_error("Titan Vulkan error " + std::to_string(r));
}

struct Push {
    // The SDK's monoscopic pc.vp slot is free here. Stereo VP lives in Pose.
    boarding::Portal portal;
    float eye[4], base[4], glowMetal[4], surface[4];
};
static_assert(sizeof(Push) == 128);
constexpr auto stages = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;

struct Buffer {
    VkDevice device{};
    VkBuffer handle{};
    VkDeviceMemory memory{};
    void* map{};
    ~Buffer() {
        if (map) vkUnmapMemory(device, memory);
        if (handle) vkDestroyBuffer(device, handle, nullptr);
        if (memory) vkFreeMemory(device, memory, nullptr);
    }
};
struct Image {
    VkDevice device{};
    VkImage handle{};
    VkImageView view{};
    VkDeviceMemory memory{};
    ~Image() {
        if (view) vkDestroyImageView(device, view, nullptr);
        if (handle) vkDestroyImage(device, handle, nullptr);
        if (memory) vkFreeMemory(device, memory, nullptr);
    }
};
struct Frame {
    Buffer bones, effects, strip;
    uint32_t count = 0, vertices = 0;
    float heat{};
    bool ready = false;
    std::vector<VkDescriptorSet> sets;
};
struct Model {
    VkDevice device{};
    VkDescriptorPool pool{};
    uint32_t joints{};
    Buffer verts, indices;
    std::vector<Primitive> parts, pilotParts;
    std::vector<Material> materials;
    std::unique_ptr<Image[]> images;
    std::unique_ptr<Frame[]> frames;
    ~Model() { if (pool) vkDestroyDescriptorPool(device, pool, nullptr); }
};
struct Transfer {
    VkDevice device;
    VkCommandPool pool{};
    VkFence fence{};
    VkCommandBuffer cmd{};
    Buffer staging;
    ~Transfer() {
        if (fence) vkDestroyFence(device, fence, nullptr);
        if (pool) vkDestroyCommandPool(device, pool, nullptr);
    }
};
struct Modules {
    VkDevice device;
    VkShaderModule vs{}, fs{};
    ~Modules() {
        if (vs) vkDestroyShaderModule(device, vs, nullptr);
        if (fs) vkDestroyShaderModule(device, fs, nullptr);
    }
};
enum class Pass { Opaque, Flame, Ribbon };

struct Gpu {
    RenderConfig cfg;
    VkDevice device;
    VkPhysicalDeviceMemoryProperties memory{};
    VkDescriptorSetLayout sets{};
    VkPipelineLayout layout{};
    VkPipeline actor{}, flame{}, ribbon{};
    VkSampler sampler{};
    std::vector<std::unique_ptr<Model>> models;
    static constexpr size_t maxShots = 512; // instanced salvos, seals, impact sparks and blast

    explicit Gpu(RenderConfig info) : cfg(info), device(cfg.device) {}
    ~Gpu() {
        models.clear();
        for (auto p : {actor, flame, ribbon}) if (p) vkDestroyPipeline(device, p, nullptr);
        if (layout) vkDestroyPipelineLayout(device, layout, nullptr);
        if (sets) vkDestroyDescriptorSetLayout(device, sets, nullptr);
        if (sampler) vkDestroySampler(device, sampler, nullptr);
    }
    void init() {
        if (!device || !cfg.pass || !cfg.gpu || !cfg.queue || !cfg.slots || cfg.slots>64)
            throw std::invalid_argument("Invalid Vulkan configuration");
        vkGetPhysicalDeviceMemoryProperties(cfg.gpu, &memory);
        VkDescriptorSetLayoutBinding bindings[4]{};
        bindings[0] = {0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_VERTEX_BIT, nullptr};
        for (uint32_t i=1; i<4; ++i)
            bindings[i] = {i, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
        VkDescriptorSetLayoutCreateInfo ds{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        ds.bindingCount=4; ds.pBindings=bindings;
        check(vkCreateDescriptorSetLayout(device, &ds, nullptr, &sets));
        VkPushConstantRange range{stages,0,sizeof(Push)};
        VkPipelineLayoutCreateInfo pl{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        pl.setLayoutCount=1; pl.pSetLayouts=&sets;
        pl.pushConstantRangeCount=1; pl.pPushConstantRanges=&range;
        check(vkCreatePipelineLayout(device,&pl,nullptr,&layout));
        VkSamplerCreateInfo sc{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
        sc.magFilter=sc.minFilter=VK_FILTER_LINEAR;
        sc.mipmapMode=VK_SAMPLER_MIPMAP_MODE_LINEAR; sc.maxLod=VK_LOD_CLAMP_NONE;
        check(vkCreateSampler(device,&sc,nullptr,&sampler));
        actor=pipeline(Pass::Opaque,actorVS,actorFS);
        flame=pipeline(Pass::Flame,fireVS,fireFS);
        ribbon=pipeline(Pass::Ribbon,ribbonVS,ribbonFS);
    }
    template<size_t N, size_t M>
    VkPipeline pipeline(Pass pass, const uint32_t (&vs)[N], const uint32_t (&fs)[M]) {
        Modules modules{device};
        VkShaderModuleCreateInfo ci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
        ci.codeSize=sizeof(vs); ci.pCode=vs;
        check(vkCreateShaderModule(device,&ci,nullptr,&modules.vs));
        ci.codeSize=sizeof(fs); ci.pCode=fs;
        check(vkCreateShaderModule(device,&ci,nullptr,&modules.fs));
        VkPipelineShaderStageCreateInfo shader[2]{};
        for (int i=0;i<2;++i) {
            shader[i].sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
            shader[i].stage=i?VK_SHADER_STAGE_FRAGMENT_BIT:VK_SHADER_STAGE_VERTEX_BIT;
            shader[i].module=i?modules.fs:modules.vs;
            shader[i].pName="main";
        }
        VkVertexInputAttributeDescription attrs[] = {
            {0,0,VK_FORMAT_R32G32B32_SFLOAT,offsetof(Vertex,position)},
            {1,0,VK_FORMAT_R32G32B32_SFLOAT,offsetof(Vertex,normal)},
            {2,0,VK_FORMAT_R32G32_SFLOAT,offsetof(Vertex,uv)},
            {3,0,VK_FORMAT_R32G32B32A32_SFLOAT,offsetof(Vertex,color)},
            {4,0,VK_FORMAT_R16G16B16A16_UINT,offsetof(Vertex,joints)},
            {5,0,VK_FORMAT_R16G16B16A16_UNORM,offsetof(Vertex,weights)}};
        VkVertexInputAttributeDescription shots[] = {
            {0,0,VK_FORMAT_R32G32B32_SFLOAT,offsetof(Projectile,position)},
            {1,0,VK_FORMAT_R32G32B32_SFLOAT,offsetof(Projectile,velocity)},
            {2,0,VK_FORMAT_R32G32_SFLOAT,offsetof(Projectile,radius)}};
        VkVertexInputAttributeDescription streak[] = {
            {0,0,VK_FORMAT_R32G32B32_SFLOAT,offsetof(TrailVertex,position)},
            {1,0,VK_FORMAT_R32G32B32_SFLOAT,offsetof(TrailVertex,across)}};
        VkVertexInputBindingDescription binding{0,sizeof(Vertex),VK_VERTEX_INPUT_RATE_VERTEX};
        VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
        {
            if (pass==Pass::Flame) binding={0,sizeof(Projectile),VK_VERTEX_INPUT_RATE_INSTANCE};
            vi.vertexBindingDescriptionCount=1; vi.pVertexBindingDescriptions=&binding;
            vi.vertexAttributeDescriptionCount=pass==Pass::Flame?3:6;
            vi.pVertexAttributeDescriptions=pass==Pass::Flame?shots:attrs;
            if (pass==Pass::Ribbon) {
                binding={0,sizeof(TrailVertex),VK_VERTEX_INPUT_RATE_VERTEX};
                vi.vertexAttributeDescriptionCount=2;
                vi.pVertexAttributeDescriptions=streak;
            }
        }
        VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
        ia.topology=pass==Pass::Ribbon?VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP:VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
        VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
        vp.viewportCount=vp.scissorCount=1;
        VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
        rs.lineWidth=1; rs.cullMode=VK_CULL_MODE_NONE; // reflected grip and two-sided robes
        VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
        ms.rasterizationSamples=cfg.samples;
        VkPipelineDepthStencilStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
        ds.depthTestEnable=VK_TRUE; ds.depthWriteEnable=pass==Pass::Opaque;
        ds.depthCompareOp=VK_COMPARE_OP_GREATER_OR_EQUAL;
        VkPipelineColorBlendAttachmentState attachment{};
        attachment.colorWriteMask=0xf; attachment.blendEnable=pass==Pass::Flame || pass==Pass::Ribbon;
        attachment.srcColorBlendFactor=attachment.dstColorBlendFactor=VK_BLEND_FACTOR_ONE;
        attachment.dstAlphaBlendFactor=VK_BLEND_FACTOR_ONE;
        VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
        cb.attachmentCount=1; cb.pAttachments=&attachment;
        VkDynamicState states[]={VK_DYNAMIC_STATE_VIEWPORT,VK_DYNAMIC_STATE_SCISSOR};
        VkPipelineDynamicStateCreateInfo dyn{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
        dyn.dynamicStateCount=2; dyn.pDynamicStates=states;
        VkGraphicsPipelineCreateInfo info{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
        info.stageCount=2; info.pStages=shader; info.pVertexInputState=&vi; info.pInputAssemblyState=&ia;
        info.pViewportState=&vp; info.pRasterizationState=&rs; info.pMultisampleState=&ms;
        info.pDepthStencilState=&ds; info.pColorBlendState=&cb; info.pDynamicState=&dyn;
        info.layout=layout; info.renderPass=cfg.pass; info.subpass=cfg.subpass;
        VkPipeline handle{};
        check(vkCreateGraphicsPipelines(device,VK_NULL_HANDLE,1,&info,nullptr,&handle));
        return handle;
    }
    void allocate(VkMemoryRequirements req, VkMemoryPropertyFlags flags, VkDeviceMemory& dst) {
        for (uint32_t i=0;i<memory.memoryTypeCount;i++) {
            if ((req.memoryTypeBits&(1u<<i)) && (memory.memoryTypes[i].propertyFlags&flags)==flags) {
                VkMemoryAllocateInfo info{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
                info.allocationSize=req.size; info.memoryTypeIndex=i;
                check(vkAllocateMemory(device,&info,nullptr,&dst));
                return;
            }
        }
        throw std::runtime_error("No compatible Vulkan memory type");
    }
    void buffer(Buffer& b,VkDeviceSize size,VkBufferUsageFlags usage,bool host=true) {
        b.device=device;
        VkBufferCreateInfo info{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        info.size=size; info.usage=usage;
        check(vkCreateBuffer(device,&info,nullptr,&b.handle));
        VkMemoryRequirements req;
        vkGetBufferMemoryRequirements(device,b.handle,&req);
        allocate(req,host?VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT:
                 VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,b.memory);
        check(vkBindBufferMemory(device,b.handle,b.memory,0));
        if (host) check(vkMapMemory(device,b.memory,0,size,0,&b.map));
    }

    void texture(Transfer& upload, Image& im,const Texture& t,VkDeviceSize offset) {
        im.device=device;
        auto fmt=t.srgb?VK_FORMAT_R8G8B8A8_SRGB:VK_FORMAT_R8G8B8A8_UNORM;
        VkFormatProperties caps;
        vkGetPhysicalDeviceFormatProperties(cfg.gpu,fmt,&caps);
        constexpr auto blit=VK_FORMAT_FEATURE_BLIT_SRC_BIT | VK_FORMAT_FEATURE_BLIT_DST_BIT |
                            VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT;
        uint32_t levels=1;
        if ((caps.optimalTilingFeatures&blit)==blit)
            for (auto n=std::max(t.width,t.height);n>1;n>>=1) ++levels;
        VkImageCreateInfo info{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
        info.imageType=VK_IMAGE_TYPE_2D; info.format=fmt;
        info.extent={t.width,t.height,1}; info.mipLevels=levels; info.arrayLayers=1;
        info.samples=VK_SAMPLE_COUNT_1_BIT;
        info.usage=VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        if (levels>1) info.usage|=VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
        check(vkCreateImage(device,&info,nullptr,&im.handle));
        VkMemoryRequirements req;
        vkGetImageMemoryRequirements(device,im.handle,&req);
        allocate(req,VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,im.memory);
        check(vkBindImageMemory(device,im.handle,im.memory,0));
        VkImageViewCreateInfo view{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        view.image=im.handle; view.viewType=VK_IMAGE_VIEW_TYPE_2D; view.format=fmt;
        view.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,levels,0,1};
        check(vkCreateImageView(device,&view,nullptr,&im.view));

        auto barrier=[&](uint32_t level,uint32_t count,VkImageLayout old,VkImageLayout next) {
            VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
            b.srcQueueFamilyIndex=b.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
            b.image=im.handle; b.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,level,count,0,1};
            b.oldLayout=old; b.newLayout=next;
            if (old!=VK_IMAGE_LAYOUT_UNDEFINED)
                b.srcAccessMask=old==VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL?VK_ACCESS_TRANSFER_READ_BIT:VK_ACCESS_TRANSFER_WRITE_BIT;
            bool final=next==VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
            b.dstAccessMask=final?VK_ACCESS_SHADER_READ_BIT:(next==VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL?
                            VK_ACCESS_TRANSFER_READ_BIT:VK_ACCESS_TRANSFER_WRITE_BIT);
            vkCmdPipelineBarrier(upload.cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,final?VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT:
                VK_PIPELINE_STAGE_TRANSFER_BIT,0,0,nullptr,0,nullptr,1,&b);
        };
        barrier(0,levels,VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
        VkBufferImageCopy region{};
        region.bufferOffset=offset; region.imageExtent=info.extent;
        region.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};
        vkCmdCopyBufferToImage(upload.cmd,upload.staging.handle,im.handle,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,1,&region);
        int32_t w=int32_t(t.width),h=int32_t(t.height);
        for (uint32_t i=1;i<levels;++i) {
            barrier(i-1,1,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
            VkImageBlit mip{};
            mip.srcSubresource={VK_IMAGE_ASPECT_COLOR_BIT,i-1,0,1};
            mip.dstSubresource={VK_IMAGE_ASPECT_COLOR_BIT,i,0,1};
            mip.srcOffsets[1]={w,h,1};
            w=std::max(1,w/2); h=std::max(1,h/2);
            mip.dstOffsets[1]={w,h,1};
            vkCmdBlitImage(upload.cmd,im.handle,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                           im.handle,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,1,&mip,VK_FILTER_LINEAR);
        }
        if (levels>1) barrier(0,levels-1,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        barrier(levels-1,1,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    }

    void transfer(Model& model,const Mesh& mesh) {
        const Texture white{1,1,false,{255,255,255,255}};
        std::vector<const Texture*> images;
        for (auto& t: mesh.textures) {
            if (!t.width || !t.height || t.pixels.size()!=size_t(t.width)*t.height*4)
                throw std::invalid_argument("Invalid RGBA texture");
            images.push_back(&t);
        }
        images.push_back(&white);
        model.images=std::make_unique<Image[]>(images.size());
        VkDeviceSize a=sizeof(Vertex)*mesh.vertices.size(), b=4*mesh.indices.size(), size=a+b;
        for (auto* t:images) size+=t->pixels.size();
        Transfer upload{device};
        buffer(upload.staging,size,VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
        auto* bytes=static_cast<uint8_t*>(upload.staging.map);
        std::memcpy(bytes,mesh.vertices.data(),a);
        std::memcpy(bytes+a,mesh.indices.data(),b);
        buffer(model.verts,a,VK_BUFFER_USAGE_TRANSFER_DST_BIT|VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,false);
        buffer(model.indices,b,VK_BUFFER_USAGE_TRANSFER_DST_BIT|VK_BUFFER_USAGE_INDEX_BUFFER_BIT,false);
        VkCommandPoolCreateInfo pool{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
        pool.queueFamilyIndex=cfg.family; pool.flags=VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;
        check(vkCreateCommandPool(device,&pool,nullptr,&upload.pool));
        VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        ai.commandPool=upload.pool; ai.commandBufferCount=1;
        check(vkAllocateCommandBuffers(device,&ai,&upload.cmd));
        VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        begin.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        check(vkBeginCommandBuffer(upload.cmd,&begin));
        VkBufferCopy verts{0,0,a}, indices{a,0,b};
        vkCmdCopyBuffer(upload.cmd,upload.staging.handle,model.verts.handle,1,&verts);
        vkCmdCopyBuffer(upload.cmd,upload.staging.handle,model.indices.handle,1,&indices);
        VkMemoryBarrier memoryBarrier{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
        memoryBarrier.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;
        memoryBarrier.dstAccessMask=VK_ACCESS_INDEX_READ_BIT|VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT;
        vkCmdPipelineBarrier(upload.cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_VERTEX_INPUT_BIT,
                             0,1,&memoryBarrier,0,nullptr,0,nullptr);
        VkDeviceSize offset=a+b;
        for (size_t i=0;i<images.size();++i) {
            const auto& t=*images[i];
            std::memcpy(bytes+offset,t.pixels.data(),t.pixels.size());
            texture(upload,model.images[i],t,offset);
            offset+=t.pixels.size();
        }
        check(vkEndCommandBuffer(upload.cmd));
        VkFenceCreateInfo f{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
        check(vkCreateFence(device,&f,nullptr,&upload.fence));
        VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        submit.commandBufferCount=1; submit.pCommandBuffers=&upload.cmd;
        check(vkQueueSubmit(cfg.queue,1,&submit,upload.fence));
        check(vkWaitForFences(device,1,&upload.fence,VK_TRUE,UINT64_MAX));
    }

    void bind(Model& m, uint32_t fallback) {
        uint32_t count=uint32_t(m.materials.size()), n=cfg.slots*count;
        VkDescriptorPoolSize sizes[]={{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,n},{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,n*3}};
        VkDescriptorPoolCreateInfo pool{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
        pool.poolSizeCount=2; pool.pPoolSizes=sizes; pool.maxSets=n;
        check(vkCreateDescriptorPool(device,&pool,nullptr,&m.pool));
        m.frames=std::make_unique<Frame[]>(cfg.slots);
        std::vector<VkDescriptorSetLayout> layouts(count,sets);
        for (uint32_t i=0;i<cfg.slots;++i) {
            Frame& f=m.frames[i];
            buffer(f.bones,sizeof(Stereo)+64*m.joints,VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
            buffer(f.effects,sizeof(Projectile)*maxShots,VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
            buffer(f.strip,sizeof(TrailVertex)*64,VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
            f.sets.resize(count);
            VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
            ai.descriptorPool=m.pool; ai.descriptorSetCount=count; ai.pSetLayouts=layouts.data();
            check(vkAllocateDescriptorSets(device,&ai,f.sets.data()));
            for (uint32_t j=0;j<count;++j) {
                VkWriteDescriptorSet writes[4]{};
                VkDescriptorBufferInfo ssbo{f.bones.handle,0,VK_WHOLE_SIZE};
                VkDescriptorImageInfo tex[3]{};
                auto& mat=m.materials[j];
                int32_t idx[]={mat.baseTexture,mat.mrTexture,mat.normalTexture};
                for (uint32_t k=0;k<4;++k) {
                    auto& w=writes[k];
                    w.sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
                    w.dstSet=f.sets[j]; w.dstBinding=k; w.descriptorCount=1;
                    if (k==0) {
                        w.descriptorType=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
                        w.pBufferInfo=&ssbo;
                    } else {
                        auto id=idx[k-1]<0?fallback:uint32_t(idx[k-1]);
                        if (id>fallback) throw std::invalid_argument("Invalid texture index");
                        tex[k-1]={sampler,m.images[id].view,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
                        w.descriptorType=VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
                        w.pImageInfo=&tex[k-1];
                    }
                }
                vkUpdateDescriptorSets(device,4,writes,0,nullptr);
            }
        }
    }

    Frame& frame(Id id,uint32_t slot,bool needReady=true) const {
        if (slot>=cfg.slots) throw std::out_of_range("Invalid frame slot");
        auto& f=models.at(id)->frames[slot];
        if (needReady && !f.ready) throw std::logic_error("Call prepare before recording");
        return f;
    }
    Push start(VkCommandBuffer cmd,const Frame& frame,const GameFrame& view,VkPipeline pipeline) const {
        vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,pipeline);
        Push push{};
        push.portal=boarding::portal(view);
        vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,layout,0,1,&frame.sets.front(),0,nullptr);
        push.eye[0]=view.eye.x; push.eye[1]=view.eye.y; push.eye[2]=view.eye.z;
        push.eye[3]=cfg.color==VK_FORMAT_R8G8B8A8_UNORM || cfg.color==VK_FORMAT_B8G8R8A8_UNORM;
        return push;
    }

    Id upload(const Mesh& mesh, std::vector<Primitive> pilotParts={}) {
        if (!mesh.jointCount || mesh.vertices.empty() || mesh.indices.empty() || mesh.materials.empty() || mesh.primitives.empty())
            throw std::invalid_argument("Empty skinned mesh");
        for (auto& prim:mesh.primitives)
            if (prim.material>=mesh.materials.size() || size_t(prim.firstIndex)+prim.indexCount>mesh.indices.size())
                throw std::invalid_argument("Invalid primitive");
        for (auto i:mesh.indices)
            if (i>=mesh.vertices.size()) throw std::invalid_argument("Vertex outside mesh");
        for (auto& v:mesh.vertices)
            for (int k=0;k<4;k++)
                if ((!k || v.weights[k]) && v.joints[k]>=mesh.jointCount)
                    throw std::invalid_argument("Joint outside palette");
        auto m=std::make_unique<Model>();
        m->device=device; m->joints=mesh.jointCount;
        m->pilotParts=std::move(pilotParts);
        m->parts=mesh.primitives; m->materials=mesh.materials;
        transfer(*m,mesh);
        bind(*m,uint32_t(mesh.textures.size()));
        models.push_back(std::move(m));
        return Id(models.size()-1);
    }


    // Completed slots have independent coherent storage.
    Frame& prepare(Id id,uint32_t slot,const Actor& actor,const GameFrame& game,
                   Point3 origin, float yaw, std::array<float,4> fx) {
        auto& f=frame(id,slot,false);
        auto& shots=actor.projectiles();
        if (actor.matrixCount()>models[id]->joints || shots.size()>maxShots)
            throw std::invalid_argument("Mismatched actor or oversized barrage");
        const float c=std::cos(yaw),s=std::sin(yaw);
        Stereo stereo{{},{c,0,-s,0, 0,1,0,0, s,0,c,0, origin.x,origin.y,origin.z,1},{},{}};
        if(game.ride)stereo.ride=pilot_r19::rideMatrix(game);
        std::copy_n(game.vp,32,stereo.vp);
        std::copy_n(fx.data(),4,stereo.fx);
        std::memcpy(f.bones.map,&stereo,sizeof stereo);
        std::memcpy(static_cast<char*>(f.bones.map)+sizeof(Stereo),actor.matrices(),64*actor.matrixCount());
        f.count=uint32_t(shots.size());
        if (f.count) std::memcpy(f.effects.map,shots.data(),sizeof(Projectile)*shots.size());
        const auto& trail=actor.bladeTrail();
        if (trail.size()>64) throw std::invalid_argument("Oversized blade trail");
        f.vertices=uint32_t(trail.size());
        if (f.vertices) {
            std::memcpy(f.strip.map,trail.data(),sizeof(TrailVertex)*trail.size());
            f.heat=std::clamp(float((actor.seconds()-13.)/3.),0.f,1.f);
        }
        f.ready=true;
        return f;
    }
    void draw(VkCommandBuffer cmd,const GameFrame& view,Id id,uint32_t slot,bool bladeOnly=false) const {
        auto& f=frame(id,slot);
        const auto& model=*models[id];
        Push push=start(cmd,f,view,actor);
        VkDeviceSize zero=0;
        vkCmdBindVertexBuffers(cmd,0,1,&model.verts.handle,&zero);
        vkCmdBindIndexBuffer(cmd,model.indices.handle,0,VK_INDEX_TYPE_UINT32);
        bool pilot=view.cockpit && !boarding::physicalCabin(view)
                   && !model.pilotParts.empty();
        for (auto& part:pilot?model.pilotParts:model.parts) {
            if (bladeOnly && !part.weapon) continue;
            auto& mat=model.materials[part.material];
            std::copy_n(mat.baseColor,3,push.base);
            push.base[3]=mat.anisotropy; // both actors use opaque materials
            std::copy_n(mat.emissive,3,push.glowMetal);
            push.glowMetal[3]=mat.metallic;
            push.surface[0]=mat.roughness;
            push.surface[1]=mat.normalTexture>=0?mat.normalScale:0.f;
            push.surface[2]=mat.clearcoat;
            push.surface[3]=mat.clearcoatRoughness;
            vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,layout,0,1,&f.sets[part.material],0,nullptr);
            vkCmdPushConstants(cmd,layout,stages,0,sizeof(push),&push);
            // One shared set of vertices/materials. Instance zero is the
            // original, still skinned to the R19. One is the rider's RIFT.
            const uint32_t copies=part.weapon && view.ride && !bladeOnly ? 2 : 1;
            vkCmdDrawIndexed(cmd,part.indexCount,copies,part.firstIndex,0,bladeOnly?1:0);
        }
    }
    void drawTrail(VkCommandBuffer cmd,const GameFrame& view,Id id,uint32_t slot) const {
        auto& f=frame(id,slot);
        if (f.vertices<4) return;
        auto push=start(cmd,f,view,ribbon);
        push.base[0]=f.heat;
        VkDeviceSize zero=0;
        vkCmdBindVertexBuffers(cmd,0,1,&f.strip.handle,&zero);
        vkCmdPushConstants(cmd,layout,stages,0,sizeof(push),&push);
        vkCmdDraw(cmd,f.vertices,1,0,0);
    }
    void drawFire(VkCommandBuffer cmd,const GameFrame& view,Id id,uint32_t slot) const {
        auto& f=frame(id,slot);
        if (!f.count) return;
        auto push=start(cmd,f,view,flame);
        VkDeviceSize zero=0;
        vkCmdBindVertexBuffers(cmd,0,1,&f.effects.handle,&zero);
        vkCmdPushConstants(cmd,layout,stages,0,sizeof(push),&push);
        vkCmdDraw(cmd,6,f.count,0,0);
    }
};
} // namespace

