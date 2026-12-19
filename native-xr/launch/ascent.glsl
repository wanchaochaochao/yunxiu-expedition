// Evaluate the same sea and cloud deck along both sky rays and port fragments.
// At the end of the local flight the entire port lies behind this layer.
vec3 risingAir(vec3 d,vec3 base){
    float blend=scene.optics.w;
    if(blend<=0. || scene.space.x>=1.)return base;
    float elevation=max(d.y,0.);
    float high=smoothstep(14.,25.,scene.optics.z);
    vec3 air=mix(vec3(.68,.83,.98),vec3(.034,.15,.36),1.-exp2(-9.*elevation));
    base=mix(base,air,high*smoothstep(-.08,.14,d.y));
    if(d.y>=0.)return base;
    // A shallow cloud layer below the flight path. The projection follows
    // the pilot's actual position, then slows as the orbital map takes over.
    float h=max(0.,scene.flight.x-1170.);
    float dist=(220.+3900.*log(1.+h/3900.))/max(.065,-d.y);
    vec2 uv=(scene.eye.xz+d.xz*dist)*vec2(.000019,.000038)+vec2(.34,.62);
    float mip=clamp(log2(.00012*dist),0.,4.);
    float a=textureLod(atlas,uv,mip).a;
    float b=textureLod(atlas,uv*3.24,mip+1.35).a;
    float cloud=.71*a+.29*b;
    float shade=textureLod(atlas,uv+vec2(-.002,.004),mip+1.).a;
    vec3 white=mix(vec3(.54,.65,.81),vec3(1.,.96,.92),clamp(.63+1.7*(cloud-shade),0.,1.));
    vec3 sea=mix(vec3(.042,.219,.399),vec3(.21,.48,.69),b);
    vec3 deck=mix(sea,white,smoothstep(.39,.61,cloud));
    deck=mix(deck,air,.74*exp2(5.*d.y));
    return mix(base,deck,blend*smoothstep(0.,.24,-d.y));
}
