#version 450
#define FRAGMENT
#include "uniform.glsl"
layout(location=0) in vec2 uv;
layout(location=1) flat in vec4 tint;
layout(location=2) flat in vec2 seed;
layout(location=0) out vec4 color;
void main(){
    float mask=1.-smoothstep(.067,1.,dot(uv,uv));
    if(inst.offset.w==4.){
        float r=length(uv);
        float core=1.-smoothstep(.07,.23,r);
        float beam=exp2(-17.*abs(uv.y))+.28*exp2(-19.*abs(uv.x));
        float glow=exp2(-4.*r)+beam;
        color=display(mix(tint.rgb,vec3(1.),core),min(1.,glow*mask+core)*tint.a);
    }else if(inst.offset.w==2. || inst.offset.w==5.) color=display(tint.rgb,mask*tint.a);
    else {
        float fg=texture(atlas,uv*.074+seed).a;
        color=display(tint.rgb*(.76+.47*fg),mask*tint.a*(.23+fg));
    }
}
