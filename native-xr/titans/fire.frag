#version 450
#include "view.glsl"
layout(location=0) in vec2 p;
layout(location=1) flat in vec2 flight;
layout(location=2) flat in vec4 cue;
layout(location=0) out vec4 result;
float wire(float x,float w,float aa){return 1.-smoothstep(w,w+aa,abs(x));}
// Original hot-metal wheel from combat.js. The same geometry, scaled down,
// marks each of the six palms while its launch socket is charging.
vec3 eclipse(float r,float angle,float aa){
    float phase=angle+cue.x*.26;
    float spokes=cos(phase*24.);
    float fold=mod(phase,1.047198)-.523599;
    float corona=.19*exp(-abs(r-.82)*12.)+.27*exp(-abs(r-.68)*34.);
    float rim=wire(r-.84,.002,aa)+wire(r-.82,.006,aa)+wire(r-.65,.003,aa);
    float rays=smoothstep(.846,.86,r)*(1.-smoothstep(.88,1.,r))*
         (.72*pow(abs(cos(phase*36.)),16.)+.2*spokes*spokes);
    float markings=wire(r-.756,.028,aa)*step(.48,sin(phase*84.))
                  +.8*wire(r-.71,.01,aa)*step(.08,spokes);
    float lattice=wire(r*cos(fold)-.544,.001,aa)+wire(r*cos(.523599-abs(fold))-.544,.001,aa);
    float cracks=smoothstep(cue.z-.13,cue.z+.05,abs(p.x)+.06*spokes);
    float f=(corona+rim+rays+.7*markings+.62*lattice)*cracks*cue.y;
    vec3 c=mix(vec3(1.,.17,.013),vec3(1.,.86,.39),clamp(f*.76,0.,1.));
    return c*f;
}
void main(){
    float l=length(p);
    float code=flight.x;
    float age=fract(code);
    float gain=cue.w;
    vec3 c;
    if(code<2. || (code>=6. && code<8.)){
        float z=max(-p.x,0.);
        float wave=.88+.12*sin(2.*p.x+code*27.+p.y*1.3);
        float line=abs(p.y+.08*sin(z*1.6+code*31.)*min(z,1.));
        float tail=exp(-.31*z-3.*line)*smoothstep(0.,.8,z)*wave;
        tail*=1.-smoothstep(.4,1.,z/flight.y);
        float glow=exp(-1.32*l*l);
        if(code<0.) {
            float column=exp(-1.8*line*line-.16*z)*smoothstep(0.,.35,z);
            column*=1.-smoothstep(.42,1.,z/flight.y);
            c=vec3(.075,.49,1.)*(glow*2.+column*wave*1.7)
              +vec3(.6,.94,1.)*(exp(-3.*l*l)+pow(column,3.));
            gain=1.;
        }else{
            c=vec3(1.,.105,.006)*(glow*2.8+tail*3.);
            c+=vec3(1.,.85,.34)*(1.-smoothstep(.12,.86,l));
            c+=vec3(.6,.032,.003)*exp(-.55*l*l);
            if(code>=7.)c=c.bgr*vec3(.5,1.4,1.);
            if(code>=6.)gain*=1.-smoothstep(.06,1.,age);
        }
        gain*=1.-smoothstep(2.,3.,max(abs(p.y),p.x));
    }else{
        float angle=atan(p.y,p.x+.000001);
        float aa=max(.0015,fwidth(l));
        gain*=1.-smoothstep(.98,1.,l);
        if(code<3.){
            c=eclipse(l,angle,aa);
        }else if(code<5.){
            float hot=1.-smoothstep(0.,.37,age);
            float core=exp(-56.*l*l);
            float streak=exp(-abs(p.y)*125.)*(1.-smoothstep(0.,.98,abs(p.x)));
            float flash=exp(-6.7*l*l)*.38+(1.4*core+.91*streak)*(.49+.64*hot);
            c=mix(code>=4.?vec3(.045,.54,1.):vec3(1.,.18,.012),vec3(1.,.92,.68),min(1.,core+streak));
            gain*=flash*(1.-smoothstep(.07,1.,age));
        }else if(code<6.){
            float d=l-.86+.012*sin(19.*angle);
            c=vec3(1.,.34,.045)*(.6*exp(-abs(d)*21.)+wire(d,.005,aa));
            gain*=1.-age;
        }else{
            float t=cue.x+age*6.;
            float cloud=sin(8.*p.x+t+2.*sin(6.*p.y+t))+cos(9.*p.y-t+.8*cos(p.x*18.+t));
            float heat=clamp(1.-l+.12*cloud,0.,1.);
            c=mix(vec3(1.,.028,.002),vec3(1.8,.78,.083),heat);
            gain*=.42*heat*heat*(1.-smoothstep(0.,.92,age));
        }
    }
    result=vec4(outputRGB(c)*gain,0.);
}
