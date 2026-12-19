#version 450
precision highp float;
precision highp int;
layout(constant_id=0) const bool encoded=false;
layout(location=0) in vec4 wake;
layout(location=1) in mediump vec4 flame;
layout(location=2) flat in mediump vec4 body;
layout(location=0) out mediump vec4 result;

float eddy(vec2 p){
    vec2 f=fract(p);
    f=f*f*(3.-2.*f);
    vec4 x=fract((dot(floor(p),vec2(1.,73.))+vec4(0.,1.,73.,74.))*.1031);
    x*=x+33.33;
    x=fract((x+x)*x);
    return mix(mix(x.x,x.y,f.x),mix(x.z,x.w,f.x),f.y)-.5;
}
void main(){
    mediump vec3 light;
    if(body.a>=3.5){
        mediump float r2=dot(wake.xy,wake.xy), r=sqrt(r2);
        mediump float scale=body.a<4.5?1.:.53;
        mediump vec3 core=mix(body.rgb,vec3(1.,.93,.79),.79);
        light=(vec3(1.,.135,.025)*exp2(-7.8*r2)*.23*scale
             +body.rgb*exp2(-13.8*r)*1.32+core*exp2(-418.*r2)*2.05)
              *(1.-smoothstep(.63,1.,r));
    }else if(body.a<.5){
        float dist=wake.x, y=wake.y, born=wake.z, age=wake.w;
        float slow=eddy(vec2(born*1.9,y*2.15+.29*age));
        float shear=eddy(vec2(born*4.1+.43*slow,y*4.2-.42*age));
        float u=y-(1.-exp2(-.64*dist))*(.54*slow+.35*shear);
        float fine=eddy(vec2(born*9.4+slow,u*8.+.53*age));
        float heat=clamp(.46+.55*slow+.64*shear+.88*fine,0.,1.);
        float filament=exp2(-1.6*u*u)*(.04+2.6*heat*heat);
        float hot=exp2(-.18*dist);
        light=vec3(1.,.095,.009)*filament*.35
             +vec3(1.,.30,.046)*exp2(-6.5*u*u)*(.085+.56*heat)
             +mix(vec3(1.,.41,.079),vec3(1.,.82,.53),hot)
              *exp2(-8.2*abs(u+.09*fine))*(.34+1.1*hot);
    }else{
        mediump float y2=wake.y*wake.y;
        mediump float fade=1.-wake.x;
        light=(body.rgb*(.87*exp2(-28.*y2)+.19*exp2(-6.7*y2))+.135*exp2(-61.*y2))
              *(fade*(.49+.51*fade));
    }
    light*=flame.x;
    if(encoded) light=sqrt(max(light,vec3(0.)))*.75;
    result=vec4(light,0.);
}
