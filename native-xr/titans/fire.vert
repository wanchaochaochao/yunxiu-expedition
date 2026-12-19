#version 450
#include "stereo.glsl"
layout(location=0) in vec3 position;
layout(location=1) in vec3 velocity;
layout(location=2) in vec2 radiusTime;
layout(location=0) out vec2 p;
layout(location=1) flat out vec2 flight;
layout(location=2) flat out vec4 cue;
const vec2 corners[6]=vec2[](vec2(0,0),vec2(1,0),vec2(1,1),vec2(0,0),vec2(1,1),vec2(0,1));
void main(){
    // Jet nozzles live in hero coordinates. A fireball, once launched,
    // remains in world space even during the collapse of its caster.
    bool absolute=fx.x<0.;
    vec3 origin=absolute?position:(model*vec4(position,1.)).xyz;
    vec3 delta=pc.eye.xyz-origin;
    float dist=length(delta);
    vec3 v=dist>.001 ? delta/dist : vec3(0,0,1);
    vec3 right=normalize(cross(abs(v.y)<.99?vec3(0,1,0):vec3(1,0,0),v));
    vec2 q=corners[gl_VertexIndex];
    float r=radiusTime.x;
    float code=radiusTime.y;
    flight=vec2(code,0.);
    cue=vec4(velocity,smoothstep(3.,13.,dist));
    vec3 xyz;
    if(code<2. || (code>=6. && code<8.)){
        vec3 motion=absolute?velocity:mat3(model)*velocity;
        vec3 dir=motion-v*dot(motion,v);
        float len=length(dir);
        vec3 tang=len>.0001 ? dir/len : right;
        flight.y=3.+min(10.,len*(code>=6.?.041:.13)/max(r,.001));
        p=mix(vec2(-flight.y,-3.),vec2(3.),q);
        xyz=origin+r*(tang*p.x+cross(v,tang)*p.y);
    }else{
        p=2.*q-1.;
        vec3 up=cross(v,right);
        if(code<2.7){
            // Standing solar disc and split guard are fixed in world space.
            right=code<2.25?vec3(-1,0,0):vec3(-cos(.46),0,sin(.46));
            up=vec3(0,1,0);
        }else if(code>=5. && code<6.){
            right=vec3(1,0,0);up=vec3(0,0,1);
        }else if(code>=3. && code<5.){
            origin+=v*min(.12*dist,.2*r);
            up*=.77;
        }
        xyz=origin+r*(right*p.x+up*p.y);
    }
    gl_Position=vp[gl_ViewIndex]*vec4(xyz,1.);
}
