#pragma once
// Include alongside the native YVR1 types. The sidecar contains bounds only.
// An absent, stale, malformed or incomplete table falls back to whole draws.
struct ClusterTable {
    struct Header { uint32_t magic, nv, ni, prim, model, mat, ranges, boxes; uint8_t sha[32]; };
    struct Group { uint32_t prim,level,start,count,first,n; };
    struct Box { uint32_t start,count; V3 center,half; };
    struct Span { uint32_t first=0, n=0; };
    static_assert(sizeof(Header)==64 && sizeof(Group)==24 && sizeof(Box)==32);
    vector<Box> boxes;
    vector<Span> spans;
    bool read(const string& path,const Mesh& mesh,const uint32_t* dims) {
        ifstream f(path,ios::binary|ios::ate);
        if(!f)return false;
        auto bytes=f.tellg();
        f.seekg(0);
        Header h{};
        if(!f.read((char*)&h,sizeof h) || memcmp(&h.magic,"YCL2",4) ||
           memcmp(&h.nv,dims+1,20) || !h.ranges || h.ranges>mesh.prim.size()*4 ||
           !h.boxes || h.boxes>500000 || uint64_t(bytes)!=68ull+24ull*h.ranges+32ull*h.boxes)return false;
        vector<Group> groups(h.ranges);
        vector<Span> lookup(mesh.prim.size()*4);
        vector<Box> data(h.boxes);
        uint32_t expected=0;
        if(!f.read((char*)groups.data(),sizeof(Group)*h.ranges) ||
           !f.read((char*)data.data(),sizeof(Box)*h.boxes) || !f.read((char*)&expected,4))return false;
        uLong crc=0;
        auto add=[&](const auto& v){ crc=crc32(crc,(const Bytef*)v.data(),v.size()*sizeof(v[0])); };
        add(mesh.prim);add(mesh.models);add(mesh.mats);
        if(uint32_t(crc)!=expected)return false;
        uint32_t cursor=0;
        for(const auto& group:groups){
            if(group.prim>=h.prim || group.level>=4 || !group.n || group.first!=cursor ||
                group.n>h.boxes-cursor)return false;
            auto& span=lookup[4*group.prim+group.level];
            const auto& p=mesh.prim[group.prim];
            auto r=p.lod[group.level];
            if(span.n || p.copies!=1 || mesh.mats.at(p.mat).mode!=0 ||
               r.start!=group.start || r.count!=group.count)return false;
            uint32_t pos=r.start;
            for(uint32_t j=0;j<group.n;j++){
                const auto& b=data[cursor++];
                if(b.start!=pos || !b.count || b.count%3 || b.count>r.start+r.count-pos ||
                   !isfinite(b.center.x+b.center.y+b.center.z+b.half.x+b.half.y+b.half.z) ||
                   b.half.x<0 || b.half.y<0 || b.half.z<0)return false;
                pos+=b.count;
            }
            if(pos!=r.start+r.count)return false;
            span={group.first,group.n};
        }
        if(cursor!=h.boxes)return false;
        boxes.swap(data);spans.swap(lookup);
        return true;
    }
    template<typename Emit>
    void emit(const Camera& camera,uint32_t prim,uint32_t level,Range all,StereoCover& cover,Emit issue) const {
        Span span=spans[size_t(prim)*4+level];
        if(!span.n){issue(all);return;}
        Range run{};
        for(uint32_t i=span.first;i<span.first+span.n;i++){
            const auto& b=boxes[i];
            if(!camera.visibleBox(b.center,b.half))continue;
            if(cover.hidden(b.center,b.half)){
                cover.skippedTriangles+=b.count/3;continue;
            }
            if(run.count && run.start+run.count!=b.start){
                issue(run);run.count=0;
            }
            if(!run.count)run.start=b.start;
            run.count+=b.count;
        }
        if(run.count)issue(run);
    }
};
