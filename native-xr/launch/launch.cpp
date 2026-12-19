#include "launch.hpp"
#include "flight.hpp"
#include "yard.hpp"
#include "banks.hpp"
#include "../game/duel.hpp"
#include "cockpit.hpp"
#include <android/asset_manager.h>
#include <array>
#include <cstddef>
#include <cstring>
#include <stdexcept>
#include <string>

namespace {
using namespace launch_yard;
float clearPad(const GameFrame& f){
    if(f.fieldLaunch || launch_path::training(f.briefing))return 1;
    if(f.trainingPending && f.chapter==Chapter::Tower)
        return launch_path::curve(boarding::ready,boarding::ready+5.5f,f.time);
    return 0;
}
void check(VkResult rc,const char* what) {
    if(rc!=VK_SUCCESS) throw std::runtime_error(std::string("Launch ")+what+" "+std::to_string(rc));
}
struct Vec4 {float x=0,y=0,z=0,w=0;};
struct Data {
    float vp[32]; Vec4 eye,mech,globe,space,light,flight,pilot,controls,contact,craft,touchdown;
    std::array<std::array<float,4>,3> footDust{};
    Vec4 room,aisle;
    boarding::Portal portal;
    Vec4 optics,mouth,channel,halfBaseline;
    Vec4 planetX,planetY,planetZ;
    void set(const GameFrame& f,const launch_path::Transfer& path){
        using launch_path::curve;
        std::memcpy(vp,f.vp,sizeof(vp));
        portal=boarding::portal(f);
        float t=f.time;
        eye={f.eye.x,f.eye.y,f.eye.z,t};
        mech={f.mech.x,f.mech.y,f.mech.z,-1};
        V center={-.28f,.06f,-1};
        float size=.46f;
        float elapsed=0,altitude=0,speed=0,pitch=0;
        using launch_path::outbound;
        space={1,0,0,0};
        light={.772f,0,0,0};
        if(f.titleScene || f.menu==Menu::Title){
            eye.w=0;
        }else switch(f.chapter) {
            case Chapter::Tower:
                space.x=0;
                break;
            case Chapter::Launch:case Chapter::Orbit:{
                elapsed=t+(f.chapter==Chapter::Orbit?boarding::ascent:0.f);
                const launch_path::Ascent route(elapsed);
                center=route.center;
                size=route.radius;
                light.x=route.longitude;
                altitude=route.altitude;
                space.x=curve(launch_path::yardEnd,26.f,elapsed);
                speed=7810*curve(launch_path::liftOff,33.f,elapsed);
                pitch=76*curve(launch_path::liftOff,12,elapsed)*(1-curve(17,36,elapsed));
                if(f.chapter==Chapter::Launch){
                    mech.w=t;
                    light.y=curve(0,.58f,t)*(1-curve(3,6.7f,t));
                }
                break;
            }
            case Chapter::Rift:{
                const auto& g=f.gate;
                const float s=g.lockTime,turn=curve(0,5.4f,t);
                mech.w=t;
                elapsed=outbound+t;
                const launch_path::Ascent end(outbound);
                const float departure=1-(g.range-GateFlight::hold)/(GateFlight::start-GateFlight::hold);
                const float yaw=(f.cockpit?0.f:-.31f)*(1-turn)-turn*(.75f+.46f*departure);
                const float vertical=end.center.y-.19f*turn;
                const float horizontal=std::sqrt(1-vertical*vertical);
                center={std::sin(yaw)*horizontal,vertical,-std::cos(yaw)*horizontal};
                size=end.radius-.051f*turn-.06f*departure;
                light.x=end.longitude;
                altitude=end.altitude+(419954-end.altitude)*curve(11,22,s);
                speed=7810+g.speed+1840*curve(GateFlight::jump,12,s)*(1-curve(20,25,s));
                constexpr float ramp=GateFlight::entry-GateFlight::jump;
                constexpr float velocity=2*GateFlight::hold/ramp;
                const float burn=std::clamp(s-GateFlight::jump,0.f,ramp);
                const float distance=g.range-velocity*(.5f*burn*burn/ramp+std::max(0.f,s-GateFlight::entry));
                const float trim=1-curve(0,3.8f,s);
                mouth={f.mech.x-g.x*trim,f.mech.y+48-g.y*trim,f.mech.z-distance,s};
                channel={curve(.65f,3.5f,t)*(1-curve(24.8f,26,s)),velocity*(GateFlight::exit-GateFlight::entry),
                         curve(.3f,GateFlight::jump,s),std::abs(g.speed)/GateFlight::maxSpeed};
                space.z=curve(GateFlight::jump,12,s)*(1-curve(22.4f,24.6f,s));
                if(s>12){
                    // Both eyes, including the chase camera, are now inside.
                    // Reveal the destination through the far end of the tube.
                    const float rise=curve(12,GateFlight::end,s);
                    light.x=.772f;space.y=1;
                    center={.26f*curve(20,26,s),.06f*rise,-1};
                    size=.006f+.122f*rise;
                }
                break;
            }
            case Chapter::Arrival: case Chapter::Descent: case Chapter::Impact:{
                const launch_path::Approach route(f);
                elapsed=outbound+f.gate.elapsed+route.age;
                altitude=route.height;
                speed=route.speed;
                pitch=-24*curve(0,18,route.age)*(1-curve(27,39,route.age));
                center=route.center;
                size=route.radius;
                space.y=1;
                space.w=route.age;
                // The globe and its near geometry share one radial frame.
                // Keep ray origins local to each eye even in the chase view.
                mouth={f.mech.x,f.mech.y,f.mech.z,0};
                auto column=[&](V axis,float value){
                    auto v=route.toPlanet(axis);
                    return Vec4{v.x,v.y,v.z,value};
                };
                planetX=column({1,0,0},route.planetRadius);
                planetY=column({0,1,0},route.range);
                planetZ=column({0,0,1},curve(450,1950,altitude));
                if(f.chapter==Chapter::Impact)mech.w=t-Landing::contact;
                break;
            }
            default:break;
        }
        // Both the wormhole and the cloud deck use a single flat origin
        // per eye, including the full 3D baseline during head turns.
        const auto& l=f.pupils[0];
        const auto& r=f.pupils[1];
        halfBaseline={(r.x-l.x)*.5f,(r.y-l.y)*.5f,(r.z-l.z)*.5f,0};
        const bool flightPhase=f.chapter>=Chapter::Launch && f.chapter<=Chapter::Impact;
        if(flightPhase)eye.w=boarding::fire+elapsed;
        const float heading=83.f+44.f*curve(12,36,elapsed);
        const bool boardingView=f.chapter==Chapter::Tower && f.cockpit && !launch_path::training(f.briefing);
        optics={f.sensorBlend,boardingView?curve(boarding::sealed+.03f,boarding::linkStart-.05f,t):0.f,
                flightPhase?elapsed:0.f,curve(12,launch_path::yardEnd,elapsed)};
        flight={boarding::seatY+(boarding::sensorHeight-boarding::seatY)*f.sensorBlend+altitude,speed,heading,pitch};
        if(f.chapter>=Chapter::Arrival && f.chapter<=Chapter::Impact)flight.x=altitude;
        pilot={f.systems,f.ignition,f.warning,f.clock};
        bool battle=f.chapter==Chapter::Battle;
        controls={battle?f.battleYaw:0.f,f.swivel,t,battle?1.f:0.f};
        V origin=f.station;
        if(boardingView){
            pilot.x=std::min(f.systems,curve(.17f,.88f,f.sensorBlend));
            pilot.w=f.clock;
        }
        if(f.hatch>0 || boarding::physicalCabin(f)){
            float sign=f.chapter==Chapter::Tower?1.f:-1.f;
            auto o=Structure::bridgeCenter;
            origin=f.mech+V{o.x*sign,o.y,o.z*sign};
            controls.x=f.chapter==Chapter::Tower?0.f:cockpit::pi;
            if(!f.cockpit)controls.y=0;
            pilot.x=.94f;
            pilot.w=f.clock;
        }
        room={origin.x,origin.y,origin.z,Structure::displayPower(f.eye,origin)};
        aisle={f.aisleDistance,f.clock,f.chapter==Chapter::Tower?1.f:0.f,0};
        contact={f.hp,f.bossHp,f.objectiveDir,f.distance};
        if(battle){
            pilot={1,f.tracking?1.f:0.f,f.barrage&&!f.guard?.36f:0.f,t};
            flight={f.station.y,12*std::hypot(f.moveX,f.moveZ),std::fmod(360.f-f.battleYaw*57.2957795f,360.f),0};
            space={.15f,1,0,0};
        }
        craft={0,0,0,0};
        if(f.fieldLaunch)light.z=5;
        if(!f.titleScene && f.menu!=Menu::Title){
            if(launch_path::transfer(f.briefing)){
                eye.w=path.clock;
                light.z=path.city?1.f:2.f;
                craft={path.ship.x,path.ship.y,path.ship.z,path.yaw};
            }else if(launch_path::departing(f)){
                craft={path.ship.x,path.ship.y,path.ship.z,path.yaw};
            }else if(launch_path::training(f.briefing)){
                const bool demo=f.briefing==Briefing::Demo;
                light.z=demo?4:3;
                eye.w=boarding::ready+f.briefTime;
                controls.x=f.mechYaw-cockpit::pi;
                flight={f.station.y,12*std::hypot(f.moveX,f.moveZ),controls.x*180/cockpit::pi,0};
                pilot={1,f.tracking?1.f:0.f,0,f.briefTime};
                if(demo){
                    flight.y=runway::groundSpeed(f.briefTime);
                        for(auto j:runway::jumps)if(f.briefTime>=j.landing){
                        const auto hit=runway::ground(j.landing);
                        mech.w=f.briefTime-float(j.landing);
                        touchdown={hit.x,0,hit.z,0};
                    }
                }
            }
        }
        // The chase composition leaves room for the mech on the right. The
        // stabilised forward sensor instead frames Earth between both displays.
        if(f.cockpit && flightPhase && f.chapter<=Chapter::Orbit){
            center.z=-std::hypot(center.x,center.z);
            center.x=0;
        }
        if(f.chapter>=Chapter::Descent && !f.titleScene){
            craft={f.demon.x,f.demon.y,f.demon.z,0};
            if(battle){
                mech.w=f.duelTime-duel::contact;
                touchdown={duel::origin.x,duel::origin.y,duel::origin.z,0};
                flight.y=runway::groundSpeed(std::max(0.f,f.duelTime-10));
            }
        }
        center=unit(center);
        globe={center.x,center.y,center.z,size};
        light.w=std::max(0.f,std::log2(.52f/size));
    }
};
static_assert(offsetof(Data,halfBaseline)==496 && sizeof(Data)==560,
              "Launch std140 block must match uniform.glsl");
struct Memory {
    VkBuffer buf{};
    VkDeviceMemory mem{};
    void* mapped{};
    void release(VkDevice dev){
        if(mapped)vkUnmapMemory(dev,mem);
        vkDestroyBuffer(dev,buf,nullptr);
        vkFreeMemory(dev,mem,nullptr);
        *this={};
    }
};
struct Slot {
    Memory ubo,clouds;
    VkDescriptorSet set{};
};
}
struct Launch::System {
    XrGpu g;
    VkDevice dev;
    VkPhysicalDeviceMemoryProperties props{};
    VkPipelineLayout layout{};
    VkDescriptorSetLayout descriptor{};
    VkDescriptorPool pool{};
    VkPipeline pipes[10]{};
    banks::Field clouds;
    VkImage bankImage{};
    VkImageView bankView{};
    VkDeviceMemory bankMemory{};
    VkImage planet{},symbols{};
    VkDeviceMemory backing{};
    VkImageView view{},symView{};
    VkDeviceMemory glyphs{};
    VkSampler sampler{};
    VkCommandPool uploadPool{};
    std::vector<Slot> slots;
    Memory mesh,staging,cabin,land,indexBuffer;
    std::vector<valley::Mesh::Tile> tiles;
    cockpit::Builder bridge;
    Structure structure;
    System(const XrGpu& gpu):g(gpu),dev(g.device),slots(g.count){
        vkGetPhysicalDeviceMemoryProperties(g.physical,&props);
    }
    ~System(){
        for(auto p:pipes)vkDestroyPipeline(dev,p,nullptr);
        vkDestroyPipelineLayout(dev,layout,nullptr);
        vkDestroyDescriptorPool(dev,pool,nullptr);
        vkDestroyDescriptorSetLayout(dev,descriptor,nullptr);
        for(auto& s:slots){s.ubo.release(dev);s.clouds.release(dev);}
        mesh.release(dev);
        cabin.release(dev);land.release(dev);indexBuffer.release(dev);
        vkDestroyCommandPool(dev,uploadPool,nullptr);
        staging.release(dev);
        vkDestroySampler(dev,sampler,nullptr);
        vkDestroyImageView(dev,bankView,nullptr);
        vkDestroyImage(dev,bankImage,nullptr);
        vkFreeMemory(dev,bankMemory,nullptr);
        vkDestroyImageView(dev,symView,nullptr);
        vkDestroyImage(dev,symbols,nullptr);
        vkFreeMemory(dev,glyphs,nullptr);
        vkDestroyImageView(dev,view,nullptr);
        vkDestroyImage(dev,planet,nullptr);
        vkFreeMemory(dev,backing,nullptr);
    }
    void allocate(VkMemoryRequirements r,uint32_t flags,VkDeviceMemory& mem){
        VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        ai.allocationSize=r.size;
        for(uint32_t i=0;i<props.memoryTypeCount;i++){
            if((r.memoryTypeBits&(1u<<i)) && (props.memoryTypes[i].propertyFlags&flags)==flags){
                ai.memoryTypeIndex=i;
                check(vkAllocateMemory(dev,&ai,nullptr,&mem),"alloc");
                return;
            }
        }
        throw std::runtime_error("No Vulkan memory for Launch");
    }
    void buffer(Memory& b,size_t size,VkBufferUsageFlags usage){
        VkBufferCreateInfo ci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        ci.size=size;ci.usage=usage;
        check(vkCreateBuffer(dev,&ci,nullptr,&b.buf),"buffer");
        VkMemoryRequirements req;
        vkGetBufferMemoryRequirements(dev,b.buf,&req);
        allocate(req,VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,b.mem);
        check(vkBindBufferMemory(dev,b.buf,b.mem,0),"bind");
        check(vkMapMemory(dev,b.mem,0,size,0,&b.mapped),"map");
    }
    std::vector<uint32_t> read(std::string name){
        name="launch/"+name;
        std::unique_ptr<AAsset,decltype(&AAsset_close)> file(
            AAssetManager_open(g.activity->assetManager,name.c_str(),AASSET_MODE_STREAMING),AAsset_close);
        if(!file)throw std::runtime_error("Missing asset "+name);
        auto n=AAsset_getLength(file.get());
        if(n<=0 || n%4 || n>12*1024*1024)throw std::runtime_error("Invalid asset "+name);
        std::vector<uint32_t> out(n/4);
        if(AAsset_read(file.get(),out.data(),n)!=n)throw std::runtime_error("Truncated asset "+name);
        return out;
    }
    enum class Texture {Planet,Telemetry,Banks};
    void upload(Texture source){
        const bool mask=source==Texture::Telemetry,bank=source==Texture::Banks;
        auto bytes=read(mask?"telemetry.r8":bank?"banks.rgba":"planet.rgba");
        const uint32_t levels=mask?6:bank?7:12;
        const uint32_t height=mask?2048:1024;
        auto& image=mask?symbols:bank?bankImage:planet;
        auto& deviceMemory=mask?glyphs:bank?bankMemory:backing;
        auto& imageView=mask?symView:bank?bankView:view;
        VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
        ci.imageType=VK_IMAGE_TYPE_2D; ci.format=mask?VK_FORMAT_R8_UNORM:VK_FORMAT_R8G8B8A8_UNORM;
        ci.extent={2048,height,1};ci.mipLevels=levels;ci.arrayLayers=1;
        ci.samples=VK_SAMPLE_COUNT_1_BIT;
        ci.usage=VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        check(vkCreateImage(dev,&ci,nullptr,&image),"launch atlas");
        VkMemoryRequirements req;
        vkGetImageMemoryRequirements(dev,image,&req);
        allocate(req,VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,deviceMemory);
        check(vkBindImageMemory(dev,image,deviceMemory,0),"image memory");
        VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        vi.image=image;vi.viewType=VK_IMAGE_VIEW_TYPE_2D;vi.format=ci.format;
        vi.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,levels,0,1};
        check(vkCreateImageView(dev,&vi,nullptr,&imageView),"image view");
        VkSamplerCreateInfo si{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
        si.magFilter=si.minFilter=VK_FILTER_LINEAR;si.mipmapMode=VK_SAMPLER_MIPMAP_MODE_LINEAR;
        si.maxLod=levels-1;
        if(!sampler)check(vkCreateSampler(dev,&si,nullptr,&sampler),"sampler");
        VkBufferImageCopy copies[12]{};
        size_t total=0;
        for(uint32_t i=0;i<levels;i++){
            auto& c=copies[i];
            c.bufferOffset=total;
            c.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,i,0,1};
            c.imageExtent={2048u>>i,std::max(1u,height>>i),1};
            total+=c.imageExtent.width*c.imageExtent.height*(mask?1:4);
        }
        if(bytes.size()*4!=total)throw std::runtime_error("Unexpected planet mip size");
        buffer(staging,total,VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
        std::memcpy(staging.mapped,bytes.data(),total);
        VkCommandPoolCreateInfo pc{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
        pc.queueFamilyIndex=g.family;pc.flags=VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;
        check(vkCreateCommandPool(dev,&pc,nullptr,&uploadPool),"pool");
        VkCommandBuffer cmd{};
        VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        ai.commandPool=uploadPool;ai.commandBufferCount=1;
        check(vkAllocateCommandBuffers(dev,&ai,&cmd),"upload command");
        VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        bi.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        check(vkBeginCommandBuffer(cmd,&bi),"upload begin");
        VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        b.srcQueueFamilyIndex=b.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
        b.dstAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;
        b.image=image;b.subresourceRange=vi.subresourceRange;
        b.newLayout=VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,0,0,nullptr,0,nullptr,1,&b);
        vkCmdCopyBufferToImage(cmd,staging.buf,image,b.newLayout,levels,copies);
        b.srcAccessMask=b.dstAccessMask;b.dstAccessMask=VK_ACCESS_SHADER_READ_BIT;
        b.oldLayout=b.newLayout;b.newLayout=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,0,0,nullptr,0,nullptr,1,&b);
        check(vkEndCommandBuffer(cmd),"upload end");
        VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        submit.commandBufferCount=1;submit.pCommandBuffers=&cmd;
        check(vkQueueSubmit(g.queue,1,&submit,VK_NULL_HANDLE),"queue submit");
        check(vkQueueWaitIdle(g.queue),"upload wait");
        vkDestroyCommandPool(dev,uploadPool,nullptr); uploadPool=VK_NULL_HANDLE;
        staging.release(dev);
    }
    static constexpr auto flags=VK_SHADER_STAGE_VERTEX_BIT|VK_SHADER_STAGE_FRAGMENT_BIT;
    void descriptors(){
        VkDescriptorSetLayoutBinding bind[]={
            {0,VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,1,flags,nullptr},
            {1,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1,VK_SHADER_STAGE_FRAGMENT_BIT,nullptr},
            {2,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1,VK_SHADER_STAGE_FRAGMENT_BIT,nullptr},
            {3,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1,VK_SHADER_STAGE_FRAGMENT_BIT,nullptr}};
        VkDescriptorSetLayoutCreateInfo d{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        d.bindingCount=4;d.pBindings=bind;
        check(vkCreateDescriptorSetLayout(dev,&d,nullptr,&descriptor),"set layout");
        VkDescriptorPoolSize size[]={{bind[0].descriptorType,g.count},{bind[1].descriptorType,3*g.count}};
        VkDescriptorPoolCreateInfo p{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
        p.maxSets=g.count;p.poolSizeCount=2;p.pPoolSizes=size;
        check(vkCreateDescriptorPool(dev,&p,nullptr,&pool),"descriptor pool");
        VkPushConstantRange push{flags,0,sizeof(Vec4)};
        VkPipelineLayoutCreateInfo l{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        l.setLayoutCount=1;l.pSetLayouts=&descriptor;l.pushConstantRangeCount=1;l.pPushConstantRanges=&push;
        check(vkCreatePipelineLayout(dev,&l,nullptr,&layout),"pipeline layout");
        for(auto& s:slots){
            buffer(s.clouds,banks::Field::capacity*sizeof(Vertex),VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
            buffer(s.ubo,sizeof(Data),VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT);
            VkDescriptorSetAllocateInfo a{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
            a.descriptorPool=pool; a.descriptorSetCount=1;a.pSetLayouts=&descriptor;
            check(vkAllocateDescriptorSets(dev,&a,&s.set),"descriptor");
            VkDescriptorBufferInfo b{s.ubo.buf,0,sizeof(Data)};
            VkDescriptorImageInfo img{sampler,view,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
            VkDescriptorImageInfo sym{sampler,symView,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
            VkDescriptorImageInfo fog{sampler,bankView,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
            VkWriteDescriptorSet write[4]{};
            for(int i:{0,1,2,3}){
                write[i].sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
                write[i].dstSet=s.set;write[i].dstBinding=i;write[i].descriptorCount=1;
                write[i].descriptorType=bind[i].descriptorType;
            }
            write[0].pBufferInfo=&b;write[1].pImageInfo=&img;write[2].pImageInfo=&sym;write[3].pImageInfo=&fog;
            vkUpdateDescriptorSets(dev,4,write,0,nullptr);
        }
    }
    void build(VkRenderPass pass,unsigned subpass,unsigned type,std::string name){
        VkPipelineShaderStageCreateInfo stages[2]{};
        const bool skyLayer=type==6 || type==7;
        const bool terrain=type==8,bank=type==9;
        try{
            for(int i:{0,1}){
                auto data=read((skyLayer && !i?std::string("sky"):name)+(i?".frag.spv":".vert.spv"));
                VkShaderModuleCreateInfo ci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
                ci.codeSize=data.size()*4;ci.pCode=data.data();
                auto& s=stages[i];s.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
                s.stage=i?VK_SHADER_STAGE_FRAGMENT_BIT:VK_SHADER_STAGE_VERTEX_BIT;s.pName="main";
                check(vkCreateShaderModule(dev,&ci,nullptr,&s.module),"shader");
            }
            VkBool32 raw=g.format!=VK_FORMAT_R8G8B8A8_SRGB && g.format!=VK_FORMAT_B8G8R8A8_SRGB;
            const VkBool32 options[]={raw,type==7};
            VkSpecializationMapEntry flags[]={{0,0,4},{1,4,4}};
            VkSpecializationInfo spec{skyLayer?2u:1u,flags,sizeof(options),options};
            stages[1].pSpecializationInfo=&spec;
            VkVertexInputBindingDescription vb{0,sizeof(Vertex),VK_VERTEX_INPUT_RATE_VERTEX};
            VkVertexInputAttributeDescription attr[]={{0,0,VK_FORMAT_R32G32B32_SFLOAT,0},
                {1,0,VK_FORMAT_R32G32B32_SFLOAT,12},{2,0,VK_FORMAT_R8G8B8A8_UNORM,24}};
            VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
            const bool lining=type==5;
            if(bank)vb.inputRate=VK_VERTEX_INPUT_RATE_INSTANCE;
            if(type==1 || type==3 || type==4 || lining || terrain || bank){
                vi.vertexBindingDescriptionCount=1;vi.pVertexBindingDescriptions=&vb;
                vi.vertexAttributeDescriptionCount=3;vi.pVertexAttributeDescriptions=attr;
            }
            VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
            ia.topology=(type==2 || bank)?VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP:VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
            VkPipelineViewportStateCreateInfo vs{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
            vs.viewportCount=vs.scissorCount=1;
            VkDynamicState modes[]={VK_DYNAMIC_STATE_VIEWPORT,VK_DYNAMIC_STATE_SCISSOR,VK_DYNAMIC_STATE_BLEND_CONSTANTS};
            VkPipelineDynamicStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
            ds.dynamicStateCount=lining?3:2;ds.pDynamicStates=modes;
            VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
            rs.lineWidth=1;
            rs.frontFace=VK_FRONT_FACE_COUNTER_CLOCKWISE;
            if(type==4)rs.cullMode=VK_CULL_MODE_BACK_BIT;
            VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
            ms.rasterizationSamples=VK_SAMPLE_COUNT_1_BIT;
            VkPipelineDepthStencilStateCreateInfo depth{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
            depth.depthTestEnable=!skyLayer;depth.depthWriteEnable=type==1 || type==3 || lining || terrain;depth.depthCompareOp=VK_COMPARE_OP_GREATER_OR_EQUAL;
            VkPipelineColorBlendAttachmentState blend{};
            blend.colorWriteMask=15;
            if(type==2 || type==4 || type==7 || lining || terrain || bank){
                blend.blendEnable=VK_TRUE;
                blend.srcColorBlendFactor=lining?VK_BLEND_FACTOR_CONSTANT_ALPHA:VK_BLEND_FACTOR_SRC_ALPHA;
                blend.dstColorBlendFactor=lining?VK_BLEND_FACTOR_ONE_MINUS_CONSTANT_ALPHA:VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
                blend.dstAlphaBlendFactor=VK_BLEND_FACTOR_ONE;
            }
            VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
            cb.attachmentCount=1;cb.pAttachments=&blend;
            VkGraphicsPipelineCreateInfo ci{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
            ci.layout=layout;ci.renderPass=pass;ci.subpass=subpass;ci.stageCount=2;ci.pStages=stages;
            ci.pVertexInputState=&vi;ci.pInputAssemblyState=&ia;ci.pViewportState=&vs;
            ci.pRasterizationState=&rs;ci.pMultisampleState=&ms;ci.pDepthStencilState=&depth;
            ci.pDynamicState=&ds;ci.pColorBlendState=&cb;
            check(vkCreateGraphicsPipelines(dev,VK_NULL_HANDLE,1,&ci,nullptr,&pipes[type]),name.c_str());
        } catch(...){
            for(auto s:stages)vkDestroyShaderModule(dev,s.module,nullptr);
            throw;
        }
        for(auto s:stages)vkDestroyShaderModule(dev,s.module,nullptr);
    }
    void init(VkRenderPass pass,unsigned subpass){
        auto& v=structure.vertices;
        buffer(mesh,v.size()*sizeof(Vertex),VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
        std::memcpy(mesh.mapped,v.data(),v.size()*sizeof(Vertex));
        std::vector<Vertex>().swap(v);
        // Keep the static chair's baked accessibility in the length of the
        // unit normal. Decode before interpolation, with no additional stream.
        const auto baked=read("seat.ao");
        if(baked.size()*sizeof(uint32_t)!=bridge.chair.count)
            throw std::runtime_error("Rebake seat.ao after chair topology changes");
        const auto* ao=reinterpret_cast<const uint8_t*>(baked.data());
        for(uint32_t i=0;i<bridge.chair.count;++i){
            auto& normal=bridge.vertices[bridge.chair.start+i].normal;
            normal=normal*(.25f+.75f*float(ao[i])/255.f);
        }
        size_t bytes=bridge.vertices.size()*sizeof(Vertex);
        buffer(cabin,bytes,VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
        std::memcpy(cabin.mapped,bridge.vertices.data(),bytes);
        std::vector<Vertex>().swap(bridge.vertices);
        {
            valley::Mesh ground;
            tiles=std::move(ground.tiles);
            size_t nv=ground.vertices.size()*sizeof(Vertex),ni=ground.indices.size()*sizeof(uint32_t);
            buffer(land,nv,VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
            buffer(indexBuffer,ni,VK_BUFFER_USAGE_INDEX_BUFFER_BIT);
            std::memcpy(land.mapped,ground.vertices.data(),nv);
            std::memcpy(indexBuffer.mapped,ground.indices.data(),ni);
        }
        upload(Texture::Planet);upload(Texture::Telemetry);upload(Texture::Banks);
        descriptors();
        build(pass,subpass,0,"sky");
        build(pass,subpass,1,"yard");
        build(pass,subpass,2,"dust");
        build(pass,subpass,3,"cabin");
        build(pass,subpass,4,"glass");
        build(pass,subpass,5,"yard");
        build(pass,subpass,6,"reentry");
        build(pass,subpass,7,"reentry");
        build(pass,subpass,8,"valley");
        build(pass,subpass,9,"banks");
    }
    // Composite both shells after opaque geometry, effects and characters.
    // Depth-tested stereo glass never writes depth or needs a second world pass.
    void overlay(VkCommandBuffer cmd,unsigned index,const GameFrame& f){
        if(!f.cockpit || f.hatch>0 || boarding::physicalCabin(f) || Structure::displayPower(f.eye,f.station)<=0)return;
        vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,layout,0,1,&slots.at(index).set,0,nullptr);
        VkDeviceSize offset=0;
        vkCmdBindVertexBuffers(cmd,0,1,&cabin.buf,&offset);
        vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,pipes[4]);
        Vec4 k{f.station.x,f.station.y,f.station.z,0};
        vkCmdPushConstants(cmd,layout,flags,0,sizeof(k),&k);
        vkCmdDraw(cmd,bridge.panorama.count,1,bridge.panorama.start,0);
        // The room stays fixed around the pilot. Reveal the live stereo
        // world behind the map without a second scene render or camera cut.
        if(f.chapter==Chapter::Tower && f.sensorBlend<.78f){
            float opacity=1-launch_path::curve(0,.78f,f.sensorBlend);
            float blend[4]={0,0,0,opacity};
            vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,pipes[5]);
            vkCmdSetBlendConstants(cmd,blend);
            vkCmdBindVertexBuffers(cmd,0,1,&mesh.buf,&offset);
            const V delta=f.station-Structure::bridgeCenter;
            Vec4 origin{delta.x,delta.y,delta.z,0};
            vkCmdPushConstants(cmd,layout,flags,0,sizeof(origin),&origin);
            vkCmdDraw(cmd,structure.interior.count,1,structure.interior.start,0);
            if(f.sensorBlend<=.17f)return;
            vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,pipes[4]);
            vkCmdBindVertexBuffers(cmd,0,1,&cabin.buf,&offset);
            vkCmdPushConstants(cmd,layout,flags,0,sizeof(k),&k);
        }
        if(f.systems>.02f)vkCmdDraw(cmd,bridge.displays.count,1,bridge.displays.start,0);
    }
    void record(VkCommandBuffer cmd,unsigned index,const GameFrame& f){
        const bool title=f.titleScene || f.menu==Menu::Title;
        const bool training=!title && launch_path::training(f.briefing);
        const bool transfer=!title && launch_path::transfer(f.briefing);
        const bool arriving=!title && (f.chapter==Chapter::Arrival || f.chapter==Chapter::Descent);
        const bool ground=arriving && f.chapter==Chapter::Descent && f.time>=Landing::mapStart;
        bool cosmic=title || f.chapter<=Chapter::Rift || (arriving && !ground) || training || transfer;
        bool tower=!title && (f.chapter==Chapter::Tower || (f.chapter==Chapter::Launch && f.time<launch_path::yardEnd));
        V base=duel::origin;
        V d=f.eye-base;
        if(!cosmic && f.chapter>=Chapter::Climb && (f.chapter==Chapter::Shrine || d.x*d.x+d.y*d.y+d.z*d.z>2200*2200))return;
        auto& s=slots.at(index);
        launch_path::Transfer route(f);
        Data u{};u.set(f,route);std::memcpy(s.ubo.mapped,&u,sizeof(u));
        vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,layout,0,1,&s.set,0,nullptr);
        auto push=[&](V p,float tag){
            Vec4 k{p.x,p.y,p.z,tag};
            vkCmdPushConstants(cmd,layout,flags,0,sizeof(k),&k);
        };
        auto solid=[&](Section a,V p){
            push(p,0);
            vkCmdDraw(cmd,a.count,1,a.start,0);
        };
        auto fx=[&](float tag,int number){
            push({},tag);
            vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,pipes[2]);
            vkCmdDraw(cmd,4,number,0,0);
        };
        if(arriving && (!ground || f.time<Landing::clear)){
            vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,pipes[ground?7:6]);
            vkCmdDraw(cmd,3,1,0,0);
        }
        // Keep only the map's own clouds when flying past the gate.
        const bool landscape=arriving ? u.space.w>=14.f : (!cosmic && f.chapter<Chapter::Climb);
        if(landscape){
            VkDeviceSize offset=0;
            vkCmdBindVertexBuffers(cmd,0,1,&land.buf,&offset);
            vkCmdBindIndexBuffer(cmd,indexBuffer.buf,0,VK_INDEX_TYPE_UINT32);
            vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,pipes[8]);
            // Move the origin, not the mesh scale. At the end of the arc
            // this is exactly the unmodified combat frame.
            V groundOrigin=base;
            if(u.planetZ.w>0){
                groundOrigin.y=f.mech.y-u.flight.x;
                groundOrigin.z=f.mech.z-u.planetY.w;
            }
            valley::Patch patch{groundOrigin,{-u.globe.x,-u.globe.y,-u.globe.z},
                                u.planetX.w,u.planetY.w,u.flight.x,u.planetZ.w};
            push(groundOrigin,0);
            uint32_t count=0,first=0;
            for(const auto& tile:tiles){
                if(f.chapter>=Chapter::Egress && tile.lo.z<-700)continue;
                if(patch.bend<=0 && tile.lo.z>d.z+26500)break;
                if(!patch.inView(f,tile.lo,tile.hi))continue;
                if(count && first+count!=tile.first){
                    vkCmdDrawIndexed(cmd,count,1,first,0,0);
                    count=0;
                }
                if(!count)first=tile.first;
                count+=tile.count;
            }
            if(count)vkCmdDrawIndexed(cmd,count,1,first,0,0);
            // Wind is continuous through braking and combat.
            float wind=arriving || f.chapter==Chapter::Impact ?
                       u.space.w-launch_path::Approach::touchdownTime :
                       f.chapter==Chapter::Battle ? f.duelTime-duel::contact :
                       duel::duration-duel::contact+std::min(3.f,f.chapter==Chapter::Victory?f.time:3.f);
            unsigned cells=clouds.prepare(f,patch,wind,static_cast<Vertex*>(s.clouds.mapped));
            if(cells){
                vkCmdBindVertexBuffers(cmd,0,1,&s.clouds.buf,&offset);
                vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,pipes[9]);
                push(groundOrigin,wind);
                vkCmdDraw(cmd,4,cells,0,0);
            }
        }
        const bool entering=(f.hatch>0 || boarding::physicalCabin(f)) && !title && !training;
        if(f.cockpit || entering){
            const V center{u.room.x,u.room.y,u.room.z};
            VkDeviceSize offset=0;
            vkCmdBindVertexBuffers(cmd,0,1,&cabin.buf,&offset);
            vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,pipes[3]);
            auto section=[&](Section a,float kind){
                push(center,kind);
                vkCmdDraw(cmd,a.count,1,a.start,0);
            };
            section(bridge.foundation,0);section(bridge.chair,1);
            if(u.room.w>0 && (entering || tower || training || f.systems>.46f))section(bridge.chart,2);
        }
        if(tower || (!cosmic && !ground) || training || transfer || u.channel.x>0){
            VkDeviceSize offset=0;
            vkCmdBindVertexBuffers(cmd,0,1,&mesh.buf,&offset);
            vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,pipes[1]);
        }
        if(u.channel.x>0){
            auto ring=[&](float z){
                V center{u.mouth.x,u.mouth.y,z};
                push(center,2);vkCmdDraw(cmd,structure.gateHull.count,1,structure.gateHull.start,0);
                push(center,3);vkCmdDraw(cmd,structure.gateRotor.count,1,structure.gateRotor.start,0);
            };
            ring(u.mouth.z);
            if(u.mouth.w>8)ring(u.mouth.z-u.channel.y);
        }
        if(transfer || (!title && launch_path::departing(f))){
            // Local lateral offsets keep both pairs of doors on the yawing hull.
            auto shuttle=[&](Section a,float x){
                push({x,0,0},1);
                vkCmdDraw(cmd,a.count,1,a.start,0);
            };
            shuttle(structure.hull,0);
            shuttle(structure.tailL,-route.tail*.83f);
            shuttle(structure.tailR, route.tail*.83f);
            shuttle(structure.noseL,-route.nose*.82f);
            shuttle(structure.noseR, route.nose*.82f);
            if(route.city){
                solid(structure.train,{-88+16*route.clock,0,0});
                solid(structure.city,{});
            }
        }
        if(tower && !(transfer && route.city)){
            float clear=clearPad(f);
            float retract=std::max(launch_path::curve(0,.32f,clear),
                f.chapter==Chapter::Launch?launch_path::curve(0,1.36f,f.time):0.f);
            V car=launch_path::car(f);
            car.y*=1-clear;
            if(route.gate>0){
                solid(structure.lift,car);
                solid(structure.gate,car+V{0,-1.21f*route.gate,0});
            }else{
                // The gate follows the deck in the same draw during boarding.
                solid({structure.lift.start,structure.lift.count+structure.gate.count},car);
            }
            solid(structure.bridge,{0,0,14*retract});
            float rail=59*launch_path::curve(.32f,1,clear);
            solid(structure.left,{-17*retract,0,rail});
            solid(structure.right,{17*retract,0,rail});
            solid(structure.towers,{0,0,rail});
            solid(structure.station,{});
        }
        if(entering){
            // Negative tags identify only the lining. -1 also turns it for egress.
            push(f.mech,tower?-.25f:-1.f);
            vkCmdDraw(cmd,structure.interior.count,1,structure.interior.start,0);
        }
        if(arriving)return;
        if(cosmic){
            vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,pipes[0]);
            vkCmdDraw(cmd,3,1,0,0);
            if(u.light.y>0)fx(0,64);
            if(u.channel.x>0 && u.mouth.w<GateFlight::jump){
                fx(4,32);
                fx(5,664);
            }
            if(f.briefing==Briefing::Demo && u.mech.w>=0 && u.mech.w<2.62f)fx(1,96);
            if(f.briefing==Briefing::Demo && u.footDust[0][3]>0)fx(3,3*16);
            if(u.space.z>0)fx(2,460);
        }
    }
};
Launch::Launch(const XrGpu& g,VkRenderPass pass,unsigned subpass):system(std::make_unique<System>(g)){
    system->init(pass,subpass);
}
Launch::~Launch()=default;
void Launch::overlay(VkCommandBuffer cmd,unsigned slot,const GameFrame& frame){system->overlay(cmd,slot,frame);}
void Launch::draw(VkCommandBuffer cmd,unsigned index,const GameFrame& frame){
    system->record(cmd,index,frame);
}
