// Shared by the forward pass and triangle-ID resolve. Both provide
// texture gradients, the original interpolants and the rasterized face.
    vec4 a=texel*color;
    if(cutout && a.a<emit.a)discard;
    if(materialClass!=3u && (flags&255u)==0u){
        float face=YX_FRONT?1.:-1.;
        geom*=face;
        vec3 n=geom;
        uint bits=surface.z>>24;
        vec4 factors=unpackUnorm4x8(surface.x);
        float metal=materialClass==4u ? 0. : factors.x,rough=factors.y,ao=1.;
        if(materialClass>=4u || (materialClass!=1u && (bits&1u)!=0u)){
            vec4 nr=textureGrad(normalRough,uv,du,dv);
            n=perturb(geom,nr.rgb,factors.z,face,dx,dy,du,dv);
            if((bits&2u)!=0u)rough*=nr.a;
        }
        if(materialClass<4u && materialClass!=1u && (bits&4u)!=0u){
            vec4 mr=textureGrad(dataMap,uv,du,dv);
            metal*=mr.b;rough*=mr.g;
        }
        if(materialClass==0u && (bits&32u)!=0u)ao=textureGrad(dataMap,secondaryUV,su,sv).r;
        vec3 emission=emit.rgb;
        if(materialClass<4u && (bits&8u)!=0u)emission*=texel.rgb;
        if(materialClass==0u && (bits&16u)!=0u)emission*=textureGrad(emissive,secondaryUV,su,sv).rgb;
        float geometryRoughness=max(max(slope.x,slope.y),slope.z);
        rough=min(1.,max(.0525,rough)+geometryRoughness);
        a.rgb=shade(a.rgb,n,geom,metal,rough,ao,materialClass>=4u ? 1. : factors.w,geometryRoughness,emission);
        uint water=(flags>>8)&255u;
        if(materialClass==0u && water>=245u)a.rgb=waterColor(water,world,eyeTime.w,a.rgb);
        a.rgb=filmic(a.rgb);
    }else{
        // The sky, celestial bodies and cloud atlas are display-authored.
        a.rgb+=emit.rgb;
    }
    if(encode)a.rgb=mix(12.92*a.rgb,1.055*pow(max(a.rgb,vec3(0.)),vec3(1./2.4))-.055,greaterThan(a.rgb,vec3(.0031308)));
    result=a;
