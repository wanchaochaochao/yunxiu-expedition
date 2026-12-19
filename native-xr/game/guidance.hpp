#pragma once
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace expedition_audio {

// XR publishes the line and its elapsed time together. Advance at the audio
// clock between cues so a low or uneven frame rate can't repeat syllables.
struct SpeechCue {
    static_assert(std::atomic<uint64_t>::is_always_lock_free);
    std::atomic<uint64_t> message{0};
    uint16_t serial=0;
    unsigned previous=0;
    float last=0;
    void publish(int voice,float elapsed,bool restart) {
        unsigned id=voice>0 && voice<=65535?unsigned(voice):0;
        if(id!=previous || restart || elapsed<last-.08f)++serial;
        previous=id;
        last=elapsed;
        auto offset=uint32_t(std::clamp(elapsed,0.f,3600.f)*24000);
        message.store((uint64_t(serial)<<48)|(uint64_t(id)<<32)|offset);
    }
};

struct Guidance {
    struct Line {uint32_t start,length;float scale;};
    std::vector<Line> lines;
    std::vector<int16_t> pcm;
    Line current{};
    uint32_t command=0;
    double pos=0;
    float duck=0,fade=0;
    // The APK and both target CPUs are little endian. Read unaligned asset
    // headers by value and validate every count before touching any samples.
    bool load(const void* bytes,size_t size) {
        if(!bytes || size<8 || size>64*1024*1024 || size%2)return false;
        auto word=[bytes](int i){
            uint32_t v;
            std::memcpy(&v,static_cast<const char*>(bytes)+i*4,sizeof(v));
            return v;
        };
        unsigned count=word(0);
        if(count==0 || count>65535 || 4*(count+1)>size || word(1)!=0)return false;
        uint32_t total=uint32_t((size-4*(count+1))/2);
        uint32_t length=0;
        for(unsigned i=0;i<count;i++){
            uint32_t n=word(i+1);
            if(n>total-length)return false;
            length+=n;
        }
        if(total==0 || total!=length)return false;
        pcm.resize(total);
        std::memcpy(pcm.data(),static_cast<const char*>(bytes)+4*(count+1),2*total);
        lines.resize(count);
        for(unsigned i=0,start=0;i<count;i++){
            unsigned n=word(i+1);
            // Match the loudness of separately recorded lines, with bounded
            // gain for whispers and lines containing long pauses.
            double energy=0;
            for(unsigned j=0;j<n;j++){
                float v=pcm[start+j]*(1.f/32768);
                energy+=v*v;
            }
            float rms=std::sqrt(energy/std::max(1u,n));
            lines[i]={start,n,std::clamp(.203f/std::max(.001f,rms),.45f,4.f)/32768.f};
            start+=n;
        }
        return true;
    }
    void sync(const SpeechCue& cue,bool resumed) {
        const uint64_t msg=cue.message.load();
        const uint32_t event=uint32_t(msg>>32),id=event&65535;
        if(event==command && !resumed)return;
        if(event!=command || std::abs(pos-double(uint32_t(msg)))>2400) {
            command=event;
            current=id<lines.size()?lines[id]:Line{};
            pos=uint32_t(msg);
            fade=0;
        }
    }
    float sample(float step) {
        bool speaking=pos<current.length;
        duck+=((speaking?1.f:0.f)-duck)*step*(speaking?135.f:4.5f);
        if(!speaking)return 0;
        unsigned i=unsigned(pos);
        auto p=pcm.data()+current.start;
        float v=p[i]+float(pos-i)*(p[std::min(i+1,current.length-1)]-p[i]);
        float release=std::min(1.f,float(current.length-pos)/192);
        pos+=24000.*step;
        fade=std::min(1.f,fade+step*250);
        return v*current.scale*release*fade;
    }
};
} // namespace expedition_audio
