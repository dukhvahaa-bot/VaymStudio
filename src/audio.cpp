#include "stream.hpp"
#include "studio_fx.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <fstream>
#include <limits>
#include <numbers>
#include <stdexcept>
#include <cstring>
#include <type_traits>
namespace vaym {
namespace {
double gain(double db) { return std::pow(10.0, std::clamp(db,-100.0,30.0)/20.0); }
float clean(double x) { return std::isfinite(x) ? float(std::clamp(x,-1000.0,1000.0)) : 0.f; }
double db(double x) { return 20*std::log10(std::max(x,1e-10)); }
uint16_t u16(const unsigned char* p) { return uint16_t(p[0]) | uint16_t(p[1])<<8; }
uint32_t u32(const unsigned char* p) { return uint32_t(p[0]) | uint32_t(p[1])<<8 | uint32_t(p[2])<<16 | uint32_t(p[3])<<24; }
int64_t signedValue(uint32_t x, unsigned bits) {
    return int64_t(x) - ((uint64_t(x)>>(bits-1)) ? (int64_t(1)<<bits) : 0);
}
void put16(std::ostream& f, uint16_t v){ char b[]{char(v),char(v>>8)}; f.write(b,2); }
void put32(std::ostream& f, uint32_t v){ char b[]{char(v),char(v>>8),char(v>>16),char(v>>24)}; f.write(b,4); }
void need(bool x, const char* message) { if(!x) throw std::runtime_error(message); }
struct Filter {
    double a, s[2]{};
    explicit Filter(double hz):a(1-std::exp(-2*std::numbers::pi*hz/rate)){}
    double lp(double x,int ch){ return s[ch]+=a*(x-s[ch]); }
};
}
Audio resample(const Audio& x,int sr,int dst) {
    need(sr>0&&dst>0,"Invalid sample rate");
    if(sr==dst||x.frames()==0) return x;
    // Windowed-sinc interpolation with low-pass cutoff for downsampling.
    Audio y; size_t n=size_t(std::llround(double(x.frames())*dst/sr));
    y.samples.resize(n*2);
    double cutoff=std::min(1.0,double(dst)/sr)*0.94;
    constexpr int radius=24;
    for(size_t i=0;i<n;++i){
        double pos=double(i)*sr/dst; auto center=int64_t(std::floor(pos));
        double sum[2]{}, wsum=0;
        for(int k=-radius+1;k<=radius;++k){
            auto j=center+k; if(j<0||j>=int64_t(x.frames()))continue;
            double d=pos-j; if(std::abs(d)>=radius) continue;
            double h=std::abs(d)<1e-9?cutoff:std::sin(std::numbers::pi*cutoff*d)/(std::numbers::pi*d);
            double w=h*(0.5+0.5*std::cos(std::numbers::pi*d/radius));
            for(int c=0;c<2;++c)sum[c]+=x.samples[size_t(j)*2+c]*w;
            wsum+=w;
        }
        for(int c=0;c<2;++c)y.samples[i*2+c]=clean(wsum?sum[c]/wsum:0);
    }
    return y;
}
Audio readWav(const std::filesystem::path& path) {
    std::ifstream f(path,std::ios::binary); need(bool(f),"Cannot open WAV");
    unsigned char hdr[12]; f.read((char*)hdr,12);
    need(f.gcount()==12&&!std::memcmp(hdr,"RIFF",4)&&!std::memcmp(hdr+8,"WAVE",4),"Expected RIFF/WAVE");
    uint16_t format=0,channels=0,bits=0,align=0; uint32_t sr=0;
    std::vector<unsigned char> data;
    auto fileSize=std::filesystem::file_size(path);
    while(f){
        unsigned char ch[8];f.read((char*)ch,8); if(f.gcount()!=8) break;
        uint32_t len=u32(ch+4); auto off=f.tellg();
        need(off>=0 && uint64_t(off)+len<=fileSize,"Truncated WAV chunk");
        if(!std::memcmp(ch,"fmt ",4)){
            need(len>=16&&len<=65536,"Invalid WAV format");
            std::vector<unsigned char> b(len);f.read((char*)b.data(),len);
            format=u16(b.data());channels=u16(b.data()+2);sr=u32(b.data()+4);align=u16(b.data()+12);bits=u16(b.data()+14);
            if(format==0xfffe && len>=40) {
                static constexpr unsigned char guidSuffix[]{0,0,0x10,0,0x80,0,0,0xaa,0,0x38,0x9b,0x71};
                need(!std::memcmp(b.data()+28,guidSuffix,sizeof(guidSuffix)),"Unsupported WAV subtype");
                format=u16(b.data()+24); need(u16(b.data()+26)==0,"Unsupported WAV subtype");
                need(u16(b.data()+18)==bits,"Unsupported WAV valid bits");
            }
        } else if(!std::memcmp(ch,"data",4)){
            need(len<=512u*1024*1024,"WAV too large for this in-memory prototype");
            data.resize(len);f.read((char*)data.data(),len);need(bool(f),"Truncated WAV data");
        }
        f.seekg(off+std::streamoff(uint64_t(len)+(len&1)));
    }
    need((channels==1||channels==2)&&sr>=8000&&sr<=192000,"Unsupported channel count or sample rate");
    need((format==1&&(bits==8||bits==16||bits==24||bits==32))||(format==3&&bits==32),"Unsupported WAV encoding");
    unsigned bytes=bits/8; need(align==bytes*channels&&data.size()%align==0,"Invalid PCM block size");
    Audio a; a.samples.resize(data.size()/align*2);
    for(size_t i=0;i<a.frames();++i) for(unsigned c=0;c<2;++c){
        auto p=&data[i*align+std::min<unsigned>(c,channels-1)*bytes];
        double v=0;
        if(format==3){ uint32_t raw=u32(p); float fl; std::memcpy(&fl,&raw,4); v=fl;}
        else if(bits==8)v=(double(p[0])-128)/128;
        else{
            uint32_t raw=0; for(unsigned j=0;j<bytes;++j)raw|=uint32_t(p[j])<<(8*j);
            v=double(signedValue(raw,bits))/double(uint64_t(1)<<(bits-1));
        }
        a.samples[i*2+c]=clean(v);
    }
    return resample(a,int(sr),rate);
}
void writeFloat(const std::filesystem::path& path,const Audio& a){
    need(a.samples.size()%2==0&&a.samples.size()<(UINT32_MAX-48u)/4u,"WAV too large or malformed");
    std::ofstream f(path,std::ios::binary|std::ios::trunc);need(bool(f),"Cannot write WAV");
    uint32_t size=uint32_t(a.samples.size()*4);
    f.write("RIFF",4);put32(f,size+48);f.write("WAVEfmt ",8);put32(f,16);put16(f,3);put16(f,2);put32(f,rate);
    put32(f,rate*8);put16(f,8);put16(f,32);f.write("fact",4);put32(f,4);put32(f,uint32_t(a.frames()));
    f.write("data",4);put32(f,size);f.write(reinterpret_cast<const char*>(a.samples.data()),size);
    f.flush();need(bool(f),"WAV write failed");
}
void writeWav(const std::filesystem::path& path,const Audio& a){
    need(a.samples.size()%2==0&&a.samples.size()<(UINT32_MAX-36u)/2u,"WAV too large or malformed");
    std::ofstream f(path,std::ios::binary|std::ios::trunc);need(bool(f),"Cannot write WAV");
    uint32_t size=uint32_t(a.samples.size()*2);
    f.write("RIFF",4);put32(f,size+36);f.write("WAVEfmt ",8);put32(f,16);put16(f,1);put16(f,2);put32(f,rate);
    put32(f,rate*4);put16(f,4);put16(f,16);f.write("data",4);put32(f,size);
    for(auto x:a.samples){ auto v=int(std::lround(std::clamp(double(clean(x)),-1.0,1.0)*32767));put16(f,uint16_t(v)); }
    f.flush();need(bool(f),"WAV write failed");
}
namespace {
struct Chain {
    Space room;
    Bell bell,nextBell;
    int transition=0;double hz,db,width;
    bool deess,gate;
    Filter sibilant{5200};
    double detector=0,gateLevel=0;
    Filter low{250},high{4500};
    Filter mid1{650},mid2{1850};
    std::array<double,5> eq{},target{};
    double threshold,ratio,env=0;
    const double att=std::exp(-1./(rate*.010)),rel=std::exp(-1./(rate*.100));
    double drive,d,wet;
    double targetDrive,targetWet,targetThreshold,targetRatio;
    static constexpr size_t delayFrames=size_t(rate*.27);
    std::vector<float> history;
    size_t i=0;
    explicit Chain(const Effects& e):room(e.space),bell(e.bypassEQ?Effects{}:e),nextBell(bell),hz(e.bellHz),db(e.bypassEQ?0:e.bellDb),width(e.q),deess(e.deess),gate(e.gate),
        threshold(gain(e.thresholdDb)),ratio(std::clamp(e.ratio,1.,20.)),
        drive(std::clamp(e.drive,0.,1.)),d(1+drive*5),wet(std::clamp(e.delayMix,0.,.6)),
        history(wet>0?delayFrames*2:0){
        targetDrive=drive;targetWet=wet;targetThreshold=threshold;targetRatio=ratio;
        if(!e.bypassEQ)eq={gain(e.lowDb)-1,gain(e.mids[0])-1,gain(e.mids[1])-1,gain(e.mids[2])-1,gain(e.highDb)-1};
        target=eq;
    }
    void tick(float* frame) noexcept {
        double x[2]{};
        drive+=.004*(targetDrive-drive);d=1+5*drive;
        wet+=.004*(targetWet-wet);
        threshold+=.004*(targetThreshold-threshold);ratio+=.004*(targetRatio-ratio);
        if(drive<1e-10&&targetDrive==0)drive=0;
        if(wet<1e-10&&targetWet==0)wet=0;
        for(size_t j=0;j<5;++j)eq[j]+=.004*(target[j]-eq[j]);
        for(int c=0;c<2;++c){
            double raw=clean(frame[c]),a=low.lp(raw,c),b=mid1.lp(raw,c),d=mid2.lp(raw,c),f=high.lp(raw,c);
            x[c]=raw+eq[0]*a+eq[1]*(b-a)+eq[2]*(d-b)+eq[3]*(f-d)+eq[4]*(raw-f);
        }
        double hf[2]{};
        for(int c=0;c<2;++c){
            double old=bell.tick(x[c],c);
            x[c]=transition?old+(nextBell.tick(x[c],c)-old)*(129-transition)/128.:old;
            if(deess)hf[c]=x[c]-sibilant.lp(x[c],c);
        }
        if(transition&&!--transition)bell=nextBell;
        if(deess){
            double level=std::max(std::abs(hf[0]),std::abs(hf[1]));
            detector+=(level>detector?.08:.00045)*(level-detector);
            double cut=std::clamp((detector-.035)*6.,0.,.78);
            for(int c=0;c<2;++c)x[c]-=cut*hf[c];
        }
        if(gate){
            double level=std::max(std::abs(x[0]),std::abs(x[1]));
            gateLevel=std::max(level,gateLevel*.99965);
            double g=std::clamp((gateLevel-.001)/.005,0.,1.);
            x[0]*=g;x[1]*=g;
        }
        double peak=std::max(std::abs(x[0]),std::abs(x[1])), coeff=peak>env?att:rel;
        env=coeff*env+(1-coeff)*peak;
        double comp=(env>threshold&&ratio>1)?std::pow(env/threshold,1./ratio-1):1;
        for(int c=0;c<2;++c){double v=x[c]*comp;
            if(drive>0)v=(1-drive)*v+drive*std::tanh(d*v)/std::tanh(d);
            if(!history.empty()){auto k=(i%delayFrames)*2+c;double delayed=i<delayFrames?0.:history[k];history[k]=wet>0?clean(v+.30*delayed):0;v=(1-wet)*v+wet*delayed;}
            frame[c]=clean(v);
        }
        room.tick(frame);
        ++i;
    }
};
struct Limiter {
    double level=1,release=std::exp(-1./(rate*.08)),ceiling;
    explicit Limiter(double value):ceiling(gain(std::clamp(value,-40.,0.))){}
    void tick(float* frame) noexcept {
        double l=clean(frame[0]),r=clean(frame[1]);
        double peak=std::max(std::abs(l),std::abs(r)), wanted=peak>ceiling?ceiling/peak:1;
        level=std::min(wanted,1+(level-1)*release);
        frame[0]=clean(l*level);frame[1]=clean(r*level);
    }
};
}
void process(Audio& a,const Effects& e){
    Chain chain(e);
    if(e.space)a.samples.resize(a.samples.size()+2*tailFrames(e));
    for(size_t i=0;i<a.frames();++i)chain.tick(&a.samples[i*2]);
}
void limit(Audio& a,double ceilingDb){
    Limiter limiter(ceilingDb);
    for(size_t i=0;i<a.frames();++i)limiter.tick(&a.samples[i*2]);
}

void ChannelLevel::publish(const Track& t,bool audible){
    const auto& e=t.fx;
    trim=float(gain(t.strip.trim)*(t.strip.invert?-1:1));stereoWidth=float(t.strip.width);
    hz=float(e.bellHz);db=e.bypassEQ?0.f:float(e.bellDb);width=float(e.q);
    threshold=float(gain(e.thresholdDb));ratio=float(e.ratio);drive=float(e.drive);wet=float(e.delayMix);
    double dbs[]{e.lowDb,e.mids[0],e.mids[1],e.mids[2],e.highDb};
    for(size_t i=0;i<5;++i)band[i].store(e.bypassEQ?0.f:float(gain(dbs[i])-1),std::memory_order_relaxed);
    double g=audible?gain(t.gainDb):0,p=std::clamp(t.pan,-1.,1.);
    left=float(g*std::sqrt(1-p));right=float(g*std::sqrt(1+p));
}
double envelope(const Track& t,size_t frame) noexcept{
    if(t.curve.empty())return 0;
    auto it=std::upper_bound(t.curve.begin(),t.curve.end(),frame,[](size_t n,const Knot& k){return n<k.frame;});
    auto a=it==t.curve.begin()?Knot{0,0}:it[-1];
    auto b=it==t.curve.end()?Knot{t.audio.frames()-1,0}:*it;
    if(b.frame<=a.frame)return a.db;
    return a.db+(b.db-a.db)*double(frame-a.frame)/(b.frame-a.frame);
}
#include "rack.inc"
struct Stream::State {
    struct Tap {int bus;double l,r;bool pre;};
    std::atomic<float> busGain[13]{};
    ReturnBus buses[12];bool used[12]{},routed=false,mono=false;
    Modules masterRack;
    struct Voice {
        const Track* track;
        size_t start,index;
        double l,r;
        Chain fx;
        Modules rack;double trim,width;std::vector<Tap> taps;
    };
    std::vector<Voice> voices;
    size_t position=0,length=0;
    bool master,protect,live;
    Chain fx;
    Limiter limiter,safety{-1};
    double output;
    State(const Project& p,bool safe,bool realtime):mono(p.master.mono),masterRack(p.master.rack),master(p.master.enabled),protect(safe),live(realtime),
        fx(p.master.fx),limiter(p.master.ceilingDb),output(gain(p.master.outputDb)){
        bool solo=std::any_of(p.tracks.begin(),p.tracks.end(),[](auto& t){return t.solo;});
        for(auto& t:p.tracks){
            bool audible=!t.mute&&(!solo||t.solo);
            if(!live&&!audible)continue;
            need(std::isfinite(t.startSeconds),"Invalid offset");
            size_t start=size_t(std::clamp(t.startSeconds,0.,3600.)*rate);
            need(start+t.audio.frames()<=size_t(rate)*3600,"Project exceeds one hour");
            length=std::max(length,start+t.audio.frames()+tailFrames(t.fx));
            double g=audible?gain(t.gainDb):0,pan=std::clamp(t.pan,-1.,1.);
            voices.push_back({&t,start,size_t(&t-p.tracks.data()),g*std::sqrt(1-pan),g*std::sqrt(1+pan),Chain(t.fx),Modules(t.strip.rack),gain(t.strip.trim)*(t.strip.invert?-1:1),t.strip.width,{}});
            auto& v=voices.back();
            auto route=[&](int j){
                if(!used[j])buses[j].configure(p.master.buses[j],j>=4);
                used[j]=routed=true;
                auto mode=buses[j].type;
                size_t extra=mode==4?2:mode;
                length=std::max(length,start+t.audio.frames()+tailFrames(t.fx)+extra*rate);
            };
            if(t.strip.group)route(t.strip.group-1);
            for(int j=0;j<8;++j){
                auto f=t.strip.sends[j];if(!f.on)continue;
                route(4+j);double a=gain(f.db);
                v.taps.push_back({4+j,a*std::sqrt(1-f.pan),a*std::sqrt(1+f.pan),f.pre});
            }
            if(live)voices.back().fx.history.resize(2*Chain::delayFrames);
        }
    }
};
Stream::Stream(const Project& p,bool safe,bool live):state(std::make_unique<State>(p,safe,live)){publishBus(p.master);}
void Stream::publishBus(const Master& m){
    for(int j=0;j<12;j++)state->busGain[j]=m.buses[j].mute?0:float(gain(m.buses[j].db));
    state->busGain[12]=float(gain(m.outputDb));
}
Stream::~Stream()=default;
void Stream::bypassMaster(){state->master=false;state->mono=false;}
void Stream::startAt(size_t frame) noexcept{state->position=std::min(frame,state->length);}
void Stream::rewind() noexcept{
    auto reset=[](Chain& c){
        c.env=0;c.i=0;c.room.reset();c.detector=c.gateLevel=0;
        if(c.transition){c.bell=c.nextBell;c.transition=0;}
        for(auto& row:c.bell.z)row[0]=row[1]=0;
        c.sibilant.s[0]=c.sibilant.s[1]=0;
        for(int ch=0;ch<2;++ch)c.mid1.s[ch]=c.mid2.s[ch]=c.low.s[ch]=c.high.s[ch]=0;
    };
    state->position=0;
    reset(state->fx);
    auto clear=[&](Modules& m){for(auto& i:m.slots){reset(i.chain);i.previous[0]=i.previous[1]=i.fast=i.slow=0;i.ceiling.level=1;}};
    clear(state->masterRack);
    for(auto& bus:state->buses)if(bus.fx)reset(*bus.fx);
    for(auto& voice:state->voices){reset(voice.fx);clear(voice.rack);}
    state->limiter.level=state->safety.level=1;
}
size_t Stream::frames()const noexcept{return state->length;}
size_t Stream::read(float* out,size_t count,std::span<ChannelLevel> levels) noexcept {
    auto& s=*state;
    if(s.routed&&count>512){
        size_t pos=0;
        while(pos<count){auto chunk=std::min<size_t>(512,count-pos);auto got=read(out+2*pos,chunk,levels);pos+=got;if(got<chunk)break;}
        std::fill(out+2*pos,out+2*count,0.f);return pos;
    }
    size_t n=std::min(count,s.length-s.position);
    for(int j=0;j<12;++j)if(s.used[j])std::fill_n(s.buses[j].buffer,n*2,0.f);
    std::fill_n(out,count*2,0.f);
    for(auto& v:s.voices){
        double tl=v.l,tr=v.r,trim=v.trim,width=v.width;
        auto& strip=v.track->strip;
        float* output=strip.group?s.buses[strip.group-1].buffer:out;
        if(s.live&&v.index<levels.size()){
            auto& channel=levels[v.index];
            v.fx.targetDrive=channel.drive.load();v.fx.targetWet=channel.wet.load();
            double hz=channel.hz.load(),db=channel.db.load(),q=channel.width.load();
            auto& chain=v.fx;
            if(!chain.transition&&(hz!=chain.hz||db!=chain.db||q!=chain.width)){
                Effects e;e.bellHz=chain.hz=hz;e.bellDb=chain.db=db;e.q=chain.width=q;
                chain.nextBell=Bell(e);chain.transition=128;
            }
            v.fx.targetThreshold=channel.threshold.load();v.fx.targetRatio=channel.ratio.load();
            trim=channel.trim.load();width=channel.stereoWidth.load();tl=channel.left.load();tr=channel.right.load();
            for(size_t i=0;i<5;++i)v.fx.target[i]=channel.band[i].load(std::memory_order_relaxed);
        }
        float peak=0,pl=0,pr=0;double sum=0;
        size_t end=std::min(s.position+n,v.start+v.track->audio.frames()+size_t(v.fx.room.mode)*rate);
        for(size_t k=std::max(s.position,v.start);k<end;++k){
            float pair[2]{};
            if(k-v.start<v.track->audio.frames()){
                auto src=v.track->audio.samples.data()+2*(k-v.start);pair[0]=src[0];pair[1]=src[1];
            }
            v.trim+=.004*(trim-v.trim);v.width+=.004*(width-v.width);
            if(v.trim!=1||v.width!=1){
                double mid=(double(pair[0])+pair[1])*.5,side=(double(pair[0])-pair[1])*.5*v.width;
                pair[0]=float((mid+side)*v.trim);pair[1]=float((mid-side)*v.trim);
            }
            v.rack.tick(pair,false);v.fx.tick(pair);
            auto dst=output+2*(k-s.position);
            v.l+=.004*(tl-v.l);v.r+=.004*(tr-v.r);
            double g=!strip.read||v.track->curve.empty()?1:gain(envelope(*v.track,std::min(k-v.start,v.track->audio.frames()-1)));
            float l=clean(pair[0]*v.l*g),r=clean(pair[1]*v.r*g);
            float post[]{l,r};v.rack.tick(post,true);l=post[0];r=post[1];
            for(auto& tap:v.taps){
                auto p=s.buses[tap.bus].buffer+2*(k-s.position);
                bool pre=tap.pre&&(tl!=0||tr!=0);
                p[0]+=float((pre?pair[0]:l)*tap.l);p[1]+=float((pre?pair[1]:r)*tap.r);
            }
            pl=std::max(pl,std::abs(l));pr=std::max(pr,std::abs(r));
            dst[0]+=l;dst[1]+=r;
            if(v.index<levels.size()){
                peak=std::max({peak,std::abs(l),std::abs(r)});
                sum+=double(l)*l+double(r)*r;
            }
        }
        if(v.index<levels.size()){
            auto& m=levels[v.index];
            m.peakL=std::max(pl,.9f*m.peakL.load());m.peakR=std::max(pr,.9f*m.peakR.load());if(peak>=1)m.clip=true;
            m.peak.store(std::max(peak,.9f*m.peak.load(std::memory_order_relaxed)),std::memory_order_relaxed);
            m.rms.store(n?float(std::sqrt(sum/(2*n))):0.f,std::memory_order_relaxed);
        }
    }
    for(int j=0;j<12;++j)if(s.used[j])s.buses[j].mix(out,n,j>=4,s.live?s.busGain[j].load():s.buses[j].level,meters[j]);
    double target=s.live?s.busGain[12].load():s.output;
    bool clipped=false;
    for(size_t k=0;k<n;++k){
        auto dst=out+2*k;
        if(s.mono)dst[0]=dst[1]=.5f*(dst[0]+dst[1]);
        if(s.master){
            s.output+=.004*(target-s.output);
            s.masterRack.tick(dst,false);s.fx.tick(dst);
            for(int c=0;c<2;++c)dst[c]=clean(dst[c]*s.output);
            s.masterRack.tick(dst,true);s.limiter.tick(dst);
        }
        if(s.live)analyzer.push(dst);
        if(s.protect){clipped|=std::abs(dst[0])>=1||std::abs(dst[1])>=1;s.safety.tick(dst);}
    }
    if(clipped)meters[12].clip=true;
    s.position+=n;
    return n;
}
namespace {
struct Meter {
    double peak=0,l2=0,r2=0,lr=0;
    size_t frames=0;
    void add(const float* data,size_t n){
        for(size_t i=0;i<n;++i){
            double l=clean(data[2*i]),r=clean(data[2*i+1]);
            peak=std::max({peak,std::abs(l),std::abs(r)});
            l2+=l*l;r2+=r*r;lr+=l*r;
        }
        frames+=n;
    }
    Analysis result()const{
        return {db(peak),db(std::sqrt((l2+r2)/std::max<size_t>(1,2*frames))),
                (l2*r2>1e-20)?std::clamp(lr/std::sqrt(l2*r2),-1.,1.):0};
    }
};
}
Analysis analyze(const Audio& a){
    Meter m;
    m.add(a.samples.data(),a.frames());
    return m.result();
}
Analysis measureSession(const Project& project){
    Stream stream(project,false);
    Meter m;
    std::array<float,4096> block;
    while(size_t n=stream.read(block.data(),block.size()/2))m.add(block.data(),n);
    return m.result();
}
Audio Project::render(bool useMaster)const{
    Stream engine(*this,false);
    if(!useMaster)engine.bypassMaster();
    Audio mix;mix.samples.resize(2*engine.frames());
    if(mix.frames())engine.read(mix.samples.data(),mix.frames());
    return mix;
}
void autoMix(Project& p){
    // Deterministic RMS-based level balancing; not a trained AI model.
    size_t n=0;bool solo=std::any_of(p.tracks.begin(),p.tracks.end(),[](auto& t){return t.solo;});
    for(auto& t:p.tracks)if(!t.mute&&(!solo||t.solo)&&analyze(t.audio).peakDb>-80)++n;
    if(!n)return;
    double target=-21-10*std::log10(double(n));
    for(auto& t:p.tracks) {
        if(t.mute||(solo&&!t.solo))continue;
        auto a=analyze(t.audio);if(a.peakDb>-80)t.gainDb=std::clamp(std::min(target-a.rmsDb,-9-a.peakDb),-30.,12.);
    }
}
void autoMaster(Project& p){
    auto a=analyze(p.render(false)); p.master.enabled=true;
    p.master.fx={0,0,-12,1.5,0,0}; p.master.ceilingDb=-1;
    p.master.outputDb=a.peakDb>-80?std::clamp(std::min(-16-a.rmsDb,-3-a.peakDb),-18.,12.):0;
}
Project demo(){
    Project p; constexpr double pi=std::numbers::pi;
    auto mk=[&](std::string name,int type){Track t;t.name=std::move(name);t.audio.samples.resize(rate*8*2);
        for(size_t i=0;i<t.audio.frames();++i){
            double s=double(i)/rate, b=std::fmod(s,.5), val=0;
            if(type==0)val=.35*std::sin(2*pi*(45*b+3*(1-std::exp(-40*b))))*std::exp(-15*b);
            if(type==1){double hz=std::array<double,4>{55,65.406,73.416,49}[int(s/2)%4];val=.19*std::sin(2*pi*hz*s)*std::min(b/.025,1.)*std::exp(-1.6*b);}
            if(type==2){double base=std::array<double,4>{220,261.626,293.665,195.998}[int(s/2)%4];double local=std::fmod(s,2.);double en=std::min({1.,local/.10,(2-local)/.25});
                val=.064*en*(std::sin(2*pi*base*s)+std::sin(2*pi*base*1.259921*s)+std::sin(2*pi*base*1.498307*s));}
            t.audio.samples[i*2]=t.audio.samples[i*2+1]=clean(val);}
        return t;};
    p.tracks={mk("Kick",0),mk("Bass",1),mk("Keys",2)};
    p.tracks[0].gainDb=-4;p.tracks[1].gainDb=-6;p.tracks[2].gainDb=-8;p.tracks[2].pan=.16;
    return p;
}
}
