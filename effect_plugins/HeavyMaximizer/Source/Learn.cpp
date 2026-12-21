#include "Engine.h"
#include <algorithm>
#include <cmath>

namespace heavy {
void Capture::prepare(double sampleRate) {
    stage=idle;
    rate=sampleRate;
    for(auto& a:audio) a.resize(size_t(rate*12));
}
void Capture::push(float* const* data,int nch,int frames,const Settings& s) {
    int current=stage.load();
    if(current==arm) {
        if(!stage.compare_exchange_strong(current,recording)) return;
        length=0; seconds=0; channels=nch; used=s;
        current=recording;
    }
    if(current!=recording && current!=finish) return;
    if(current==recording) {
        auto n=std::min(frames,int(audio[0].size())-length);
        for(int c=0;c<channels;++c) std::copy_n(data[c],n,audio[c].data()+length);
        length+=n; seconds=float(length/rate);
        if(length<int(audio[0].size())) return;
    }
    stage.compare_exchange_strong(current,length>=rate?ready:failed);
}

// Runs on a worker. Re-render the same excerpt with fixed controls, including
// the final limiter. Bound CPU time even when loudness saturates below target.
void Capture::analyse(const std::atomic<bool>& cancel) {
    Engine engine;
    engine.prepare(rate);
    constexpr int block=512;
    float buf[2][block];
    float* ptrs[]{buf[0],buf[1]};
    auto run=[&](float drive) {
        engine.reset();
        auto copy=used;
        copy[gain]=drive;
        for(int off=0;off<length+engine.latencySamples();off+=block) {
            if(cancel.load()) return -100.f;
            int n=std::min(block,length+engine.latencySamples()-off);
            for(int c=0;c<channels;++c) {
                int actual=std::clamp(length-off,0,n);
                if(actual>0) std::copy_n(audio[c].data()+off,actual,ptrs[c]);
                std::fill(ptrs[c]+actual,ptrs[c]+n,0.f);
            }
            engine.process(ptrs,channels,n,copy);
        }
        ++progress;
        return engine.display.integratedOut.load();
    };
    float lo=-12,hi=30;
    for(int i=0;i<8 && !cancel.load();++i) {
        float mid=(lo+hi)*.5f;
        if(run(mid)<used[target]) lo=mid;
        else hi=mid;
    }
    suggested=std::round((lo+hi)*5)*.1f;
    float neighbour=suggested>29 ? suggested-1 : suggested+1;
    float adjacent=run(neighbour);
    predicted=run(suggested);
    reduction=engine.display.maxGR;
    efficiency=(adjacent-predicted)/(neighbour-suggested);
    if(!cancel.load()) stage=std::abs(predicted-used[target])<.35f ? done:failed;
}
}
