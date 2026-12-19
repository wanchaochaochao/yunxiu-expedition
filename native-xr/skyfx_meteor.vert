#version 450
#extension GL_EXT_multiview : require
layout(push_constant) uniform Eyes { mat4 projection[2]; };
layout(location=0) in vec4 orbit;   // meridian time, lane, degrees per second, mass
layout(location=1) in vec4 extent;  // entry, fade length, exit, trail length
layout(location=2) in vec4 tint;    // linear color and kind
layout(location=3) in vec4 parcel;  // random phase, lifetime, drag, transverse spread
layout(location=0) out vec4 wake;
layout(location=1) out mediump vec4 flame;
layout(location=2) flat out mediump vec4 body;
const float rad=.01745329252;
// Equivalent to cloud-sect/src/meteors.js::skyPoint, evaluated directly in
// Cartesian space. No azimuth wrap or shared radiant above the horizon.
vec3 skyPoint(float u,float lane){
    float rim=max(0.,abs(u)-20.);
    float v=lane*(1.+.18*tanh(u/32.)+.00009*rim*rim)-.0043*u*u;
    float r=max(.0001,length(vec2(u,v)));
    float a=.15*rad*(r-45.), k=sin(r*rad)/r;
    float c=cos(a),s=sin(a);
    return vec3((-u*c+v*s)*k,cos(r*rad),(v*c+u*s)*k);
}
void main(){
    mat4 m=projection[gl_ViewIndex];
    float elapsed=mod(m[0].z-orbit.x+14.,34.)-14.;
    float theta=elapsed*orbit.z;
    float burning=smoothstep(extent.x,extent.x+extent.y,theta)*(1.-smoothstep(extent.z-25.,extent.z,theta));
    float lane=orbit.y, mass=orbit.w;
    int kind=int(tint.w);
    bool head=gl_VertexIndex>=1000;
    if(burning<.002 || (abs(theta)>112. && !head)){
        gl_Position=vec4(2.,0.,0.,1.);
        return;
    }
    float width, power;
    float span=min(extent.w,theta-extent.x);
    if(kind==0){
        width=mass;
        power=mass*burning*(.94+.075*sin(13.*elapsed)+.04*cos(24.*elapsed));
    }else if(kind==1){
        width=.04+.126*mass;
        power=burning*min(1.72,mass*3.23+.065)*(.83+.16*cos(elapsed*parcel.y+parcel.x)+.066*sin(elapsed*13.6+parcel.x));
    }else if(kind==2){
        // Positive velocity even at maximum drag. Debris never drifts back
        // against its parent and new embers emerge along the existing path.
        float age=fract(parcel.x+(elapsed+14.)/parcel.y);
        float dt=age*parcel.y;
        theta-=orbit.z*dt*(parcel.z+.19*age);
        lane+=mass*parcel.w*(1.-exp(-dt*.69))*(.47+.55*age)+.28*age*age*sign(lane);
        power=burning*mass*smoothstep(0.,.34,dt)*(1.-smoothstep(.22,1.,age));
        width=(.035+.024*parcel.x)*(1.+age);
        span*=.64+1.47*age;
    }else{
        power=burning*parcel.z*(.55+.33*sin(elapsed*2.+parcel.x));
        width=mass;
    }
    int index=head?gl_VertexIndex-1000:gl_VertexIndex;
    float fraction=float(index>>1)/(head?1.:kind==0?32.:kind==1?6.:1.);
    float lateral=float((index&1)*2-1);
    float behind=head?0.:fraction*span;
    float u=theta-behind;
    vec3 dir=skyPoint(u,lane);
    vec3 ahead=skyPoint(u+.25,lane);
    vec3 side=normalize(cross(dir,ahead));
    // At the eastern fringe (<10 degrees above the horizon), the curved
    // original chart can briefly increase X. Ignite after that turning point.
    power*=smoothstep(.00004,.00043,dir.x-ahead.x);
    power*=smoothstep(.035,.125,dir.y)*(1.-smoothstep(.984,1.,dir.y));
    if(head){
        float x=2.*fraction-1.;
        float radius=kind==0?3.65*mass:width*8.2;
        dir+=rad*radius*(lateral*side+x*cross(side,dir));
        wake=vec4(x,lateral,0.,0.);
    }else if(kind==0){
        float radius=mass*(.29+1.04*(1.-exp(-behind*.16))+.012*behind);
        dir+=rad*(lateral*2.6*radius)*side;
        // Label gas by its emission time. The derivative of the lag integral
        // remains >1, so the whole wake advances westward while cooling.
        float age=(1.85*behind+8.*log(1.+behind*.2))/orbit.z;
        float born=elapsed+orbit.x*.37-age;
        wake=vec4(behind,lateral*2.6,born,age);
        power*=pow(max(0.,1.-fraction),1.55);
    }else{
        float halfWidth=(1.-.44*fraction)*width;
        float filtered=sqrt(halfWidth*halfWidth+.0026);
        dir+=rad*lateral*3.6*filtered*side;
        power*=halfWidth/filtered;
        wake=vec4(fraction,lateral,0.,0.);
    }
    body=vec4(tint.rgb,head?4.+float(kind):float(kind));
    flame=vec4(power,mass,0.,0.);
    gl_Position=m*vec4(dir,1.);
    gl_Position.z=m[3].z;
}
