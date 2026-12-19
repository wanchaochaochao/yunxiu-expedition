#version 450
#define FRAGMENT
#include "uniform.glsl"
#include "ascent.glsl"
layout(location=0) noperspective in vec3 direction;
layout(location=1) flat in vec3 gateOrigin;
layout(location=0) out vec4 color;
#include "orbital.glsl"
// Coastal launch at golden hour. The ocean meets the same horizon colour as
// the sky. Its finer ripples and ridge detail fade out with angular size.
vec3 dawn(vec3 d,float t){
    float mu=max(0.,dot(d,sun));
    float air=pow(mu,5.);
    vec3 horizon=mix(vec3(.794,.833,.857),vec3(1.,.888,.732),.18+.82*air);
    float height=max(d.y,0.);
    vec3 blue=mix(vec3(.295,.509,.713),vec3(.108,.26,.50),height);
    vec3 c=mix(horizon,blue,1.-exp2(-4.42*height));
    c+=vec3(1.,.792,.551)*(.19*air+.29*pow(mu,36.)+.43*pow(mu,310.)+smoothstep(.99976,.99995,mu));
    if(d.y>0.){
        // Two cloud decks, with self-shadow along the sun-facing lip.
        vec2 uv=d.xz/(height+.066)*.048+vec2(.00055*t,0.);
        float layer=textureLod(atlas,uv,1.).a;
        float body=.78*layer+.22*textureLod(atlas,uv*2.8,1.4).a;
        float shade=textureLod(atlas,uv+sun.xz*.005,2.4).a;
        float cover=smoothstep(.424,.767,body)*smoothstep(.035,.31,height);
        vec3 cloud=mix(vec3(.69,.736,.794),vec3(1.,.921,.854),clamp(.36+(body-shade)*1.6+air,0.,1.));
        c=mix(c,cloud,cover*.88);
        float silk=textureLod(atlas,uv*vec2(.64,4.)+vec2(.01,.0008*t),2.1).a;
        c=mix(c,vec3(.93,.918,.89),smoothstep(.5,.91,silk)*.26*smoothstep(.04,.23,height));
    }
    float h=scene.eye.y+10.;
    float rise=d.y/max(length(d.xz),.001);
    if(rise<.32){
        if(d.y<0.){
            float dist=h/max(.001,-d.y);
            vec2 sea=d.xz*dist+scene.eye.xz;
            float lod=clamp(log2(dist*.002),0.,5.);
            vec2 ripple=sea*vec2(.00068,.00277)+vec2(.0009*t,.0062*t);
            float wave=textureLod(atlas,ripple,lod).a;
            float foam=textureLod(atlas,sea*.000145,0.).a;
            float crest=textureLod(atlas,ripple*3.55+vec2(.004*t,-.029*t),lod+1.).a;
            vec3 water=mix(vec3(.047,.179,.246),vec3(.177,.41,.477),foam);
            water+=vec3(.14,.19,.236)*(.74*wave+.26*crest);
            float glint=pow(max(dot(d,sun*vec3(1.,-1.,1.)),0.),20.);
            water+=vec3(.989,.824,.612)*glint*(.15+.94*smoothstep(.45,.69,wave*.68+crest*.32));
            water+=.16*smoothstep(.77,.92,wave*.65+crest*.35);
            c=mix(water,horizon,.75*exp2(d.y*6.)+.25*smoothstep(1580.,7900.,dist));
        }
        // Long, uneven peninsulas across the water, not a ring of spires.
        float theta=atan(d.x,-d.z)*.159155;
        for(int i=0;i<3;++i){
            float k=float(i);
            float range=6300.-2250.*k;
            float u=theta+.28*k;
            float ridge=textureLod(atlas,vec2(u,.152*k),5.1).a;
            float rough=textureLod(atlas,vec2(u*(2.+k),.227*k),2.).a;
            float coast=textureLod(atlas,vec2(u,.425+.09*k),7.3).a;
            float peak=(ridge-.49)*(.194-.018*k)+(rough-.5)*.045;
            peak+=.072-.039*k+.051*sin(18.849556*u+.17)+.049*sin(12.56637*u+2.2)+.32*(coast-.5);
            peak=clamp(peak,0.,.306);
            float y=rise+h/range;
            if(y>=0. && y<peak){
                float slope=clamp((textureLod(atlas,vec2(u-.008,.152*k),5.1).a-ridge)*4.,-.4,.4);
                float relief=textureLod(atlas,vec2(u*3.-.22*y,y*.48),1.4).a;
                vec3 stone=vec3(.193,.335,.466)+vec3(.23,.19,.14)*(.54*slope+relief);
                float haze=.701-.152*k+.171*exp2(-27.*y);
                c=mix(c,mix(stone,horizon,haze),smoothstep(0.,.0035,peak-y));
            }
        }
    }
    return c;
}
#include "wormhole.glsl"
void main(){
    vec3 d=normalize(direction);
    float t=scene.eye.w;
    vec3 c=vec3(0.);
    if(scene.space.x<1.) c=risingAir(d,dawn(d,t));
    if(scene.channel.x>.0001){
        c=passage(d,t);
    }else if(scene.space.x>0.){
        vec3 sky=world(d,universe(d),t);
        c=mix(c,sky,scene.space.x);
    }
    color=display(c,1.);
}
