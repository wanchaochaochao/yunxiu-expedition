#version 450
#extension GL_EXT_multiview : require
// Three folded curtains, each split into a narrow limb and a high, soft veil.
// Integer azimuth harmonics close the seam between the two southern endpoints.
layout(push_constant) uniform Eyes { mat4 projection[2]; };
layout(location=0) out mediump vec3 mint;
layout(location=1) out mediump vec3 violet;
layout(location=2) out mediump vec3 ray;
const float rad=.01745329252;
void main() {
    int band=gl_InstanceIndex>>1;
    mat4 m=projection[gl_ViewIndex];
    float t=m[0].z*(6.28318530718/34.);
    float u=(float(gl_VertexIndex>>1)/1536.-.5)*6.28318530718;
    int row=(gl_InstanceIndex&1)+(gl_VertexIndex&1);
    float h=row==0?-.26:row==1?.16:1.84;
    vec4 basis=band==0?vec4(30.,5.,.23,1.38):band==1?vec4(17.,3.,2.82,.49):vec4(48.,8.,4.64,.49);
    float seed=basis.z;
    float folds=band==0?4.:band==1?8.:5.;
    float drift=band==0?1.:band==1?-1.:2.;
    float w=u+rad*(3.1*sin(5.*u-t+seed)+.66*sin(12.*u+t+seed));
    float valley=2.*w+.38*sin(4.*w-t+seed)+t+seed;
    float fold=folds*w+.79*sin(3.*w+t+seed)-drift*t+seed*2.5;
    float curl=13.*w+.66*sin(fold+.5)-2.*t+seed;
    float roll=.81+.35*cos(3.*w-2.*t+seed);
    float a=u+roll*(1.04/folds*sin(fold)+rad*1.79*sin(curl))+rad*.36*sin(37.*w+2.*t+seed);
    float ripple=.34*sin(38.*w+2.*t+seed)+.16*sin(80.*w-4.*t+seed)+.079*sin(194.*w-5.*t);
    float el=basis.x+basis.y*(.52*cos(3.*u+seed)+.88*sin(2.*u-seed))+
        5.2*(1.-cos(u))+6.1*sin(valley)+roll*(7.3*cos(fold)+1.72*cos(curl))+ripple;
    float pulse=.60+.198*sin(6.*w-2.*t+seed)+.106*cos(13.*w+3.*t+seed)+.066*cos(30.*w+4.*t);
    float stream=w+rad*(.53*sin(29.*w-2.*t+seed)+.24*cos(65.*w+3.*t));
    float threads=.39*sin(stream*64.-5.*t)+.36*cos(stream*156.-8.*t+seed)
                 +.27*sin(stream*321.-12.*t)+.205*cos(stream*528.-16.*t+seed);
    float power=(.095+pulse*pulse)*(.89+.32*cos(3.*w+2.*t+seed*2.4))*basis.w
                *smoothstep(4.,13.,el)*exp2(threads*1.23);
    float reach=.735+.16*cos(13.*w+2.*t)+.066*sin(33.*w-5.*t+seed)+.105*threads;
    float height=h*reach;
    vec2 sc=vec2(sin(a),cos(a));
    float dist=1./tan(clamp(el,3.,76.)*rad);
    float lean=height*min(1.,.92*dist);
    // Vertical magnetic field lines incline slightly together in world space.
    vec3 d=vec3(sc.x*dist-.025*lean,1.+height,-sc.y*dist-.125*lean);
    float inv=inversesqrt(dot(d,d));
    float south=.5-.5*sc.y, west=.5-.5*sc.x;
    float cool=band==0?.012:band==1?.88:.68;
    float tint=.75*cool+.135+.13*cos(valley+t+seed);
    vec3 color=mix(vec3(.054,1.,.275),vec3(.026,.78,1.),tint);
    color=mix(color,vec3(.082,.41,1.),.73*(1.-west)*south);
    color=mix(color,mix(vec3(.21,.115,1.),vec3(.94,.055,.57),west),smoothstep(.15,1.,south)*(.61+.35*west));
    color.g*=1.-.61*south*west;
    mint=color;
    violet=mix(vec3(.21,.117,1.),vec3(1.,.083,.64),.49+.44*sin(5.*w+t+seed));
    // Homogeneous height restores perspective-correct limb width after the
    // projection onto a constant-radius sphere, including the sharp folds.
    ray=vec3(h*inv,inv,power/(1.+.52*power));
    gl_Position=m*vec4(d*inv,1.);
    gl_Position.z=m[3].z;
}
