#pragma once
// Conservative, current-frame occlusion. Positive viewport height, infinite
// reverse Z. Store a *far* bound in view metres, not a centre depth sample.
// Only fully covered tiles count. No readback, temporal guesses or eye reuse.
struct StereoCover {
    struct Header { uint32_t magic,n,meta,stride; };
    struct Face { uint32_t prim,model,flags,pad; V3 v[4]; };
    static_assert(sizeof(Face)==64 && sizeof(Header)==16);
    vector<Face> faces;
    bool read(const string& path,const Mesh& mesh){
        ifstream f(path,ios::binary|ios::ate);
        if(!f)return false;
        auto bytes=f.tellg();f.seekg(0);
        Header h{};
        if(!f.read((char*)&h,sizeof h) || memcmp(&h.magic,"YOC1",4) || !h.n || h.n>8192 ||
           h.stride!=sizeof(Face) || uint64_t(bytes)!=20ull+sizeof(Face)*h.n)return false;
        uLong hash=0;
        auto add=[&](const auto& v){hash=crc32(hash,(const Bytef*)v.data(),v.size()*sizeof(v[0]));};
        add(mesh.prim);add(mesh.models);add(mesh.mats);
        if(uint32_t(hash)!=h.meta)return false;
        vector<Face> data(h.n);
        uint32_t check;
        if(!f.read((char*)data.data(),h.n*sizeof(Face)) || !f.read((char*)&check,4) ||
           crc32(0,(const Bytef*)data.data(),h.n*sizeof(Face))!=check)return false;
        for(const auto& a:data){
            if(a.prim>=mesh.prim.size() || a.flags>7 || a.pad)return false;
            const auto& p=mesh.prim[a.prim];
            if(a.model<p.first || a.model-p.first>=p.copies || mesh.mats[p.mat].mode!=0)return false;
            for(auto v:a.v)if(!isfinite(v.x+v.y+v.z))return false;
        }
        faces.swap(data);
        return true;
    }
    struct Eye {
        static constexpr int W=80,H=68;
        float farDepth[H][W];
        uint32_t owner[H][W]{}; // Read only where this frame has finite near depth.
        const float* m;
        float norm[4];
        float dot(V3 p,int k)const{
            return m[k]*p.x+m[k+4]*p.y+m[k+8]*p.z+m[k+12];
        }
        void reset(const float* clip){
            m=clip;
            for(int k:{0,1,3})norm[k]=sqrtf(m[k]*m[k]+m[k+4]*m[k+4]+m[k+8]*m[k+8]);
            memset(farDepth,0x7f,sizeof farDepth); // finite, greater than scene depths
        }
        void raster(const Face& face){
            const int n=(face.flags&2)?4:3;
            float x[4],y[4],x0=W,y0=H,x1=0,y1=0,farW=0;
            for(int i=0;i<n;i++){
                auto p=face.v[i];
                float w=dot(p,3);
                if(!(w>.12f))return; // no clipping or back projection
                float s=1.f/w;
                farW=max(farW,w);
                x[i]=(.5f*W)*(1.f+dot(p,0)*s);
                y[i]=(.5f*H)*(1.f+dot(p,1)*s);
                x0=min(x0,x[i]);x1=max(x1,x[i]);y0=min(y0,y[i]);y1=max(y1,y[i]);
            }
            x0=max(0.f,x0);y0=max(0.f,y0);x1=min(float(W),x1);y1=min(float(H),y1);
            if(x1-x0<1 || y1-y0<1)return;
            // In Vulkan's positive-height viewport, CCW corresponds to negative signed area.
            float cross=(x[1]-x[0])*(y[2]-y[0])-(y[1]-y[0])*(x[2]-x[0]);
            if(fabsf(cross)<1.e-4f || (cross>0 && !(face.flags&1)))return;
            float sign=cross>0?1.f:-1.f;
            float dx[4],dy[4],offset[4];
            for(int i=0;i<n;i++){
                int j=(i+1)%n,k=(i+2)%n;
                dx[i]=sign*(y[i]-y[j]);dy[i]=sign*(x[j]-x[i]);
                if(dx[i]*(x[k]-x[i])+dy[i]*(y[k]-y[i])<1.e-4f)return;
                // Worst corner of a tile, inset further to cover quantization,
                // viewport and fragment-density footprint differences.
                offset[i]=-dx[i]*x[i]-dy[i]*y[i]+min(0.f,dx[i])+min(0.f,dy[i])
                          -.09f*(fabsf(dx[i])+fabsf(dy[i]));
            }
            int left=int(ceilf(x0)),top=int(ceilf(y0)),right=int(x1),bottom=int(y1);
            for(int v=top;v<bottom;v++)for(int u=left;u<right;u++){
                if(farDepth[v][u]<=farW)continue;
                bool inside=true;
                for(int i=0;i<n;i++)
                    if(dx[i]*u+dy[i]*v+offset[i]<=0){inside=false;break;}
                if(inside){farDepth[v][u]=farW;owner[v][u]=face.prim;}
            }
        }
        // enclose the projection of the whole bound, including both extrema of W
        bool covered(V3 center,V3 half,float radius)const{
            auto extent=[&](int k){
                return .025f+((radius>=0)?radius*norm[k]:
                    fabsf(m[k])*half.x+fabsf(m[k+4])*half.y+fabsf(m[k+8])*half.z);
            };
            float w=dot(center,3),dw=extent(3);
            if(w-dw<.12f)return false;
            float a=1.f/(w-dw),b=1.f/(w+dw);
            auto bounds=[&](int k,int size,int& lo,int& hi){
                float c=dot(center,k),r=extent(k);
                float l=(1.f+(c-r)*(c<r?a:b))*(.5f*size)-.04f;
                float h=(1.f+(c+r)*(c>-r?a:b))*(.5f*size)+.04f;
                lo=int(clamp(l,0.f,float(size)));hi=int(clamp(h,-1.f,float(size-1)));
                if(h<0)hi=-1;
            };
            int x0,x1,y0,y1;
            bounds(0,W,x0,x1);bounds(1,H,y0,y1);
            if(x0>x1 || y0>y1)return true;
            float nearest=w-dw-.04f;
            for(int y=y0;y<=y1;y++)for(int x=x0;x<=x1;x++)
                if(farDepth[y][x]>=nearest)return false;
            return true;
        }
    } eyes[2];
    unsigned parts=0,boxes=0;
    // If an open view saved little work, bypass the entire test for up to
    // 24 frames. On a turn or translation, sample again sooner. Never use
    // last frame's pixels or hide any draw on a bypassed frame.
    bool active=false;
    unsigned retry=0,skippedTriangles=0;
    V3 lastPos{},lastForward{};
    void finish(){
        if(active && skippedTriangles<40000)retry=24;
    }
    void build(const Camera& camera){
        active=false;
        parts=boxes=skippedTriangles=0;
        if(faces.empty())return;
        V3 forward{camera.vp[3],camera.vp[7],camera.vp[11]};
        if(retry){
            --retry;
            auto sq=[](float x){return x*x;};
            auto delta=[&](V3 a,V3 b){return sq(a.x-b.x)+sq(a.y-b.y)+sq(a.z-b.z);};
            if(delta(forward,lastForward)<.045f && delta(camera.eye,lastPos)<9.f)return;
        }
        active=true;retry=0;lastPos=camera.eye;lastForward=forward;
        for(int i=0;i<2;i++){
            eyes[i].reset(camera.vp+16*i);
            for(auto& f:faces)eyes[i].raster(f);
        }
    }
    // Use current, fully covered tiles only as a cost estimate. This never
    // culls geometry and is independent of the distance to a named camera.
    bool preferDepthPass(bool wasEnabled) const {
        if(!active)return false;
        unsigned count=0;
        for(const auto& eye:eyes)for(const auto& row:eye.farDepth)
            for(float z:row)count+=z<40.f;
        return count*100u >= (wasEnabled?14u:18u)*2u*Eye::W*Eye::H;
    }
    // The asset reader validates all face.prim values against the same mesh.
    void countNearTiles(vector<unsigned>& counts) const {
        fill(counts.begin(),counts.end(),0u);
        if(!active)return;
        for(const auto& eye:eyes)
            for(int y=0;y<Eye::H;y++)for(int x=0;x<Eye::W;x++)
                if(eye.farDepth[y][x]<40.f)++counts[eye.owner[y][x]];
    }
    bool hidden(V3 c,V3 e,float r=-1){
        if(!active || !eyes[0].covered(c,e,r) || !eyes[1].covered(c,e,r))return false;
        if(r<0)++boxes;else ++parts;
        return true;
    }
};
