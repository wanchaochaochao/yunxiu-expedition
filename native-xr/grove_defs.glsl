layout(std430,set=0,binding=0) readonly buffer Config { mat4 clip[2]; mat4 prev[2]; vec4 eyeFocal; vec4 info; } cfg;
layout(std430,set=0,binding=1) buffer Depth {uint z[];};
layout(std430,set=0,binding=2) readonly buffer Last {uint lastZ[];};
layout(std430,set=0,binding=3) readonly buffer Faces {vec4 faces[];};
layout(push_constant) uniform Push { uint level,phase,faceCount,root; } pc;
