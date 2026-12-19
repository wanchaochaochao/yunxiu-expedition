#version 450
#define FRAGMENT
#include "uniform.glsl"
layout(location=0) in vec2 uv;
layout(location=1) flat in int id;
layout(location=2) flat in float phase;
layout(location=0) out vec4 color;
const vec3 blue=vec3(.12,.69,1.);
const vec3 frost=vec3(.78,.97,1.);
const vec3 green=vec3(.18,1.,.57);
const vec3 gold=vec3(1.,.8,.39);
const float tau=6.2831853;
float unit(float v){return clamp(v,0.,1.);}
float pulse(float d,float width,float aa){return 1.-smoothstep(width-aa,width+aa,abs(d));}
float tile(int k,vec2 p,float lod){
    vec2 base=vec2(float(k%4),float(k/4));
    return textureLod(telemetry,(base+clamp(p,.009,.991))*.25,lod).r;
}
float numeric(vec2 p,int slots,float val,float lod){
    // p is in em squares, left-centred. Use the same type as the labels.
    if(abs(p.y)>.5 || p.x<0. || p.x>=float(slots)*.56)return 0.;
    float k=p.x/.56;
    float place=float(slots-1)-floor(k);
    int digit=int(mod(floor(round(val)*pow(10.,-place)+.0005),10.));
    vec2 pos=vec2((fract(k)-.5)*.56+.5,p.y+.5);
    return tile(14,(vec2(digit%4,digit/4)+pos)*.25,lod);
}
// Entire exterior is the live stereo scene. This cylindrical optical layer
// adds subtle calibration marks and rim reflections at 5 m, without a copy.
vec4 panorama(vec2 st){
    float y=st.y;
    float q=st.x*360.;
    float a=max(.02,fwidth(q));
    float edge=min(y,1.-y);
    float w=max(fwidth(y),.00035);
    float leds=pulse(edge-.025,.0009,w);
    float x=abs(fract(q/5.+.5)-.5)*5.;
    float tick=pulse(x,.048,a*.6)*step(edge,.018);
    float annular=exp2(-edge*44.);
    float band=annular*.33+leds*.45+tick*.7;
    float joins=pulse(abs(fract(q/45.+.5)-.5)*45.,.022,a*.56);
    float shade=annular*.07+joins*.046;
    return display(mix(vec3(.11,.33,.53),frost,unit(leds+tick)),unit(band+shade));
}
void main(){
    if(id<0){color=panorama(uv);return;}
    float life=smoothstep(.025+.023*float(id),.54+.026*float(id),scene.pilot.x);
    if(id>=0 && id<=4){
        float pulse=smoothstep(0.,4.,scene.mouth.w)*(1.-smoothstep(23.,26.,scene.mouth.w));
        life*=1.-.51*pulse;
    }
    // Dim the four side instruments while the Earth fills the windscreen.
    // Keep the central flight data and the rest of the cabin online.
    if(id<5 && id!=2) {
        float cruise=smoothstep(26.,34.,scene.optics.z)*(1.-smoothstep(42.,48.,scene.optics.z));
        life*=1.-.80*cruise;
    }
    float t=scene.pilot.w;
    vec2 px=max(fwidth(uv),vec2(.0001));
    float aa=max(px.x,px.y)*.61;
    float lod=clamp(log2(max(px.x,px.y)*450.)-.3,0.,5.);
    vec2 edge=min(uv,1.-uv);
    // Millimetre luminous edge, double laminated outer border, chamfered corner brackets.
    float d=min(min(edge.x,edge.y),min(uv.x+uv.y,2.-uv.x-uv.y)*.707-.031);
    float mask=unit(.5+d/aa);
    float rim=pulse(d-.008,.003,aa);
    float bracket=step(edge.x+edge.y,.154)*pulse(d-.016,.008,aa);
    float glint=exp2(-abs(d)*37.);
    float sheen=.5+.5*cos(uv.y*3.5+uv.x*1.9+phase);
    float scan=fract(t*.266+phase);
    float bar=exp2(-abs(uv.y-scan)*121.);
    vec3 surface=mix(vec3(.006,.050,.123),vec3(.024,.203,.339),.13+.39*sheen+.19*bar);
    vec3 ink=blue;
    float strength=tile(id,uv,lod);
    bool battle=scene.controls.w>.5;
    bool code=(id==5 || id==8 || id==10);
    float value=0.;
    if(code){
        if(uv.y>.17 && uv.y<.965 && uv.x>.046 && uv.x<.96){
            float rate=id==8?.98:id==10?.72:1.29;
            float line=fract(uv.y*(id==5?.62:1.18)+t*rate+phase);
            vec2 p=vec2((uv.x-.046)/.914,line);
            float glyph=tile(15,p,max(lod-.26,0.));
            float group=floor(p.y*18.);
            float hot=fract(group*.38197+phase);
            float tracer=exp2(-abs(fract(.79*t+phase)-uv.y)*47.);
            strength=glyph*(.75+.25*hot)+tracer*.17;
            ink=mix(green,vec3(.73,1.,.71),tracer*.91);
            if(uv.x<.145)ink=blue;
            surface*=vec3(.60,.82,.71);
        }
    }else if(id==0){
        vec2 p=uv-vec2(.5,.57);
        float r=length(p);
        float charge=battle?scene.contact.x:scene.pilot.x;
        float angle=fract(atan(p.y,p.x)/tau-.375)/.75;
        float arc=step(angle,charge)*pulse(r-.300,.012,aa);
        strength+=arc*.92+.52*exp2(-abs(r-.30)*104.)*step(angle,charge);
        value=numeric((uv-vec2(.277,.57))/.267,3,100.*charge,lod);
        ink=mix(frost,charge>.27?blue:vec3(1.,.3,.1),unit(arc+.16));
    }else if(id==1){
        vec2 p=uv-vec2(.498,.553);
        float r=length(p);
        float a=t*1.81;
        vec2 ray=vec2(sin(a),-cos(a));
        float line=dot(p,vec2(-ray.y,ray.x));
        float sweep=exp2(-max(0.,line)*15.)*step(0.,line)*step(.001,dot(ray,p));
        strength+=step(r,.323)*(.48*sweep+.81*pulse(line,.0025,aa)*step(0.,dot(ray,p)));
        vec2 target=battle ? vec2(sin(scene.contact.z),-cos(scene.contact.z))*clamp(scene.contact.w*.002,.04,.27):
                vec2(.136*cos(.37*t),-.156+.04*sin(.61*t));
        if(scene.channel.x>0.){
            vec2 delta=scene.mouth.xy-scene.mech.xy-vec2(0.,48.);
            vec2 bearing=delta*vec2(.45,-.45)/max(420.,scene.mech.z-scene.mouth.z);
            target=mix(target,bearing,scene.channel.x);
        }
        float dot1=length(p-target);
        float lock=pulse(dot1-.039-.009*cos(3.6*t),.004,aa)+exp2(-dot1*88.);
        strength+=lock;
        ink=mix(vec3(.43,.9,1.),battle?vec3(1.,.33,.12):scene.channel.x>0. && scene.mouth.w>=0.?green:gold,step(dot1,.073));
    }else if(id==2){
        int slot=min(2,int(uv.x*3.));
        float numericValue=slot==0?scene.flight.y:slot==1?scene.flight.x:scene.flight.z;
        bool km=slot==1 && numericValue>9999.49;
        if(km)numericValue*=.001;
        float mid=slot==0?.19:slot==1?.50:.807;
        bool wide=km && numericValue>=9999.5;
        vec2 p=vec2((uv.x-mid)/(wide?.082:.098)+(slot==2?.84:wide?1.4:1.12),(uv.y-.536)/.404);
        value=numeric(p,slot==2?3:wide?5:4,numericValue,lod);
        if(slot==1){
            // The distance/altitude unit changes from metres to kilometres.
            vec2 q=(uv-vec2(.612,.70))/vec2(.047,.19);
            if(max(abs(q.x),abs(q.y))<.5)value+=tile(14,(vec2(1,3)+q+.5)*.25,lod+.7);
            if(km && max(abs(q.x+.53),abs(q.y))<.5)value+=tile(14,(vec2(0,3)+q+vec2(1.03,.5))*.25,lod+.7);
        }
    }else if(id==3){
        vec2 p=(uv-vec2(.075,.43))/vec2(.85,.245);
        float level=battle?clamp(scene.flight.y/12.,0.,1.):scene.pilot.y;
        if(min(p.x,p.y)>0. && max(p.x,p.y)<1. && fract(p.x*32.)<.74){
            strength+=p.x<level?.92:.27;
            ink=mix(blue,gold,step(.78,p.x));
        }
    }else if(id==4){
        for(int j=0;j<2;++j){
            float x=uv.x*38.+float(j)*2.;
            float pulse1=sin(x*.43+t*3.8)*sin(1.9*x-t*3.);
            float y=.57+(.125+.052*sin(t))*(pulse1+.29*cos(3.*x+t*2.));
            strength+=pulse(uv.y-y,.005,aa+.013)*.89;
        }
        ink=mix(blue,frost,step(uv.y,.21));
    }else if(id==9 || id==13){
        float gate=exp2(-abs(uv.y-scan)*20.);
        strength*=1.+1.75*gate;
        strength+=.54*bar;
        ink=mix(vec3(.42,.85,1.),frost,gate);
    }else if(id==12){
        for(int i=0;i<4;i++){
            float y=(155.+94.*float(i))/512.;
            float k=i==0?scene.contact.x:i==1?scene.pilot.y:.75+.19*sin(t+float(i));
            strength+=pulse(uv.y-y,.006,aa)*step(.063,uv.x)*step(uv.x,.063+.85*k);
        }
    }else if(id==11){
        vec2 beacon=vec2(.50,.55)+vec2(.346*cos(t),.243*sin(t));
        strength+=1.7*exp2(-length(uv-beacon)*34.);
    }
    float stroke=unit(strength*1.56);
    float white=unit(value*1.55);
    float lamp=unit(rim*.95+bracket);
    float hueShift=.5+.5*sin(phase+t*1.97);
    vec3 base=surface+blue*(.26*glint+.18*bar);
    base=mix(base,ink,stroke);
    base=mix(base,frost,white);
    base=mix(base,mix(blue,frost,.25*bracket+.32*hueShift),lamp);
    float alpha=max(max(white,stroke),max(lamp,.32+.086*sheen+.28*glint+(code?.12:0.)));
    float power=life*mask;
    color=display(base,unit(alpha)*power);
}
