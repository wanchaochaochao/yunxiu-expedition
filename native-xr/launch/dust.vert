#version 450
#extension GL_EXT_multiview : require
#include "uniform.glsl"
layout(location=0) out vec2 uv;
layout(location=1) flat out vec4 tint;
layout(location=2) flat out vec2 seed;
float rand(float x){return fract(175.123*sin(18.513*x));}
void main(){
    float id=float(gl_InstanceIndex);
    float a=id*2.399963;
    float q=rand(id+37.),k=rand(id+9.);
    vec3 radial=vec3(cos(a),0.,sin(a));
    vec3 p;
    float t=scene.mech.w;
    float size;
    uv=vec2((gl_VertexIndex<<1)&2,gl_VertexIndex&2)-1.;
    seed=vec2(q,k);
    if(inst.offset.w>=4.){
        // Fixed orbital beacons and dust supply parallax. With the thrusters
        // idle nothing streams past the pilot, even if the HUD clock runs.
        bool lane=inst.offset.w==4.;
        float z=lane?700.+floor(id*.25)*291.:110.+rand(id+27.)*3150.;
        float side=mod(id,2.)<1.?-1.:1.;
        float slope=mod(id,4.)<2.?-1.:1.;
        vec2 offset=lane?vec2(side*(320.+.074*z),slope*(134.+.061*z)):
                          vec2(radial.x,radial.z)*(244.+1150.*k);
        p=scene.mouth.xyz+vec3(offset+vec2(-.127,-.023)*z,z);
        float dist=length(scene.eye.xyz-p);
        float fade=scene.channel.x*(1.-smoothstep(0.,4.,scene.mouth.w))*smoothstep(75.,285.,dist);
        if(lane){
            float pulse=exp2(-13.*abs(fract(.37*t+z*.00045)-.5));
            tint=vec4(slope<0.?vec3(.28,.88,1.):vec3(1.,.70,.31),(.68+.32*pulse)*fade);
            size=28.+10.*pulse;
        }else{
            tint=vec4(mix(vec3(.52,.74,1.),vec3(1.,.87,.52),q),.52*fade*(1.-smoothstep(850.,1900.,dist)));
            size=.6+1.8*q;
        }
    }else if(inst.offset.w==2.){
        float f=fract(t*.91+q);
        p=scene.eye.xyz+vec3(radial.x*(52.+71.*k),radial.z*(52.+71.*k),f*590.-530.);
        vec3 across=vec3(radial.z,-radial.x,0.);
        p+=across*uv.x*(.23+.79*k);
        p.z+=uv.y*(7.+38.*k);
        tint=vec4(mix(vec3(.49,.89,1.),vec3(1.,.77,.62),k),sin(f*3.141593)*scene.space.z);
        gl_Position=scene.vp[gl_ViewIndex]*vec4(p,1.);
        return;
    } else if(inst.offset.w==1.){
        float f=max(0.,t-k*.31);
        vec3 source=(scene.light.z==4. || scene.controls.w>.5)?scene.touchdown.xyz:scene.mech.xyz;
        p=source+radial*(10.+f*(11.+32.*q));
        p.y+=1.+f*(4.+k*13.)-2.4*f*f;
        size=2.+f*(3.+q*5.);
        tint=vec4(mix(vec3(.86,.61,.34),vec3(.6,.88,.95),k),smoothstep(0.,.14,f)*(1.-smoothstep(.65,2.62,f))*.78);
    } else if(inst.offset.w==3.){
        vec4 stepHit=scene.footDust[gl_InstanceIndex/16];
        if(stepHit.w<=0.){gl_Position=vec4(2.,2.,2.,1.);return;}
        float age=stepHit.z;
        p=vec3(stepHit.x,scene.touchdown.y+.52+age*(1.7+3.2*k),stepHit.y);
        p+=radial*(3.+age*(4.5+9.*q)*stepHit.w);
        p.z+=age*(1.5+2.5*k);
        size=1.3+age*(2.3+2.6*k);
        tint=vec4(mix(vec3(.62,.59,.55),vec3(.88,.82,.71),q),
                  .45*stepHit.w*smoothstep(0.,.08,age)*(1.-smoothstep(.19,.96,age)));
    } else {
        float age=fract(t*.54+k);
        p=vec3(scene.mech.x,0.,scene.mech.z)+radial*(5.+age*(23.+16.*q));
        p.y+=1.+age*(3.+11.*k);
        size=4.+9.*age;
        tint=vec4(mix(vec3(1.,.58,.19),vec3(.79,.75,.68),smoothstep(.08,.51,age)),scene.light.y*(1.-age));
    }
    vec3 toward=normalize(scene.eye.xyz-p);
    vec3 side=normalize(cross(vec3(0,1,0),toward));
    p+=(side*uv.x+cross(toward,side)*uv.y)*size;
    gl_Position=scene.vp[gl_ViewIndex]*vec4(p,1.);
}
