// All albedo, emission and light arithmetic is linear. Only the final world
// radiance passes through the same fitted ACES transform as viewer.js.
vec3 filmic(vec3 rgb){
    const mat3 toAP1=mat3(.59719,.07600,.02840, .35458,.90834,.13383, .04823,.01566,.83777);
    const mat3 fromAP1=mat3(1.60475,-.10208,-.00327, -.53108,1.10813,-.07276, -.07367,-.00605,1.07602);
    vec3 x=toAP1*(max(rgb,vec3(0.))*(1.06/.6));
    return clamp(fromAP1*((x*(x+.0245786)-.000090537)/(x*(.983729*x+.432951)+.238081)),0.,1.);
}

vec3 unitVector(vec3 v){
    return v*inversesqrt(max(dot(v,v),1e-24));
}

// YEC1 bakes the environment rotation and filtering. The GPU resolves
// cube faces, including the seam. LOD 5 stores diffuse irradiance / PI.
vec3 probe(vec3 d,float level){
    return textureLod(environmentMap,d,level).rgb*.39;
}
vec3 radiance(vec3 v,vec3 n,float r){
    float a=r*r;
    return probe(mix(reflect(-v,n),n,a*a),r*4.);
}

// Split-sum approximation for prefiltered environment light.
vec2 dfg(float nv,float rough){
    vec4 r=rough*vec4(-1.,-.0275,-.572,.022)+vec4(1.,.0425,1.04,-.04);
    float a=min(r.x*r.x,exp2(-9.28*nv))*r.x+r.y;
    return vec2(-1.04,1.04)*a+r.zw;
}
float pow5(float f){float f2=f*f;return f2*f2*f;}

// Daylight already includes 1/pi. Cancel the GGX distribution's pi here.
// Use correlated Smith visibility and keep grazing angles finite.
// The half vector and Schlick angle depend on the light and eye only.
vec4 sharedHalf(vec3 v,vec3 l){
    vec3 h=unitVector(l+v);
    return vec4(h,pow5(1.-clamp(dot(v,h),0.,1.)));
}
vec3 specular(vec3 n,vec4 hf,float nl,float nv,float rough,vec3 f0,float f90){
    float nh=clamp(dot(n,hf.xyz),0.,1.);
    float a=rough*rough, a2=a*a;
    float denom=1.-nh*nh+nh*nh*a2;
    float ggx=a2/(denom*denom);
    float vis=.5/max(1e-6,nl*sqrt(nv*nv*(1.-a2)+a2)+nv*sqrt(nl*nl*(1.-a2)+a2));
    return mix(f0,vec3(f90),hf.w)*(ggx*vis*nl);
}

// All scene primitives lack authored tangents. Build the frame in world
// space, accounting for both Vulkan's downwards framebuffer Y and the glTF
// loader's inverted normalScale.y for derivative tangents. A collapsed UV
// triangle must preserve the geometric normal, not create NaNs.
vec3 perturb(vec3 n,vec3 sampleN,float strength,float face,vec3 dx,vec3 dy,vec2 du,vec2 dv){
    vec3 p=cross(n,dy),q=cross(n,dx);
    vec3 t=p*du.x-q*dv.x, b=p*du.y-q*dv.y;
    float area=max(dot(t,t),dot(b,b));
    if(area<1e-24)return n;
    vec3 local=sampleN*2.-1.;
    vec3 r=(t*local.x-b*local.y)*(face*strength*inversesqrt(area))+n*local.z;
    return unitVector(r);
}

float visibilityAt(vec3 pos){
    vec3 q=(lightVP*vec4(pos,1.)).xyz;
    float edge=max(max(abs(q.x),abs(q.y)),abs(q.z*2.-1.));
    if(edge>=1.)return 1.;
    float lit=textureLod(shadow,vec3(q.xy*.5+.5,q.z-.000065),0.);
    return mix(.16+.84*lit,1.,smoothstep(.82,1.,edge));
}

