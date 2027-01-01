#pragma once
#include <atomic>
#include <cmath>
#include <algorithm>
#include <array>
namespace vaym {
// 48 kHz stereo. 100 ms hops, overlapping 400 ms windows, histogram relative gate.
struct MixMeter {
    struct Filter {
        double b0,b1,b2,a1,a2,z1=0,z2=0;
        double run(double x){
            double y=x*b0+z1;z1=x*b1-y*a1+z2;z2=x*b2-y*a2;return y;
        }
    };
    Filter shelf[2],cut[2];
    double energy=0,history[30]{},bins[1001]{},sum=0;
    unsigned long long counts[1001]{},blocks=0,total=0;
    int pos=0,frames=0;
    std::atomic<float> moment{-100},shortTerm{-100},integrated{-100};
    std::atomic<float> wave[1024]{};
    std::atomic<float> truePeak{0};
    float taps[3][16]{},delay[2][16]{},highest=0;
    unsigned cursor=0;
    MixMeter(){
        for(int p=0;p<3;p++){
            double sum=0;
            for(int j=0;j<16;j++){
                double d=j-7-(p+1)*.25,a=3.141592653589793*d;
                taps[p][j]=float(std::sin(a)/a*(.5+.5*std::cos(a/8)));sum+=taps[p][j];
            }
            for(float& x:taps[p])x/=float(sum);
        }
        for(int i=0;i<2;i++){
            shelf[i]={1.53512485958697,-2.69169618940638,1.19839281085285,-1.69065929318241,.73248077421585};
            cut[i]={1,-2,1,-1.99004745483398,.99007225036621};
        }
    }
    static double loud(double e){return -.691+10*std::log10(std::max(1e-12,e));}
    void push(const float* x){
        wave[cursor++%1024].store((x[0]+x[1])*.5f,std::memory_order_relaxed);
        for(int j=0;j<2;j++){double y=cut[j].run(shelf[j].run(x[j]+1e-20));energy+=y*y;}
        for(int c=0;c<2;c++){
            auto& d=delay[c];for(int j=15;j>0;j--)d[j]=d[j-1];d[0]=x[c];
            highest=std::max(highest,std::abs(x[c]));
            for(auto& kernel:taps){float y=0;for(int j=0;j<16;j++)y+=kernel[j]*d[j];highest=std::max(highest,std::abs(y));}
        }
        if(++frames!=4800)return;
        truePeak=highest;
        frames=0;history[pos]=energy/4800;energy=0;pos=(pos+1)%30;
        if(++blocks<4)return;
        double m=0,s=0;
        for(int i=0;i<30;i++){auto e=history[(pos+29-i)%30];s+=e;if(i<4)m+=e;}
        m/=4;moment=float(loud(m));if(blocks>=30)shortTerm=float(loud(s/30));
        if(loud(m)<-70)return;
        int b=std::clamp(int((loud(m)+70)*10),0,1000);bins[b]+=m;++counts[b];sum+=m;++total;
        int floor=std::clamp(int((loud(sum/total)+60)*10),0,1000);
        double kept=0;unsigned long long n=0;
        for(int j=floor;j<=1000;j++){kept+=bins[j];n+=counts[j];}
        if(n)integrated=float(loud(kept/n));
    }
};
}
