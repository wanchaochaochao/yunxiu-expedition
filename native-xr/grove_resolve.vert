#version 450
// One triangle covers both views of the multiview subpass.
layout(location=0) noperspective out vec2 rasterNdc;
void main(){
    gl_Position=vec4(gl_VertexIndex==1 ? 3. : -1., gl_VertexIndex==2 ? 3. : -1.,0.,1.);
    // w=1, full viewport. Interpolate the actual sample position in each view.
    rasterNdc=gl_Position.xy;
}
