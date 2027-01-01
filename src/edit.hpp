#pragma once
#include "audio.hpp"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace vaym {
inline double moveStart(double seconds,size_t frames,int bpm,bool snap){
    const double beat=60./std::clamp(bpm,30,300);
    if(snap)seconds=std::round(seconds/beat)*beat;
    return std::clamp(seconds,0.,std::max(0.,3600.-double(frames)/rate));
}
inline double sampleTime(size_t frame){
    double time=double(frame)/rate;
    return size_t(time*rate)<frame?std::nextafter(time,3601.):time;
}
inline void setKnot(Track& t,size_t frame,double db){
    if(frame>=t.audio.frames())return;
    auto it=std::lower_bound(t.curve.begin(),t.curve.end(),frame,[](Knot k,size_t f){return k.frame<f;});
    if(it!=t.curve.end()&&it->frame==frame)it->db=db;else t.curve.insert(it,{frame,db});
}
inline std::vector<Knot> curveSlice(const Track& t,size_t a,size_t b){
    if(a>=b||t.curve.empty())return {};
    std::vector<Knot> result{{0,envelope(t,a)}};
    for(auto k:t.curve)if(k.frame>a&&k.frame+1<b)result.push_back({k.frame-a,k.db});
    if(b>a+1)result.push_back({b-a-1,envelope(t,b-1)});
    return result;
}
inline void excise(Track& t,size_t a,size_t b){
    if(a>=b||b>t.audio.frames()||b-a==t.audio.frames())throw std::runtime_error("Invalid range");
    auto left=curveSlice(t,0,a);
    for(auto k:curveSlice(t,b,t.audio.frames()))left.push_back({k.frame+a,k.db});
    t.audio.samples.erase(t.audio.samples.begin()+2*a,t.audio.samples.begin()+2*b);
    t.curve=std::move(left);
}
// Session v1 has one region per track. Split onto an adjacent lane.
inline void splitLane(Project& p,size_t index,size_t frame){
    auto& t=p.tracks.at(index);
    if(!frame||frame>=t.audio.frames())throw std::runtime_error("Click inside the clip to split.");
    Track tail=t;
    tail.curve=curveSlice(t,frame,t.audio.frames());
    auto first=curveSlice(t,0,frame);
    tail.startSeconds=sampleTime(size_t(t.startSeconds*rate)+frame);
    tail.audio.samples.erase(tail.audio.samples.begin(),tail.audio.samples.begin()+frame*2);
    p.tracks.insert(p.tracks.begin()+index+1,std::move(tail));
    p.tracks[index].curve=std::move(first);
    p.tracks[index].audio.samples.resize(frame*2);
}
inline bool adjacent(const Project& p,size_t i){
    if(i+1>=p.tracks.size())return false;
    auto& a=p.tracks[i];auto& b=p.tracks[i+1];
    return size_t(a.startSeconds*rate)+a.audio.frames()==size_t(b.startSeconds*rate);
}
inline void joinLane(Project& p,size_t i){
    if(!adjacent(p,i))throw std::runtime_error("The next track must start at the end of this clip.");
    auto& a=p.tracks[i].audio.samples;
    auto& b=p.tracks[i+1].audio.samples;
    auto& track=p.tracks[i];auto& next=p.tracks[i+1];
    if(!track.curve.empty()||!next.curve.empty()){
        auto n=track.audio.frames();
        setKnot(track,n-1,envelope(track,n-1));
        track.curve.push_back({n,envelope(next,0)});
        for(auto k:next.curve)if(k.frame)track.curve.push_back({n+k.frame,k.db});
    }
    a.insert(a.end(),b.begin(),b.end());
    p.tracks.erase(p.tracks.begin()+i+1);
}
inline void fadeEdge(Audio& a,bool end){
    auto n=std::min<size_t>(a.frames(),rate/4);
    for(size_t i=0;i<n;++i){
        auto k=2*(end?a.frames()-1-i:i);
        float gain=float(i)/std::max<size_t>(1,n-1);
        a.samples[k]*=gain;
        a.samples[k+1]*=gain;
    }
}
}
