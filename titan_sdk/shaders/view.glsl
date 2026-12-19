layout(push_constant) uniform Push {
    mat4 vp;
    vec4 eye; // w = encode for non-sRGB 8-bit output
    vec4 base;
    vec4 glowMetal;
    vec4 surface; // roughness, normal strength, clearcoat, coat roughness
} pc;

vec3 outputRGB(vec3 c) {
    c = clamp(c, 0.0, 1.0);
    if (pc.eye.w < 0.5) return c;
    return mix(12.92*c, 1.055*pow(c,vec3(1./2.4))-.055, step(vec3(.0031308),c));
}
vec3 film(vec3 x) {
    return outputRGB((x*(2.51*x+.03))/(x*(2.43*x+.59)+.14));
}
