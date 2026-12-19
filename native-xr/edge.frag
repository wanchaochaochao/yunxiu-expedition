#version 450
// Spatial edge reconstruction. No previous frames or per-sample shading.
layout(binding=0) uniform sampler2DArray patchColor;
layout(push_constant) uniform Patch {
    ivec2 origin;
    int layer;
    float pad;
    vec2 center;
    vec2 inverseRadius;
};
layout(location=0) out vec4 result;

// Pick the strongest local contrast, including isoluminant boundaries.
// Keep this channel fixed throughout the directional search.
vec3 axis;
float signal(vec3 v){return dot(v,axis);}
vec3 rgb(ivec2 p){
    return texelFetch(patchColor,ivec3(p,layer),0).rgb;
}
float at(ivec2 p){return signal(rgb(p));}

// A one-pixel stripe can swap foreground and background between the two
// samples at a step. The pair average alone would see no change at all.
float stepDelta(ivec2 q,ivec2 normal,float c,float other){
    float a=at(q),b=at(q+normal);
    float slope=c-other;
    float delta=.5*(a+b-c-other);
    if(abs(delta)<=.27*abs(slope) && (a-b)*sign(slope)<-.55*abs(slope))
        return -.5*slope;
    return delta;
}

void main(){
    vec2 d=(gl_FragCoord.xy-center)*inverseRadius;
    float r2=dot(d,d);
    if(r2>=1.)discard;
    ivec2 p=ivec2(gl_FragCoord.xy)-origin;
    const ivec2 x=ivec2(1,0),y=ivec2(0,1);
    vec3 a=rgb(p);
    vec3 W=rgb(p-x),E=rgb(p+x),N=rgb(p-y),S=rgb(p+y);
    vec3 hi=max(a,max(max(W,E),max(N,S)));
    vec3 lo=min(a,min(min(W,E),min(N,S)));
    vec3 span=hi-lo;
    axis=span.r>=max(span.g,span.b) ? vec3(1,0,0)
        : (span.g>=span.b ? vec3(0,1,0) : vec3(0,0,1));
    float threshold=max(.003,.155*signal(hi));
    if(signal(span)<threshold)discard;
    float c=signal(a);
    float w=signal(W),e=signal(E),n=signal(N),s=signal(S);
    // Estimate curvature along each axis. Follow the edge tangent rather
    // than averaging across both axes, especially on thin ridge trim.
    float nw=at(p-x-y),ne=at(p+x-y),sw=at(p-x+y),se=at(p+x+y);
    float h=2.*abs(n+s-2.*c)+abs(nw+sw-2.*w)+abs(ne+se-2.*e);
    float v=2.*abs(w+e-2.*c)+abs(nw+ne-2.*n)+abs(sw+se-2.*s);
    bool horizontal=h>=v;
    float neg=horizontal?n:w, pos=horizontal?s:e;
    bool minus=abs(c-neg)>abs(c-pos);
    float other=minus?neg:pos;
    float grad=abs(other-c);
    if(grad<threshold*.65)discard;
    ivec2 normal=(horizontal?y:x)*(minus?-1:1);
    ivec2 along=horizontal?x:y;
    float stop=grad*.27;
    // Search both ways for the nearest step in this edge. Straight runs
    // with no detected step, including parallel 1-pixel lines, stay intact.
    const float outside=24.;
    float left=outside,right=outside,dl=0.,dr=0.;
    const int taps[8]=int[](1,2,3,4,6,9,13,18);
    for(int i=0;i<8;i++){
        int k=taps[i];
        if(left==outside){
            ivec2 q=p-along*k;
            dl=stepDelta(q,normal,c,other);
            if(abs(dl)>stop)left=float(k);
        }
        if(right==outside){
            ivec2 q=p+along*k;
            dr=stepDelta(q,normal,c,other);
            if(abs(dr)>stop)right=float(k);
        }
        if(left<outside && right<outside)break;
    }
    if(left==right || (left<right?dl:dr)*(c-other)>=0.)discard;
    float blend=(.5-min(left,right)/(left+right))*(1.-smoothstep(.64,1.,r2));
    if(blend<.01)discard;
    result=vec4(mix(a,rgb(p+normal),blend),1.);
}
