#version 450
precision highp float;
precision mediump int;
layout(set=0,binding=0) uniform sampler2D sheet;
layout(constant_id=0) const bool srgb = true;
layout(constant_id=1) const float portraitStride = 544./4096.;
layout(location=0) in vec2 uv;
layout(location=1) in mediump vec4 color;
layout(location=2) flat in float portrait;
layout(location=0) out mediump vec4 pixel;
void main() {
    mediump float coverage = texture(sheet,uv).r;
    if(portrait>.5){
        vec2 stepUV=vec2(portraitStride,0.);
        vec3 rgb=vec3(coverage,texture(sheet,uv+stepUV).r,texture(sheet,uv+2.*stepUV).r);
        // The R8 sampler returns the PNG's sRGB values. Only an sRGB
        // swapchain applies the forward transfer function on write.
        if(srgb)rgb=mix(pow((rgb+.055)/1.055,vec3(2.4)),rgb/12.92,lessThanEqual(rgb,vec3(.04045)));
        pixel=vec4(color.rgb*rgb,color.a);
        return;
    }
    pixel = vec4(color.rgb, color.a*coverage);
}
