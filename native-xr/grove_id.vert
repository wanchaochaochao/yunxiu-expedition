#version 450
#extension GL_EXT_multiview : require
struct Node {vec3 center; uint kind; vec3 extent; uint owner; uvec4 range;};
struct Draw {vec4 x,y,z,base,emit;uvec4 meta,params;};
layout(location=0) in vec3 point;
layout(std430,binding=1) readonly buffer Nodes {Node nodes[];};
layout(std430,binding=2) readonly buffer Objects {Draw draws[];};
layout(std430,binding=7) readonly buffer Config {mat4 clip[2];};
layout(std430,binding=8) readonly buffer InstanceStream {uvec4 rows[];};
layout(location=0) flat out uint leaf;
void main(){
    leaf=uint(gl_InstanceIndex);
    if(leaf>=nodes.length())leaf=rows[(leaf-uint(nodes.length()))*7u].x;
    Draw d=draws[nodes[leaf].owner];
    vec4 p=vec4(point,1.);
    vec3 world=vec3(dot(p,d.x),dot(p,d.y),dot(p,d.z));
    gl_Position=clip[gl_ViewIndex]*vec4(world,1.);
}
