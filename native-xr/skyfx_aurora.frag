#version 450
precision highp float;
precision highp int;
layout(constant_id=0) const bool encoded=false;
layout(location=0) in mediump vec3 mint;
layout(location=1) in mediump vec3 violet;
layout(location=2) in mediump vec3 ray;
layout(location=0) out mediump vec4 result;
void main(){
    mediump float h=ray.x/ray.y;
    mediump float top=max(0.,h),bottom=min(0.,h);
    mediump float green=exp2(-7.1*top)*(exp2(-446.*bottom*bottom)*.76+.24*smoothstep(-.26,.01,h));
    mediump float cyan=top*exp2(-4.66*top);
    mediump float purple=top*top*exp2(-4.06*top);
    mediump vec3 light=(mint*green+vec3(.027,.61,1.)*cyan+violet*purple*3.85)
                       *ray.z*(.74-.74*smoothstep(.98,1.84,h));
    if(encoded) light=sqrt(light)*.58;
    result=vec4(light,0.);
}
