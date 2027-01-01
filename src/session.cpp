#include "audio.hpp"
#include <windows.h>
#include <fstream>
#include <cmath>
#include <stdexcept>
#include <bit>
#include <algorithm>

namespace vaym {
namespace {
namespace fs=std::filesystem;
static_assert(std::endian::native==std::endian::little);
void valid(bool ok){if(!ok)throw std::runtime_error("Invalid or truncated VAYM project");}

// v1: little-endian lengths, UTF-8 names, IEEE doubles, embedded stereo float media.
struct Archive {
    std::istream* in;
    std::ostream* out;
    uint64_t remaining;
    void bytes(void* data,size_t n){
        if(in){
            valid(n<=remaining);
            in->read(static_cast<char*>(data),n);
            valid(bool(*in));
            remaining-=n;
        }else out->write(static_cast<char*>(data),n);
    }
    template<class T> void scalar(T& v){bytes(&v,sizeof v);}
    void flag(bool& b){uint8_t v=b;scalar(v);valid(v<=1);if(in)b=v!=0;}
    void number(double& v,double lo,double hi){scalar(v);valid(v>=lo&&v<=hi);}
    uint32_t version=2;
    void chain(Effects& e){
        number(e.lowDb,-24,24);number(e.highDb,-24,24);number(e.thresholdDb,-100,0);
        number(e.ratio,1,20);number(e.drive,0,1);number(e.delayMix,0,.6);
        if(version>=2){for(auto& gain:e.mids)number(gain,-12,12);flag(e.bypassEQ);}
        if(version>=4){
            scalar(e.space);valid(e.space>=0&&e.space<=3);flag(e.deess);flag(e.gate);
            number(e.bellHz,20,20000);number(e.bellDb,-12,12);number(e.q,.25,12);
        }
    }
    void session(Project& p){
        uint32_t magic=0x4d594156,hz=rate;
        if(out){
            auto needsV2=[](const Effects& e){return e.bypassEQ||e.mids!=std::array<double,3>{};};
            if(!needsV2(p.master.fx)&&std::none_of(p.tracks.begin(),p.tracks.end(),[&](const Track& t){return needsV2(t.fx);}))version=1;
        }
        if(out&&std::any_of(p.tracks.begin(),p.tracks.end(),[](auto& t){return !t.curve.empty();}))version=3;
        if(out&&std::any_of(p.tracks.begin(),p.tracks.end(),[](auto& t){
            auto& e=t.fx;return e.space||e.deess||e.gate||e.bellDb||e.bellHz!=1600||e.q!=1;
        }))version=4;
        if(out&&(p.master.mono||p.master.rack!=Rack{}||p.master.buses!=std::array<Bus,12>{}||
            std::any_of(p.tracks.begin(),p.tracks.end(),[](auto& t){return t.strip!=Strip{};})))version=5;
        auto rack=[&](Rack& r){for(auto& i:r){scalar(i.type);valid(i.type>=0&&i.type<=10);flag(i.bypass);flag(i.post);}};
        scalar(magic);scalar(version);scalar(hz);
        valid(magic==0x4d594156&&(version>=1&&version<=5)&&hz==rate);
        auto& m=p.master;
        flag(m.enabled);chain(m.fx);valid(!m.fx.space);number(m.outputDb,-24,12);number(m.ceilingDb,-40,0);
        if(version>=5){
            flag(m.mono);rack(m.rack);
            for(auto& b:m.buses){number(b.db,-60,12);flag(b.mute);scalar(b.effect);valid(b.effect>=0&&b.effect<=4);}
        }
        uint64_t count=p.tracks.size();scalar(count);
        if(in){valid(count<=remaining/90);p.tracks.clear();}
        for(uint64_t i=0;i<count;++i){
            if(in)p.tracks.emplace_back();
            auto& t=p.tracks[i];
            uint64_t len=t.name.size();scalar(len);valid(len<=65535);
            if(in)t.name.resize(len);
            bytes(t.name.data(),len);
            number(t.startSeconds,0,3600);number(t.gainDb,-100,30);number(t.pan,-1,1);
            flag(t.mute);flag(t.solo);chain(t.fx);
            if(version>=5){
                auto& a=t.strip;number(a.trim,-24,24);number(a.width,0,2);flag(a.invert);flag(a.read);
                scalar(a.group);valid(a.group>=0&&a.group<=4);scalar(a.color);valid(a.color<=0xffffff);
                rack(a.rack);
                for(auto& f:a.sends){flag(f.on);flag(f.pre);number(f.db,-60,12);number(f.pan,-1,1);}
            }
            uint64_t n=t.audio.frames();scalar(n);
            valid(n<=3600ull*rate-size_t(t.startSeconds*rate));
            if(in){valid(n*8<=remaining);t.audio.samples.resize(2*n);}
            if(version>=3){
                uint64_t points=t.curve.size();scalar(points);valid(points<=n);
                if(in){valid(points*16+n*8<=remaining);t.curve.resize(points);}
                uint64_t prev=0;
                for(auto& k:t.curve){scalar(k.frame);valid(k.frame>=prev&&k.frame<n);prev=k.frame+1;number(k.db,-60,12);}
            }
            if(n)bytes(t.audio.samples.data(),n*8);
            for(float x:t.audio.samples)valid(std::isfinite(x)&&std::abs(x)<=1000);
        }
        if(in)valid(!remaining);
    }
};
}
Project loadSession(const fs::path& path){
    std::ifstream input(path,std::ios::binary);
    Project p;
    Archive{&input,nullptr,fs::file_size(path)}.session(p);
    return p;
}
void saveSession(const fs::path& path,Project& project){
    wchar_t temporary[MAX_PATH]{};
    auto parent=fs::absolute(path).parent_path();
    if(!GetTempFileNameW(parent.c_str(),L"vym",0,temporary))
        throw std::runtime_error("Cannot create temporary session file");
    try{
        std::ofstream out;
        out.exceptions(std::ios::badbit|std::ios::failbit);
        out.open(fs::path(temporary),std::ios::binary);
        Archive{nullptr,&out,0}.session(project);
        out.close();
        if(fs::exists(path)){
            auto backup=path;backup+=L".bak";
            if(!CopyFileW(path.c_str(),backup.c_str(),FALSE))
                throw std::runtime_error("Backup failed");
        }
        if(!MoveFileExW(temporary,path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))
            throw std::runtime_error("Cannot replace session");
    }catch(...){DeleteFileW(temporary);throw;}
}
}
