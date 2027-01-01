#pragma once
#include "audio.hpp"
#include <algorithm>
#include <cmath>
#include <complex>
#include <numbers>
namespace vaym {
inline size_t tailFrames(const Effects& e){return e.space?size_t(rate)*e.space:0;}
struct Bell {
    double b0=1,b1=0,b2=0,a1=0,a2=0,z[2][2]{};
    explicit Bell(const Effects& e){
        if(!e.bellDb)return;
        double w=2*std::numbers::pi*e.bellHz/rate,A=std::pow(10.,e.bellDb/40),alpha=std::sin(w)/(2*e.q);
        double inv=1/(1+alpha/A);
        b0=(1+alpha*A)*inv;b1=a1=-2*std::cos(w)*inv;
        b2=(1-alpha*A)*inv;a2=(1-alpha/A)*inv;
    }
    double tick(double x,int c){
        double y=b0*x+z[c][0];z[c][0]=b1*x-a1*y+z[c][1];z[c][1]=b2*x-a2*y;return y;
    }
    std::complex<double> response(std::complex<double> z)const{
        return (b0+b1*z+b2*z*z)/(1.+a1*z+a2*z*z);
    }
};
// Eight delay lines, orthogonal Householder mixing and frequency dependent damping.
struct Space {
    std::array<std::vector<float>,8> lines;
    size_t index[8]{},age=0;
    double feedback[8]{},damp[8]{},brightness=.5;
    int mode;
    explicit Space(int preset):mode(preset){
        if(!mode)return;
        constexpr int lengths[]{1187,1321,1559,1699,1901,2053,2221,2347};
        double size=mode==1?.49:mode==2?.78:1.28;
        double decay=mode==1?.65:mode==2?1.55:2.55;
        brightness=mode==2?.76:mode==3?.29:.48;
        for(int i=0;i<8;i++){
            int n=int(lengths[i]*size)|1;
            lines[i].resize(n);
            feedback[i]=std::pow(.001,n/(rate*decay));
        }
    }
    void reset(){age=0;for(int j=0;j<8;++j){damp[j]=0;index[j]=0;}}
    void tick(float* x){
        if(!mode)return;
        double sum=0,left=0,right=0;
        for(int j=0;j<8;++j){
            double value=age<lines[j].size()?0:lines[j][index[j]];
            damp[j]+=brightness*(value-damp[j]);
            if(std::abs(damp[j])<1e-22)damp[j]=0;
            sum+=damp[j];left+=(j&2?-1:1)*damp[j];right+=(j&4?-1:1)*damp[j];
        }
        for(int j=0;j<8;++j){
            auto& line=lines[j];
            line[index[j]]=float(.35*x[j&1]+feedback[j]*(damp[j]-.25*sum));
            if(++index[j]==line.size())index[j]=0;
        }
        ++age;
        x[0]=float(.92*x[0]+.19*left);x[1]=float(.92*x[1]+.19*right);
    }
};
inline Audio instrument(int sound,int midi,double seconds){
    Audio a;
    auto count=size_t(rate*seconds);
    a.samples.resize(2*count);
    double f=440*std::exp2((midi-69)/12.);
    for(size_t i=0;i<count;++i){
        double t=double(i)/rate,phase=2*std::numbers::pi*f*t;
        double env=std::min({1.,t/(sound==1?.18:.006),(seconds-t)/.08});
        for(int c=0;c<2;++c){
            double p=phase*(c?1.0006:.9994),v=0;
            if(sound==0)v=std::sin(p+2.7*std::exp(-5*t)*std::sin(2*p))*std::exp(-2*t);
            if(sound==1)v=.55*std::sin(p)+.31*std::sin(p*1.005)+.24*std::sin(p*2)+.18*std::sin(p*.5);
            if(sound==2)for(int j=1;j<=16&&j*f<20000;j++)v+=std::sin(j*p)*std::exp(-t*(2+j))/j;
            if(sound==3)v=.66*std::sin(p*.5)+.28*std::sin(p)+.14*std::sin(2*p);
            a.samples[2*i+c]=float(.35*env*v);
        }
    }
    return a;
}
}
