// Shared by the skinned armour, cabin and boarding deck. The first two
// columns are the actual eyes in aperture space. The last two give the
// centre, facing and half-extents of the original 07 seal.
bool visibleThroughHatch(mat4 portal, vec3 world) {
    vec3 eye=portal[gl_ViewIndex].xyz;
    if(eye.z<=0.)return true; // already through the seal, or the test is off
    vec3 p=world-portal[2].xyz;
    p.z*=portal[2].w;
    if(p.z>0.)return false;
    // Project onto the seal without dividing by ray depth near the threshold.
    vec2 hit=p.xy*eye.z-eye.xy*p.z;
    return all(lessThanEqual(abs(hit),portal[3].xy*(eye.z-p.z)));
}
