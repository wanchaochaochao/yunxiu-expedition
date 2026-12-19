layout(std140,set=1,binding=0) uniform Daylight {
    mat4 lightVP;
    vec4 eyeTime,sunDir,key,skyIrr,groundIrr,bounce;
};
