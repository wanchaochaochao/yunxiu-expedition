#pragma once
#ifdef __ANDROID__
#include <aaudio/AAudio.h>
#include <android/asset_manager.h>
#include <android/log.h>
#include <chrono>
#define YX_AUDIO_LOG(priority,...) __android_log_print(priority,"YunxiuVK","audio " __VA_ARGS__)
#endif

class ExpeditionSound {
    expedition_audio::Mixer mixer;
#ifdef __ANDROID__
    using Clock=std::chrono::steady_clock;
    AAudioStream* stream=nullptr;
    std::atomic<int32_t> disconnected{0};
    std::atomic<unsigned> written{0},firstPeak{0};
    Clock::time_point retry{},progress{};
    unsigned route=0,lastWritten=0;
    bool pcm16=true,reported=false;
    static aaudio_data_callback_result_t audio(AAudioStream*,void* user,void* output,int32_t frames) {
        auto& self=*static_cast<ExpeditionSound*>(user);
        bool measure=!self.firstPeak.load();
        float peak=0;
        float scratch[2*256];
        for(int pos=0;pos<frames;pos+=256) {
            int count=std::min(frames-pos,256);
            auto* block=self.pcm16?scratch:static_cast<float*>(output)+2*pos;
            self.mixer.render(block,count);
            if(measure)
                for(int i=0;i<count*2;i++)peak=std::max(peak,std::abs(block[i]));
            if(self.pcm16) {
                auto* dst=static_cast<int16_t*>(output)+2*pos;
                for(int i=0;i<count*2;i++)dst[i]=int16_t(32767.f*block[i]);
            }
        }
        self.written.fetch_add(unsigned(frames));
        if(peak>.001f)self.firstPeak.store(unsigned(32767*peak));
        return AAUDIO_CALLBACK_RESULT_CONTINUE;
    }
    static void error(AAudioStream*,void* user,aaudio_result_t err) {
        static_cast<ExpeditionSound*>(user)->disconnected.store(err);
    }
    void close() {
        if(!stream)return;
        AAudioStream_requestStop(stream);
        AAudioStream_close(stream);
        stream=nullptr;
    }
    bool failed(const char* step,aaudio_result_t result) {
        YX_AUDIO_LOG(ANDROID_LOG_WARN,"%s route=%u: %s (%d)",step,route,AAudio_convertResultToText(result),result);
        close();
        return false;
    }
    bool tryRoute() {
        AAudioStreamBuilder* builder=nullptr;
        auto result=AAudio_createStreamBuilder(&builder);
        if(result!=AAUDIO_OK)return failed("builder",result);
        // Native-rate shared output. Retry with conservative media settings
        // and with the original floating-point game path on other headsets.
        pcm16=route!=2;
        bool media=route==1;
        auto format=pcm16?AAUDIO_FORMAT_PCM_I16:AAUDIO_FORMAT_PCM_FLOAT;
        AAudioStreamBuilder_setDirection(builder,AAUDIO_DIRECTION_OUTPUT);
        AAudioStreamBuilder_setUsage(builder,media?AAUDIO_USAGE_MEDIA:AAUDIO_USAGE_GAME);
        AAudioStreamBuilder_setContentType(builder,AAUDIO_CONTENT_TYPE_MUSIC);
        AAudioStreamBuilder_setPerformanceMode(builder,media?AAUDIO_PERFORMANCE_MODE_NONE:AAUDIO_PERFORMANCE_MODE_LOW_LATENCY);
        AAudioStreamBuilder_setSharingMode(builder,AAUDIO_SHARING_MODE_SHARED);
        AAudioStreamBuilder_setFormat(builder,format);
        AAudioStreamBuilder_setChannelCount(builder,2);
        AAudioStreamBuilder_setDataCallback(builder,audio,this);
        AAudioStreamBuilder_setErrorCallback(builder,error,this);
        disconnected.store(0);
        result=AAudioStreamBuilder_openStream(builder,&stream);
        AAudioStreamBuilder_delete(builder);
        if(result!=AAUDIO_OK)return failed("open",result);
        int hz=AAudioStream_getSampleRate(stream);
        if(hz<8000 || hz>192000 || AAudioStream_getChannelCount(stream)!=2 ||
           AAudioStream_getFormat(stream)!=format)return failed("format",AAUDIO_ERROR_INVALID_FORMAT);
        written.store(0);firstPeak.store(0);reported=false;lastWritten=0;
        mixer.setup(unsigned(hz));
        result=AAudioStream_requestStart(stream);
        if(result!=AAUDIO_OK)return failed("start",result);
        progress=Clock::now();
        YX_AUDIO_LOG(ANDROID_LOG_INFO,"start route=%u rate=%d format=%s stereo device=%d burst=%d buffer=%d",
            route,hz,pcm16?"i16":"f32",AAudioStream_getDeviceId(stream),
            AAudioStream_getFramesPerBurst(stream),AAudioStream_getBufferSizeInFrames(stream));
        return true;
    }
    void open() {
        for(int attempt=0;attempt<3;attempt++){
            if(tryRoute())return;
            route=(route+1)%3;
        }
        retry=Clock::now()+std::chrono::seconds(2);
    }
    void service(bool focused) {
        if(!focused)return;
        auto now=Clock::now();
        if(!stream){
            if(now>=retry)open();
            return;
        }
        unsigned count=written.load();
        if(count!=lastWritten){lastWritten=count;progress=now;}
        int32_t err=disconnected.exchange(0);
        if(err || now-progress>std::chrono::milliseconds(1500)){
            failed(err?"disconnected":"stalled",err?err:AAUDIO_ERROR_TIMEOUT);
            route=(route+1)%3;
            open();
        }else if(!reported && firstPeak.load()) {
            reported=true;
            YX_AUDIO_LOG(ANDROID_LOG_INFO,"playing frames=%u peak16=%u written=%lld read=%lld xruns=%d device=%d",
                count,firstPeak.load(),(long long)AAudioStream_getFramesWritten(stream),
                (long long)AAudioStream_getFramesRead(stream),AAudioStream_getXRunCount(stream),
                AAudioStream_getDeviceId(stream));
        }
    }
#endif
public:
    explicit ExpeditionSound(AAssetManager* manager=nullptr) {
#ifdef __ANDROID__
        auto* asset=manager?AAssetManager_open(manager,"game/guidance.pcm",AASSET_MODE_BUFFER):nullptr;
        if(asset) {
            mixer.guidance.load(AAsset_getBuffer(asset),size_t(AAsset_getLength64(asset)));
            AAsset_close(asset);
        }
        if(mixer.guidance.lines.empty())
            YX_AUDIO_LOG(ANDROID_LOG_ERROR,"missing or invalid game/guidance.pcm");
        else YX_AUDIO_LOG(ANDROID_LOG_INFO,"guidance lines=%zu duration=%.2fs",
            mixer.guidance.lines.size()-1,mixer.guidance.pcm.size()/24000.);
        asset=manager?AAssetManager_open(manager,"game/duel.pcm",AASSET_MODE_BUFFER):nullptr;
        if(asset){
            mixer.duel.load(AAsset_getBuffer(asset),size_t(AAsset_getLength64(asset)));
            AAsset_close(asset);
        }
        if(mixer.duel.pcm.empty())
            YX_AUDIO_LOG(ANDROID_LOG_ERROR,"missing or invalid game/duel.pcm");
        else YX_AUDIO_LOG(ANDROID_LOG_INFO,"duel samples=%zu",mixer.duel.pcm.size());
        open();
#else
        (void)manager;
#endif
    }
    ~ExpeditionSound() {
#ifdef __ANDROID__
        close();
#endif
    }
    void update(const GameFrame& f,bool focused) {
        mixer.control.update(f,focused);
#ifdef __ANDROID__
        service(focused);
#endif
    }
};
#ifdef __ANDROID__
#undef YX_AUDIO_LOG
#endif
