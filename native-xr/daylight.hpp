#pragma once
// Port of the daylight footprints in upper-daylight.js and gorge-site.js.
// The same frame and light projection feed both eyes.
struct Daylight {
    float vp[16];
    float eyeTime[4],sun[4],key[4],sky[4],ground[4],bounce[4];
    static float smooth(float a,float b,float x) {
        float u=std::clamp((x-a)/(b-a),0.f,1.f);
        return u*u*(3.f-2.f*u);
    }
    static float weight(V3 p,float& cliff) {
        float x=p.x,z=p.z;
        float lake=smooth(694,728,-z)*(1-smooth(775,806,-z));
        float court=smooth(-160,-136,x)*(1-smooth(221+59*lake,245+59*lake,x))*smooth(538,558,-z);
        float maple=1-smooth(26,54,hypotf(x+135.5f,z+398.25f));
        float dx=x+559,dz=z+511;
        float gorge=1-smooth(95,139,hypotf((dx*cosf(1.5f)-dz*sinf(1.5f))/1.45f,dx*sinf(1.5f)+dz*cosf(1.5f)));
        float span=1-smooth(30,65,hypotf(std::max({0.f,160-x,x-280}),z+475));
        cliff=1-smooth(48,91,hypotf(x+420,z+557));
        return std::max({court,maple,gorge,span,cliff});
    }
    void update(V3 p,float t,float day,V3 focus){
        eyeTime[0]=p.x;eyeTime[1]=p.y;eyeTime[2]=p.z;eyeTime[3]=t;
        bool east=focus.x>0&&focus.z<-488,river=focus.x>208&&focus.z<-520;
        // Convert authored sRGB lights to linear irradiance once on the CPU.
        auto mix=[day](float* dst,unsigned a,unsigned b,float ia,float ib){
            auto linear=[](unsigned n){return powf(((n&255)/255.f+.055f)/1.055f,2.4f);};
            for(int i=2;i>=0;i--,a>>=8,b>>=8)
                dst[i]=(linear(a)*(1-day)+linear(b)*day)*(ia*(1-day)+ib*day)/3.14159265f;
        };
        mix(key,river?0xffddb3:east?0xffe2b9:0xffce95,0xffe9ca,3.5f,3.15f);
        mix(sky,river?0xc8d9f1:east?0xb9d3f2:0xc1dae8,0xc7e0fa,1.24f,1.58f);
        mix(ground,0xafa294,0xa2afba,1.24f,1.58f);
        mix(bounce,east?0xc9dbe8:0xffd0a6,0xd8e9ff,river?1.24f:1.53f,1.55f);
    }
};
static_assert(sizeof(Daylight)==160);
