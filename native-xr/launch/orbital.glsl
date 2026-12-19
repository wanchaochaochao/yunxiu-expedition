const vec3 sun=vec3(-.628,.501,.596);
float field(vec2 uv) {return textureLod(atlas,uv,0.).a;}
float square(float t) {return t*t;}
float hash(vec3 p){
    p=fract(p*vec3(.1031,.11369,.13787));
    p+=dot(p,p.yzx+33.33);
    return fract((p.x+p.y)*p.z);
}
vec3 universe(vec3 d){
    // Cartesian cells avoid a polar singularity on head turns.
    vec3 p=d*235.;
    float star=hash(floor(p));
    vec3 delta=fract(p)-.5;
    float point=1.-smoothstep(.01,.133,dot(delta,delta));
    vec2 uv=vec2(atan(d.x,-d.z)*.159155,d.y*.48);
    float haze=field(uv*.5)*.67+field(uv)*.33;
    float disk=d.y-.38*d.x+.24*d.z+.11*(haze-.5);
    float band=1./(1.+disk*disk*14.);
    vec3 c=vec3(.012,.018,.061)+band*haze*haze*mix(vec3(.19,.24,.6),vec3(.63,.2,.48),haze);
    c+=smoothstep(.972,1.,star)*point*mix(vec3(.54,.87,1.), vec3(1.,.8,.57),star*39.-38.);
    return c;
}
vec3 planet(vec3 d,vec3 c,float t,vec3 center,float radius,float airMass){
    bool other=scene.space.y>.5;
    float front=dot(center,d);
    float ratio=length(cross(d,center))/radius;
    vec3 rim=other ? vec3(.42,1.,.86) : vec3(.22,.62,1.);
    vec3 L=normalize(vec3(-.68,.56,.48));
    float dist=2.;
    if(front>0. && ratio<=1.){
        float facing=sqrt(max(0.,1.-ratio*ratio));
        dist=front-radius*facing;
        vec3 n=normalize((dist*d-center)/radius);
        vec3 pole=normalize(vec3(-.31,.934,-.185));
        vec3 tilted=vec3(dot(n,normalize(cross(pole,vec3(0,0,1)))),dot(n,pole),n.z);
        if(!other && scene.optics.z>0.){
            // Keep the launch coast under the observer while the limb rises.
            vec3 north=normalize(cross(vec3(1,0,0),center));
            vec3 east=cross(center,north);
            vec3 local=vec3(dot(n,east),dot(n,north),-dot(n,center));
            tilted=vec3(local.x,.94*local.y+.341174*local.z,.94*local.z-.341174*local.y);
        }
        vec2 uv=vec2(atan(tilted.x,tilted.z)*.159155+scene.light.x,.5-asin(clamp(tilted.y,-1.,1.))*.31831);
        float light=dot(n,L);
        float exposure=smoothstep(-.19,.28,light);
        float hill=field(uv*2.);
        vec2 drift=uv+vec2(.0014*t,0.)+vec2(.01,.015)*hill*(other?1.:.42);
        float cloud=smoothstep(.47,.78,.65*field(drift*1.35)+.35*field(drift*4.));
        if(!other && scene.optics.z>0.){
            float detail=.64*field(drift*22.)+.36*field(drift*61.);
            float deck=smoothstep(.34,.72,detail*.65+.35*field(drift*7.));
            cloud=mix(deck,cloud,smoothstep(23.,32.,scene.optics.z));
        }
        vec4 map=textureLod(atlas,uv,scene.light.w);
        vec3 albedo;
        float ocean;
        if(other){
            // Separate the large land masses from the shorter wave bands.
            // Sample a filtered weather field even when the planet is tiny
            // in the distance, so the exit doesn't scintillate in stereo.
            float lod=max(1.,scene.light.w+1.25);
            vec2 sea=uv*vec2(.54,.45)+vec2(.44,.31);
            float ridges=textureLod(atlas,sea*2.7,lod+1.).a;
            float height=.76*textureLod(atlas,sea,4.2).a+.18*ridges+.06*map.a;
            ocean=1.-smoothstep(.49,.518,height);
            vec3 basin=mix(vec3(.018,.11,.29),vec3(.032,.54,.52),smoothstep(.35,.51,height));
            vec3 land=mix(vec3(.09,.28,.24),vec3(.58,.50,.39),smoothstep(.51,.67,height));
            land+=vec3(.14,.23,.20)*(ridges-.5);
            land=mix(land,vec3(.91,.90,.82),smoothstep(.67,.77,height));
            albedo=mix(land,basin,ocean);
            vec2 band=uv*vec2(1.,1.55)+vec2(.012*sin(35.*uv.y),.016*ridges);
            float weather=textureLod(atlas,band,lod).a;
            if(airMass>0.){
                // Higher-frequency detail belongs to the same surface UV,
                // so coastlines and weather stay anchored through approach.
                float rock=textureLod(atlas,uv*9.,lod).a;
                float fine=textureLod(atlas,uv*31.,lod).a;
                albedo*=1.+airMass*(.47*(rock-.5)+.24*(fine-.5));
                weather+=airMass*(.20*(textureLod(atlas,band*6.,lod).a-.5)+.12*(fine-.5));
            }
            float cap=smoothstep(.74,.96,abs(tilted.y)+.12*ridges);
            // Resolve breaks in the distant ice/cloud cap along the descent.
            cloud=clamp(.89*smoothstep(.51,.73,weather)+cap*(1.-airMass*facing),0.,1.);
        } else {
            ocean=1.-smoothstep(.045,.145,map.g);
            albedo=mix(map.rgb*1.23+vec3(.04,.09,.08),vec3(.028,.204,.498)+.12*hill,ocean);
        }
        float spec=pow(max(dot(reflect(-L,n),-d),0.),45.)*ocean;
        vec3 day=mix(albedo+spec*.58,vec3(.99,.98,1.),cloud);
        vec3 night=mix(vec3(.018,.031,.081),vec3(.09,.17,.22),cloud);
        night+=vec3(.97,.63,.25)*smoothstep(.73,.91,textureLod(atlas,uv*6.,scene.light.w).a)*(1.-ocean)*(1.-cloud);
        c=mix(night,day*(.61+.59*max(0.,light)),exposure);
        float air=square(1.-facing);
        air*=1.-airMass;
        c=mix(c,rim,.19*air)+rim*air*(.34+.48*exposure);
    }
    if(!other && scene.optics.z>0.){
        // Angular distance from the horizon remains well conditioned even
        // while the Earth fills nearly a hemisphere at the edge of space.
        float tangent=sqrt(max(0.,1.-radius*radius));
        if(front<tangent){
            float gap=ratio*tangent-front;
            c+=rim*(.55*exp2(-96.*gap)+.12*exp2(-17.*gap));
        }
    }else if(front>0. && ratio>1.) c+=(1.-airMass)*rim*(.54*exp2(-110.*(ratio-1.))+.105*exp2(-17.*(ratio-1.)));
    if(other){
        // Intersect rays with the actual inclined ring plane, including
        // foreground occlusion and the curved shadow cast by the planet.
        vec3 axis=normalize(vec3(-.45,.86,.255));
        float denom=dot(d,axis);
        float plane=dot(center,axis)/(abs(denom)<.0001?.0001:denom);
        if(plane>0. && plane<dist) {
            vec3 p=(plane*d-center)/radius;
            float r=length(p);
            float edge=smoothstep(1.23,1.29,r)*(1.-smoothstep(1.7,1.96,r));
            // Fade into atmospheric scattering before crossing the rings.
            edge*=1.-smoothstep(.49,.82,radius);
            float stripes=.6+.3*sin(74.*r)+.1*sin(288.*r);
            edge*=1.-smoothstep(.026,.04,.064-abs(r-1.56));
            float shade=dot(p,L)<0.?smoothstep(.91,1.04,length(cross(p,L))):1.;
            c=mix(c,mix(vec3(.46,.26,.44),vec3(1.,.86,.61),shade),edge*(.42+.44*stripes));
        }
    }
    return c;
}

vec3 world(vec3 d,vec3 c,float t){
    return planet(d,c,t,scene.globe.xyz,scene.globe.w,0.);
}
