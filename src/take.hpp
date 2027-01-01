#pragma once
#include "audio.hpp"
#include <algorithm>
#include <cmath>

namespace vaym {
// Prepared on the UI thread. Only the WASAPI worker writes until joined.
class Take {
    Audio audio;
    size_t written=0;
public:
    explicit Take(size_t capacity){audio.samples.resize(2*capacity);}
    size_t frames()const noexcept{return written;}
    bool full()const noexcept{return written==audio.frames();}
    float append(const float* stereo,size_t count,bool mono) noexcept {
        float peak=0;
        count=std::min(count,audio.frames()-written);
        auto safe=[](float v){return std::isfinite(v)?std::clamp(v,-1000.f,1000.f):0.f;};
        for(size_t i=0;i<count;++i){
            float l=stereo?safe(stereo[i*2]):0;
            float r=stereo?safe(stereo[i*2+1]):0;
            if(mono)l=r=(l+r)*.5f;
            audio.samples[2*written]=l;
            audio.samples[2*written+1]=r;
            ++written;
            peak=std::max({peak,std::abs(l),std::abs(r)});
        }
        return peak;
    }
    Audio finish(){
        audio.samples.resize(written*2);
        // Off the audio thread. Retain the original buffer if compaction fails.
        try{audio.samples.shrink_to_fit();}catch(const std::bad_alloc&){}
        written=0;
        return std::move(audio);
    }
};
}
