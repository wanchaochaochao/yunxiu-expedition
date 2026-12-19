// Included after Mesh. Index ranges are in the original YVR1 index buffer.
// Every placement has its own world-space bounds, including mirrored instances.
#pragma once
struct Grove {
    struct Node {
        float center[3]; uint32_t kind;
        float half[3]; uint32_t owner;
        uint32_t a,b,c,d;
    };
    static_assert(sizeof(Node)==48, "std430 Grove node");
    static constexpr uint32_t clusterIndices = 256*3;
    static constexpr uint32_t fanout = 8;
    vector<Node> nodes;
    vector<uint32_t> staticParts;
    uint32_t root=0, maxSteps=0;

    static bool eligible(const Prim& p,const Mat& mat) {
        // CraneFlight changes the transforms every frame. applyWater has
        // already tagged the opaque pools. Neither can be static occluders.
        return mat.mode==0 && p.mat!=990 && ((mat.unlit>>8)&255u)<245u;
    }

private:
    struct Bounds {
        float lo[3]={INFINITY,INFINITY,INFINITY},hi[3]={-INFINITY,-INFINITY,-INFINITY};
        void add(const Node& n) {
            for(unsigned k=0;k<3;k++){
                lo[k]=min(lo[k],n.center[k]-n.half[k]);
                hi[k]=max(hi[k],n.center[k]+n.half[k]);
            }
        }
        void store(Node& n) const {
            for(unsigned k=0;k<3;k++){
                float mid=lo[k]+.5f*(hi[k]-lo[k]);
                n.center[k]=mid;
                // Round outwards at every level so union never shrinks.
                float extent=max(mid-lo[k],hi[k]-mid);
                n.half[k]=extent+2.e-7f*max(1.f,abs(mid)+extent);
            }
        }
    };

    // Work on transformed vertices once per placement, not per index or LOD.
    struct Point {float xyz[3];};
    struct Scratch {
        vector<Point> points;
        float margin[3];
        void transform(const unsigned char* src,uint32_t count,const Model& model) {
            points.resize(count);
            const auto& m=model.m;
            for(unsigned j=0;j<count;j++){
                float v[3]; memcpy(v,src+24ull*j,12);
                for(unsigned k=0;k<3;k++)
                    points[j].xyz[k]=m[k][0]*v[0]+m[k][1]*v[1]+m[k][2]*v[2]+m[k][3];
            }
            for(unsigned k=0;k<3;k++)margin[k]=.001f+2.e-6f*abs(m[k][3]);
        }
        void leaf(Node& n,const uint32_t* indices) const {
            Bounds box;
            for(uint32_t j=n.a;j<n.a+n.b;j++){
                uint32_t i=indices[j];
                if(i>=points.size())throw runtime_error("Grove: index outside primitive");
                for(unsigned k=0;k<3;k++){
                    float x=points[i].xyz[k];
                    box.lo[k]=min(box.lo[k],x);
                    box.hi[k]=max(box.hi[k],x);
                }
            }
            box.store(n);
            for(unsigned k=0;k<3;k++){
                if(!isfinite(n.center[k]+n.half[k]))throw runtime_error("Grove: invalid position");
                n.half[k]+=margin[k]+2.e-6f*(abs(n.center[k])+n.half[k]);
            }
        }
    };

    // Build bottom up. Contiguous leaf IDs preserve source triangle order
    // for consumers that compact in ID order rather than scheduling order.
    uint32_t subtree(uint32_t owner,uint32_t base,Range r,const Scratch& s,
                     const uint32_t* indices,uint32_t& depth) {
        if(!r.count || r.count%3)throw runtime_error("Grove: invalid triangle range");
        uint32_t first=uint32_t(nodes.size());
        for(uint32_t at=r.start;at<r.start+r.count;at+=clusterIndices){
            Node leaf{{},2,{},owner,at,min(clusterIndices,r.start+r.count-at),base,0};
            s.leaf(leaf,indices);
            nodes.push_back(leaf);
        }
        uint32_t levels=1;
        while(nodes.size()-first>1){
            uint32_t end=uint32_t(nodes.size());
            for(uint32_t i=first;i<end;i+=fanout){
                Node n{{},0,{},owner,i,min(fanout,end-i),0,0};
                Bounds bounds;
                for(uint32_t j=0;j<n.b;j++)bounds.add(nodes[i+j]);
                bounds.store(n);
                nodes.push_back(n);
            }
            first=end;
            ++levels;
        }
        depth=max(depth,levels);
        return first;
    }

    // Split scene placements on the longest spatial axis. All child nodes
    // occupy adjacent slots regardless of how many descendants they have.
    uint32_t scene(uint32_t id,Node* objects,uint32_t count) {
        if(count==1){nodes[id]=objects[0];return 1;}
        Bounds bounds;
        for(uint32_t i=0;i<count;i++)bounds.add(objects[i]);
        uint32_t axis=0;
        for(uint32_t k=1;k<3;k++)
            if(bounds.hi[k]-bounds.lo[k]>bounds.hi[axis]-bounds.lo[axis])axis=k;
        sort(objects,objects+count,[axis](const Node& l,const Node& r){
            if(l.center[axis]==r.center[axis])return l.owner<r.owner;
            return l.center[axis]<r.center[axis];
        });
        uint32_t first=uint32_t(nodes.size()),children=min(fanout,count),height=0;
        nodes[id]=Node{{},0,{},UINT32_MAX,first,children,0,0};
        nodes.resize(first+children);
        Bounds rounded;
        for(uint32_t j=0;j<children;j++){
            uint32_t begin=count*j/children, end=count*(j+1)/children;
            height=max(height,scene(first+j,objects+begin,end-begin));
            rounded.add(nodes[first+j]);
        }
        rounded.store(nodes[id]);
        return 1+height;
    }

public:
    void build(const Mesh& world,const void* vertices,const uint32_t* indices) {
        nodes.clear(); staticParts.clear(); root=maxSteps=0;
        if(!vertices || !indices)throw runtime_error("Grove: missing mesh bytes");
        vector<Node> objects;
        objects.reserve(world.parts.size());
        Scratch s;
        uint32_t clusterDepth=0;
        for(uint32_t i=0;i<world.parts.size();i++){
            const Part& part=world.parts[i];
            const Prim& p=world.prim.at(part.prim);
            if(!eligible(p,world.mats.at(p.mat)))continue;
            uint32_t end=part.prim+1<world.prim.size()?world.prim[part.prim+1].vertex:world.vertexCount;
            if(end<=p.vertex || end>world.vertexCount)throw runtime_error("Grove: invalid vertex span");
            s.transform(static_cast<const unsigned char*>(vertices)+24ull*p.vertex,end-p.vertex,world.models.at(part.instance));
            Bounds bounds;
            uint32_t roots[4];
            for(uint32_t l=0;l<4;l++){
                const Range r=p.lod[l];
                uint32_t prev=0;
                while(prev<l && (p.lod[prev].start!=r.start || p.lod[prev].count!=r.count))++prev;
                roots[l]=prev<l ? roots[prev] : subtree(i,p.vertex,r,s,indices,clusterDepth);
                bounds.add(nodes[roots[l]]);
            }
            Node obj{{},1,{},i,roots[0],roots[1],roots[2],roots[3]};
            bounds.store(obj);
            objects.push_back(obj);
            staticParts.push_back(i);
        }
        if(objects.empty())return;
        root=uint32_t(nodes.size());
        nodes.emplace_back();
        maxSteps=scene(root,objects.data(),uint32_t(objects.size()))+clusterDepth;
    }
};