vec3 shade(vec3 base,vec3 n,vec3 geom,float metal,float rough,float ao,float specWeight,
           float geometryRoughness,vec3 emission){
    vec3 v=unitVector(eyeTime.xyz-world);
    float nv=clamp(dot(n,v),0.,1.);
    // WebXR uses bouncedSky.position - bouncedSky.target.position.
    const vec3 fill=normalize(vec3(173.,108.,240.));
    float nl=max(0.,dot(n,sunDir.xyz)), nf=max(0.,dot(n,fill));
    vec3 hemi=mix(groundIrr.rgb,skyIrr.rgb,.5+.5*n.y);
    float w=templeVisibility(eyeTime.xyz);

    vec3 diffuse=base*(1.-metal);
    vec3 f0=mix(vec3(.04*specWeight),base,metal);
    float f90=mix(specWeight,1.,metal);
    vec3 sun=key.rgb*visibilityAt(world);
    vec3 direct=diffuse*(sun*nl+bounce.rgb*nf);
    vec3 layer=unpackUnorm4x8(surface.y).rgb;
    float coatRough=min(1.,max(.0525,layer.y)+geometryRoughness);
    float gv=clamp(dot(geom,v),0.,1.);
    vec3 localCoat=vec3(0.);
    if(!outsideTemple && w>0. && inTemple(world)){
        for(int i=0;i<templeCount;i++){
            vec3 d=sockets[i].xyz-world;
            float d2=dot(d,d), r2=d2*sockets[i].w;
            if(r2>=1.)continue;
            vec3 l=d*inversesqrt(max(d2,1e-12));
            float cosine=max(0.,dot(n,l));
            float window=1.-r2*r2;
            vec3 power=lampRGB[i]*(w*window*window/max(d2,.01));
            vec4 hlamp=sharedHalf(v,l);
            if(cosine>0.)direct+=power*(diffuse*cosine+specular(n,hlamp,cosine,nv,rough,f0,f90));
            if(materialClass==5u || (materialClass==0u && layer.x>0.))
                localCoat+=power*specular(geom,hlamp,max(dot(geom,l),0.),gv,coatRough,vec3(.04),1.);
        }
    }
    vec4 hsun=sharedHalf(v,sunDir.xyz), hfill=sharedHalf(v,fill);
    if(nl>0.)direct+=sun*specular(n,hsun,nl,nv,rough,f0,f90);
    if(nf>0.)direct+=bounce.rgb*specular(n,hfill,nf,nv,rough,f0,f90);
    vec3 irradiance=probe(n,5.);
    vec2 ab=dfg(nv,rough);
    vec3 single=f0*ab.x+f90*ab.y;
    float loss=1.-ab.x-ab.y;
    vec3 avg=f0+(1.-f0)/21.;
    vec3 multi=single*avg*loss/max(vec3(1.)-loss*avg,vec3(1e-4));
    vec3 energy=single+multi;
    vec3 envDiffuse=diffuse*(1.-max(max(energy.r,energy.g),energy.b));
    vec3 indirect=diffuse*hemi+(envDiffuse+multi)*irradiance+single*radiance(v,n,rough);
    vec3 lit=direct+indirect*ao+emission;
    // Optional secondary lobes. Keep the geometric normal on the outer coat.
    if(materialClass!=0u && materialClass!=5u)return lit;
    if(materialClass==5u || layer.x>0.){
        float r=coatRough;
        vec2 lut=dfg(gv,r);
        vec3 coat=localCoat+radiance(v,geom,r)*(.04*lut.x+lut.y)*ao;
        float gl=max(0.,dot(geom,sunDir.xyz)), gf=max(0.,dot(geom,fill));
        if(gl>0.)coat+=sun*specular(geom,hsun,gl,gv,r,vec3(.04),1.);
        if(gf>0.)coat+=bounce.rgb*specular(geom,hfill,gf,gv,r,vec3(.04),1.);
        lit=lit*(1.-layer.x*(.04+.96*pow5(1.-gv)))+layer.x*coat;
    }
    if(materialClass==0u && (surface.z&0xffffffu)!=0u){
        vec3 sheen=unpackUnorm4x8(surface.z).rgb;
        float rim=pow5(1.-nv);
        lit+=sheen*(irradiance*ao+sun*nl+bounce.rgb*nf)*mix(rim,.18,layer.z);
    }
    return lit;
}
