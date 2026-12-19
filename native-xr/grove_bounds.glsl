// World-space AABBs projected conservatively into (clip X, clip Y, W).
// Each extent contains every corner. Using independent W extrema is
// conservative for asymmetric/canted eyes as well as a symmetric camera.
vec3 groveExtent(mat4 m,vec3 e) {
    return abs(m[0].xyw)*e.x+abs(m[1].xyw)*e.y+abs(m[2].xyw)*e.z+.025;
}

bool groveOutsideEye(mat4 m,vec3 center,vec3 halfSize) {
    vec4 c=m*vec4(center,1.);
    vec3 r=groveExtent(m,halfSize);
    float farW=c.w+r.z;
    return farW<c.z || any(greaterThan(abs(c.xy)-r.xy,vec2(farW+.003*abs(farW))));
}

bool groveOutside(vec3 center,vec3 halfSize) {
    return groveOutsideEye(cfg.clip[0],center,halfSize) &&
           groveOutsideEye(cfg.clip[1],center,halfSize);
}

bool groveCovered(uint eye,vec3 center,vec3 halfSize,bool history) {
    mat4 m=history?cfg.prev[eye]:cfg.clip[eye];
    vec4 c=m*vec4(center,1.);
    vec3 r=groveExtent(m,halfSize);
    float nearW=c.w-r.z,farW=c.w+r.z;
    if(!(nearW>.12))return false;
    vec2 lo=c.xy-r.xy,hi=c.xy+r.xy;
    vec2 scale=128./vec2(nearW,farW);
    // Expand the candidate as well as insetting the occluder. Points outside
    // one eye alone never reject a cluster from both eyes.
    vec2 low=127.68+min(lo*scale.x,lo*scale.y);
    vec2 high=128.32+max(hi*scale.x,hi*scale.y);
    if(any(lessThan(high,vec2(0.))) || any(greaterThanEqual(low,vec2(256.))))return true;
    uvec2 a=uvec2(clamp(low,vec2(0.),vec2(255.)));
    uvec2 b=uvec2(clamp(high,vec2(0.),vec2(255.)));
    uint span=max(b.x-a.x,b.y-a.y);
    // At most 3x3 reads. Check every intersected tile, not just corners.
    uint mip=uint(max(0,findMSB(max(span,1u)-1u)));
    a>>=mip;b>>=mip;
    uint base=(eye+1u)*87381u-(87381u>>(mip*2u));
    uint width=256u>>mip;
    uint nearest=floatBitsToUint(nearW-.04);
    for(uint y=a.y;y<=b.y;++y)
        for(uint x=a.x;x<=b.x;++x){
            uint index=base+y*width+x;
            uint farthest=history?lastZ[index]:z[index];
            if(farthest>=nearest)return false;
        }
    return true;
}

// Previous-frame occlusion only schedules work. A rejection must always
// pass the current-frame test before the indirect draw can be dropped.
bool groveHidden(vec3 center,vec3 halfSize,bool history) {
    return groveCovered(0u,center,halfSize,history) &&
           groveCovered(1u,center,halfSize,history);
}
