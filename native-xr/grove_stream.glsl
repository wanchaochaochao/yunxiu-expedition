struct Node {vec3 center; uint kind; vec3 radius; uint owner; uvec4 data;};
struct Object {vec4 sphere; uvec4 draw;};
struct DrawCommand {uint count,instances,start,vertex,part;};
layout(std430,binding=4) readonly buffer Nodes {Node nodes[];};
layout(std430,binding=5) readonly buffer Parts {Object parts[];};
layout(std430,binding=6) buffer Work {uint queue[];};
layout(std430,binding=7) buffer Stats {
    uvec4 dispatch[64]; // x/y/z indirect group counts, w exact node count
    uint triangles, rejected, recovered, emitted;
    uint counts[];
};
layout(std430,binding=8) writeonly buffer Commands {DrawCommand commands[];};
layout(std430,binding=10) buffer Mask {uint mask[];};
