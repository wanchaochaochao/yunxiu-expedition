#include <sys/mman.h>
#include <fcntl.h>
#include <unistd.h>
#include <map>
#include <numeric>
#include "bridge.hpp"
#include "camera.hpp"
#include "peripheral.hpp"
#include "texture.hpp"
#include "skyfx.hpp"
#include "daylight.hpp"
#include "temple_bounds.hpp"
#include <android/log.h>
#include <zlib.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <functional>
#include <memory>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>
#define LOG(...) __android_log_print(ANDROID_LOG_INFO,"YunxiuVK",__VA_ARGS__)
#ifndef YX_OFFSCREEN
#include "game/install.hpp"
#include "game/expedition.hpp"
#include "qa_intro.hpp"
#include "game/audio.hpp"
#include "titans/titans.hpp"
#include "launch/launch.hpp"
#include "ui/panel.hpp"
#endif
#define CHECK(call) do { VkResult r_=(call); if(r_!=VK_SUCCESS) throw std::runtime_error(std::string(#call)+" returned "+std::to_string(r_)); } while(0)
namespace {
using namespace std;
using Clock=chrono::steady_clock;
double elapsed(Clock::time_point start) {return chrono::duration<double,milli>(Clock::now()-start).count();}
struct Data {
    ifstream f;
    explicit Data(const string& file): f(file,ios::binary) {
        if(!f) throw runtime_error("Missing "+file);
        f.exceptions(ios::failbit|ios::badbit);
    }
    void read(void* dst,size_t n){ f.read((char*)dst,n); }
    template <class T> void array(vector<T>& a,size_t count){a.resize(count); read(a.data(),count*sizeof(T));}
};
struct Mat {float base[4],emit[4];uint32_t tex,mode,both,unlit;};
struct Model {float m[3][4]={{1,0,0,0},{0,1,0,0},{0,0,1,0}};};
struct Draw { Model model; Mat mat; std::array<uint32_t,4> params{}; };
struct Range {uint32_t start,count;};
struct Prim {uint32_t vertex,mat,first,copies;V3 center;float radius;Range lod[4];};
static_assert(sizeof(Prim)==64 && sizeof(Draw)==112);
struct Buffer {VkBuffer handle{}; void* ptr{};};
struct Part {V3 center; float radius; uint32_t prim,instance; uint8_t previous=255; bool mirrored=false; uint8_t peripheralPrevious=255;};
struct Mesh {
    Buffer vertices,indices;
    uint32_t vertexCount=0;
    vector<Prim> prim;
    vector<Model> models;
    vector<Mat> mats;
    vector<Part> parts;
};
#include "occlusion.hpp"
#include "clusters.hpp"
#include "grove.hpp"
#include "birds.hpp"
#include "water.hpp"
struct Item {uint32_t key,prim,level,model; float depth; bool broad=false;};
struct Slot {
    VkCommandBuffer cmd{}; VkFramebuffer fb{}; VkFence fence{};
    VkFramebuffer runtimeFb{};
    VkImageView msColor{},msDepth{},visibility{};
#ifdef YX_OFFSCREEN
    unsigned tileSeq=0,tileMode=0;
    VkDeviceMemory lazyDepth{},lazyColor{};
#endif
    bool measuredRuntime=false;
    Buffer draws,commands,uniform,casts;
    VkDescriptorSet lights{};
    VkQueryPool timer{}; bool measured=false, read=false;
};
float dist(V3 a,V3 b){float x=a.x-b.x,y=a.y-b.y,z=a.z-b.z;return sqrtf(x*x+y*y+z*z);}
struct Track {
    float roll;
    vector<V3> angles;
    void read(Data& d,uint32_t n){
        d.read(&roll,4);angles.resize(n);
        for(auto& v:angles)d.read(&v,8);
    }
    Model at(V3 eye,float phase) const {
        float t=phase*(angles.size()-1);
        unsigned k=min(unsigned(t),unsigned(angles.size()-2));
        float a=-(angles[k].x+(angles[k+1].x-angles[k].x)*(t-k));
        float e=angles[k].y+(angles[k+1].y-angles[k].y)*(t-k);
        float ca=cosf(a),sa=sinf(a),ce=cosf(e),se=sinf(e),cr=cosf(roll),sr=sinf(roll);
        return {{{ca*cr+sa*se*sr,-ca*sr+sa*se*cr,sa*ce,eye.x},
                 {ce*sr,ce*cr,-se,eye.y},
                 {-sa*cr+ca*se*sr,sa*sr+ca*se*cr,ca*ce,eye.z}}};
    }
};
}
struct Scene {
#ifndef YX_OFFSCREEN
    unique_ptr<expedition::Game> game;
    unique_ptr<Titans> actors;
    unique_ptr<Launch> launch;
    unique_ptr<ExpeditionSound> sound;
    IntroQa intro;
    yxui::Panel ui;
#endif
    XrGpu g;
    VkDevice dev;
    VkPhysicalDeviceMemoryProperties mem{};
    VkPhysicalDeviceProperties props{};
    string dir;
    vector<function<void()>> cleanup, assets;
    VkRenderPass pass{};
    VkCommandPool pool{};
    VkPipelineLayout layout{};
    VkPipeline pipelines[20]{}, outdoor[20]{}, depthPipes[2]{};
    struct Batch {uint32_t key,first,end;};
    vector<Batch> groups,depthGroups;
    bool depthPass=false,farLighting=false;
    unsigned depthTris=0;
    vector<unsigned> nearTiles;
    struct DepthCandidate {unsigned index,side,tris;bool primary,selected;};
    vector<DepthCandidate> candidates;
    vector<uint32_t> materialKey;
    // Index by original opaque pipeline family and texture set. Mirrored
    // instances may share the two-sided key with non-mirrored geometry.
    array<uint8_t,1024> dielectric{},coated{};
    bool needsSpecial[4]{};
    vector<Slot> slots;
    Mesh world,sky;
    uint32_t worldIndexCount=0;
    ClusterTable clusters;
    StereoCover cover;
    CraneFlight birds;
    SkyFx skyFx;
    Textures textures;
    vector<Item> list;
    Track tracks[2];
    float period=102;
    int slices[64]{};
    Camera camera;
    int capture=0,mode=0,cycle=0;
    unsigned frames=0,triangles=0,batches=0,timerBits=0;
    Buffer readback;
    unsigned snapshotLayers=1;
    thread loader;
    atomic<int> state{0};
    string failure;
    VkFence uploadFence{};
    bool uploading=false,active=false;
    XrTime start=0,lastLog=0;
    double gpuTotal=0,gpuMax=0;
    int gpuN=0;
    bool landingPass=false;
    float detail=.68f,filteredMs=10;
    VkExtent2D extent{};
    unsigned budgetCount=0;
    vector<float> timings;
#ifdef YX_OFFSCREEN
    // Optional ABBA timing within one warm session. Only the standalone
    // benchmark can bypass the optimizations, never an OpenXR frame.
    const bool comparePasses=getenv("YX_COMPARE_PASSES") && !strcmp(getenv("YX_COMPARE_PASSES"),"1");
    #include "test/tiles.inl"
    unsigned phase=0;
    bool reference=false;
    // Isolate actual cache rebuilds. A stationary head turn normally reuses
    // the shadow map and cannot measure a change to the caster list.
    const bool benchShadow=getenv("YX_MEASURE_SHADOW") && !strcmp(getenv("YX_MEASURE_SHADOW"),"1");
    vector<double> shadowTimes;
    void readShadowStamp(const Slot& slot,uint64_t start){
        if(!benchShadow || !sample)return;
        uint64_t t=0;
        CHECK(vkGetQueryPoolResults(dev,slot.timer,2,1,sizeof(t),&t,8,VK_QUERY_RESULT_64_BIT));
        shadowTimes.push_back(((t-start)&(~0ull>>(64-timerBits)))*props.limits.timestampPeriod*1.e-6);
    }
    uint32_t timerCount()const{return stamps?7u:benchShadow?3u:2u;}
#else
    static constexpr uint32_t timerCount(){return 2u;}
#endif
    bool sample=false;
    uint64_t sampleTriangles=0,sampleParts=0,sampleBoxes=0;
    double sampleCollect=0;
    unsigned sampleOccFrames=0;
    // The completed slot is already fenced. No synchronous query or frame wait.
    // Ignore first-use pipeline warmup. Reduce detail faster than we restore it.
    void adapt(float ms){
#ifdef YX_OFFSCREEN
        if(getenv("YX_GROVE_FIXED"))return;
#endif
        if(mode==2 || camera.full || frames<12 || !(ms>0 && ms<100))return;
        filteredMs+=.16f*(ms-filteredMs);
        if(++budgetCount%8)return;
        if(filteredMs>10.f)detail=max(.30f,detail*.90f);
        else if(filteredMs<7.6f)detail=min(.93f,detail+.025f);
    }
    const Clock::time_point created=Clock::now();
    Scene(const XrGpu& gpu):g(gpu),dev(g.device){
        // The debug installer writes via run-as directly to getFilesDir().
        // The standalone benchmark passes its own directory as externalDataPath.
        const char *root=g.activity->internalDataPath?g.activity->internalDataPath:g.activity->externalDataPath;
        if(!root)throw runtime_error("No app files directory");
        dir=string(root)+"/";
        vkGetPhysicalDeviceMemoryProperties(g.physical,&mem);
        vkGetPhysicalDeviceProperties(g.physical,&props);
        uint32_t n=0; vkGetPhysicalDeviceQueueFamilyProperties(g.physical,&n,nullptr);
        vector<VkQueueFamilyProperties> q(n);
        vkGetPhysicalDeviceQueueFamilyProperties(g.physical,&n,q.data());timerBits=q.at(g.family).timestampValidBits;
        if(!g.play){ifstream opts(dir+"options.txt");opts>>camera.pose>>capture>>mode>>cycle;}
        if(g.qaStairs && !g.canCopy){LOG("Stair capture unavailable");g.qaStairs=false;}
        if(g.qaStairs){snapshotLayers=2;capture=20;}
        if(g.qaIntro==4){
            if(!g.canCopy)LOG("qaStereo skipped, no transfer support");
            snapshotLayers=2;
        }
        if(g.introSnapshots() && !g.canCopy)LOG("qaIntro transfer unavailable, running without snapshots");
        camera.full=(mode==1);
#ifdef YX_OFFSCREEN
        if(tileCheck){
            if(probes.empty() || probes.front()!='0' || !g.canCopy || capture || getenv("YX_SEQUENCE"))
                throw runtime_error("Invalid tile validation configuration");
            snapshotLayers=2;capture=INT32_MAX;
        }
        if(auto* fixed=getenv("YX_GROVE_FIXED"))detail=clamp(float(atof(fixed)),.30f,1.f);
        if((!probes.empty() && (g.grove!=2 || benchShadow || comparePasses ||
                probes.find_first_not_of("0123456789abcd")!=string::npos)) || (stamps && probes.empty()))
            throw runtime_error("Tile probes require Grove 2 and exclusive timing");
#endif
        LOG("device=%s dir=%s eye=%ux%u pose=%d mode=%d capture=%d timestamp=%u",props.deviceName,dir.c_str(),g.width,g.height,camera.pose,mode,capture,timerBits);
    }
    ~Scene(){
        if(loader.joinable())loader.join();
        vkDeviceWaitIdle(dev);
#ifndef YX_OFFSCREEN
        sound.reset();ui.destroy();actors.reset();launch.reset();
#endif
        for(auto it=assets.rbegin();it!=assets.rend();++it)(*it)();
        skyFx.destroy();
        textures.destroy();
        for(auto it=cleanup.rbegin();it!=cleanup.rend();++it)(*it)();
    }
    uint32_t type(uint32_t mask,VkMemoryPropertyFlags flags) const{
        for(unsigned i=0;i<mem.memoryTypeCount;i++)
            if((mask&(1u<<i)) && (mem.memoryTypes[i].propertyFlags&flags)==flags)return i;
        throw runtime_error("No compatible Vulkan memory type");
    }
    Buffer buffer(size_t bytes,VkBufferUsageFlags usage,Data* initial=nullptr){
        VkBufferCreateInfo ci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        ci.size=bytes;ci.usage=usage;
        VkBuffer b{};CHECK(vkCreateBuffer(dev,&ci,nullptr,&b));
        VkMemoryRequirements req;vkGetBufferMemoryRequirements(dev,b,&req);
        VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        ai.allocationSize=req.size;
        ai.memoryTypeIndex=type(req.memoryTypeBits,VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        VkDeviceMemory m{};CHECK(vkAllocateMemory(dev,&ai,nullptr,&m));
        assets.emplace_back([=]{
            if(!initial)vkUnmapMemory(dev,m);
            vkDestroyBuffer(dev,b,nullptr); vkFreeMemory(dev,m,nullptr);
        });
        CHECK(vkBindBufferMemory(dev,b,m,0));
        void* p;CHECK(vkMapMemory(dev,m,0,bytes,0,&p));
        if(initial){initial->read(p,bytes);vkUnmapMemory(dev,m); p=nullptr;}
        return {b,p};
    }
    void loadMesh(Mesh& dst,const char* file){
        Data input(dir+file);
        uint32_t h[6]; input.read(h,sizeof(h));
        if(memcmp(h,"YVR1",4)||h[1]>50000000||h[2]>200000000||h[3]>200000||h[4]>200000||h[5]>50000)
            throw runtime_error("Invalid map header");
        dst.vertexCount=h[1];
        if(&dst==&world)worldIndexCount=h[2];
        const auto pull=g.grove==2 && &dst==&world?VK_BUFFER_USAGE_STORAGE_BUFFER_BIT:0;
        dst.vertices=buffer(24ull*h[1],VK_BUFFER_USAGE_VERTEX_BUFFER_BIT|pull,&input);
        dst.indices=buffer(4ull*h[2],VK_BUFFER_USAGE_INDEX_BUFFER_BIT|pull,&input);
        input.array(dst.prim,h[3]);input.array(dst.models,h[4]);input.array(dst.mats,h[5]);
        for(unsigned i=0;i<h[3];++i){
            auto& p=dst.prim[i];
            const auto& mat=dst.mats.at(p.mat);
            if(mat.mode>2||mat.tex>=512||p.vertex>=h[1]||p.first>h[4]||p.copies>h[4]-p.first)
                throw runtime_error("Invalid primitive");
            for(auto l:p.lod)if(l.start>h[2]||l.count>h[2]-l.start)throw runtime_error("Index range");
            for(unsigned j=p.first;j<p.first+p.copies;j++){
                auto& m=dst.models[j].m;
                auto axis=[&](int k){return p.center.x*m[k][0]+p.center.y*m[k][1]+p.center.z*m[k][2]+m[k][3];};
                float s=0;
                for(int k=0;k<3;k++)s=max(s,m[0][k]*m[0][k]+m[1][k]*m[1][k]+m[2][k]*m[2][k]);
                float det=m[0][0]*(m[1][1]*m[2][2]-m[1][2]*m[2][1])
                    +m[0][1]*(m[1][2]*m[2][0]-m[1][0]*m[2][2])
                    +m[0][2]*(m[1][0]*m[2][1]-m[1][1]*m[2][0]);
                dst.parts.push_back({{axis(0),axis(1),axis(2)},p.radius*sqrtf(s),i,j,255,det<0});
            }
        }
        if(&dst==&world && g.occlusion){
            bool ok=cover.read(dir+"occluders.bin",dst);
            LOG("occlusion loaded=%d count=%zu",int(ok),cover.faces.size());
#ifdef YX_OFFSCREEN
            printf("occlusion loaded=%d count=%zu\n",int(ok),cover.faces.size());
#endif
        }
        if(&dst==&world && g.clusters){
            bool ok=clusters.read(dir+"clusters.bin",dst,h);
            LOG("clusters loaded=%d count=%zu",int(ok),clusters.boxes.size());
#ifdef YX_OFFSCREEN
            printf("clusters loaded=%d count=%zu\n",int(ok),clusters.boxes.size());
#endif
        }
        LOG("load %s vertices=%u primitives=%u placed=%zu elapsed=%.0fms",file,h[1],h[3],dst.parts.size(),elapsed(created));
    }
    VkImageView view(VkImage image,VkFormat fmt,VkImageAspectFlags aspect){
        VkImageViewCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        ci.viewType=VK_IMAGE_VIEW_TYPE_2D_ARRAY;ci.format=fmt;ci.image=image;
        ci.subresourceRange={aspect,0,1,0,2};
        VkImageView v{};CHECK(vkCreateImageView(dev,&ci,nullptr,&v));
        cleanup.emplace_back([=]{vkDestroyImageView(dev,v,nullptr);});return v;
    }
    #include "transient_depth.inl"
    VkSampleCountFlagBits sceneSamples=VK_SAMPLE_COUNT_1_BIT;
    #include "msaa.inl"
    #include "edge.inl"
    #include "rate.inl"
    void init(){
        slots.resize(g.count);
        prepareMsaa();
        makeMultiviewPass();
        VkCommandPoolCreateInfo pi{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
        pi.flags=VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;pi.queueFamilyIndex=g.family;
        CHECK(vkCreateCommandPool(dev,&pi,nullptr,&pool));
        cleanup.emplace_back([this]{vkDestroyCommandPool(dev,pool,nullptr);});
        VkFenceCreateInfo fi{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
        CHECK(vkCreateFence(dev,&fi,nullptr,&uploadFence));
        cleanup.emplace_back([this]{vkDestroyFence(dev,uploadFence,nullptr);});
        runtimeReady=compatibleRuntimeDensity();
        for(unsigned i=0;i<g.count;i++){
            auto& s=slots[i];
            VkImageView target=view(g.images[i],g.format,VK_IMAGE_ASPECT_COLOR_BIT);
            const bool resolve=sceneSamples!=VK_SAMPLE_COUNT_1_BIT;
            const unsigned densityIndex=(resolve||g.grove==2)?3:2;
            VkImageView a[4]={resolve?s.msColor:target,resolve?s.msDepth:depth(i),target,{}};
            if(g.grove==2)a[2]=s.visibility=depth(i,true);
            a[densityIndex]=rateView;
            VkFramebufferCreateInfo ci{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
            ci.renderPass=pass;ci.attachmentCount=densityIndex+unsigned(g.useRate);ci.pAttachments=a;ci.width=g.width;ci.height=g.height;ci.layers=1;
            CHECK(vkCreateFramebuffer(dev,&ci,nullptr,&s.fb));
            cleanup.emplace_back([this,&s]{vkDestroyFramebuffer(dev,s.fb,nullptr);});
            if(runtimeReady){
                // Only the density attachment differs. OpenXR retains ownership
                // of the image and updates it before vkCmdBeginRenderPass.
                // On any optional binding failure all slots stay on fixed FDM.
                try {
                    a[densityIndex]=view(g.runtimeDensity[i],VK_FORMAT_R8G8_UNORM,VK_IMAGE_ASPECT_COLOR_BIT);
                    CHECK(vkCreateFramebuffer(dev,&ci,nullptr,&s.runtimeFb));
                    cleanup.emplace_back([this,fb=s.runtimeFb]{vkDestroyFramebuffer(dev,fb,nullptr);});
                } catch(const runtime_error& e) {
                    LOG("OpenXR density binding failed slot=%u %s, keeping fixed FDM",i,e.what());
                    runtimeReady=false;
                }
            }
            VkCommandBufferAllocateInfo ca{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
            ca.commandPool=pool;ca.commandBufferCount=1;
            CHECK(vkAllocateCommandBuffers(dev,&ca,&s.cmd));
            fi.flags=VK_FENCE_CREATE_SIGNALED_BIT;
            CHECK(vkCreateFence(dev,&fi,nullptr,&s.fence));
            cleanup.emplace_back([this,&s]{vkDestroyFence(dev,s.fence,nullptr);});
            if(timerBits){
                VkQueryPoolCreateInfo qi{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
                qi.queryType=VK_QUERY_TYPE_TIMESTAMP;qi.queryCount=timerCount();
                CHECK(vkCreateQueryPool(dev,&qi,nullptr,&s.timer));
                cleanup.emplace_back([this,&s]{vkDestroyQueryPool(dev,s.timer,nullptr);});
            }
        }
        if(g.runtimeDensity)
            LOG("OpenXR density ready=%d slots=%u size=%ux%u",runtimeReady,g.count,g.densityWidth,g.densityHeight);
#ifndef YX_OFFSCREEN
        if(g.edgeAA)installExpedition(g.activity->assetManager,dir,true);
        if(g.play){
            const unsigned sub=g.grove==2?1u:0u;
            // A/B capture runs must never replace the player's checkpoint.
            game=make_unique<expedition::Game>(g.qaStairs || g.qaIntro ? string{} : dir);
            ui.init(g,pass,sub,sceneSamples);
            launch=make_unique<Launch>(g,pass,sub);
            actors=make_unique<Titans>(g,pass,sub);
            sound=make_unique<ExpeditionSound>(g.activity->assetManager);
        }
#endif
        prepareEdge();
        loader=thread([this]{
            try {
#ifndef YX_OFFSCREEN
                installExpedition(g.activity->assetManager,dir);
#endif
                load();state.store(1);
            }
            catch(const exception& e){failure=e.what();state.store(-1);}
        });
    }
    VkShaderModule module(const char* file){
        Data f(dir+file);f.f.seekg(0,ios::end);size_t len=f.f.tellg();f.f.seekg(0);
        if(len>2000000||len%4)throw runtime_error("Invalid SPIR-V");
        vector<uint32_t> code;f.array(code,len/4);
        VkShaderModuleCreateInfo ci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
        ci.pCode=code.data();ci.codeSize=len;
        VkShaderModule result;CHECK(vkCreateShaderModule(dev,&ci,nullptr,&result));
        assets.emplace_back([=]{vkDestroyShaderModule(dev,result,nullptr);});return result;
    }
    #include "sun.inl"
    #include "grove.inl"
    void makePipelines(){
        createSun();
        createGrove();
        VkPushConstantRange range{VK_SHADER_STAGE_VERTEX_BIT,0,sizeof(camera.vp)};
        VkPipelineLayoutCreateInfo pl{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        VkDescriptorSetLayout layouts[]={textures.layout,lightLayout};
        pl.setLayoutCount=2;pl.pSetLayouts=layouts;pl.pushConstantRangeCount=1;pl.pPushConstantRanges=&range;
        CHECK(vkCreatePipelineLayout(dev,&pl,nullptr,&layout));
        assets.emplace_back([this]{vkDestroyPipelineLayout(dev,layout,nullptr);});
        VkPipelineShaderStageCreateInfo sh[2]{};
        for(int i=0;i<2;i++){
            sh[i].sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
            sh[i].stage=i?VK_SHADER_STAGE_FRAGMENT_BIT:VK_SHADER_STAGE_VERTEX_BIT;
            sh[i].module=module(i?"map.frag.spv":"map.vert.spv");sh[i].pName="main";
        }
        uint32_t flags[4]={0,g.format!=VK_FORMAT_R8G8B8A8_SRGB && g.format!=VK_FORMAT_B8G8R8A8_SRGB};
        VkSpecializationMapEntry entries[4]={{0,0,4},{1,4,4},{2,8,4},{3,12,4}};
        VkSpecializationInfo spec{4,entries,sizeof(flags),flags};sh[1].pSpecializationInfo=&spec;
        VkVertexInputBindingDescription bindings[2]={{0,24,VK_VERTEX_INPUT_RATE_VERTEX},{1,sizeof(Draw),VK_VERTEX_INPUT_RATE_INSTANCE}};
        VkVertexInputAttributeDescription a[11]={{0,0,VK_FORMAT_R32G32B32_SFLOAT,0},{1,0,VK_FORMAT_R8G8B8A8_SNORM,12},
            {2,0,VK_FORMAT_R16G16_SFLOAT,16},{3,0,VK_FORMAT_R8G8B8A8_UNORM,20}};
        for(unsigned j=0;j<6;j++)a[j+4]={j+4,1,j==5?VK_FORMAT_R32G32B32A32_UINT:VK_FORMAT_R32G32B32A32_SFLOAT,16*j};
        a[10]={10,1,VK_FORMAT_R32G32B32A32_UINT,96};
        VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
        vi.vertexBindingDescriptionCount=2;vi.pVertexBindingDescriptions=bindings;vi.vertexAttributeDescriptionCount=11;vi.pVertexAttributeDescriptions=a;
        VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
        ia.topology=VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
        VkViewport viewport{0,0,float(g.width),float(g.height),0,1};
        VkRect2D rect{{0,0},{g.width,g.height}};
        VkPipelineViewportStateCreateInfo vs{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
        vs.viewportCount=1;vs.pViewports=&viewport;vs.scissorCount=1;vs.pScissors=&rect;
        VkDynamicState modes[2]={VK_DYNAMIC_STATE_VIEWPORT,VK_DYNAMIC_STATE_SCISSOR};
        VkPipelineDynamicStateCreateInfo dynamic{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
        dynamic.dynamicStateCount=2;dynamic.pDynamicStates=modes;
        VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
        rs.lineWidth=1;rs.frontFace=VK_FRONT_FACE_COUNTER_CLOCKWISE;
        VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
        ms.rasterizationSamples=sceneSamples;
        VkPipelineDepthStencilStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
        ds.depthTestEnable=1;ds.depthCompareOp=VK_COMPARE_OP_GREATER_OR_EQUAL;
        VkPipelineColorBlendAttachmentState att{};att.colorWriteMask=15;
        att.srcColorBlendFactor=VK_BLEND_FACTOR_SRC_ALPHA;att.dstColorBlendFactor=VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        att.srcAlphaBlendFactor=VK_BLEND_FACTOR_ONE;att.dstAlphaBlendFactor=VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
        cb.attachmentCount=1;cb.pAttachments=&att;
        VkGraphicsPipelineCreateInfo ci{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
        ci.pDynamicState=&dynamic;ci.layout=layout;ci.renderPass=pass;ci.stageCount=2;ci.pStages=sh;
        ci.pVertexInputState=&vi;ci.pInputAssemblyState=&ia;ci.pViewportState=&vs;ci.pRasterizationState=&rs;
        ci.pMultisampleState=&ms;ci.pDepthStencilState=&ds;ci.pColorBlendState=&cb;
        if(g.grove==2){
            makeVisibilityPipelines(ci);
            ci.subpass=1;
        }
        // Same depth, blending and cull settings independent of shading cost.
        // Masked/transparent materials can always use the general shader.
        auto make=[&](unsigned i,unsigned state,unsigned materialClass){
            flags[3]=0;
            flags[0]=state/2==1;flags[2]=materialClass;
            ds.depthWriteEnable=state<4;att.blendEnable=state>=4;
            rs.cullMode=state%2?VK_CULL_MODE_NONE:VK_CULL_MODE_BACK_BIT;
            CHECK(vkCreateGraphicsPipelines(dev,VK_NULL_HANDLE,1,&ci,nullptr,&pipelines[i]));
            assets.emplace_back([this,i]{vkDestroyPipeline(dev,pipelines[i],nullptr);});
            if(materialClass!=3 && state/2!=1){
                flags[3]=1;
                CHECK(vkCreateGraphicsPipelines(dev,VK_NULL_HANDLE,1,&ci,nullptr,&outdoor[i]));
                assets.emplace_back([this,i]{vkDestroyPipeline(dev,outdoor[i],nullptr);});
            }
        };
        for(unsigned i=0;i<6;i++)make(i,i,0);
        make(7,1,3);  // opaque sky, moon and Mars
        for(unsigned side=0;side<2;++side){
            make(8+side,side,1);  // simple opaque
            make(10+side,side,2); // normal, optional roughness/metal
            make(12+side,4+side,3); // unlit transparent
            make(14+side,2+side,1); // base-only alpha cutouts, still discard before depth writes
        }
        for(unsigned i=0;i<4;++i)if(needsSpecial[i])make(16+i,i&1,4+i/2);
        // Pre-fill only selected opaque ranges in the same multiview pass.
        // Share the exact vertex transform, depth compare, cull and draw buffers.
        ci.stageCount=1;att.colorWriteMask=0;att.blendEnable=false;ds.depthWriteEnable=true;
        for(unsigned side=0;side<2;side++){
            rs.cullMode=side?VK_CULL_MODE_NONE:VK_CULL_MODE_BACK_BIT;
            CHECK(vkCreateGraphicsPipelines(dev,VK_NULL_HANDLE,1,&ci,nullptr,&depthPipes[side]));
            assets.emplace_back([this,side]{vkDestroyPipeline(dev,depthPipes[side],nullptr);});
        }
        ci.stageCount=2;att.colorWriteMask=15;att.blendEnable=true;ds.depthWriteEnable=false;
        const auto& cloud=sky.mats.at(3);
        if(g.fastClouds && cloud.tex==403 && cloud.mode==2 && !(cloud.both&1u) && cloud.unlit==1 &&
           ifstream(dir+"cloud.frag.spv").good()){
            sh[1].module=module("cloud.frag.spv");
            spec.mapEntryCount=1;spec.pMapEntries=entries+1;
            rs.cullMode=VK_CULL_MODE_BACK_BIT;
            CHECK(vkCreateGraphicsPipelines(dev,VK_NULL_HANDLE,1,&ci,nullptr,&pipelines[6]));
            assets.emplace_back([this]{vkDestroyPipeline(dev,pipelines[6],nullptr);});
            LOG("cloud pipeline=early");
#ifdef YX_OFFSCREEN
            printf("cloud pipeline=early\n");
#endif
        }
        // One mono depth-only pass per shadow region. Only cutouts need a fragment shader.
        ms.rasterizationSamples=VK_SAMPLE_COUNT_1_BIT;
        sh[0].module=module("shadow.vert.spv");sh[1].module=module("shadow.frag.spv");
        sh[1].pSpecializationInfo=nullptr;
        cb.attachmentCount=0;cb.pAttachments=nullptr;ci.renderPass=sunPass;ci.subpass=0;ci.pNext=nullptr;
        ds.depthWriteEnable=true;ds.depthCompareOp=VK_COMPARE_OP_LESS;
        rs.cullMode=VK_CULL_MODE_NONE;rs.depthBiasEnable=true;
        rs.depthBiasConstantFactor=1.25f;rs.depthBiasSlopeFactor=1.45f;
        for(unsigned i=0;i<2;i++){
            ci.stageCount=1+i;
            CHECK(vkCreateGraphicsPipelines(dev,VK_NULL_HANDLE,1,&ci,nullptr,&casterPipes[i]));
            assets.emplace_back([this,i]{vkDestroyPipeline(dev,casterPipes[i],nullptr);});
        }
    }
    void load(){
        loadMesh(world,"world.bin");loadMesh(sky,"sky.bin");
        birds.bind(world);
        // Check the exact source table first. Water tags are runtime-only.
        uint32_t materialCrc=crc32(0,reinterpret_cast<const Bytef*>(world.mats.data()),world.mats.size()*sizeof(Mat));
        if(!applyWater(world.mats))throw runtime_error("Incompatible water tags");
        LOG("animated cranes=%zu",size_t(birds.size()));
        if(sky.prim.size()!=195)throw runtime_error("Unexpected sky pack");
        sky.models.resize(4);
        Data orbit(dir+"tracks.bin");
        uint32_t n;orbit.read(&n,4);orbit.read(&period,4);
        if(n<2||n>50000||period<1)throw runtime_error("Invalid orbits");
        for(auto& t:tracks)t.read(orbit,n);
        auto maxCount=world.parts.size()+sky.prim.size();
        list.reserve(maxCount);
        groups.reserve(128);
        depthGroups.reserve(256);
        nearTiles.resize(world.prim.size());
        candidates.reserve(1024);
        for(auto& s:slots){
            s.draws=buffer(maxCount*sizeof(Draw),VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
            s.commands=buffer((maxCount+clusters.boxes.size())*sizeof(VkDrawIndexedIndirectCommand),VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT);
        }
        // Only the standalone sequence harness exposes a single fenced slot.
        // This guarantees every copy has been saved before reusing readback.
        const char* seq=g.count==1 && !g.activity->internalDataPath ? getenv("YX_SEQUENCE") : nullptr;
        const bool sequence=seq && strcmp(seq,"1")==0;
        if(sequence)capture=-1;
#ifdef YX_OFFSCREEN
        if(!sequence && capture>0 && getenv("YX_STEREO_SNAPSHOT"))snapshotLayers=2;
#endif
        if((capture>0 || sequence || g.introSnapshots() || g.qaIntro==4) && g.canCopy)
            readback=buffer(size_t(g.width)*g.height*4*snapshotLayers,VK_BUFFER_USAGE_TRANSFER_DST_BIT);
        textures.load(g,dir,uint32_t(world.mats.size()),materialCrc);
        // Sparse second UVs: use the same indices as LOD0 at every distance.
        // Convert the start to a bias once, so gl_VertexIndex can index directly.
        vector<bool> seen(world.mats.size());
        unsigned uvSets=0;
        for(size_t i=0;i<world.prim.size();++i) {
            const auto& p=world.prim[i];
            auto& row=textures.materials[p.mat];
            if(row.images[0]!=world.mats[p.mat].tex)throw runtime_error("Mismatched base slot");
            if(!row.secondaryCount)continue;
            uint32_t end=i+1<world.prim.size()?world.prim[i+1].vertex:world.vertexCount;
            if(seen[p.mat]||end!=p.vertex+row.secondaryCount)
                throw runtime_error("Mismatched secondary UV span");
            row.params[3]-=p.vertex;
            seen[p.mat]=true;
            ++uvSets;
        }
        LOG("surface=YMT1 materials=%zu uvSets=%u water=1 environment=YEC1",textures.materials.size(),uvSets);
        buildKeys();
        skyFx.init(g,pass,dir,sceneSamples);
        makePipelines(); LOG("ready for upload elapsed=%.0fms",elapsed(created));
    }
    // Bits 16..17 pass, bit 15 mesh, bits 10..13 pipeline and 0..9
    // immutable descriptor. The low pipeline bit selects two-sided drawing.
    void buildKeys(){
        materialKey.resize(world.mats.size());
        fill_n(needsSpecial,4,false);
        dielectric.fill(1);
        coated.fill(1);
        for(unsigned i=0;i<world.mats.size();++i){
            const auto& m=world.mats[i];
            const auto& params=textures.materials[i].params;
            unsigned bits=params[2]>>24;
            unsigned passId=m.mode==2?3:m.mode;
            unsigned pipe=m.mode*2;
            bool baseLayerOnly=!params[1] && !(params[2]&0xffffffu) && !(bits&0x70u);
            if(m.mode==0 && baseLayerOnly && !m.unlit)pipe=(bits&7u)?10:8;
            if(m.mode==1 && baseLayerOnly && !m.unlit && !(bits&7u))pipe=14;
            if(m.mode==2 && (m.unlit&255u))pipe=12;
            auto slot=textures.slots[i];
            materialKey[i]=(passId<<16)|((pipe|(m.both&1u))<<10)|slot;
            bool fullSpec=(params[0]>>24)==255u;
            if(pipe==10)dielectric.at(slot)&=fullSpec && (params[0]&255u)==0 && (bits==1 || bits==3);
            if(pipe==0)coated.at(slot)&=fullSpec && !m.unlit && bits==1 &&
                (params[1]&255u)!=0 && (params[2]&0xffffffu)==0;
        }
        for(auto& part:world.parts){
            unsigned key=materialKey[world.prim[part.prim].mat]|(part.mirrored?1024u:0u);
            unsigned pipe=selectPipeline(key);
            if(pipe>=16)needsSpecial[pipe-16]=true;
        }
    }
    unsigned selectPipeline(uint32_t key)const{
        unsigned pipe=(key>>10)&15;
        if((pipe&~1u)==10 && dielectric[key&1023])return 16+(pipe&1);
        if(pipe<2 && coated[key&1023])return 18+(pipe&1);
        return pipe;
    }
    static uint32_t skyKey(const Mat& m,unsigned pipe){
        return ((m.mode==2?3u:2u)<<16)|(1u<<15)|(pipe<<10)|m.tex;
    }
    void collect(float seconds){
        // The valley has its own geometry, lighting and receiver shadows.
        // Keep the same moving sky, giant planets and cloud banks. Submit
        // the island complex only once the mission moves into the pass.
        if(!landingPass)birds.update(world,seconds);
        cover.build(camera);
        depthPass=!landingPass && !g.grove && cover.preferDepthPass(depthPass);
        if(depthPass)cover.countNearTiles(nearTiles);
        const auto& c=TempleLight::center;
        farLighting=dist(camera.eye,{c[0],c[1],c[2]})>TempleLight::outer;
        list.clear();
        const float focal=.5f*extent.width*sqrtf(camera.vp[0]*camera.vp[0]+camera.vp[4]*camera.vp[4]+camera.vp[8]*camera.vp[8]);
        if(!landingPass)for(auto& part:world.parts){
            if(g.grove && Grove::eligible(world.prim[part.prim],world.mats[world.prim[part.prim].mat]))continue;
            if(!camera.visible(part.center,part.radius))continue;
            const auto& p=world.prim[part.prim];const auto& mat=world.mats[p.mat];
            const float d=dist(camera.eye,part.center);
            const float px=part.radius*focal/max(.1f,d-.45f*part.radius);
            // Use the same level in both eyes. Bounds stay in the finest
            // available range near the observer, even under load.
            const float q=mode==2?px:px*max(detail,clamp((40.f-d+part.radius)/35.f,0.f,1.f));
            const float bounds[3]={300,120,45};
            unsigned level=q>bounds[0]?0:q>bounds[1]?1:q>bounds[2]?2:3;
            unsigned old=part.previous;
            if(old<4){
                if(level>old && q>bounds[old]*.89f)level=old;
                else if(level<old && q<bounds[old-1]*1.11f)level=old;
            }
            // The very distant solid foliage proxy keeps aggregate surface area.
            // Keep the individual triangles whenever the spray is still resolved.
            if(level==3 && mat.tex==0 && (mat.both&1u) && p.lod[3].count*8<p.lod[2].count && px>22.f)level=2;
            part.previous=level;
            // Always start from the normal LOD. Protect nearby, translucent
            // and animated surfaces and avoid two different levels per stereo pair.
#ifdef YX_OFFSCREEN
            if(g.peripheral && !camera.full && !useRuntime){
                level=peripheralLevel(camera,part.center,part.radius,d,q,level,part.peripheralPrevious,
                                      mat.mode==0 && ((mat.unlit>>8)&255u)<245u);
                if(level==3 && mat.tex==0 && (mat.both&1u) && p.lod[3].count*8<p.lod[2].count && px>22.f)level=2;
                part.peripheralPrevious=uint8_t(level);
            }
#endif
            if(camera.full)level=0;
            if(!camera.full && px<.55f)continue;
            if(cover.hidden(part.center,{},part.radius)){
                cover.skippedTriangles+=p.lod[level].count/3;continue;
            }
            list.push_back({materialKey[p.mat]|(part.mirrored?1024u:0u),part.prim,level,part.instance,d,part.radius>.18f*d});
        }
        float phase=fmodf(seconds/period,1.f);
        sky.models[0]={};sky.models[0].m[0][3]=camera.eye.x;sky.models[0].m[1][3]=camera.eye.y;sky.models[0].m[2][3]=camera.eye.z;
        for(int i=0;i<2;i++)sky.models[1+i]=tracks[i].at(camera.eye,phase);
        // The near edge of the original sky cuts through the approach valley
        // at ~6 km. Scale around the viewer, leaving angular sizes unchanged.
        if(landingPass)for(int i=0;i<3;++i)
            for(int r=0;r<3;++r)for(int c=0;c<3;++c)sky.models[i].m[r][c]*=8.f;
        for(uint32_t i=0;i<3;i++)list.push_back({skyKey(sky.mats[i],7),i,0,i,0});
        for(unsigned j=0;j<64;j++){
            unsigned i=3+3*j;
            auto& p=sky.prim[i];V3 c=p.center;
            if(!camera.visible(c,p.radius))continue;
            float d=dist(c,camera.eye);
            float v[3]={fabsf(c.x-camera.eye.x),fabsf(c.y-camera.eye.y),fabsf(c.z-camera.eye.z)};
            if(d<150)for(int k=0;k<3;k++)v[k]=fabsf(camera.vp[4*k+3]);
            int& current=slices[j];int next=int(max_element(v,v+3)-v);
            if(v[current]*1.08f<v[next])current=next;
            const uint32_t cloudKey=skyKey(sky.mats[3],pipelines[6]?6:12);
            list.push_back({cloudKey,i+current,0,3,d});
        }
        sort(list.begin(),list.end(),[](const Item& a,const Item& b){
            if((a.key>>16)==3&&(b.key>>16)==3)return a.depth>b.depth;
            if(a.key!=b.key)return a.key<b.key;
            if(a.prim!=b.prim)return a.prim<b.prim;
            return a.level<b.level;
        });
    }
    void record(Slot& s,float seconds){
        const auto cmd=s.cmd;
        VkViewport viewport{0,0,float(extent.width),float(extent.height),0,1};
        VkRect2D scissor{{0,0},extent};
        vkCmdSetViewport(cmd,0,1,&viewport);vkCmdSetScissor(cmd,0,1,&scissor);
        vkCmdPushConstants(cmd,layout,VK_SHADER_STAGE_VERTEX_BIT,0,sizeof(camera.vp),camera.vp);
        VkDeviceSize zero=0;
        vkCmdBindVertexBuffers(cmd,1,1,&s.draws.handle,&zero);
        auto* draws=(Draw*)s.draws.ptr;
        auto* commands=(VkDrawIndexedIndirectCommand*)s.commands.ptr;
        unsigned i=0,n=0,prior=~0u;triangles=batches=0;
        auto bindLights=[&](){
            vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,layout,1,1,&s.lights,0,nullptr);
        };
        bindLights();
        if(g.grove==1 && !landingPass){
            recordGrove(unsigned(&s-slots.data()),false);
            vkCmdBindVertexBuffers(cmd,1,1,&s.draws.handle,&zero);
        }
        batches+=bins.size();
        bool skyDone=false;
        auto skyLayer=[&](){
            skyFx.record(cmd,uint32_t(&s-slots.data()),camera,seconds);
            skyDone=true;
        };
        groups.clear();depthGroups.clear();candidates.clear();depthTris=0;
        bool prewrite=depthPass, skipLights=farLighting;
#ifdef YX_OFFSCREEN
        if(reference)prewrite=skipLights=false;
#endif
        while(i<list.size()){
            uint32_t k=list[i].key;auto& mesh=(k&(1u<<15))?sky:world;
            unsigned begin=n;
            do{
                auto first=i;
                auto& item=list[i];auto& p=mesh.prim[item.prim];auto r=p.lod[item.level];
                do{
                    draws[i]={mesh.models[list[i].model],mesh.mats[p.mat],
                              &mesh==&world?textures.materials[p.mat].params:array<uint32_t,4>{}};
                    ++i;
                }while(i<list.size()&&list[i].key==k&&list[i].prim==item.prim&&list[i].level==item.level);
                auto issue=[&](Range range){
                    commands[n++]={range.count,i-first,range.start,int32_t(p.vertex),first};
                    const unsigned tris=range.count/3*(i-first);
                    triangles+=tris;
                    // Limit only the extra prepass. The colour list is complete.
                    if(!prewrite || (k>>16)!=0 || i-first>4 || p.lod[item.level].count>30000)return;
                    const bool primary=nearTiles[item.prim]>=4;
                    if(!primary && tris>2000)return;
                    for(unsigned j=first;j<i;++j)if(list[j].broad){
                        candidates.push_back({n-1,(k>>10)&1u,tris,primary,false});
                        break;
                    }
                };
                if(&mesh==&world && !clusters.spans.empty() && i==first+1)
                    clusters.emit(camera,item.prim,item.level,r,cover,issue);
                else issue(r);
            }while(i<list.size()&&list[i].key==k);
            if(begin<n)groups.push_back({k,begin,n});
        }
        // Prefer low-cost occluders owning fully covered tiles in this frame.
        // A tile is a scheduling hint only. Replay depth in the original order.
        for(bool primary:{true,false})for(auto& c:candidates){
            if(c.primary!=primary || depthTris+c.tris>80000)continue;
            c.selected=true;
            depthTris+=c.tris;
        }
        for(const auto& c:candidates)if(c.selected){
            if(!depthGroups.empty() && depthGroups.back().key==c.side && depthGroups.back().end==c.index)
                ++depthGroups.back().end;
            else depthGroups.push_back({c.side,c.index,c.index+1});
        }
        auto drawRange=[&](const Batch& b){
            for(unsigned j=b.first;j<b.end;){
                uint32_t count=min(b.end-j,props.limits.maxDrawIndirectCount);
                vkCmdDrawIndexedIndirect(cmd,s.commands.handle,VkDeviceSize(j)*sizeof(*commands),count,sizeof(*commands));
                ++batches;j+=count;
            }
        };
        if(!depthGroups.empty()){
            vkCmdBindVertexBuffers(cmd,0,1,&world.vertices.handle,&zero);
            vkCmdBindIndexBuffer(cmd,world.indices.handle,0,VK_INDEX_TYPE_UINT32);
            for(const auto& group:depthGroups){
                vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,depthPipes[group.key]);
                drawRange(group);
            }
        }
        // Replay all original colour batches in order, including coplanar ties.
        for(const auto& group:groups){
            if(!skyDone && (group.key>>16)==3){
                skyLayer();
                vkCmdPushConstants(cmd,layout,VK_SHADER_STAGE_VERTEX_BIT,0,sizeof(camera.vp),camera.vp);
                vkCmdBindVertexBuffers(cmd,1,1,&s.draws.handle,&zero);
                bindLights();prior=~0u;
            }
            uint32_t k=group.key;auto& mesh=(k&(1u<<15))?sky:world;
            if((prior^k)&(1u<<15)||prior==~0u){
                vkCmdBindVertexBuffers(cmd,0,1,&mesh.vertices.handle,&zero);
                vkCmdBindIndexBuffer(cmd,mesh.indices.handle,0,VK_INDEX_TYPE_UINT32);
            }
            unsigned pipe=selectPipeline(k);
            if(prior==~0u || selectPipeline(prior)!=pipe){
#ifdef YX_OFFSCREEN
                if(reference && pipe>=14 && pipe<16)pipe-=12; // MASK with the generic shader
#endif
                auto p=skipLights && outdoor[pipe]?outdoor[pipe]:pipelines[pipe];
                vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,p);
            }
            if(prior==~0u || ((prior^k)&1023))vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,layout,0,1,&textures.sets[k&1023],0,nullptr);
            prior=k;
            drawRange(group);
        }
#ifdef YX_OFFSCREEN
        if(!frames)printf("prepass=%d depthTris=%u farLighting=%d\n",int(depthPass),depthTris,int(farLighting));
#endif
        cover.finish();
        if(!skyDone)skyLayer();
    }
    void snapshot(Slot& s,unsigned i){
        VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        b.srcAccessMask=VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;b.dstAccessMask=VK_ACCESS_TRANSFER_READ_BIT;
        b.oldLayout=VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;b.newLayout=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        b.srcQueueFamilyIndex=b.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;b.image=g.images[i];
        b.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,snapshotLayers};
        vkCmdPipelineBarrier(s.cmd,VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,0,0,nullptr,0,nullptr,1,&b);
        VkBufferImageCopy copy{};copy.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,snapshotLayers};copy.imageExtent={g.width,g.height,1};
        vkCmdCopyImageToBuffer(s.cmd,b.image,b.newLayout,readback.handle,1,&copy);
        VkMemoryBarrier host{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
        host.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;host.dstAccessMask=VK_ACCESS_HOST_READ_BIT;
        vkCmdPipelineBarrier(s.cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_HOST_BIT,0,1,&host,0,nullptr,0,nullptr);
        swap(b.oldLayout,b.newLayout);swap(b.srcAccessMask,b.dstAccessMask);
        vkCmdPipelineBarrier(s.cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,0,0,nullptr,0,nullptr,1,&b);
        s.read=true;
    }
    void prepare(unsigned i){
        Slot& s=slots.at(i);
        CHECK(vkWaitForFences(dev,1,&s.fence,VK_TRUE,UINT64_MAX));
        if(active && g.grove)readGrove(i);
#ifdef YX_OFFSCREEN
        if(s.read && tileCheck){
            compareTile(s);
            s.read=false;
        }
#else
        if(s.read && intro.stereoPending){
            intro.stereoStats(g,readback.ptr);
            s.read=false;
        }
        if(s.read && intro.pending){
            intro.save(dir,g,readback.ptr);
            s.read=false;
        }
#endif
        if(s.read){
            string file=dir+"eye.rgba";
            if(g.qaStairs){
                file=dir+"stairs-"+to_string(capture)+".rgba";
                LOG("stereo stairs frame=%d slot=%u",capture,i);
                capture=capture<70?capture+25:0;
            }
            if(capture==-1){
                char suffix[48];snprintf(suffix,sizeof(suffix),"frames/%03u.rgba",frames-1);
                file=dir+suffix;
            }
            ofstream out(file,ios::binary);out.write((char*)readback.ptr,size_t(g.width)*g.height*4*snapshotLayers);
            out.close();
            if(capture==-1 && !out)throw runtime_error("Cannot write "+file);
            if(capture!=-1)LOG("snapshot %ux%u fmt=%d success=%d",g.width,g.height,g.format,bool(out));
            s.read=false;
        }
        if(s.measured){
            uint64_t t[2]{};
            if(vkGetQueryPoolResults(dev,s.timer,0,2,sizeof(t),t,8,VK_QUERY_RESULT_64_BIT)==VK_SUCCESS){
                uint64_t ticks=(t[1]-t[0]) & (~0ull>>(64-timerBits));
                double ms=ticks*props.limits.timestampPeriod*1.e-6;
#ifdef YX_OFFSCREEN
                readShadowStamp(s,t[0]);readTile(s,t[0],t[1]);
#endif
                runtimeSamples+=s.measuredRuntime;
                gpuTotal+=ms;gpuMax=max(gpuMax,ms);gpuN++;adapt(float(ms));if(sample)timings.push_back(float(ms));
            }
            s.measured=false;
        }
    }
    void draw(unsigned i,const XrView* views,XrTime predicted,const FlightInput& input){
        Slot& s=slots.at(i);
#ifdef YX_OFFSCREEN
        prepare(i);
#endif
        if(!active){
            if(state.load()<0)throw runtime_error(failure);
            if(!uploading&&state.load()==1){
                VkSubmitInfo sub{VK_STRUCTURE_TYPE_SUBMIT_INFO};sub.commandBufferCount=1;sub.pCommandBuffers=&textures.upload;
                CHECK(vkQueueSubmit(g.queue,1,&sub,uploadFence));uploading=true;
            } else if(uploading&&vkGetFenceStatus(dev,uploadFence)==VK_SUCCESS){
                textures.retire();active=true;start=predicted;lastLog=predicted;
                LOG("map active elapsed=%.1fms",elapsed(created));
            }
        }
        CHECK(vkResetCommandBuffer(s.cmd,0));
        VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};bi.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        if(g.useRate&&!rateReady)uploadRates(s.cmd,views);
        CHECK(vkBeginCommandBuffer(s.cmd,&bi));
        extent={g.width,g.height};
        float seconds=0;
        bool world=active;
#ifndef YX_OFFSCREEN
        if(game){
            ui.upload(s.cmd);
            if(g.qaIntro && active)intro.step(*game,views,predicted,input,g.qaIntro);
            else game->step(views,predicted,input,active);
            auto& f=game->f;
            if(g.qaStairs && active){
                // Three distances centred on the reported 204 m marker.
                if(!frames)game->enter(Chapter::Climb);
                game->move=expedition::length-204.f+0.12f*(float(min(frames,69u))-44.f);
                f.autopilot=true;
                game->stage();
                f.fade=0;
            }
            const auto light=game->light;
            camera.direct(views,{f.eye.x,f.eye.y,f.eye.z},game->worldYaw,{light.x,light.y,light.z},f.pupils);
            memcpy(f.vp,camera.vp,sizeof(f.vp));
            sound->update(f,input.focused);
            if(active)actors->prepare(i,f);
            world=active && game->map();
            landingPass=world && f.chapter<=Chapter::Victory;
            if(landingPass && mode==0 && !camera.full){
                // Start the wide aerial view at the existing adaptive budget
                // instead of waiting for dozens of expensive feedback frames.
                detail=.30f;
            }
            seconds=game->simTime;
        }
#endif
        if(world){
            if(!g.play){
                if(cycle>0)camera.pose=int((predicted-start)/(1000000000ll*cycle))%19;
                camera.step(views,predicted,input);
                seconds=float(predicted-start)*1.e-9f;
            }
#ifdef YX_OFFSCREEN
            if(const char* offset=std::getenv("YX_TIME"))seconds+=float(std::atof(offset));
            if(!probes.empty()){
                s.tileSeq=phase++;
                char key=probes[s.tileSeq%probes.size()];
                s.tileMode=probe=unsigned(key>='a'?10+key-'a':key-'0');
            }
            if(comparePasses){
                unsigned k=phase++%4;
                reference=k==0 || k==3;
            }
            auto collectStart=Clock::now();
#endif
            collect(seconds);
#ifdef YX_OFFSCREEN
            if(sample)sampleCollect+=elapsed(collectStart);
#endif
            if(s.timer){
                vkCmdResetQueryPool(s.cmd,s.timer,0,timerCount());
                vkCmdWriteTimestamp(s.cmd,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,s.timer,0);
            }
            updateSun(s,seconds);
#ifdef YX_OFFSCREEN
            stamp(s,2);
#endif
            if(g.grove && !landingPass)walkGrove(i);
#ifdef YX_OFFSCREEN
            stamp(s,5);
            if(benchShadow && sample && s.timer)vkCmdWriteTimestamp(s.cmd,VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,s.timer,2);
#endif
        }
        VkClearValue clears[3]{};clears[0].color={{.04f,.085f,.14f,1.f}};
        clears[2].color.uint32[0]=~0u;
        VkRenderPassBeginInfo rp{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
        rp.renderPass=pass;rp.framebuffer=useRuntime?s.runtimeFb:s.fb;rp.renderArea={{0,0},extent};
        rp.clearValueCount=g.grove==2?3:2;rp.pClearValues=clears;
#ifdef YX_OFFSCREEN
        if(active && probe==10)rp.renderPass=storePass;
#endif
        vkCmdBeginRenderPass(s.cmd,&rp,VK_SUBPASS_CONTENTS_INLINE);
        if(g.grove==2){
            if(world && !landingPass)recordGrove(i,true);
            else vkCmdNextSubpass(s.cmd,VK_SUBPASS_CONTENTS_INLINE);
        }
        bool drawForward=world,drawEdge=bool(edgePipeline);
#ifdef YX_OFFSCREEN
        drawForward&=!isolated();
        drawEdge&=!isolated() && probe!=6;
#endif
        if(drawForward)record(s,seconds);
#ifndef YX_OFFSCREEN
        if(game){
            if(active){
                // The map sets these inside record(), which is skipped in orbit.
                const VkViewport vp{0,0,float(extent.width),float(extent.height),0,1};
                const VkRect2D clip{{0,0},extent};
                vkCmdSetViewport(s.cmd,0,1,&vp);
                vkCmdSetScissor(s.cmd,0,1,&clip);
                launch->draw(s.cmd,i,game->f);
                actors->draw(s.cmd,i,game->f);
                launch->overlay(s.cmd,i,game->f);
            }
            ui.draw(s.cmd,i,game->f);
        }
#endif
        if(sample && world){
            sampleTriangles+=triangles;
            sampleParts+=cover.parts;sampleBoxes+=cover.boxes;sampleOccFrames+=cover.active;
        }
        vkCmdEndRenderPass(s.cmd);
        if(world){
#ifdef YX_OFFSCREEN
            stamp(s,6);
#endif
            if(drawEdge)recordEdge(s.cmd,i,views,input);
            frames++;
            if(s.timer){
                vkCmdWriteTimestamp(s.cmd,VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,s.timer,1);
                s.measured=true;s.measuredRuntime=useRuntime;
            }
#ifdef YX_OFFSCREEN
            if(tileCheck && sample && (s.tileSeq/probes.size())%18==0)snapshot(s,i);
#endif
            if((frames==unsigned(capture)||capture==-1)&&readback.handle)snapshot(s,i);
            if(frames==1||frames%60==0||predicted-lastLog>2000000000ll||input.next||input.quality){
                LOG("map frames=%u pose=%d full=%d placed=%zu batches=%u tris=%u GPU=%.2fms max=%.2fms samples=%d detail=%.3f raster=maximum width=%u height=%u runtimeFdmSamples=%u hiddenParts=%u hiddenClusters=%u depthTris=%u farLighting=%d",frames,camera.pose,camera.full,list.size(),batches,triangles+(landingPass?0:lastStaticTris),gpuTotal/max(gpuN,1),gpuMax,gpuN,detail,extent.width,extent.height,runtimeSamples,cover.parts,cover.boxes,depthTris,int(farLighting));
                runtimeSamples=0;
                lastLog=predicted;gpuTotal=gpuMax=gpuN=0;
            }
        }
#ifndef YX_OFFSCREEN
        // Intro scenes bypass the outdoor map and its frame counter.
        if(g.introSnapshots() && active && readback.handle && intro.sample(game->f))snapshot(s,i);
        if(g.qaIntro==4 && active && readback.handle && intro.sampleStereo(game->f))snapshot(s,i);
#endif
        CHECK(vkEndCommandBuffer(s.cmd));
        VkSubmitInfo info{VK_STRUCTURE_TYPE_SUBMIT_INFO};info.commandBufferCount=1;info.pCommandBuffers=&s.cmd;
        CHECK(vkResetFences(dev,1,&s.fence));
        CHECK(vkQueueSubmit(g.queue,1,&info,s.fence));
#ifdef YX_OFFSCREEN
        if(tileCheck && s.read)prepare(i);
#endif
    }
};
Scene* createScene(const XrGpu& gpu){auto scene=make_unique<Scene>(gpu);scene->init();return scene.release();}
bool runtimeDensityReady(const Scene* s){return s && s->runtimeReady;}
void setRuntimeDensity(Scene* s,bool enabled){if(s)s->useRuntime=enabled && s->runtimeReady;}
void prepareSceneSlot(Scene* s,uint32_t i){s->prepare(i);}
void drawScene(Scene* s,uint32_t i,const XrView* views,XrTime predicted,const FlightInput& input){s->draw(i,views,predicted,input);}
bool sceneActive(Scene* s){return s->active;}
VkExtent2D renderExtent(const Scene* s){return s->extent;}
void beginSamples(Scene* s,unsigned count){
#ifdef YX_OFFSCREEN
    s->phase=0;
    if(s->comparePasses && (s->mode!=2 || count<s->slots.size()+4))
        throw runtime_error("Pass comparison requires fixed geometry mode 2 and a complete ABBA block");
#endif
    for(auto& gs:s->groveSlots)gs.pending=false;
    s->timings.reserve(count);s->sampleTriangles=s->sampleParts=s->sampleBoxes=0;s->sampleCollect=0;s->sampleOccFrames=0;s->sample=true;
    for(auto& slot:s->slots)slot.measured=false;
}
void finishSamples(Scene* s){
    // Called only in the standalone harness after draining all submissions.
#ifdef YX_OFFSCREEN
    // This estimate is optional driver telemetry, outside the timed region.
    // It does not report on-chip traffic or prove render-pass tile residency.
    for(unsigned i=0;i<s->slots.size();++i)if(s->slots[i].lazyDepth){
        VkDeviceSize bytes=0;
        if(s->slots[i].lazyColor){
            vkGetDeviceMemoryCommitment(s->dev,s->slots[i].lazyColor,&bytes);
            printf("color slot=%u committedBytes=%llu\n",i,static_cast<unsigned long long>(bytes));
        }
        vkGetDeviceMemoryCommitment(s->dev,s->slots[i].lazyDepth,&bytes);
        printf("depth slot=%u committedBytes=%llu\n",i,static_cast<unsigned long long>(bytes));
    }
#endif
    for(auto& slot:s->slots)if(slot.measured){
        if(s->g.grove)s->readGrove(unsigned(&slot-s->slots.data()));
        uint64_t t[2]{};
        CHECK(vkGetQueryPoolResults(s->dev,slot.timer,0,2,sizeof(t),t,8,VK_QUERY_RESULT_64_BIT));
        auto ticks=(t[1]-t[0]) & (~0ull>>(64-s->timerBits));
        s->timings.push_back(ticks*s->props.limits.timestampPeriod*1.e-6);
#ifdef YX_OFFSCREEN
        s->readShadowStamp(slot,t[0]);s->readTile(slot,t[0],t[1]);
#endif
    }
#ifdef YX_OFFSCREEN
    if(s->benchShadow){
        auto& st=s->shadowTimes;
        if(st.empty() || st.size()!=s->timings.size())throw runtime_error("missing refresh timestamp");
        sort(st.begin(),st.end());
        printf("shadowGPU samples=%zu medianMs=%.4f p95Ms=%.4f\n",st.size(),st[(st.size()-1)/2],st[(st.size()*95+99)/100-1]);
    }
#endif
    if(s->groveFrames){
        double n=s->groveFrames;
        printf("groveGPU n=%.0f draws=%.1f tris=%.1f clusters=%.1f rejected=%.1f retry=%.1f recovered=%.1f totalTris=%.1f\n",
           n,s->groveDraws/n,s->groveTriangles/n,s->groveLeaves/n,s->groveRejected/n,s->groveRetries/n,s->groveRecovered/n,
           (s->groveTriangles+s->sampleTriangles)/n);
    }
    auto& samples=s->timings;
    if(samples.empty())return;
#ifdef YX_OFFSCREEN
    if(s->comparePasses){
        // The last in-flight results above are drained in slot order.
        // Exclude them and keep only complete, chronological ABBA blocks.
        for(unsigned k=0;k<2;k++){
            printf("TIMES %s",k?"candidate":"reference");
            for(unsigned i=0;i+4+s->slots.size()<=samples.size();i+=4)
                printf(" %.3f %.3f",samples[i+k],samples[i+3-k]);
            printf("\n");
        }
    }
#endif
    sort(samples.begin(),samples.end());
    size_t n=samples.size();
    printf("peripheral=%d avgTris=%.0f\n",int(s->g.peripheral),double(s->sampleTriangles+s->groveTriangles)/n);
    printf("avgHiddenParts=%.1f avgHiddenClusters=%.1f collectMs=%.3f activeCulling=%u\n",
           double(s->sampleParts)/n,double(s->sampleBoxes)/n,s->sampleCollect/n,s->sampleOccFrames);
    printf("fixedEye=%ux%u\n",s->g.width,s->g.height);
    printf("GPU samples=%zu medianMs=%.3f p95Ms=%.3f p99Ms=%.3f over11ms=%zu maxMs=%.3f\n",
           n,samples[(n-1)/2],samples[(n*95+99)/100-1],samples[(n*99+99)/100-1],
           size_t(samples.end()-upper_bound(samples.begin(),samples.end(),1000.f/90.f)),samples.back());
}
bool exitRequested(Scene* s){
#ifndef YX_OFFSCREEN
    return s && s->game && s->game->quit;
#else
    return false;
#endif
}
void destroyScene(Scene* s){delete s;}
