#version 450
#include "view.glsl"
layout(location=0) in vec3 ribbon;
layout(location=0) out vec4 result;
void main(){
    float age=clamp(ribbon.y,0.,1.);
    float u=ribbon.x+.065*age*age;
    float line=exp(-abs(u-.967)*104.);
    float echo=exp(-abs(u-.88)*82.);
    float field=smoothstep(.03,.85,u)*(1.-smoothstep(.89,1.,u));
    float alpha=(.42*field+line+.29*echo)*ribbon.z*pow(1.-age,1.5);
    vec3 rgb=mix(vec3(.01,.37,1.),vec3(1.,.19,.016),pc.base.x);
    rgb=mix(rgb,vec3(.91,1.,1.),line);
    float fade=smoothstep(3.,16.,1./gl_FragCoord.w);
    result=vec4(outputRGB(rgb)*alpha*fade,0.);
}
