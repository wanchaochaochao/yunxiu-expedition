#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace expedition_audio {

// One wavetable for all instruments and effects. The callback only advances
// phases and envelopes. Even pitch conversion happens before the stream opens.
struct Synth {
    static constexpr int size=2048;
    std::array<float,size+1> wave{},strings{},silk{};
    float notes[96]{},step=0;
    unsigned rate=48000;
    void tune(unsigned hz) {
        rate=hz;
        step=1.f/hz;
        for(int i=0;i<=size;++i) {
            float a=i*6.28318530718f/size;
            wave[i]=std::sin(a);
            strings[i]=wave[i]+.39f*std::sin(2*a)+.23f*std::sin(3*a)+.08f*std::sin(4*a);
            silk[i]=wave[i]+.49f*std::sin(2*a)+.24f*std::sin(3*a)+.19f*std::sin(5*a)+.11f*std::sin(7*a);
        }
        for(int i=0;i<96;i++)notes[i]=440.f*std::exp2((i-69)/12.f);
    }
    static float lookup(const std::array<float,size+1>& table,float p) {
        float index=p*size;
        int i=int(index);
        return table[i]+(table[i+1]-table[i])*(index-i);
    }
    float advance(float& p,float hz) const {
        p+=step*hz;
        if(p>=1)p-=1;
        return p;
    }
    float tone(float& p,float hz) const {return lookup(wave,advance(p,hz));}
};

enum Theme : unsigned { Summit, City, Voyage, Duel, Home, Lament };

// Music is written in eighth notes. Each scene changes instrumentation and
// tempo. Keep the harmony playing under free exploration and controller waits.
struct Score {
    struct Chord {
        int bass,third,fifth,color;
        int note(int i) const {return i==0?bass+12:i==1?third:i==2?fifth:color;}
    };
    struct Pad {float left[4]{},right[4]{},hz[4]{},level=0;};
    Pad pad[2]{};
    struct Pluck {float pitch=0,phase=0,env=0;};
    Pluck pluck[4]{};
    int beat=-1,bank=0,picker=0;
    unsigned theme=Summit;
    float remaining=0,period=0,root=0,bass=0,bassEnv=0;
    float lead=0,leadHz=0,breath=0,hold=0,vibrato=0;
    float skin=0,drum=0,bound=0,snare=0,hat=0;
    void sequence(const Synth& s,unsigned next) {
        // D add9, B minor, G maj9, A sus4, F# minor, E minor, open D, Bm9.
        constexpr Chord harmony[]={{38,54,57,64},{35,50,54,57},{31,47,50,57},{33,52,57,62},
                                   {30,45,49,52},{40,55,59,62},{38,57,62,66},{35,50,54,61}};
        constexpr int changes[][8]={
            {0,1,2,3,4,1,2,6},{1,4,2,3,1,4,5,3},{2,0,1,3,2,0,5,3},
            {7,2,5,4,1,2,3,4},{6,2,0,3,1,2,3,0},{1,4,5,7,2,1,5,4}
        };
        // Positive values start notes, zero ties, -1 rests. A rising fifth
        // answered by the falling second recurs in the final ascent.
        constexpr int motif[][32]={
            {62,0,69,71,74,0,0,-1, 71,0,69,0,66,0,0,-1, 64,0,66,69,71,0,69,0, 64,0,0,-1,62,64,66,-1},
            {-1,66,69,0,71,0,74,0, 76,0,0,74,71,0,69,-1, 66,0,64,0,62,0,64,66, 62,0,0,0,0,-1,-1,-1},
            {71,0,74,0,78,0,76,74, 69,0,0,0,66,0,69,0, 71,0,0,69,66,0,64,0, 69,0,0,0,0,-1,-1,66},
            {59,-1,59,62,66,0,64,-1, 62,0,59,-1,55,-1,59,62, 64,0,66,-1,67,66,64,-1, 61,0,0,-1,54,-1,57,0}
        };
        constexpr float lengths[]={.368f,.3125f,.294f,.234375f,.395f,.46f};
        if(theme!=next){beat=-1;remaining=0;theme=next;}
        period=lengths[theme];
        remaining+=period;
        beat=(beat+1)%128;
        const int bar=beat/8,slot=beat%8;
        const Chord& ch=harmony[changes[theme][bar%8]];
        bool battle=theme==Duel,travel=theme==Voyage;
        if(slot==0) {
            bank^=1;
            for(int i=0;i<4;i++)pad[bank].hz[i]=s.notes[ch.note(i)];
            root=s.notes[ch.bass];
        }
        if(slot==0 || (slot==4 && theme!=Lament) || (battle && (slot==3 || slot==6)))
            bassEnv=slot==0?1.f:.72f;
        constexpr int roll[]={0,2,1,3,2,1,3,2, 0,1,2,3,1,3,2,1};
        if(theme!=Lament && (battle || travel || slot%2==0 || slot==3)) {
            auto& p=pluck[picker++%4];
            int key=ch.note(roll[(beat+8*(bar/8))%16]);
            p={s.notes[key+(battle?0:12)],0,(slot==0?1.f:.65f)*(theme==City?1.2f:1.f)};
        }
        int line=battle?3:travel && bar%8<4?2:(bar/4)%2;
        int pitch=motif[line][beat%32];
        if(theme==Lament || (theme==City && bar%8<4) || (bar>=8 && bar<12))pitch=-1;
        if(pitch>0)leadHz=s.notes[pitch-(theme==City?12:0)];
        hold=pitch<0?0:period*(motif[line][(beat+1)%32]==0?1.f:.84f);
        if(travel || battle || theme==City) {
            if(slot==0 || slot==4 || (battle && (slot==3||slot==7)))
                drum=slot==0?1.f:.65f;
            if(battle && (slot==2 || slot==6))snare=.84f;
            hat=slot%2?.62f:.25f;
        }else if(slot==0 && bar%2==0 && theme!=Lament)drum=.56f;
    }

