#version 450
#extension GL_EXT_multiview : require
#include "view.glsl"
#include "../hatch.glsl"
layout(location=0) in vec3 world;
layout(location=1) in vec3 smoothNormal;
layout(location=2) in vec2 uv;
layout(location=3) in vec4 color;
layout(set=0,binding=1) uniform sampler2D albedo;
layout(set=0,binding=2) uniform sampler2D mr;
layout(set=0,binding=3) uniform sampler2D detail;
layout(location=4) in vec3 local;
layout(location=5) flat in vec4 effects;
layout(location=0) out vec4 result;
const float PI=3.14159265;

vec3 fresnel(vec3 f, float d) { return f+(1.-f)*pow(clamp(1.-d,0.,1.),5.); }
vec3 lamp(vec3 n,vec3 v,vec3 l,vec3 f,vec3 diffuse,float rough,vec3 axis){
    vec3 h=normalize(l+v);
    float nl=max(dot(n,l),0.), nv=max(dot(n,v),.001), nh=max(dot(n,h),0.);
    float a=rough*rough, a2=a*a, q=nh*nh*(a2-1.)+1.;
    float D=a2/(PI*q*q);
    if(pc.base.a>0.){
        float ax=mix(a,1.,pc.base.a*pc.base.a);
        float hx=dot(h,axis);
        float ellipsoid=max(a2,q+hx*hx*(a2/(ax*ax)-1.));
        D=a2*a/(PI*ax*ellipsoid*ellipsoid);
    }
    float k=(rough+1.)*(rough+1.)*.125;
    float vis=.25/(mix(nv,1.,k)*mix(nl,1.,k));
    vec3 F=fresnel(f,dot(h,v));
    return nl*((1.-F)*diffuse/PI+D*vis*F);
}
// Analytic softboxes, warm horizon and cool overhead reflection.
vec3 environment(vec3 r,float rough){
    vec3 c=mix(vec3(.14,.095,.095),vec3(.32,.51,.83),smoothstep(-.16,.55,r.y));
    c+=vec3(.95,.51,.24)*exp(-abs(r.y)*6.);
    float s=rough*rough;
    c+=vec3(2.4,3.6,4.7)*pow(max(dot(r,normalize(vec3(-.55,.7,.2))),0.),32./(1.+10.*s));
    c+=vec3(4.,1.35,.32)*pow(max(dot(r,normalize(vec3(.9,.26,-.25))),0.),35./(1.+10.*s));
    return c*(1.-.46*rough);
}
void main(){
    vec3 v=normalize(pc.eye.xyz-world);
    vec3 x=dFdx(world), y=dFdy(world);
    vec2 u=dFdx(uv), w=dFdy(uv);
    vec3 n=normalize(dot(smoothNormal,smoothNormal)>.000001?smoothNormal:cross(x,y));
    if(dot(n,v)<0.) n=-n;
    vec3 tx=cross(y,n)*u.x+cross(n,x)*w.x;
    vec3 ty=cross(y,n)*u.y+cross(n,x)*w.y;
    float scale=inversesqrt(max(1e-20,max(dot(tx,tx),dot(ty,ty))));
    vec3 tn=texture(detail,uv).xyz*2.-1.;
    n=normalize(n*max(tn.z,.01)+(tx*tn.x+ty*tn.y)*(scale*pc.surface.y));
    vec3 base=texture(albedo,uv).rgb*color.rgb*pc.base.rgb;
    vec2 rm=texture(mr,uv).gb;
    float rough=clamp(pc.surface.x*rm.x,.135,1.), metal=pc.glowMetal.a*rm.y;
    vec3 f=mix(vec3(.04),base,metal), diffuse=base*(1.-metal);
    float nv=clamp(dot(n,v),0.,1.);
    vec3 key=normalize(vec3(-.72,.88,.37));
    vec3 rim=normalize(vec3(.91,.36,-.48));
    vec3 axis=tx-n*dot(n,tx);
    axis*=inversesqrt(max(1e-20,dot(axis,axis)));
    vec3 rgb=vec3(3.6,4.,4.5)*lamp(n,v,key,f,diffuse,rough,axis)
            +vec3(5.6,1.94,.62)*lamp(n,v,rim,f,diffuse,rough,axis);
    rgb+=diffuse*mix(vec3(.27,.18,.18),vec3(.49,.67,.98),n.y*.5+.5);
    vec3 r=reflect(-v,n);
    rgb+=environment(r,rough)*mix(f,fresnel(f,nv),1.-rough*.76);
    float coat=pc.surface.z*fresnel(vec3(.04),nv).r;
    rgb=mix(rgb,environment(r,pc.surface.w),coat);
    rgb+=pc.glowMetal.rgb;
    // Keep the entire outside shell unless this eye actually sees the cabin
    // through 07. The moving leaf is exempt (palette entry 73 in actor.vert).
    if(effects.x>1.5 && visibleThroughHatch(pc.vp,world)) {
        vec2 p=local.xz-vec2(3.06,7.05);
        float d=dot(p,vec2(.4472136,.8944272));
        float x=dot(p,vec2(.8944272,-.4472136));
        if(d<-.16 && d>-.69 && abs(x)<.554 && local.y>44.18 && local.y<46.26)discard;
        if(local.y>41.43 && local.y<49.5 && dot(vec2(x,d+5.36),vec2(x,d+5.36))<25.46)discard;
    }
    if(effects.z<0.) {
        float y=local.y;
        float d=abs(local.x-.4*sin(y*1.83)-1.25*sin(y*.48)-.13*(y-46.));
        rgb+=vec3(1.,.23,.014)*(exp(-d*.37)*3.5+exp(-d*2.)*16.)*(-effects.z);
    }else if(effects.z>0.) {
        float ash=fract(sin(dot(floor(local*1.8),vec3(13.17,7.3,3.19)))*375.73);
        float edge=.62*local.y/105.+.38*ash-effects.z;
        if(edge<0.) discard;
        rgb+=vec3(6.,.67,.018)*(1.-smoothstep(0.,.07,edge));
    }
    rgb+=effects.y*vec3(1.7,.26,.035);
    rgb+=effects.w*vec3(.05,.72,1.85)*pow(1.-nv,2.);
    result=vec4(film(rgb),1.);
}
