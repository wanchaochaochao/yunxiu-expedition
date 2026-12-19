#version 450
layout(location=0) flat in uint leaf;
layout(location=0) out uint visibility;
void main(){
    uint t=uint(gl_PrimitiveID);
    visibility=((leaf+(t>>8u))<<10u)|((t&255u)<<1u)|(gl_FrontFacing?0u:1u);
}
