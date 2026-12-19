#version 450
#extension GL_EXT_multiview : require
#define FRAGMENT
#include "uniform.glsl"
#include "ascent.glsl"
#include "../hatch.glsl"
layout(location=0) in vec3 pos;
layout(location=1) in vec3 N;
layout(location=2) flat in vec4 surface;
layout(location=0) out vec4 color;
float stripe(float distance,float radius,float width) {
    return 1.-smoothstep(width,width+.14,abs(distance-radius));
}
vec3 inlay(vec2 p,vec3 stone){
    float r=length(p);
    float a=atan(p.y,p.x);
    float fold=abs(fract(a*1.273239545+.5)-.5)*.78539816;
    vec2 q=r*vec2(cos(fold),sin(fold));
    float gold=stripe(r,109.,.62)+stripe(r,99.,.28)+stripe(r,92.,.42)
        +stripe(r,72.,.22)+stripe(r,35.,.29)+stripe(r,21.,.61);
    gold+=stripe(q.x,72.,.34)+stripe(q.x,35.,.34);
    gold+=stripe(abs(q.x-88.)+q.y,8.,.32);
    float ticks=step(.5,cos(a*96.))*(1.-smoothstep(1.1,1.3,abs(r-104.)));
    float blades=smoothstep(24.,26.,r)*(1.-smoothstep(0.,.23,abs(q.y)-.117*(68.-q.x)));
    // A central taiji and eight trigrams in radial, folded coordinates.
    float down=length(p+vec2(0.,10.)),up=length(p-vec2(0.,10.));
    float halfDisk=p.x>=0.?1.-smoothstep(9.85,10.15,up):smoothstep(9.85,10.15,down);
    halfDisk=mix(halfDisk,0.,1.-smoothstep(2.21,2.46,up));
    halfDisk=mix(halfDisk,1.,1.-smoothstep(2.21,2.46,down));
    int octant=int(mod(round(a*1.273239545),8.));
    int row=int(clamp(floor((q.x-76.)*.25),0.,2.));
    bool broken=(octant&(1<<row))!=0;
    float bar=stripe(q.x,78.+float(row)*4.,.55);
    gold+=bar*step(q.y,10.)*(broken?step(1.5,q.y):1.);
    float age=scene.mech.w;
    float wave=age>0.?1.-smoothstep(0.,10.,abs(length(pos.xz-scene.mech.xz)-age*58.)):0.;
    vec3 c=mix(stone,mix(vec3(.1,.28,.34),vec3(.81,.81,.66),halfDisk),1.-smoothstep(19.9,20.2,r));
    c=mix(c,vec3(.12,.31,.34),blades);
    c=mix(c,vec3(.99,.76,.4),clamp(gold+ticks,0.,1.));
    c+=vec3(.35,.71,.75)*wave;
    return c;
}
// Metres throughout. Suppress small repeating details below the sample footprint.
float lineAA(float d,float r,float px){
    return (1.-smoothstep(max(0.,r-px),r+px,abs(d)))*min(1.,r/px);
}
float field(vec2 p){return texture(atlas,p).a;}
float slab(vec2 p){
    vec3 q=fract(vec3(p.xyx)*vec3(.1031,.103,.0973));
    q+=dot(q,q.yzx+33.33);
    return fract((q.x+q.y)*q.z);
}
float sdBlock(vec2 p,vec2 halfSize){
    vec2 d=abs(p)-halfSize;
    return length(max(d,0.))+min(0.,max(d.x,d.y));
}
#include "transfer.glsl"
// Two wheels and a narrower tread lip. The outer tyre on the turn scrubs
// more than the inner one. Both leave a short fading arc of rubber.
float tyre(float s,float scale,float px){
    float d=abs(s)-scale;
    return .27*lineAA(d,.24,px)+.27*lineAA(abs(d)-.145,.04,px);
}
vec3 apron(vec3 v,vec3 sun,float shade){
    vec2 p=pos.xz,b=abs(p);
    vec2 dx=fwidth(p);
    float px=max(.003,.43*max(dx.x,dx.y));
    float wide=field(p*.009);
    float wear=field(p*vec2(.054,.18)), grit=field(p*vec2(.55,.6));
    float rain=field(p*vec2(.12,.012));
    float r=length(p);
    float angle=atan(p.y,p.x);
    // Reinforced pale slabs, deeper expansion joints, mottled salt and soot.
    vec2 coord=p/vec2(4.6,6.2);
    vec2 cell=abs(fract(coord)-.5)*vec2(4.6,6.2);
    float dry=field(p*vec2(2.71,2.12));
    float joint=min(cell.x,cell.y)+.03*(grit-.5);
    float gap=lineAA(joint,.037,px);
    float rim=lineAA(joint-.053,.016,px);
    float stain=1.-smoothstep(.01,.41+.16*wear,joint);
    float batch=slab(floor(coord-.5));
    float grime=(wear-.5)*.112+(grit-.5)*.23+(wide-.5)*.153+(rain-.5)*.081+(dry-.5)*.18;
    float dark=.31*gap-.11*rim+.074*stain;
    vec3 concrete=vec3(.502,.516,.519)+grime+.137*(batch-.5)-dark;
    vec3 pavement=vec3(.205,.214,.227)+.65*grime;
    concrete*=1.-.21*smoothstep(.61,.84,wide+.21*grit);
    concrete*=1.-.37*lineAA(abs(r-30.)-1.,.097,px);
    // Flush inspection covers with circular lock plates beside the expansion joints.
    float cover=sdBlock(cell-vec2(.64,.54),vec2(.44,.27));
    float access=(1.-smoothstep(.0,px,cover))*step(.91,batch)*step(coord.x,floor(coord.x)+.5)*step(coord.y,floor(coord.y)+.5)*smoothstep(23.,34.,r);
    float screws=lineAA(length(cell-vec2(.65,.55))-.166,.046,px);
    concrete=mix(concrete,pavement+.18*screws+.13*lineAA(cover,.024,px),access);
    vec3 white=vec3(.87,.86,.79), yellow=vec3(.925,.617,.213);
    // Twin rings, a drainage trench and a firebrick launch shield.
    vec3 base=mix(pavement,concrete,smoothstep(11.5,22.,r));
    float ring=lineAA(r-14.,1.,px)+lineAA(r-39.6,.52,px)+lineAA(r-44.,.22,px);
    float hatch=lineAA(r-40.,3.,px)*smoothstep(-.17,.17,sin(92.*angle+r*1.4));
    base=mix(base,pavement,clamp(ring+.42*hatch,0.,1.));
    float bars=lineAA(abs(b.x-17.)-1.5,.11,px)*step(b.y,19.);
    float road=abs(max(b.x,b.y)-70.);
    // Perimeter roads and access from the hangar and cargo ramps.
    if(p.y>66.)road=min(road,min(abs(p.x+13.),abs(p.x-58.)));
    if(p.y< -51. && p.y> -789.)road=min(road,abs(b.x-162.));
    if(b.x>128. && p.y< -100.)road=min(road,abs(mod(p.y+69.,150.)-75.));
    if(b.x>66.)road=min(road,min(abs(p.y-51.),abs(p.y+51.)));
    float edge=lineAA(road-5.6,.115,px);
    base=mix(base,pavement,1.-smoothstep(max(5.-px,0.),5.+px,road));
    float lane=lineAA(road,.12,px)*step(.47,fract((p.x+p.y)/6.));
    vec2 park=p-vec2(238.,-350.);
    float stop=lineAA(abs(park.y)-10.,.19,px)*step(abs(park.x),14.);
    float stalls=lineAA((fract(park.x/4.)-.5)*4.,.114,px)*step(abs(park.y),10.)*step(abs(park.x),14.);
    float ticks=step(.11,sin(96.*angle))*lineAA(r-35.,1.32,px)*(1.-smoothstep(.3,1.,px));
    float paint=lineAA(r-20.5,.22,px)+lineAA(r-37.8,.25,px)+lineAA(r-42.,.18,px)+bars;
    float abrasion=clamp(.46+.87*wear+.48*grit-.32*rain,.17,1.);
    base=mix(base,white,clamp(ticks+lane+stalls+stop+lineAA(r-48.,.18,px),0.,1.)*abrasion);
    base=mix(base,yellow,clamp(paint+edge,0.,1.)*abrasion);
    float scuff=tyre(road-2.31,.99,px)+tyre(road+2.54,1.11,px);
    scuff+=tyre(length(p-vec2(9.,-48.))-25.,1.16,px)*step(p.y,-48.)*step(p.x,9.);
    scuff+=tyre(length(p-vec2(-24.,-81.))-9.8,.91,px)*step(p.x,-24.);
    scuff+=tyre(p.x-238.,1.16,px)*step(p.y,-305.)*step(-378.,p.y);
    float arc=length(p-vec2(13.,5.5))-19.;
    scuff+=tyre(arc,1.12,px)*smoothstep(-8.,13.,p.y)*smoothstep(-8.,3.,p.x);
    scuff+=tyre(length(p-vec2(-14.,7.))-20.,.79,px)*smoothstep(5.,16.,p.y)*step(p.x,6.);
    base*=1.-min(.45,scuff)*.76*clamp(1.1+.67*(wear-.7)+.79*(dry-.5),.21,1.4);
    float trench=abs(max(b.x,b.y)-62.);
    base=mix(base,pavement*.5+.16*lineAA(fract(3.*(p.x+p.y))-.5,.14,3.*px),lineAA(trench,.24,px));
    // The heavy test apron is part of the port paving in every shot.
    vec2 local=p.y< -390.53 ? p+vec2(7.8788,637.06) : p+vec2(0,144);
    float radius=length(local);
    float radial=atan(local.y,local.x);
    float guide=step(p.y,-11.)*step(-118.,p.y)*step(b.x,19.);
    float apronMask=1.-smoothstep(111.,116.,radius);
    vec3 tile=mix(pavement,concrete,.35+.44*smoothstep(19.,96.,radius));
    float drains=lineAA(radius-22.,1.5,px)+lineAA(radius-91.,1.7,px)+lineAA(radius-106.,3.4,px);
    float hatching=smoothstep(-.12,.12,cos(152.*radial+1.37*radius));
    tile=mix(tile,pavement*.61,drains);
    tile=mix(tile,yellow,drains*hatching*abrasion*.62);
    float points=lineAA(radius-77.,2.45,px)*step(.61,cos(72.*radial));
    float circle=lineAA(radius-25.,.44,px)+lineAA(radius-74.,.26,px)+lineAA(radius-98.,.61,px);
    float crosshair=lineAA(min(abs(local.x),abs(local.y)),.23,px)*step(27.,radius)*step(radius,69.);
    tile=mix(tile,white,clamp(circle+points+crosshair,0.,1.)*abrasion);
    // Match the 07 stencil on the hangar, legible from the entry lane.
    vec2 code=local+vec2(0.,51.);
    float zero=sdBlock(code+vec2(6.,0.),vec2(2.55,5.8))-1.36;
    float seven=min(sdBlock(code-vec2(6.,-7.),vec2(5.,1.11)),
                    sdBlock(vec2(code.x-7.+.43*code.y,code.y),vec2(1.31,8.)));
    float stamp=max(lineAA(zero,1.16,px),1.-smoothstep(-px,px,seven));
    tile=mix(tile,white,stamp*abrasion*step(.31,abs(code.y)));
    base=mix(base,tile,apronMask);
    float chevron=lineAA((fract((p.y-.49*b.x)/14.)-.5)*14.,.85,px)*step(b.x,6.);
    float rails=lineAA(b.x-15.,.41,px)+lineAA(b.x-17.,.17,px);
    base=mix(base,pavement,.39*guide);
    base=mix(base,yellow,(rails+chevron)*guide*abrasion);
    // Two inset thresholds link the circular aprons. All lights and paint
    // are flush with the deck so the full width remains usable by the rig.
    float run=-p.y-144.;
    float endDist=min(run,493.06-run)-65.;
    float strip=lineAA(b.x,55.,px)*smoothstep(-px,px,endDist);
    vec3 signal=vec3(0.);
    if(endDist> -8. && b.x<74.){
        float side=b.x-49.;
        float shoulder=smoothstep(-px,px,side);
        float groove=lineAA(mod(p.x,8.)-4.,.08,px);
        vec3 tar=mix(pavement,concrete,.105+.23*shoulder)-.042*groove;
        // Touchdown rubber darkens broad wheel tracks, especially at the ends.
        float rubber=lineAA(b.x-8.,5.,px)+.63*lineAA(b.x-17.,2.35,px);
        rubber+=tyre(b.x-6.7,1.42,px)+tyre(b.x-10.3,1.18,px);
        rubber*=smoothstep(8.,50.,endDist)*(1.-.79*smoothstep(85.,154.,endDist));
        rubber*=clamp(.58+1.42*(rain-.5)+.78*(grit-.5),.08,1.);
        float keys=lineAA(mod(b.x-3.,5.5)-2.75,1.52,px)*lineAA(b.x-25.,22.,px)*lineAA(endDist-14.,9.,px);
        float dash=lineAA(b.x,.78,px)*lineAA(mod(run-246.53+15.,30.)-15.,9.3,px)*step(25.,endDist);
        float aim=lineAA(b.x-24.,3.45,px)*lineAA(endDist-74.,14.,px);
        float touchdown=lineAA(abs(b.x-19.)-2.4,1.18,px)*lineAA(endDist-133.,9.,px);
        float margin=lineAA(side+1.35,.54,px)+lineAA(endDist-1.65,.86,px)*step(b.x,48.);
        float faded=abrasion*(.88+.12*dry);
        tar=mix(tar,white,min(1.,keys+dash+aim+touchdown+margin)*faded);
        tar=mix(tar,yellow,lineAA(side-4.4,.29,px)*faded);
        tar*=1.-.54*min(1.,rubber);
        base=mix(base,tar,strip);
        // Staggered 25 m shoulder ticks with a longer mark every 100 m.
        float tick=lineAA(mod(run+12.5,25.)-12.5,.57,px)*lineAA(b.x-58.,2.95,px);
        float major=lineAA(mod(run+50.,100.)-50.,1.23,px)*lineAA(b.x-63.,7.95,px);
        base=mix(base,yellow,max(tick,major)*faded);
        float bulb=length(vec2(side-1.55,mod(run-246.53+7.5,15.)-7.5));
        float sill=length(vec2(mod(p.x+3.,6.)-3.,endDist+1.4));
        vec3 bulbColor=mix(vec3(1.,.53,.12),vec3(.64,.87,1.),smoothstep(36.,40.,endDist));
        signal=bulbColor*(1.83*lineAA(bulb,.58,px)+.48*exp2(-1.45*bulb));
        signal+=vec3(.24,1.,.72)*(1.51*lineAA(sill,.54,px)+.31*exp2(-sill))*step(b.x,49.);
    }
    // Ground contact and the moving shadow of the mech.
    float contact=min(sdBlock(p-vec2(238.,-399.),vec2(33,22)),
                      sdBlock(p-vec2(234.,-189.),vec2(23.,11.)));
    contact=min(contact,sdBlock(p-vec2(-146.,49.),vec2(23.,11.)));
    contact=min(contact,sdBlock(p-vec2(118.,141.),vec2(27.,18.)));
    contact=min(contact,sdBlock(p-vec2(-112.,171.),vec2(20.,12.)));
    contact=min(contact,sdBlock(vec2(b.x-31.,p.y+(scene.light.z>=3.?-49.:10.)),vec2(4.5)));
    contact=min(contact,sdBlock(vec2(b.x-49.,p.y-28.),vec2(3.6)));
    contact=min(contact,length(vec2(b.x-113.,p.y-28.*clamp(round(p.y/28.),-1.,1.)))-8.9);
    contact=min(contact,sdBlock(p-vec2(-115.,-67.),vec2(4.1,1.53)));
    contact=min(contact,sdBlock(p-vec2(211.5,-245.),vec2(8.9,1.46)));
    contact=min(contact,sdBlock(vec2(b.x-146.,p.y+70.),vec2(9.6,4.5)));
    contact=min(contact,sdBlock(vec2(b.x-101.,p.y+33.),vec2(.31,18.))+.55);
    contact=min(contact,sdBlock(vec2(b.x-117.,p.y+51.),vec2(16.,.19))+.55);
    contact=min(contact,sdBlock(vec2(b.x-93.,p.y+12.),vec2(.77,47.))+.33);
    contact=min(contact,sdBlock(vec2(b.x-43.,p.y-94.),vec2(18.,7.)));
    vec2 relative=p-scene.mech.xz;
    float yaw=scene.controls.x;
    vec2 feet=mat2(cos(yaw),sin(yaw),-sin(yaw),cos(yaw))*relative;
    vec2 foot=vec2(abs(feet.x)-5.1,feet.y);
    float underFoot=1.-smoothstep(.2,3.2,sdBlock(foot,vec2(3.3,5.5)));
    float altitude=scene.mech.y;
    float underBody=(1.-smoothstep(3.,19.,length(relative)))*(1.-smoothstep(0.,18.,altitude));
    float ao=1.-.62*exp2(-max(0.,contact)*.66);
    ao*=1.-.49*underFoot*(1.-smoothstep(0.,2.5,altitude));
    ao*=1.-.34*underBody;
    vec2 q=p-scene.mech.xz+sun.xz*altitude/sun.y;
    vec2 along=normalize(-sun.xz);
    vec2 m=vec2(dot(q,along),dot(q,vec2(-along.y,along.x)));
    float d=min(sdBlock(m-vec2(24.,0.),vec2(22.,7.)),sdBlock(m-vec2(71.,0.),vec2(32.,12.)));
    d=min(d,sdBlock(m-vec2(81.,0.),vec2(8.,20.)));
    float blur=.38+.015*altitude;
    float key=shade*smoothstep(-blur,blur,d);
    vec3 ambient=vec3(.59,.69,.82);
    vec3 c=base*mix(ambient,vec3(1.12,1.035,.935),key)*ao;
    // Reflections remain broad and muted on the damp concrete.
    float polished=smoothstep(.48,.86,wide+.21*wear);
    float shine=pow(clamp(normalize(v+sun).y+.16*(grit-.5)+.11*(dry-.5),0.,1.),18.+23.*polished);
    c+=vec3(1.,.88,.72)*shine*key*(.08+.41*polished);
    c+=vec3(.13,.165,.193)*ao*pow(1.-clamp(v.y,0.,1.),6.)*smoothstep(.08,.97,wear);
    float lights=lineAA(radius-31.,.43,px)+(1.-strip)*lineAA(radius-100.,.28,px);
    if(scene.light.z==3.){
        float sweep=.5+.5*cos(.44*p.y+scene.eye.w*4.2);
        lights+=guide*(.35+.65*sweep)*(chevron+lineAA(b.x-14.,.42,px));
    }
    c+=vec3(.096,.59,.79)*lights+signal;
    if(scene.light.z==4. && scene.mech.w>=0.){
        float wave=length(p-scene.touchdown.xz)-8.-scene.mech.w*51.;
        c+=vec3(.37,.83,1.)*exp2(-.68*abs(wave))*(1.-smoothstep(.18,1.92,scene.mech.w));
    }
    if(scene.light.z==2.)c*=1.-.7*craftOcclusion(p);
    return c;
}
vec3 portMaterial(int kind,vec3 base,vec3 v,vec3 sun){
    vec3 n=normalize(N);
    if(dot(n,v)<0.)n=-n;
    if(kind==11)return vec3(1.,.14,.036)*(.63+.89*pow(max(0.,cos(scene.eye.w*4.61)),5.));
    if(kind==7 || kind==8)return apron(v,sun,kind==8?0.:1.);
    if(kind==1)return base;
    vec3 p=pos-inst.offset.xyz;
    vec2 uv=vec2(abs(n.x)>.64?p.z:p.x,p.y);
    if(abs(n.y)>.78)uv=p.xz;
    float broad=field(uv*vec2(.016,.009));
    float runs=field(uv*vec2(.12,.023));
    float pits=field(uv*vec2(.49,.51));
    float px=max(.001,length(fwidth(uv))*.37);
    float sunMask=clamp((length(N)-.36)*1.563,.0,1.);
    float diffuse=max(0.,dot(n,sun))*sunMask;
    vec3 halfDir=normalize(v+sun);
    float nh=clamp(dot(n,halfDir),0.,1.);
    float fresnel=pow(max(0.,1.-dot(n,v)),4.);
    vec3 r=reflect(-v,n);
    float sky=smoothstep(-.22,.59,r.y);
    vec3 env=mix(vec3(.185,.204,.251),vec3(.58,.766,.94),sky);
    env+=vec3(.83,.63,.39)*exp2(-7.*abs(r.y+.012))*(.43+.48*broad);
    float sunlit=1.-.54*exp2(-max(0.,pos.y)*.45);
    float steel=(kind==13||kind==0)?1.:.0;
    float seam=0.;
    if(kind==10){
        float window=slab(floor(uv/vec2(2.33,1.91)));
        vec2 grid=abs(fract(uv/vec2(2.33,1.91))-.5)*vec2(2.33,1.91);
        float frame=lineAA(min(grid.x,grid.y),.054,px);
        // Reflection of the waterfront and a bank of crane silhouettes on the glass.
        vec2 uf=vec2(atan(r.z,r.x)*.15915,r.y);
        float roof=.078*slab(vec2(floor(uf.x*61.),.5));
        float horizon=smoothstep(roof,roof+.024,uf.y+.034*window);
        vec3 tint=mix(vec3(.041,.085,.118),vec3(.25,.46,.611),horizon);
        tint+=env*(.085+.37*fresnel+.16*window);
        tint+=vec3(.961,.703,.478)*smoothstep(.884,.941,window)*.71;
        tint+=vec3(.985,.825,.622)*smoothstep(.55,.93,window)*lineAA(grid.y-.58,.09,px);
        return mix(tint,vec3(.135,.165,.19),frame)+pow(nh,96.)*.66;
    }
    if(kind==12){
        float wave=cos(uv.x*16.7)*(1.-smoothstep(.06,.24,px));
        float rim=lineAA((fract(uv.y*.38)-.5)/.38,.061,px);
        seam=.26*rim-.16*wave;
    }else if(kind==4){
        float across=uv.y*35.;
        seam=-.125*cos(across*6.2831853)*(1.-smoothstep(.18,.48,fwidth(across)));
        seam+=.24*smoothstep(.43,.8,abs(p.x+.42));
        steel=.67;
    }else{
        float line=lineAA((fract(uv.y*.247)-.5)/.247,.022,px);
        seam=.13*line;
    }
    if(kind==6||kind==12||kind==13){
        // Expansion seams and the rolled lip of each metal wall panel.
        vec2 panel=abs(fract(uv/vec2(3.6,1.8)-.5)-.5)*vec2(3.6,1.8);
        float joint=min(panel.x,panel.y);
        seam+=.28*lineAA(joint,.035,px)-.117*lineAA(joint-.083,.017,px);
        seam+=.051*(slab(floor(uv/vec2(3.6,1.8)))-.5);
        seam+=.08*lineAA(joint,.139,px)*smoothstep(.2,.59,runs);
    }
    float rust=smoothstep(.69,.93,.84*runs+.35*pits)*(.31+.4*(1.-sunlit));
    base=mix(base,base*vec3(.76,.51,.33),rust);
    base*=1.+.29*(pits-.5)+.23*(broad-.5)+.17*(runs-.5)-seam;
    float polished=mix(.086,.31,steel)*(.67+.66*runs);
    float expn=mix(39.,92.,steel);
    float spot=pow(nh,expn)*(.78+.4*pits)*sunMask;
    vec3 key=vec3(.76,.635,.47)*diffuse;
    vec3 ambient=vec3(.45,.553,.688)*(.91+.22*n.y)*(.69+.31*sunMask);
    vec3 c=base*(ambient+key)*sunlit;
    c+=polished*(env*(.45+.71*fresnel)+vec3(1.,.86,.69)*spot);
    c+=vec3(.78,.65,.5)*spot*.18;
    c+=env*fresnel*.13;
    c*=1.-.09*pow(1.-abs(n.y),4.)*exp2(-12.*abs(fract(pos.y*.27)-.49));
    return c;
}

// Panoramic navigation chart on the inside of the bridge's cylindrical wall.
vec3 bridgeMap(bool ceiling){
    vec3 p=(pos-scene.room.xyz)*(inst.offset.w<-.5?vec3(-1.,1.,-1.):vec3(1.));
    float r=length(p.xz);
    float a=atan(p.x,-p.z);
    if(ceiling){
        float ring=exp(-24.*abs(r-3.62))+exp(-30.*abs(r-1.38));
        return vec3(.055,.12,.21)+vec3(.5,.87,1.)*(ring+.56*exp(-r*r*.37));
    }
    // Before both eyes have cleared the threshold, the inward glass is
    // just a smoky reflector. Leave the rim, chair and floor lights on.
    float edge=abs(p.y-.35);
    vec3 unlit=vec3(.028,.073,.126)+vec3(.09,.19,.28)*exp2(-edge*1.4);
    unlit+=vec3(.26,.71,.88)*exp(-18.*abs(edge-2.78));
    unlit+=vec3(.065,.112,.175)*pow(.5+.5*cos(14.*a),12.);
    if(scene.room.w<=0.)return unlit;
    vec2 uv=vec2(.81+a*.159155+scene.eye.w*.001,.46-p.y*.107);
    vec3 land=texture(atlas,uv).rgb;
    vec2 cell=abs(fract(uv*vec2(48.,24.)+.5)-.5);
    float grid=1.-smoothstep(.006,.025,min(cell.x,cell.y));
    float shade=1.-smoothstep(1.38,3.33,edge);
    vec3 c=mix(vec3(.025,.059,.122),vec3(.043,.258,.416)+land*vec3(.67,.95,1.19),shade);
    c+=vec3(.11,.49,.72)*(.28*grid*shade+.34*exp(-edge*edge));
    for(float side=-1.;side<=1.;side+=2.){
        float orbit=.53+side*1.21*sin(a+.15*side);
        float line=abs(p.y-orbit);
        c+=(side>0.?vec3(.44,.86,1.):vec3(1.,.62,.21))*exp(-80.*line);
    }
    c+=vec3(.25,.83,1.)*(exp(-17.*abs(edge-2.78))+.26*exp(-2.*abs(edge-3.2)));
    return mix(unlit,c,scene.room.w);
}
void main(){
    if(inst.offset.w<0. && !visibleThroughHatch(scene.portal,pos))discard;
    vec3 base=surface.rgb;
    vec3 view=scene.eye.xyz-pos;
    vec3 v=normalize(view);
    vec3 sun=normalize(vec3(-.628,.501,.596));
    int kind=int(round(surface.a));
    if(inst.offset.w>1.5){
        vec3 n=dot(v,N)<0.?-N:N;
        vec3 local=pos-inst.offset.xyz;
        float a=atan(local.y,local.x);
        float sweep=pow(.5+.5*cos(a*6.-scene.mech.w*2.8),6.);
        float rim=1.-max(0.,dot(n,v));
        vec3 hot=vec3(.19,.76,1.);
        float power=scene.channel.z;
        vec3 metal=base*(.30+.86*max(0.,dot(n,sun)));
        metal+=vec3(.76,.9,1.)*(.14*rim*rim+.54*pow(max(dot(n,normalize(v+sun)),0.),33.));
        metal+=hot*(.09+.19*power)*(.55+sweep+rim);
        if(kind==1)metal=base*(.92+.48*sweep+.4*power);
        color=display(metal,1.);
        return;
    }
    if(kind==22 || kind==23 || kind==25){
        if(!gl_FrontFacing)discard;
        if(kind==25 && (scene.optics.y<=0. || pos.y-scene.room.y>2.16*scene.optics.y-1.189))discard;
        color=display(bridgeMap(kind==23),1.);
        return;
    }
    if(kind==24){
        if(scene.aisle.z<.5)discard;
        float ahead=base.r*(255./32.)-scene.aisle.x;
        float pulse=exp2(-9.*abs(fract(ahead*.54-scene.aisle.y*.74+.5)-.5));
        vec3 trail=mix(vec3(.092,.26,.35),vec3(.17,.83,1.),smoothstep(-.28,.08,ahead));
        color=display(mix(trail,vec3(1.,.79,.36),pulse),1.);
        return;
    }
    if(inst.offset.w>.5){color=display(onboard(kind,base,v),1.);return;}
    // The arena and the inside of the original 07 hatch retain their own lighting.
    // The battle cabin also uses daylight. Keep the arena inlay and foot
    // shadow on the arena path when switching to either combat camera.
    if(kind>=6 || (scene.space.x<1. && scene.controls.w<.5 && kind<5)){
        vec3 c;
        if(kind==15)c=avenue(v);
        else if(kind==16)c=skyline(v,base);
        else if(kind==21)c=placard(base);
        else c=portMaterial(kind,base,v,sun);
        float dist=length(view);
        if(scene.light.z==1.){
            vec3 fog=mix(vec3(.35,.56,.68),vec3(.93,.78,.66),smoothstep(.17,.87,-v.y));
            color=display(mix(c,fog,1.-exp2(-.0095*max(0.,dist-10.))),1.);
            return;
        }
        float mist=1.-exp2(-.00151*max(0.,dist-48.));
        vec3 haze=mix(vec3(.76,.819,.855),vec3(1.,.85,.645),pow(max(0.,dot(-v,sun)),4.));
        c=mix(c,haze,mist);
        if(scene.light.y>0.)c+=vec3(1.,.43,.13)*scene.light.y*640./(480.+dot(pos.xz-scene.mech.xz,pos.xz-scene.mech.xz)+pos.y*pos.y);
        color=display(risingAir(-v,c),1.);return;
    }
    float key=max(dot(N,sun),0.);
    float gloss=pow(max(0.,dot(normalize(v+sun),N)),32.);
    vec3 c=base*(vec3(.36,.46,.57)+key*vec3(.91,.78,.62)+N.y*.1)+gloss*.27;
    if(surface.a>.5 && surface.a<1.5) c=base;
    if(surface.a>3.5){
        vec3 p=pos-inst.offset.xyz;
        if(surface.a<4.5){
            // Filter raised tread ribs in screen space so the fine pattern
            // fades before the Nyquist limit, even when ascending in stereo.
            float across=p.z*35.;
            float rib=cos(across*6.2831853)*(1.-smoothstep(.18,.48,fwidth(across)));
            float grain=texture(atlas,p.xz*vec2(.025,.19)).a;
            float sides=smoothstep(.42,.78,abs(p.x+.42));
            c*=.89+.23*grain+.105*rib;
            c*=1.-.22*sides;
            c+=vec3(.08,.107,.13)*pow(1.-abs(dot(v,N)),4.);
        }else{
            vec2 q=vec2(abs(p.x)-.42,p.y-45.65);
            float radar=length(q*vec2(1.,1.));
            float bands=1.-smoothstep(.0007,.002,abs(fract(radar/.044+.5)-.5)*.044);
            float sweep=pow(max(0.,dot(normalize(q+1e-6),vec2(cos(scene.eye.w*3.),sin(scene.eye.w*3.)))),7.);
            c+=vec3(.12,.54,.72)*(.2*bands+.45*sweep)*(1.-smoothstep(.12,.134,radar));
        }
    }else if(surface.a>1.5){
        vec2 p=pos.xz-inst.offset.xz;
        vec2 grid=abs(fract(p*.16)-.5);
        float gap=smoothstep(.477,.498,max(grid.x,grid.y));
        float detail=texture(atlas,p*.005).a;
        c*=.83+.28*detail-.19*gap;
        if(surface.a>2.5) c=inlay(p,c);
        else {
            float r=length(p);
            float paint=stripe(r,21.,.23)+stripe(r,40.,.29)+stripe(r,47.,.07);
            c=mix(c,vec3(.95,.6,.22),min(1.,paint));
        }
        vec2 shadow=(pos.xz-scene.mech.xz)*vec2(.81,1.17);
        c*=mix(.39,1.,smoothstep(4.,27.,length(shadow)));
    }
    if(scene.light.y>0.) c+=vec3(1.,.4,.09)*scene.light.y*500./(480.+dot(pos,pos));
    float haze=smoothstep(70.,410.,length(view));
    c=mix(c,vec3(.81,.83,.86),haze*.87);
    color=display(risingAir(-v,c),1.);
}
