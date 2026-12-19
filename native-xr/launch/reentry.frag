#version 450
#define FRAGMENT
#include "uniform.glsl"
#include "orbital.glsl"
layout(location=0) noperspective in vec3 direction;
layout(location=1) flat in vec3 eyeFromRig;
layout(location=0) out vec4 color;
layout(constant_id=1) const bool localDeck=false;

void main(){
    vec3 d=normalize(direction);
    mat3 fixedAxes=mat3(scene.planetX.xyz,scene.planetY.xyz,scene.planetZ.xyz);
    float R=scene.planetX.w;
    vec3 toCentre=scene.globe.xyz*(R/scene.globe.w)-eyeFromRig;
    float distanceToCentre=length(toCentre);
    vec3 centre=toCentre/distanceToCentre;
    float radius=R/distanceToCentre;
    float altitude=distanceToCentre-R;
    float tangent=sqrt(max(0.,1.-radius*radius));
    float front=dot(d,centre);
    float limb=front-tangent;
    // Optical depth increases along grazing rays. The ground is always the
    // same sphere from the gate, viewed from the current eye and position.
    float air=exp2(-altitude/12600.);
    float weather=1.-smoothstep(1600.,46000.,altitude);
    vec3 stars=(limb<.0001 && air<.98)?universe(d):vec3(0.);
    vec3 c=planet(fixedAxes*d,stars,scene.eye.w,fixedAxes*centre,radius,weather);
    float light=clamp(.5+.5*dot(d.xz,vec2(-.83,-.55)),0.,1.);
    vec3 gold=mix(vec3(.84,.86,.94),vec3(1.,.83,.67),light);
    float skyPath=exp2(min(0.,limb)*6.);
    vec3 sky=mix(vec3(.18,.36,.57),gold,skyPath);
    float incidence=sqrt(max(0.,limb*(front+tangent)));
    float optical=limb<0. ? air*(2.6+4.8*skyPath) : weather*.20/max(.035,incidence);
    c=mix(c,sky,1.-exp2(-optical));
    // Only the open sky transmits the local sky dome. The curved near
    // geometry is drawn afterwards with its own depth and full opacity.
    float opacity=1.;
    if(localDeck){
        // The sky behind the atmosphere is resident from 28.5 s. Keep
        // the same limits in both eyes. Oblique sightlines stay hazy longer.
        float zenith=smoothstep(.0,.72,abs(limb));
        opacity=smoothstep(340.+170.*zenith,605.+155.*zenith,scene.flight.x);
    }
    color=display(c,opacity);
}
