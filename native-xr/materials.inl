// Members of Textures. Descriptor zero is the verified white base; each
// material combination gets one immutable set, including valid unused slots.
// The existing 10-bit sort key and the original shadow/sky slots stay intact.
struct Material {
    std::array<uint32_t,4> images;  // YTX1 base, normal+roughness, MR/AO, emission
    std::array<uint32_t,4> params;  // M/R/scale/spec, layers, sheen+bits, UV1 start
    uint32_t secondaryCount;
};
static_assert(sizeof(Material)==36);
std::vector<Material> materials;
std::vector<uint32_t> slots;
std::vector<float> secondary;

// Indexed material table for the optional visibility pass. Nonresident
// slots use the white material, so every descriptor is initialized.
std::array<std::array<VkDescriptorImageInfo,4>,1024> indexed{};
VkDescriptorImageInfo indexedProbe{};
private:
static constexpr VkFormat linearFormat = VK_FORMAT_R8G8B8A8_UNORM;
static constexpr unsigned bindings=5;
using Info=VkDescriptorImageInfo;
std::array<Info,512> baseViews{};

void bindSet(uint32_t slot, const Info& base, const Info& normal, const Info& data,
             const Info& emission, const Info& probe) {
    indexed[slot]={base,normal,data,emission};
    indexedProbe=probe;
    VkDescriptorSetAllocateInfo alloc{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    alloc.descriptorPool=pool;
    alloc.descriptorSetCount=1;
    alloc.pSetLayouts=&layout;
    check(vkAllocateDescriptorSets(device,&alloc,&sets[slot]),"descriptor set");
    const Info infos[bindings]={base,normal,data,emission,probe};
    VkWriteDescriptorSet writes[bindings]{};
    for (unsigned b=0;b<bindings;++b) {
        auto& w=writes[b];
        w.sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        w.dstSet=sets[slot];w.dstBinding=b;
        w.descriptorCount=1;w.descriptorType=type;w.pImageInfo=&infos[b];
    }
    vkUpdateDescriptorSets(device,bindings,writes,0,nullptr);
}

void loadMaterials(const std::string& dir, uint32_t count, uint32_t expectedCrc,
                   uint32_t maxDim, VkDeviceSize alignment) {
    std::ifstream in(dir+"materials.bin",std::ios::binary);
    uint32_t h[5];
    read(in,h,sizeof h);
    if(std::memcmp(h,"YMT1",4)||h[1]!=count||!count||count>50000||h[2]>512||
       h[3]>1000000||h[4]!=expectedCrc)
        throw std::runtime_error("Wrong materials.bin for world.bin");
    materials.resize(count);
    read(in,materials.data(),count*sizeof(Material));
    secondary.resize(h[3]*2);
    if(h[3])read(in,secondary.data(),h[3]*8);
    std::vector<Info> extra(h[2]+1);
    std::vector<bool> srgb(h[2]+1);
    extra[0]=baseViews[0];
    auto uploadImage=[&](std::ifstream& stream,uint32_t w,uint32_t height,uint32_t wrap,
                         uint32_t levels,bool cube,VkFormat fmt) {
        VkDeviceSize bytes=0;
        for(uint32_t mip=0;mip<(cube?levels:1);++mip)
            bytes+=(cube?24ull:4ull)*std::max(1u,w>>mip)*std::max(1u,height>>mip);
        if(staging.empty()||staging.back().used+bytes>staging.back().capacity)
            stage(std::max<VkDeviceSize>(32ull<<20,bytes));
        auto& s=staging.back();
        read(stream,static_cast<unsigned char*>(s.mapped)+s.used,bytes);
        auto view=add(w,height,levels,wrap,s,cube,fmt,false,cube);
        s.used=(s.used+bytes+alignment-1)&~(alignment-1);
        return view;
    };
    for(unsigned i=1;i<=h[2];i++) {
        uint32_t image[4];read(in,image,sizeof image);
        auto [w,height,wrap,color]=image;
        if(!w||!height||w>maxDim||height>maxDim||wrap>3||color>1)
            throw std::runtime_error("Invalid auxiliary image");
        uint32_t levels=1;
        for(uint32_t n=std::max(w,height);n>1;n>>=1)++levels;
        srgb[i]=bool(color);
        extra[i]=uploadImage(in,w,height,wrap,levels,false,color?format:linearFormat);
    }
    if(in.peek()!=EOF)throw std::runtime_error("Unexpected YMT1 tail");
    std::ifstream env(dir+"probe-cube.bin",std::ios::binary);
    uint32_t probeInfo[4];read(env,probeInfo,sizeof probeInfo);
    if(std::memcmp(probeInfo,"YEC1",4)||probeInfo[1]!=256||probeInfo[2]!=256||probeInfo[3]!=6)
        throw std::runtime_error("Invalid probe-cube.bin");
    Info probe=uploadImage(env,256,256,3,6,true,linearFormat);
    if(env.peek()!=EOF)throw std::runtime_error("Unexpected YEC1 tail");
    const auto white=baseViews[0];
    for(unsigned i=0;i<baseViews.size();++i)
        if(baseViews[i].imageView)bindSet(i,baseViews[i],white,white,white,probe);
    slots.clear();
    std::vector<std::array<uint32_t,4>> groups;
    for(const auto& m:materials) {
        const auto [b,n,a,e]=m.images;
        uint32_t bits=m.params[2]>>24;
        if(b>=400||!baseViews[b].imageView||n>h[2]||a>h[2]||e>h[2]||
           srgb[n]||srgb[a]||(e&&!srgb[e])||bool(bits&1)!=bool(n)||
           bool(bits&36)!=bool(a)||bool(bits&16)!=bool(e)||
           bool(bits&64)!=bool(m.secondaryCount)||m.params[3]>h[3]||
           m.secondaryCount>h[3]-m.params[3])
            throw std::runtime_error("Invalid YMT1 image or UV binding");
        if(!n&&!a&&!e) {slots.push_back(b);continue;}
        auto it=std::find(groups.begin(),groups.end(),m.images);
        unsigned slot=512+unsigned(it-groups.begin());
        if(it==groups.end()) {
            if(slot>=1024)throw std::runtime_error("Too many material groups");
            groups.push_back(m.images);
            bindSet(slot,baseViews[b],extra[n],extra[a],extra[e],probe);
        }
        slots.push_back(slot);
    }
}
public:
