#ifndef YX_AVIONICS_GLSL
#define YX_AVIONICS_GLSL

// Instrument coordinates in hundredths of the active panel height. All ink
// is authored in sRGB. The cabin supplies the glass, transfer and dimmer.
const vec3 av_mint  = vec3(.28,1.,.84);
const vec3 av_ice   = vec3(.89,1.,1.);
const vec3 av_cyan  = vec3(.33,.81,1.);
const vec3 av_rule  = vec3(.16,.43,.52);
const vec3 av_amber = vec3(1.,.725,.28);
const vec3 av_red   = vec3(1.,.21,.16);
const vec3 av_ink   = vec3(.021,.060,.109);
const vec3 av_glass = vec3(.046,.142,.207);

float av_box(vec2 p,vec2 extent) {
    vec2 d=abs(p)-extent;
    return max(d.x,d.y);
}
float av_fill(float d,float aa) {
    return clamp(.5-.5*d/aa,0.,1.);
}
float av_repeat(float p,float interval) {
    return p-interval*floor(p/interval+.5);
}

// Compact engraved legends. Four ink columns and one gutter per row,
// bottom row in the low bits. Only the current letter is sampled.
const uint av_A=0x0c94bd29u;
const uint av_C=0x1c10842eu;
const uint av_D=0x0e94a527u;
const uint av_E=0x1e13842fu;
const uint av_H=0x1297a529u;
const uint av_I=0x1e6318cfu;
const uint av_K=0x12519529u;
const uint av_L=0x0210842fu;
const uint av_M=0x12f7a529u;
const uint av_N=0x12b5b5a9u;
const uint av_O=0x0c94a526u;
const uint av_P=0x0e949c21u;
const uint av_R=0x0e949ca9u;
const uint av_S=0x1c109907u;
const uint av_T=0x1e6318c6u;
const uint av_U=0x1294a526u;
const uint av_W=0x1294bde9u;
const uint av_slash=0x10820821u;

float av_legend(vec2 p,uvec4 word,int n,float scale,float aa) {
    vec2 q=p/scale;
    q.x+=2.5*float(n);
    if(q.x<=0. || q.x>=5.*float(n) || abs(q.y)>=3.5) return 0.;
    uint bits=word[clamp(int(q.x*.2),0,3)];
    vec2 cell=vec2(mod(q.x,5.)-1.,q.y+2.5);
    ivec2 i=ivec2(floor(cell));
    uint shift=uint(i.x+1);
    uint top=(((bits>>uint((i.y+1)*5))&15u)<<1u)>>shift;
    uint bot=i.y<0?0u:(((bits>>uint(i.y*5))&15u)<<1u)>>shift;
    vec2 f=clamp(.5+(fract(cell)-.5)*max(1.,.5*scale/aa),0.,1.);
    vec2 pair=mix(vec2(bot&1u,(bot>>1u)&1u),vec2(top&1u,(top>>1u)&1u),f.y);
    return mix(pair.x,pair.y,f.x);
}

// One fragment only tests the two closest electrodes of one digit. A
// diagonal cut separates adjacent bars even at the higher headset resolution.
float av_value(vec2 p,float value,int digits,float h,bool zeroPad,float aa) {
    const uint bars[10]=uint[10](63u,6u,91u,79u,102u,109u,125u,7u,127u,111u);
    const float decade[4]=float[4](1.,10.,100.,1000.);
    float x=.5*float(digits)-p.x/(.64*h);
    if(x<0. || x>=float(digits) || abs(p.y)>.56*h) return 0.;
    int place=clamp(int(x),0,3);
    float v=floor(value+.5)/decade[place];
    uint mask=bars[int(v)%10];
    bool faint=!zeroPad && place>0 && v<1.;
    vec2 q=vec2((.5-fract(x))*.64,p.y/h);
    uint vertical=q.x>0.?(q.y>0.?2u:4u):(q.y>0.?32u:16u);
    uint horizontal=abs(q.y)<.215?64u:(q.y>0.?1u:8u);
    q=abs(q);
    vec2 a=vec2(q.x,min(q.y,abs(q.y-.43)));
    vec2 b=abs(q-vec2(.209,.215));
    float dx=max(a.y-.061,a.x+a.y-.205);
    float dy=max(b.x-.061,b.x+b.y-.206);
    float d=min((mask&horizontal)!=0u?dx:1.,(mask&vertical)!=0u?dy:1.);
    return av_fill(d*h,aa)*(faint?.16:1.);
}

vec3 av_attitude(vec2 p,float aa) {
    float pitch=clamp(scene.flight.w,-90.,90.);
    float y=p.y+pitch*.98;
    float x=abs(p.x);
    float edge=clamp(1.-abs(y)*.018,0.,1.);
    vec3 land=mix(vec3(.072,.102,.14),vec3(.275,.204,.143),edge);
    vec3 air=mix(vec3(.026,.131,.232),vec3(.057,.345,.46),edge);
    vec3 c=mix(land,air,av_fill(-y,aa));
    c*=1.-.27*smoothstep(26.,44.,x);
    float mark=av_repeat(y,9.8);
    float width=abs(av_repeat(y,19.6))<4.9?18.:11.5;
    float ladder=max(abs(mark)-.44,max(3.8-x,x-width));
    float tip=av_box(vec2(x-width,mark+sign(y)*1.05),vec2(.51,1.42));
    float ticks=min(ladder,tip);
    if(y<0.) ticks=max(ticks,abs(av_repeat(x,4.))-1.34);
    float center=min(abs(y)-.63,abs(abs(y)-1.8)-.17);
    c=mix(c,av_ice,av_fill(abs(y)<4.9?center:ticks,aa)*.87);

    // The fixed amber wings have a dark keyline, so they stay visible when
    // the moving horizon and the pitch ladder pass through them.
    float wings=av_box(vec2(x-18.2,p.y),vec2(8.3,.82));
    wings=min(wings,av_box(vec2(x-10.5,p.y+1.9),vec2(.86,2.58)));
    float pip=abs(length(p)-3.04)-.81;
    float reticle=min(wings,pip);
    c=mix(c,av_ink,av_fill(reticle-1.,aa));
    c=mix(c,av_amber,av_fill(reticle,aa));

    // Reference ticks and the top index on the attitude arc.
    if(p.y>20.) {
        float r=length(p);
        float cardinal=min(abs(x-14.5),abs(x-7.51));
        float arc=max(abs(r-29.)-.39,x-19.);
        float index=max(abs(r-29.)-1.45,cardinal-.59);
        c=mix(c,av_cyan,av_fill(min(arc,index),aa));
        float caret=max(abs(p.y-28.6)-2.05,x*.92-(p.y-26.5)*.73);
        c=mix(c,av_amber,av_fill(caret,aa));
    }
    return c;
}

vec3 av_primary(vec2 p,float aa) {
    float x=abs(p.x);
    float speed=clamp(scene.flight.y,0.,9999.);
    float altitude=max(0.,scene.flight.x);
    float heading=mod(scene.flight.z,360.);
    vec3 c=av_ink;
    if(abs(p.y)>33.) {
        // Heading ribbon across the upper edge. Every fifth tick is long.
        if(p.y>0.) {
            float tape=p.x+heading*2.4;
            float peak=abs(av_repeat(tape,60.))<6.?8.:4.;
            float tick=max(abs(av_repeat(tape,12.))-.57,abs(p.y-35.-peak*.5)-peak*.5);
            c=mix(c,av_cyan,av_fill(tick,aa));
            c=mix(c,av_rule,av_fill(abs(p.y-34.)-.47,aa));
            if(x<21.) {
                vec2 q=p-vec2(0.,41.7);
                float frame=max(av_box(q,vec2(17.4,7.35)),x+.72*abs(q.y)-20.2);
                c=mix(c,av_ink,av_fill(frame-2.,aa));
                c=mix(c,av_mint,av_fill(frame,aa));
                c=mix(c,av_ink,av_value(q,mod(floor(heading+.5),360.),3,10.9,true,aa));
            }
        } else {
            float pitch=scene.flight.w;
            c=mix(c,av_rule,av_fill(abs(p.y+34.)-.48,aa));
            vec2 q=p+vec2(0.,41.45);
            if(x<24.) {
                float t=av_legend(q+vec2(11.,0.),uvec4(av_P,av_I,av_T,0u),3,1.25,aa);
                c=mix(c,av_cyan,t);
                float d=av_box(q-vec2(1.4,0),vec2(2.57,.6));
                if(pitch>=0.)d=min(d,av_box(q-vec2(1.4,0),vec2(.6,2.57)));
                d=min(d,abs(length(q-vec2(21.,3.4))-1.4)-.51);
                float v=av_value(q-vec2(11.6,0),abs(pitch),2,10.35,true,aa);
                c=mix(c,av_ice,max(v,av_fill(d,aa)));
            } else {
                float bar=max(abs(q.y)-1.13,abs(x-62.)-32.);
                c=mix(c,av_rule,av_fill(bar,aa)*.68);
                float signal=p.x<0.?scene.pilot.y:scene.pilot.x;
                c=mix(c,av_mint,av_fill(max(bar,x-30.-64.*signal),aa));
            }
        }
        return c;
    }
    if(x<43.)return av_attitude(p,aa);
    bool left=p.x<0.;
    bool km=altitude>=9999.5;
    float measurement=left?speed:(km?altitude*.001:altitude);
    if(x<54.) {
        float tape=p.y+(left?speed*.32:altitude*.064);
        float w=abs(av_repeat(tape,25.))<2.5?6.5:3.25;
        float ruler=max(abs(av_repeat(tape,5.))-.48,abs(x-44.-.5*w)-.5*w);
        c=mix(c,av_rule,av_fill(min(ruler,abs(x-44.)-.48),aa));
        float needle=max(abs(p.y)*1.35-(x-45.),x-53.);
        return mix(c,av_amber,av_fill(needle,aa));
    }
    vec2 q=vec2(p.x-sign(p.x)*78.,p.y);
    if(abs(q.y)<12.5) {
        float border=max(av_box(q,vec2(23.3,11.)),abs(q.x)+abs(q.y)-31.2);
        c=mix(c,av_glass,av_fill(border,aa));
        c=mix(c,av_cyan,av_fill(abs(border)-.47,aa));
        float v=av_value(q,measurement,4,15.44,false,aa);
        return mix(c,av_ice,v);
    }
    if(q.y>0.) {
        uvec4 label=left?uvec4(av_S,av_P,av_D,0u):uvec4(av_A,av_L,av_T,0u);
        return mix(c,av_mint,av_legend(q-vec2(0.,21.6),label,3,1.52,aa));
    }
    uvec4 label=left?uvec4(av_M,av_slash,av_S,0u):
                 (km?uvec4(av_K,av_M,0u,0u):uvec4(av_M,0u,0u,0u));
    return mix(c,av_cyan,av_legend(q+vec2(0.,21.4),label,left?3:(km?2:1),1.26,aa));
}
// Independent start-up meters. The armor check only completes once there
// is bus power. Thrust is a separate continuous indication, not armor loss.
vec3 av_systems(vec2 p,float aa) {
    float power=clamp(scene.pilot.x,0.,1.);
    float drive=clamp(scene.pilot.y,0.,1.);
    vec3 c=av_ink;
    if(p.y< -24.) {
        c=mix(c,av_rule,av_fill(abs(p.y+26.)-.48,aa));
        vec2 q=p+vec2(0.,37.2);
        if(q.x< -35.) {
            float label=av_legend(q+vec2(48.,0.),uvec4(av_T,av_H,av_R,0u),3,1.46,aa);
            return mix(c,drive>.02?av_amber:av_cyan,label);
        }
        float level=(q.x+33.)/93.;
        float meter=max(av_box(q-vec2(13.5,0.),vec2(46.5,4.65)),
                        abs(av_repeat(level*93.-3.1,6.2))-2.47);
        float enabled=step(floor(level*15.)+.5,drive*15.);
        vec3 tint=mix(av_glass,mix(av_mint,av_amber,step(.75,level)),enabled);
        return mix(c,tint,av_fill(meter,aa));
    }

    bool hull=p.x>0.;
    vec2 q=p-vec2(hull?31.8:-31.8,11.5);
    vec3 accent=hull?av_cyan:av_mint;
    float f=hull?smoothstep(.19,.94,power):power;
    float r=length(q);
    if(r>20.) {
        float angle=atan(q.x,q.y);
        float progress=(angle+2.35)/4.70;
        float arc=max(abs(r-25.3)-2.05,(abs(angle)-2.35)*25.3);
        float level=av_fill((progress-f)*119.,aa);
        c=mix(c,mix(av_glass,accent,level),av_fill(arc,aa));
        float tick=max(abs(r-30.)-1.45,abs(av_repeat(angle,.235))*30.-.61);
        tick=max(tick,(abs(angle)-2.38)*30.);
        c=mix(c,mix(av_rule,av_ice,level),av_fill(tick,aa));
        if(q.y< -20.) {
            uvec4 label=hull?uvec4(av_H,av_U,av_L,av_L):uvec4(av_P,av_W,av_R,0u);
            c=mix(c,accent,av_legend(q+vec2(0.,26.),label,hull?4:3,1.44,aa));
        }
        return c;
    }
    if(q.y>8.4) {
        vec2 s=q-vec2(0.,14.);
        if(hull) {
            // Pointed shield with a central ridge.
            float shell=max(av_box(s,vec2(5.3,4.7)),abs(s.x)*.57-s.y-5.55);
            float line=min(abs(shell)-.71,max(abs(s.x)-.55,abs(s.y)-2.65));
            return mix(c,accent,av_fill(line,aa));
        }
        s.x+=.53*s.y;
        float bolt=min(av_box(s-vec2(-1.,2.),vec2(2.,2.74)),
                       av_box(s-vec2(1.,-2.),vec2(2.,2.74)));
        return mix(c,accent,av_fill(bolt,aa));
    }
    return mix(c,av_ice,av_value(q+vec2(0.,2.),f*100.,3,16.8,false,aa));
}

vec3 av_radar(vec2 p,float aa) {
    float t=scene.pilot.w;
    float alert=clamp(scene.pilot.z,0.,1.);
    float lock=smoothstep(.16,.86,scene.pilot.y);
    float pulse=.78+.22*sin(7.5*t);
    vec3 target=mix(mix(av_mint,av_amber,lock),av_red,alert);
    vec3 c=av_ink;
    if(p.x>24.) {
        vec2 q=p-vec2(45.,0.);
        c=mix(c,av_rule,av_fill(abs(p.x-25.)-.51,aa));
        if(q.y>17.) {
            // Reverse contrast on acquisition. Red is reserved for warnings.
            float panel=max(av_box(q-vec2(0.,29.),vec2(17.,9.)),abs(q.x)+abs(q.y-29.)-22.6);
            c=mix(c,mix(av_glass,target,lock),av_fill(panel,aa));
            uvec4 label=lock>.5?uvec4(av_L,av_O,av_C,av_K):uvec4(av_S,av_C,av_A,av_N);
            if(alert>.25) label=uvec4(av_W,av_A,av_R,av_N);
            float text=av_legend(q-vec2(0.,29.),label,4,1.43,aa);
            c=mix(c,lock>.5?av_ink:av_mint,text);
        } else if(q.y< -19.) {
            // Discrete received signal strength.
            float slot=floor((q.x+15.)/6.);
            float h=3.+slot*.91;
            float bar=av_box(vec2(av_repeat(q.x,6.),q.y+35.-h),vec2(2.14,h));
            bar=max(bar,abs(q.x)-15.);
            float power=scene.pilot.x*(.72+.28*lock);
            vec3 ink=slot+.5<=power*5.?target:av_glass;
            c=mix(c,ink,av_fill(bar,aa));
        } else {
            vec2 b=abs(q);
            float gate=abs(av_box(q,vec2(12.,12.)))-.87;
            gate=max(gate,5.8-min(b.x,b.y));
            float blip=abs(length(q)-6.53)-.79;
            float center=min(b.x,b.y)-.59;
            float sight=min(gate,min(blip,max(center,max(b.x,b.y)-3.9)));
            c=mix(c,target,av_fill(sight,aa)*(1.-alert));
            float tri=max(.88*b.x+.5*q.y-7.,-q.y-9.);
            float ex=min(av_box(q-vec2(0.,2.1),vec2(1.13,4.62)),
                         av_box(q+vec2(0.,5.5),vec2(1.16,1.15)));
            c=mix(c,av_red*pulse,av_fill(tri,aa)*alert);
            c=mix(c,av_ice,av_fill(ex,aa)*alert);
        }
        return c;
    }

    vec2 q=p+vec2(20.,0.);
    float r=length(q);
    if(r>40.) {
        float card=min(abs(q.x),abs(q.y));
        float diagonal=abs(abs(q.x)-abs(q.y))*.7071;
        float d=max(abs(r-42.5)-1.7,min(card,diagonal)-.83);
        float top=max(abs(q.y-44.7)-2.94,abs(q.x)-.83*(q.y-41.7));
        c=mix(c,av_cyan,av_fill(d,aa));
        return mix(c,target,av_fill(top,aa));
    }
    float angle=2.21*t+radians(scene.flight.z);
    vec2 ray=vec2(sin(angle),cos(angle));
    float across=dot(q,vec2(-ray.y,ray.x));
    float along=dot(q,ray);
    float front=max(0.,along/max(1.,r));
    float fan=front*front*step(0.,across);
    c+=vec3(.028,.173,.159)*fan*fan;
    float rings=abs(av_repeat(r,13.))- .44;
    float grid=min(abs(q.x),abs(q.y))-.34;
    c=mix(c,av_rule,av_fill(min(rings,grid),aa)*.68);
    c=mix(c,av_mint,av_fill(max(abs(across)-.54,-along),aa)*.89);
    c=mix(c,av_cyan,av_fill(abs(r-39.25)-.64,aa));
    c=mix(c,av_ice,av_fill(r-1.47,aa));

    // A projected contact and two echoes. Brackets tighten as the engines
    // come online, then change color with the cockpit's actual alert signal.
    vec2 drift=vec2(sin(t*.65),cos(t*.51));
    vec2 hit=vec2(10.,13.)+scene.globe.xy*9.+drift*(5.-3.*lock);
    vec2 m=q-hit;
    float ghost=min(length(q-vec2(-18.,-15.)),length(q-vec2(-24.,8.)));
    c=mix(c,av_cyan,av_fill(ghost-1.67,aa)*(.47+.53*fan));
    float size=mix(10.35,6.5,lock);
    float corners=max(abs(av_box(m,vec2(size)))-.85,size-4.6-min(abs(m.x),abs(m.y)));
    c=mix(c,target,av_fill(corners,aa));
    c=mix(c,target*pulse,av_fill(abs(m.x)+abs(m.y)-3.79,aa));
    return c;
}

vec3 avionics(int id,vec2 uv) {
    vec2 p=(uv-.5)*vec2(id==0?210.:135.,100.);
    vec2 footprint=fwidth(p);
    float aa=clamp(.58*max(footprint.x,footprint.y),.08,2.);
    if(id==0)return av_primary(p,aa);
    if(id==1)return av_systems(p,aa);
    return av_radar(p,aa);
}
#endif
