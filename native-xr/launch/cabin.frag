#version 450
#extension GL_EXT_multiview : require
#define FRAGMENT
#include "uniform.glsl"
#include "../hatch.glsl"
layout(location=0) in vec3 pos;
layout(location=1) in vec3 N;
layout(location=2) flat in vec4 surface;
layout(location=3) in float accessibility;
layout(location=4) in vec3 local;
layout(location=0) out vec4 color;
const vec3 cyan=vec3(.17,.69,1.);
vec3 chart(vec3 n,vec3 v){
    float t=scene.aisle.z>.5?scene.aisle.y:scene.pilot.w;
    float lon=atan(n.x,n.z)*.159155+.1+t*.024,lat=.5-asin(clamp(n.y,-1.,1.))*.31831;
    vec4 m=textureLod(atlas,vec2(lon,lat),2.4);
    vec2 cell=vec2(lon,lat)*vec2(24.,12.);
    vec2 gap=abs(fract(cell+.5)-.5)/max(fwidth(cell),vec2(.002));
    float grid=1.-smoothstep(.28,1.12,min(gap.x,gap.y));
    float boundary=mix(smoothstep(.085,.28,m.g),smoothstep(.37,.56,m.a),scene.space.y);
    float rim=pow(1.-clamp(dot(n,v),0.,1.),1.6);
    float line=exp2(-109.*abs(lat-fract(t*.26)));
    return mix(vec3(.015,.085,.20),mix(vec3(.13,.62,.92),vec3(.27,.93,.78),scene.space.y),boundary)*
       (.68+.5*max(0.,dot(n,normalize(vec3(.4,1.,.45)))))+vec3(.54,.9,1.)*(rim+.19*grid+.6*line);
}
void main(){
    if(!visibleThroughHatch(scene.portal,inst.offset.xyz+pos))discard;
    int kind=int(surface.a);
    vec3 v=normalize(scene.eye.xyz-inst.offset.xyz-pos),n=normalize(N);
    if(dot(n,v)<0.)n=-n;
    if(kind==7){color=display(chart(n,v),1.);return;}
    float t=scene.pilot.w,alive=max(scene.pilot.x,.94*scene.aisle.z);
    float alarm=scene.pilot.z*(.55+.45*cos(6.*t));
    vec3 hue=mix(cyan,vec3(1.,.34,.08),alarm);
    if(kind==2){
        vec3 c=surface.rgb*(.43+.63*alive);
        color=display(mix(c,vec3(1.,.21,.065),alarm*step(c.r,c.b)),1.);return;
    }
    float radius=length(pos.xz);
    vec2 uv=vec2(local.x+.67*local.z,local.y+.43*local.z);
    vec3 base=surface.rgb;
    bool metal=kind==1, seat=kind==3 || kind==4;
    float noise=texture(atlas,uv*vec2(.27,2.6)).a-.5;
    float fine=texture(atlas,uv*vec2(3.,10.2)).a-.5;
    float grain=texture(atlas,uv.yx*2.).a-.5;
    vec3 micro=vec3(grain,fine,noise);
    n=normalize(n+micro*(metal?.04:seat?.12:.012));
    vec3 r=reflect(-v,n);
    vec3 sun=normalize(vec3(-.65,.51,.53));
    float nl=max(0.,dot(n,sun));
    float nv=clamp(dot(n,v),0.,1.);
    float edge=pow(1.-nv,4.);
    float rough=metal?.17:seat?.48:kind==5?.62:.27;
    // Analytic area lights from the overhead annulus, glass horizon, uplights
    // and side emitters. Highlights move independently in each eye.
    vec3 key=normalize(vec3(-.53,.81,-.42));
    float h=clamp(dot(n,normalize(v+key)),0.,1.);
    float a=rough*rough,d=h*h*(a-1.)+1.;
    float spec=a/(d*d+.0001);
    float blur=.015+rough*.16;
    float rim=exp2(-abs(r.y-.64)/blur);
    float soft=exp2(-abs(r.y-.51)/.24);
    float horizon=exp2(-abs(r.y+.17)/(.035+rough*.11));
    float ground=exp2(-abs(r.y+.64)/blur);
    float softbox=pow(max(0.,dot(r,normalize(vec3(.93,.36,-.31)))),22.);
    vec3 env=mix(vec3(.74,.87,1.),vec3(.23,.41,.76),scene.space.x);
    vec3 reflex=env*(.11+.42*soft+.81*rim+.22*spec)+hue*(.39*horizon+.71*ground)+vec3(1.,.74,.53)*softbox;
    float radial=exp2(-8.*abs(radius-1.56));
    float occlusion=.74+.26*smoothstep(-1.25,-.77,pos.y);
    if(inst.offset.w==1.)occlusion*=.34+.66*accessibility;
    if(pos.y< -1.10)occlusion*=.42+.58*smoothstep(.24,.82,radius);
    vec3 diffuse=vec3(.40,.48,.56)+env*(.29+.44*max(0.,n.y))+
       vec3(1.,.79,.56)*(.49-.26*scene.space.x)*nl;
    base*=1.+(seat?.17:.054)*grain+(metal?.14:.045)*noise;
    vec3 finish=mix(base*diffuse,reflex*base,metal?.67:.035);
    finish+=reflex*(.07+.38*edge+(metal?.23:seat?.015:.14));
    // A satin leather response and a fine perforation grid. Fade the
    // holes before they reach subpixel size to avoid sparkling in VR.
    vec2 holes=vec2(local.x,local.z-local.y)*151.;
    float footprint=max(fwidth(holes.x),fwidth(holes.y));
    if(kind==3 && inst.offset.w==1.){
        float dist=length(fract(holes)-.5);
        float mask=(1.-smoothstep(.04,.19,dist))*(1.-smoothstep(.18,.77,footprint));
        float glint=pow(max(0.,dot(n,normalize(vec3(-.6,.26,-.49)+v))),14.);
        finish=base*(.57+.39*nl+.23*n.y+grain*.25)
               +reflex*(.045+.14*edge)+vec3(.15,.17,.19)*glint;
        finish*=1.-.62*mask;
    }
    finish+=hue*(.020+.063*radial+.053*edge)*alive;
    // Gentle highlight rolloff on brushed rails and the white ceramic shell.
    float peak=max(finish.r,max(finish.g,finish.b));
    if(peak>.66)finish*=(.66+.31*(1.-exp(-3.2*(peak-.66))))/peak;
    finish+=vec3(.85,.36,.13)*alarm*(.15+.25*nl);
    if(kind==6){
        float phi=atan(pos.z,pos.x)*3.81972;
        float seam=step(.488,abs(fract(phi)-.5));
        finish=mix(finish*.54+hue*(.12*radial+.12*horizon),vec3(.027,.04,.05),seam);
    }
    color=display(finish*occlusion*(.58+.42*alive),1.);
}
