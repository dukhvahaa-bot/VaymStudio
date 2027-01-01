// Compiled on the UI thread. Only populated slots allocate a processor.
struct Module {
    int kind;bool post;
    Chain chain;Limiter ceiling{-1};
    double previous[2]{},fast=0,slow=0;
    static Effects preset(int type){
        Effects e;
        switch(type){
        case 1:e.gate=true;break;
        case 2:e.thresholdDb=-18;e.ratio=3;break;
        case 3:e.deess=true;break;
        case 4:e.drive=.3;break;
        case 5:e.delayMix=.22;break;
        case 6:e.bellDb=3;e.bellHz=3200;break;
        }
        return e;
    }
    Module(Insert i):kind(i.type),post(i.post),chain(preset(kind)){}
    void tick(float* x){
        if(kind<=6)chain.tick(x);
        else if(kind==7)ceiling.tick(x);
        else if(kind==8||kind==9){
            for(int j=0;j<2;j++){
                previous[j]+=(kind==8?.010417:.79212)*(x[j]-previous[j]);
                x[j]=float(kind==8?x[j]-previous[j]:previous[j]);
            }
        }else{
            double a=std::max(std::abs(x[0]),std::abs(x[1]));
            fast+=.04*(a-fast);slow+=.001*(a-slow);
            double boost=1+.6*std::clamp((fast-slow)/(fast+.001),0.,1.);
            x[0]*=boost;x[1]*=boost;
        }
    }
};
struct Modules {
    std::vector<Module> slots;
    explicit Modules(const Rack& r){for(auto i:r)if(i.type&&!i.bypass)slots.emplace_back(i);}
    void tick(float* x,bool post){for(auto& i:slots)if(i.post==post)i.tick(x);}
};
struct ReturnBus {
    float buffer[1024]{};
    double level=0;
    std::unique_ptr<Chain> fx;
    int type=0;
    void configure(Bus b,bool send){
        type=b.effect?b.effect:send?1:0;
        level=b.mute?0:gain(b.db);
        Effects e;
        if(type==4)e.delayMix=.5;else e.space=type;
        if(type)fx=std::make_unique<Chain>(e);
    }
    void mix(float* out,size_t n,bool send,double target,Stream::BusLevel& meter){
        double sum=0;float a=0,b=0;
        for(size_t i=0;i<2*n;i+=2){
            float* p=buffer+i;float l=p[0],r=p[1];
            if(fx)fx->tick(p);
            if(send){double dry=type==4?.5:.92;p[0]-=float(l*dry);p[1]-=float(r*dry);}
            level+=.004*(target-level);
            float x=float(p[0]*level),y=float(p[1]*level);
            out[i]+=x;out[i+1]+=y;
            a=std::max(a,std::abs(x));b=std::max(b,std::abs(y));sum+=x*x+y*y;
        }
        if(n){
            meter.l=std::max(a,.9f*meter.l.load());meter.r=std::max(b,.9f*meter.r.load());
            meter.rms=float(std::sqrt(sum/(2*n)));if(a>=1||b>=1)meter.clip=true;
        }
    }
};
