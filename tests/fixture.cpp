// Local x64 host verification. The stereo effect applies exactly -6.0206 dB.
#include <cstring>
#include "pluginterfaces/vst/ivstaudioprocessor.h"
using namespace Steinberg;
using namespace Steinberg::Vst;
static void half(float** in,float** out,int n){
    for(int c=0;c<2;++c)for(int i=0;i<n;++i)out[c][i]=in[c][i]*.5f;
}
struct Fixture final:IPluginFactory,IComponent,IAudioProcessor{
    tresult queryInterface(const TUID id,void** p)override{
        if(memcmp(id,IAudioProcessor_iid,16))return kNoInterface;
        *p=static_cast<IAudioProcessor*>(this);return kResultOk;
    }
    uint32 addRef()override{return 1;}
    uint32 release()override{return 1;}
    tresult getFactoryInfo(PFactoryInfo*)override{return kNotImplemented;}
    int32 countClasses()override{return 1;}
    tresult getClassInfo(int32,PClassInfo* info)override{std::strcpy(info->category,kVstAudioEffectClass);return kResultOk;}
    tresult createInstance(FIDString,FIDString id,void** p)override{
        if(memcmp(id,IComponent_iid,16))return kNoInterface;
        *p=static_cast<IComponent*>(this);return kResultOk;
    }
    tresult initialize(FUnknown*)override{return kResultOk;}
    tresult terminate()override{return kResultOk;}
    tresult getControllerClassId(TUID)override{return kNotImplemented;}
    tresult setIoMode(IoMode)override{return kResultOk;}
    int32 getBusCount(MediaType type,BusDirection)override{return type==kAudio;}
    tresult getBusInfo(MediaType,BusDirection,int32,BusInfo&)override{return kNotImplemented;}
    tresult getRoutingInfo(RoutingInfo&,RoutingInfo&)override{return kNotImplemented;}
    tresult activateBus(MediaType,BusDirection,int32,TBool)override{return kResultOk;}
    tresult setActive(TBool)override{return kResultOk;}
    tresult setState(IBStream*)override{return kNotImplemented;}
    tresult getState(IBStream*)override{return kNotImplemented;}
    tresult setBusArrangements(SpeakerArrangement*,int32,SpeakerArrangement*,int32)override{return kResultOk;}
    tresult getBusArrangement(BusDirection,int32,SpeakerArrangement&)override{return kNotImplemented;}
    tresult canProcessSampleSize(int32 s)override{return s==kSample32?kResultOk:kResultFalse;}
    uint32 getLatencySamples()override{return 0;}
    tresult setupProcessing(ProcessSetup& s)override{return s.sampleRate==48000?kResultOk:kResultFalse;}
    tresult setProcessing(TBool)override{return kResultOk;}
    tresult process(ProcessData& d)override{half(d.inputs->channelBuffers32,d.outputs->channelBuffers32,d.numSamples);return kResultOk;}
    uint32 getTailSamples()override{return 0;}
};
extern "C" __declspec(dllexport) IPluginFactory* GetPluginFactory(){static Fixture f;return &f;}
