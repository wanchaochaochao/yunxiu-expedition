// All floor and glazing details use metre-scale coordinates and screen-space
// footprints. There are no screen-fixed effects on the stereo pass.
vec3 craftLocal(vec3 p){
    p-=scene.craft.xyz;
    float c=cos(scene.craft.w),s=sin(scene.craft.w);
    p.xz=mat2(c,s,-s,c)*p.xz;
    return p;
}
float craftOcclusion(vec2 p){
    vec2 q=craftLocal(vec3(p.x,0.,p.y)).xz;
    float d=min(sdBlock(q-vec2(0.,.25),vec2(1.39,1.82)),length(abs(q)-vec2(2.74,1.345))-1.17);
    float h=scene.craft.y;
    return (1.-smoothstep(-.32,.51+.26*h,d))*(1.-smoothstep(1.,12.,h));
}
vec3 avenue(vec3 v){
    vec2 p=pos.xz;
    float r=length(p),x=abs(p.x);
    float px=max(.003,.5*length(fwidth(p)));
    float grain=field(p*vec2(.52,.24)), broad=field(p*.048);
    vec2 tile=abs(fract(p/vec2(2.94,4.)-.5)-.5)*vec2(2.94,4.);
    float seam=min(tile.x,tile.y);
    float damp=field(p*vec2(.067,.24));
    vec3 grey=vec3(.16,.22,.29)+.12*(grain-.5)+.13*(broad-.5)-.064*lineAA(seam,.021,px);
    grey+=.064*lineAA(seam-.048,.012,px);
    grey*=1.-.39*lineAA(abs(x-3.)-1.,.26,px);
    vec3 yellow=vec3(1.,.63,.17),ice=vec3(.55,.94,1.);
    float lanes=lineAA(abs(x-5.29)-.15,.046,px);
    float arrow=lineAA(abs(x-3.)+.9*mod(p.y,8.)-1.13,.16,px)*step(6.,r);
    float dashed=lineAA(x,.07,px)*step(.44,fract(p.y/5.))*step(8.,r);
    float taxi=lineAA(abs(x-1.)-.088,.028,px)*step(x,r)*step(4.,p.y)*step(p.y,16.);
    float mark=lineAA(r-4.7,.049,px)+lineAA(r-4.44,.084,px)*step(.04,sin(atan(p.y,p.x)*12.));
    grey=mix(grey,yellow,clamp(mark+taxi+lanes,0.,1.)*(.57+.37*damp));
    grey=mix(grey,vec3(.81,.89,.94),min(1.,dashed+arrow)*.72);
    grey+=ice*lineAA(r-4.56,.034,px)*(.31+.5*max(0.,cos(r+scene.eye.w*2.)));
    float curb=lineAA(x-5.72,.038,px);
    float slats=lineAA(x-5.69,.14,px)*lineAA(fract(5.*p.y)-.5,.25,px*5.);
    grey*=1.-.76*min(1.,curb+slats);
    // Reflect the two lines of canopies and signal lights in damp pavement.
    vec2 bounce=p-v.xz*6./max(.013,v.y);
    float warp=(grain-.5)*.72+(damp-.5)*.54;
    float flash=exp2(-abs(abs(bounce.x+warp)-8.19)*2.2);
    float signs=exp2(-abs(abs(bounce.x+warp*1.7)-7.05)*.89);
    float stem=exp2(-abs(abs(bounce.x*.68+p.x*.32+warp)-6.19)*1.34);
    float wet=.28+.72*smoothstep(.32,.68,damp);
    vec3 glow=mix(ice,yellow,step(0.,bounce.x));
    grey+=wet*(glow*(.44*flash+.24*signs+.25*stem)+ice*pow(1.-clamp(v.y,0.,1.),6.)*.18);
    grey*=1.-.76*craftOcclusion(p);
    vec2 fan=abs(craftLocal(pos).xz)-vec2(2.74,1.345);
    float wash=exp2(-.8*scene.craft.y);
    grey+=vec3(.07,.38,.51)*wash*exp2(-2.*dot(fan,fan));
    return grey;
}
vec3 skyline(vec3 v,vec3 base){
    vec2 q=vec2(abs(N.x)>.5?pos.z:pos.x,pos.y);
    vec2 pitch=vec2(1.71,3.4);
    vec2 a=q/pitch;
    vec2 edge=(.5-abs(fract(a)-.5))*pitch;
    float px=max(.01,.43*length(fwidth(q)));
    float seam=min(edge.x,edge.y);
    float grid=lineAA(seam,.078,px);
    float panel=slab(floor(a)),office=slab(floor(a/vec2(3,1)));
    float shade=smoothstep(-2.,80.,q.y);
    vec3 r=reflect(-v,normalize(N));
    float sky=smoothstep(.35,.8,r.y+.09*panel);
    float streak=field(vec2(q.x*.011,q.y*.007));
    vec3 c=base*(.25+.34*shade+.13*panel+.13*streak)+vec3(.21,.29,.38)*sky;
    vec3 interior=mix(vec3(.25,.78,1.),vec3(1.,.65,.39),step(.45,panel));
    float blinds=lineAA(edge.y-1.09,.072,px);
    float lit=(.26*step(.73,office)+.37*step(.87,panel)+.28*blinds*step(.49,office));
    c+=interior*lit*smoothstep(.05,.63,edge.y);
    c=mix(c,vec3(.055,.112,.15),.87*grid+.22*lineAA(edge.y,.42,px));
    return c;
}
vec3 onboard(int kind,vec3 base,vec3 v){
    vec3 p=craftLocal(pos);
    if(kind==17){
        vec2 fan=p.xz-vec2(sign(p.x)*2.74,p.z>0.?1.41:-1.28);
        float r=length(fan);
        float wave=cos(12.*atan(fan.y,fan.x)+sign(p.x*p.z)*31.*scene.eye.w-5.*r);
        return vec3(.18,.31,.4)*(.83+.21*wave)+vec3(.25,.67,.79)*exp2(-85.*abs(r-.91));
    }
    if(kind==19){
        vec2 q=(vec2(abs(p.x),p.y)-vec2(.915,.935))*vec2(4.08,6.45);
        float t=scene.eye.w;
        float stepX=(floor(q.x*10.)+.5)*.1;
        float bar=step(q.y,-.31+.35*cos(stepX*2.+t)+.21*sin(12.*stepX-t))*step(.17,fract(q.x*10.));
        float scan=exp2(-36.*abs(q.x-1.+2.*fract(t*.35)));
        return vec3(.036,.112,.17)+vec3(.23,.78,.94)*(.78*bar+.19*scan+.32*step(.71,q.y))
                +vec3(1.,.6,.2)*step(.81,q.y)*step(.29,q.x);
    }
    if(kind==1)return base;
    if(kind==11)return vec3(1.,.16,.06)*(.78+.66*max(0.,cos(scene.eye.w*4.61)));
    vec3 n=normalize(N);
    if(dot(n,v)<0.)n=-n;
    vec3 r=reflect(-v,n);
    float sky=smoothstep(-.58,.65,r.y);
    float rim=pow(clamp(1.-dot(n,v),0.,1.),4.);
    float occlusion=.61+.39*smoothstep(.03,.92,p.y);
    vec2 q=abs(n.y)>.63?p.xz:vec2(abs(n.z)>.66?p.x:p.z,p.y);
    float px=max(.001,.46*length(fwidth(q)));
    float dust=field(q*.51),paint=field(q*2.21);
    vec3 c=base*(.64+.19*n.y+.37*max(0.,dot(n,vec3(-.628,.501,.596))))*occlusion;
    c+=mix(vec3(.057,.104,.145),vec3(.38,.59,.76),sky)*(.085+rim*.59);
    c+=vec3(.72,.92,.99)*exp2(-34.*abs(r.y-.14))*.13;
    c*=1.+.145*(dust-.5)+.12*(paint-.5);
    if(p.z>2.14 && abs(n.z)>.6){
        float gasket=lineAA(abs(p.y-2.03)-.59,.021,px);
        float inset=abs(fract(p.x/.82)-.5)*.82;
        float boss=length(vec2(inset-.315,abs(p.y-.869)-.39));
        float bolt=lineAA(boss-.013,.009,px);
        float scratch=lineAA(abs(p.y-.87)-.34,.005,px);
        c*=1.-.52*bolt-.31*gasket-.22*scratch;
        c+=vec3(.1,.2,.32)*exp2(-abs(p.y-2.09)*4.);
    }
    if(p.y<.34 && abs(n.y)>.78&&abs(p.x)<1.19){
        float plate=(fract((p.z+1.37)/.161)-.5)*.161;
        float groove=lineAA(plate,.005,px);
        c*=1.-.48*groove;
        c+=.05*lineAA(plate-.012,.004,px);
    }
    if(abs(p.x)>1.53 && p.y>.92 && p.y<1.39){
        vec2 fan=p.xz-vec2(sign(p.x)*2.74,p.z>0.?1.41:-1.28);
        float a=atan(fan.y,fan.x);
        c*=1.-.36*lineAA(fract(a*1.909859)-.5,.011,px*2.);
        c+=vec3(.11,.29,.38)*exp2(-14.*abs(p.y-1.02));
    }
    if(abs(p.x)<1.18 && p.y<.36)c+=vec3(.06,.32,.44)*exp2(-19.*abs(abs(p.x)-.72));
    return c;
}
vec3 placard(vec3 base){
    float x=abs(pos.x),y=pos.y;
    bool tall=y>6.;
    vec2 q=tall?(vec2(x,y)-vec2(11.37,14.8))/vec2(.65,7.61):
                (vec2(x,y)-vec2(7.05,4.29))/vec2(.58,.92);
    vec2 a=q;
    float px=.7*length(fwidth(q));
    if(tall)a.y=fract(4.*a.y+.32*scene.eye.w)*2.-1.;
    float mark=lineAA(a.y+abs(a.x)*.64-.35,.105,px)*step(abs(a.x),.68);
    mark+=lineAA(a.y+abs(a.x)*.64-.72,.08,px)*step(abs(a.x),.68);
    float rule=lineAA(max(abs(q.x),abs(q.y))-.92,.022,px);
    float code=step(-.84,q.y)*step(q.y,-.46)*step(.48,fract(a.x*6.))*step(abs(q.x),.7);
    return vec3(.021,.072,.113)+base*(.09+.78*mark+.55*rule+.63*code);
}
