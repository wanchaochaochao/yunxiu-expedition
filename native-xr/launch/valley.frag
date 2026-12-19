#version 450
#define FRAGMENT
#include "uniform.glsl"
layout(location=0) in vec3 ground;
layout(location=1) in vec3 slope;
layout(location=2) in vec3 sight;
layout(location=3) in float vapor;
layout(location=0) out vec4 color;
float noiseAt(vec2 p,float m){return textureLod(atlas,p*vec2(.5,1.),m).a;}
void main(){
    float range=length(sight);
    vec3 dir=sight/max(.01,range);
    float outer=max(abs(ground.x)/30000.,max(ground.z/34000.,-ground.z/12500.));
    float fade=(1.-smoothstep(.5,1.,outer))*(1.-smoothstep(9000.,26500.,range));
    float curveWeight=scene.planetZ.w;
    if(curveWeight>0.){
        // Don't let the far side of the curved patch project back through
        // the horizon. Include the stereo eye in the surface normal.
        vec3 radial=sight+(scene.eye.xyz-scene.mech.xyz)
                    -scene.globe.xyz*(scene.planetX.w/scene.globe.w);
        float facing=-dot(normalize(radial),dir);
        fade*=mix(1.,smoothstep(.005,.16,facing),curveWeight);
    }
    if(fade<=0.)discard;
    vec3 mist=vec3(0.);
    if(vapor>.001){
        // Sunward edges are warm, with cool blue scattered light in shadow.
        vec2 p=ground.xz;
        float lod=clamp(log2(max(range,1.)*.0025),0.,5.);
        float coarse=noiseAt(p*.00053,lod);
        float bump=noiseAt(p*.0014,lod);
        float detail=noiseAt(p*.0052,lod);
        float occlusion=noiseAt((p+vec2(-16.,6.))*.00053,lod);
        float scatter=.41+.0047*(ground.y+164.)+.72*(coarse-occlusion)
                       +.46*(bump-.5)+.22*(detail-.5)+dot(slope,vec3(-.24,.05,.095));
        mist=mix(vec3(.22,.31,.51),vec3(.83,.76,.79),smoothstep(-.20,.93,scatter));
        mist=mix(mist,vec3(.86,.83,.84),.5*smoothstep(460.,2800.,range));
        if(curveWeight>0.){
            // The edge of a bank follows a fixed geographic contour, so
            // the coast below remains visible through moving gaps.
            float macro=noiseAt(p*.000037,max(0.,lod-3.));
            float body=noiseAt(p*.000116,max(0.,lod-2.));
            float cover=.54*macro+.31*body+.15*coarse;
            float edge=smoothstep(.32,.63,cover);
            float shadow=noiseAt((p+vec2(-210.,95.))*.000037,max(0.,lod-3.));
            float light=smoothstep(-.4,.48,.83*(macro-shadow)+.45*(body-.5)+.35*(scatter-.47));
            vec3 high=mix(vec3(.31,.43,.60),vec3(.98,.91,.86),light);
            mist=mix(mist,high,curveWeight*.85);
            fade*=mix(1.,.11+.89*edge,curveWeight*vapor);
        }
        if(vapor>.998){color=display(mist,fade);return;}
    }
    vec2 q=ground.xz+ground.y*vec2(.16,.57);
    float mip=clamp(log2(max(range,1.)*.00065),0.,6.);
    float n=noiseAt(q*.00054,mip);
    float rock=noiseAt(q*.0021+vec2(.16,.4)*n*.012,mip+1.);
    float cracks=noiseAt(q*.008,mip+2.);
    vec3 N=normalize(slope+vec3(n-.5,rock-.53,cracks-.51)*.37);
    vec3 light=normalize(vec3(-.73,.60,.31));
    float lum=.26+.8*max(0.,dot(N,light));
    float clouds=noiseAt(q*.000103,2.);
    vec3 forest=mix(vec3(.055,.15,.15),vec3(.36,.52,.33),smoothstep(.16,.84,.63*rock+.37*n));
    forest=mix(forest,vec3(.82,.51,.20),smoothstep(.6,.8,.7*n+.3*clouds)*.46);
    vec3 c=forest*lum*vec3(1.13,1.,.87);
    c+=vec3(.065,.078,.125)*(.6+.4*N.y);
    c*=1.-.30*smoothstep(.54,.76,clouds);
    float haze=1.-exp2(-range*.00026);
    vec3 air=mix(vec3(.44,.59,.77),vec3(.97,.84,.73),smoothstep(.15,.97,-.65*dir.x-.6*dir.z));
    c=mix(c,air,haze*.94);
    color=display(mix(c,mist,vapor),fade);
}
