#pragma once
#include "audio.hpp"
#include <algorithm>
#include <cmath>
#include <numbers>
#include <stdexcept>
namespace vaym {
// Time-domain pitch-synchronous overlap-add for a selected sustained vowel.
// Find a stable period, then follow nearby positive peaks without changing duration.
inline double tuneNote(Audio& audio,size_t begin,size_t end,int cents){
    if(end>audio.frames()||end<=begin||end-begin<rate/10||end-begin>rate*6||std::abs(cents)>200)
        throw std::runtime_error("Select a single note (0.1 - 6 s)");
    const int n=int(end-begin);
    auto sample=[&](int i,int c){return double(audio.samples[2*(begin+i)+c]);};
    double energy[2]{};
    for(int i=0;i<n;++i)for(int c=0;c<2;++c)energy[c]+=sample(i,c)*sample(i,c);
    int ch=energy[1]>energy[0];
    auto mono=[&](int i){return sample(i,ch);};
    constexpr int minLag=rate/1000,maxLag=rate/70;
    double corr[maxLag+1]{},best=0;
    for(int lag=minLag;lag<=maxLag;++lag){
        double cross=0,a=0,b=0;
        for(int i=0;i<n-maxLag;i+=std::max(2,n/5000)){
            double l=mono(i),r=mono(i+lag);
            cross+=l*r;a+=l*l;b+=r*r;
        }
        corr[lag]=cross/std::sqrt(a*b+1e-14);best=std::max(best,corr[lag]);
    }
    int period=minLag;
    while(period<maxLag&&(corr[period]<.91*best||corr[period]<corr[period+1]||corr[period]<corr[period-1]))++period;
    if(best<.68||corr[period]<.68)throw std::runtime_error("No stable voiced note");
    auto peak=[&](int lo,int hi){
        int p=lo;for(int j=lo+1;j<=hi;++j)if(mono(j)>mono(p))p=j;
        return p;
    };
    std::vector<int> marks{peak(0,period-1)};
    while(marks.back()+period+period/5<n){
        int center=marks.back()+period;
        marks.push_back(peak(center-period/5,center+period/5));
    }
    double ratio=std::exp2(cents/1200.);
    std::vector<double> sum(2*n),weights(n);
    size_t m=0;
    for(double target=marks.front();target<n;){
        while(m+1<marks.size()&&2*target>marks[m]+marks[m+1])++m;
        int local=m+1<marks.size()?marks[m+1]-marks[m]:period;
        int pos=int(std::round(target));
        for(int d=-local;d<=local;++d){
            int src=marks[m]+d,dst=pos+d;
            if(src<0||src>=n||dst<0||dst>=n)continue;
            double w=.5+.5*std::cos(std::numbers::pi*d/local);
            weights[dst]+=w;
            for(int c=0;c<2;++c)sum[2*dst+c]+=sample(src,c)*w;
        }
        target+=local/ratio;
    }
    for(int i=0;i<n;++i)if(weights[i]>1e-6){
        double wet=std::min(1.,std::min(i,n-1-i)/double(std::max(period,480)));
        for(int c=0;c<2;++c)
            audio.samples[2*(begin+i)+c]=float((1-wet)*sample(i,c)+wet*sum[2*i+c]/weights[i]);
    }
    return double(rate)/period;
}
}
