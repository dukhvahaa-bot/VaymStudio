#include <windows.h>
#include <objbase.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include "audio.hpp"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivsthostapplication.h"

namespace {
using namespace Steinberg;
using namespace Steinberg::Vst;
constexpr int blockSize=512;
struct Host final:IHostApplication {
    tresult PLUGIN_API queryInterface(const TUID id,void** p)override{
        *p=nullptr;
        if(memcmp(id,IHostApplication_iid,16)&&memcmp(id,FUnknown_iid,16))return kNoInterface;
        *p=this;return kResultOk;
    }
    uint32 PLUGIN_API addRef()override{return 1;}
    uint32 PLUGIN_API release()override{return 1;}
    tresult PLUGIN_API getName(String128 name)override{
        const char s[]="VaymStudio";std::copy_n(s,sizeof(s),name);return kResultOk;
    }
    tresult PLUGIN_API createInstance(TUID,TUID,void** p)override{*p=nullptr;return kNoInterface;}
};
template<class Processor> int render(vaym::Audio& a,uint32 latency,Processor perform){
    if(latency>10*vaym::rate)return 15;
    float l[blockSize],r[blockSize],ol[blockSize],orr[blockSize];
    float* src[]{l,r};float* dst[]{ol,orr};
    for(size_t start=0;start<a.frames()+latency;start+=blockSize){
        int n=int(std::min<size_t>(blockSize,a.frames()+latency-start));
        for(int i=0;i<n;++i)for(int c=0;c<2;++c){
            src[c][i]=start+i<a.frames()?a.samples[2*(start+i)+c]:0;
            dst[c][i]=0;
        }
        if(!perform(src,dst,n))return 16;
        for(int i=0;i<n;++i)if(start+i>=latency)for(int c=0;c<2;++c){
            float sample=dst[c][i];if(!std::isfinite(sample))return 17;
            a.samples[2*(start+i-latency)+c]=sample;
        }
    }
    return 0;
}
int modern(HMODULE mod,vaym::Audio& a){
    auto init=reinterpret_cast<bool(*)()>(GetProcAddress(mod,"InitDll"));
    auto get=reinterpret_cast<IPluginFactory*(*)()>(GetProcAddress(mod,"GetPluginFactory"));
    if(!get||(init&&!init()))return 5;
    Host host;
    auto factory=get();if(!factory)return 6;
    IComponent* component=nullptr;
    for(int i=0;i<factory->countClasses();++i){
        PClassInfo info{};
        if(factory->getClassInfo(i,&info)==kResultOk&&!strcmp(info.category,kVstAudioEffectClass)&&
            factory->createInstance(info.cid,IComponent_iid,(void**)&component)==kResultOk)break;
    }
    if(!component||component->initialize(&host)!=kResultOk)return 7;
    IAudioProcessor* processor=nullptr;
    if(component->queryInterface(IAudioProcessor_iid,(void**)&processor)!=kResultOk||!processor)return 8;
    SpeakerArrangement stereo=SpeakerArr::kStereo;
    if(component->getBusCount(kAudio,kInput)!=1||component->getBusCount(kAudio,kOutput)!=1||
        processor->setBusArrangements(&stereo,1,&stereo,1)!=kResultOk)return 9;
    ProcessSetup setup{kOffline,kSample32,blockSize,vaym::rate};
    if(processor->setupProcessing(setup)!=kResultOk)return 10;
    component->activateBus(kAudio,kInput,0,true);component->activateBus(kAudio,kOutput,0,true);
    if(component->setActive(true)!=kResultOk)return 11;
    processor->setProcessing(true);
    int status=render(a,processor->getLatencySamples(),[&](float** src,float** dst,int n){
        AudioBusBuffers in,out;in.numChannels=out.numChannels=2;in.channelBuffers32=src;out.channelBuffers32=dst;
        ProcessData d;d.processMode=kOffline;d.symbolicSampleSize=kSample32;d.numSamples=n;
        d.numInputs=d.numOutputs=1;d.inputs=&in;d.outputs=&out;
        return processor->process(d)==kResultOk;
    });
    processor->setProcessing(false);component->setActive(false);processor->release();
    component->terminate();component->release();factory->release();
    auto done=reinterpret_cast<bool(*)()>(GetProcAddress(mod,"ExitDll"));if(done)done();
    return status;
}
}
int pluginWorker(int count,wchar_t** argv){
    if(count!=5||wcscmp(argv[1],L"--render-plugin"))return 2;
    SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX);
    try{
        std::filesystem::path path(argv[2]);
        if(!path.is_absolute())return 2;
        bool vst3=!_wcsicmp(path.extension().c_str(),L".vst3");
        if(!vst3)return 2;
        if(std::filesystem::is_directory(path))path=path/L"Contents"/L"x86_64-win"/path.filename();
        auto a=vaym::readWav(argv[3]);
        CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
        auto mod=LoadLibraryExW(path.c_str(),nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
        if(!mod)return 4;
        int code=modern(mod,a);
        if(!code)vaym::writeFloat(argv[4],a);
        return code;
    }catch(...){return 3;}
}