    void play(const Synth& s,unsigned target,float noise,float hiss,float& mid,float& side) {
        if(remaining<=0 || target!=theme)sequence(s,target);
        remaining-=s.step;
        float left=0,right=0;
        for(int b=0;b<2;b++) {
            auto& p=pad[b];
            p.level+=((bank==b?1.f:0.f)-p.level)*s.step*6;
            if(p.level<.001f)continue;
            float l=0,r=0;
            for(int j=0;j<4;j++) {
                l+=s.lookup(s.strings,s.advance(p.left[j],p.hz[j]*.997f));
                r+=s.lookup(s.strings,s.advance(p.right[j],p.hz[j]*1.003f));
            }
            left+=l*p.level;
            right+=r*p.level;
        }
        mid=.041f*(left+right);
        side=.029f*(left-right);
        for(int j=0;j<4;j++) {
            auto& p=pluck[j];
            if(p.env<.0001f)continue;
            float v=.149f*p.env*s.lookup(s.silk,s.advance(p.phase,p.pitch*(1+.003f*p.env)));
            p.env-=p.env*s.step*3.35f;
            mid+=v;side+=j%2?.35f*v:-.35f*v;
        }
        hold-=s.step;
        breath+=((hold>0?1.f:0.f)-breath)*s.step*28;
        float vib=s.tone(vibrato,5.24f);
        float pipe=s.tone(lead,leadHz*(.987f+breath*(.013f+.003f*vib)));
        float leadNote=breath*(.138f*pipe+.027f*(pipe*pipe-.5f)+.042f*hiss);
        mid+=leadNote;side+=.11f*leadNote;
        bassEnv-=bassEnv*s.step*1.38f;
        mid+=(.052f+.115f*bassEnv)*s.lookup(s.strings,s.advance(bass,root));
        if(drum+snare+hat>.0001f) {
            mid+=drum*(.25f*s.tone(skin,63+61*drum*drum)+.087f*s.tone(bound,156+59*drum)+.21f*drum*hiss);
            float tick=(noise-hiss)*hat;
            mid+=.067f*tick+.26f*snare*hiss;
            side-=.027f*tick;
            drum-=drum*s.step*6;snare-=snare*s.step*16;hat-=hat*s.step*48;
        }
    }
};
} // namespace expedition_audio
