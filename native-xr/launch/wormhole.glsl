// The two apertures share the physical ring meshes' centres and inner radii.
// Solve for the first visible surface per eye, including when looking back.
const vec3 ice=vec3(.25,.86,1.);
const vec3 violet=vec3(.63,.30,1.);
const float tau=6.28318530718;
vec3 conduit(vec3 hit,float span,float t,float depth){
    // Material coordinates belong to the wall. Camera translation, not a
    // rotating sky texture, drives the apparent motion down the tunnel.
    float angle=atan(hit.y,hit.x)/tau;
    float along=-hit.z;
    float far=clamp(depth*.09,0.,1.);
    float lod=far*3.5;
    vec2 flow=vec2(angle+.035*along,.024*along);
    float mist=textureLod(atlas,flow+vec2(0.,.012*t),lod+1.8).a;
    vec2 warp=vec2(.027*mist+.010*sin(along*1.7+.46*t),.035*mist);
    float silk=textureLod(atlas,flow+warp,lod+.8).a;
    float strand=textureLod(atlas,vec2(angle*3.-.13*along,.073*along)+.67*warp,lod+.8).a;
    float phase=angle*tau+.22*along+.58*mist;
    float flame=pow(.5+.5*cos(5.*phase+.44*sin(1.8*along+.54*t)),3.);
    float braid=pow(.5+.5*cos(7.*phase-2.7*mist),7.);
    float light=smoothstep(.17,.83,.62*silk+.38*mist);
    float core=pow(smoothstep(.39,.88,.65*strand+.35*silk),2.);
    vec3 gas=mix(vec3(.066,.31,.93),violet,.47+.42*sin(3.*phase+.38*along));
    vec3 c=vec3(.018,.022,.098)+gas*(.16+.70*light+.25*flame);
    c+=ice*(.68*core+.31*light*flame+.34*braid*strand);
    // Localised waves run along a much more slowly twisting field. Each
    // crossing has a fine leading edge and a broad, dim wake.
    float front=fract((along+.57*t+.064*sin(phase*3.)+.058*mist)/2.8);
    float delta=min(front,1.-front);
    c+=mix(ice,vec3(.87,.64,1.),flame)*(.31*exp2(-86.*delta)+.19*exp2(-18.*delta))*(.45+light);
    float end=max(0.,min(along,span-along));
    c+=ice*(.45*exp2(-4.*end)+.38*far)+vec3(.2,.07,.17)*far;
    return c/(.94+.22*c);
}
vec3 passage(vec3 d,float t){
    float radius=245.*scene.channel.x;
    float span=scene.channel.y/radius;
    vec3 o=gateOrigin/radius;
    bool nearSide=o.z>=0.;
    bool outside=nearSide || o.z<=-span;
    float energy=scene.channel.z;
    vec3 corona=vec3(0.);
    vec3 veil=vec3(0.);
    float open=1.;
    if(outside){
        float axial=nearSide?o.z:o.z+span;
        if((nearSide && d.z>=0.) || (!nearSide && d.z<=0.))return world(d,universe(d),t);
        vec2 aperture=o.xy-d.xy*(axial/d.z);
        float r=length(aperture);
        if(r>1.92)return world(d,universe(d),t);
        float a=atan(aperture.y,aperture.x)/tau;
        float arc=square(.5+.5*cos(tau*6.*a-2.8*scene.mech.w));
        float fall=abs(r-1.);
        corona=ice*(.72*exp2(-47.*fall)+(.23+.45*arc)*exp2(-6.*fall))*(.67+.65*energy);
        if(r>=1.)return world(d,universe(d),t)+corona;
        if(nearSide && energy<1.){
            // The iris unwinds from the centre as command counts down.
            float spin=.48*r+.048*scene.mech.w;
            float eddy=field(vec2(a+spin,.24*r-.037*t));
            float haze=field(vec2(2.*a-.54*r+.024*t,.35*r+.07*eddy));
            float rays=pow(.5+.5*cos(tau*(a+spin)*6.+3.*eddy),3.);
            float flux=smoothstep(.31,.92,mix(eddy,haze,.45));
            float edge=1.10*smoothstep(.14,1.,energy);
            float line=abs(r-edge);
            veil=vec3(.012,.026,.079)+universe(d)*.48;
            veil+=mix(violet,ice,r)*(.10+flux*(.36+.52*rays))*(.36+.84*energy);
            veil+=ice*(.90*exp2(-12.*r)+.32*exp2(-80.*abs(aperture.y))*exp2(-5.*r));
            corona+=mix(ice,vec3(1.,.88,.66),.55)*(.87*exp2(-45.*line)+.24*exp2(-7.*line));
            open=smoothstep(r-.045,r+.045,edge)*smoothstep(.02,.14,energy);
            if(open==0.)return veil+corona;
        }
    }
    // Work in units of the clear radius. Through either mouth, the second
    // cylinder intersection is the inner wall, or a direct view out to space.
    float A=dot(d.xy,d.xy);
    float B=dot(o.xy,d.xy);
    // A miss is not a tangent. For a nearly axial ray, keep the exit
    // visible. The cross product avoids cancellation near the lip.
    float skew=o.x*d.y-o.y*d.x;
    float discriminant=A-skew*skew;
    if(A<1.e-12 || discriminant<0.)return mix(veil,world(d,universe(d),t),open)+corona;
    float hit=(-B+sqrt(discriminant))/A;
    vec3 p=o+d*hit;
    vec3 c;
    if(p.z<0. && p.z>-span){
        c=conduit(p,span,t,hit);
    }else{
        c=world(d,universe(d),t);
        float edge=abs(length(o.xy-d.xy*((d.z<0.?o.z+span:o.z)/(abs(d.z)<.0001?.0001:d.z)))-1.);
        c+=ice*(.74*exp2(-13.*edge)+.14*exp2(-3.*edge));
    }
    return mix(veil,c,open)+corona;
}
