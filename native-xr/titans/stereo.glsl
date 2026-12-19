// Shared by both eyes and all three pipelines. SDK bones, strips, nozzles
// and salvos stay in actor space even while the carrier is moving.
#extension GL_EXT_multiview : require
#include "view.glsl"
layout(std430,set=0,binding=0) readonly buffer Pose {
    mat4 vp[2];
    mat4 model;
    vec4 fx; // machine, hit flash, dissolve fraction, shield
    mat4 ride; // scaled RIFT in world coordinates, independent of the hull
    mat4 bone[];
};
