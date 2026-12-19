#ifndef YUNXIU_WATER_GLSL
#define YUNXIU_WATER_GLSL

// Web createFallsAnimator: offset.y = base - (seconds * fallsScroll % 1).
// YVR1 already contains the base transform. Retain signed glTF currents,
// including the four reverse-UV sheets. Code zero also covers static spray.
vec2 waterUV(uint code, vec2 tex, float seconds) {
    if (code > 0u && code < 245u) {
        float phase = seconds * (float(int(code) - 110) * 0.01);
        tex.y -= phase - trunc(phase);
    }
    return tex;
}

// Fine, world-anchored ripples on the original vertex-coloured surfaces.
// +Z is downstream through the two bridges to the south lip of Qingling.
// Keep the primary hue and alpha. Foam and glints have their own meshes.
vec3 waterColor(uint code, vec3 world, float seconds, vec3 rgb) {
    bool river = code == 248u || code == 249u;
    vec2 p = world.xz;
    if (river) p.y -= 1.65 * seconds;
    float t = seconds * (river ? 0.23 : 1.0);
    if (code == 246u) p *= 1.65;
    float a = sin(dot(p, vec2(0.67, 2.37)) - 1.57*t);
    float b = sin(dot(p, vec2(-1.31, 4.27)) - 2.08*t + a);
    float c = sin(dot(p, vec2(2.95, 6.59)) - 2.72*t + 1.18*b);
    float wave = a*0.38 + b*0.40 + c*0.22;
    if (code == 247u || code == 249u) return rgb*(0.98 + 0.25*wave);
    float crest = smoothstep(0.68, 1.0, wave);
    return rgb*(1.0 + 0.085*wave) + vec3(0.043,0.060,0.069)*crest;
}
#endif
