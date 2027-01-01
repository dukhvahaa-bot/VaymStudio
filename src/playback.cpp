#include "playback.hpp"
#include <audioclient.h>
#include <mmdeviceapi.h>
#include <propsys.h>
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace vaym {
namespace {
void require(HRESULT hr){if(FAILED(hr))throw hr;}
template<class T> struct Interface {
    T* p=nullptr;
    ~Interface(){if(p)p->Release();}
    T* operator->(){return p;}
};
struct Event {
    HANDLE value=CreateEventW(nullptr,FALSE,FALSE,nullptr);
    ~Event(){if(value)CloseHandle(value);}
};
struct Port {
    Event ready;
    Interface<IMMDevice> device;
    Interface<IAudioClient> client;
    void open(IMMDeviceEnumerator* devices,EDataFlow flow,const Endpoint& endpoint,int ms){
        if(!ready.value)throw E_FAIL;
        if(endpoint.id.empty())require(devices->GetDefaultAudioEndpoint(flow,eMultimedia,&device.p));
        else require(devices->GetDevice(endpoint.id.c_str(),&device.p));
        require(device->Activate(__uuidof(IAudioClient),CLSCTX_ALL,nullptr,(void**)&client.p));
        WAVEFORMATEX fmt{WAVE_FORMAT_IEEE_FLOAT,2,rate,rate*8,8,32,0};
        require(client->Initialize(AUDCLNT_SHAREMODE_SHARED,AUDCLNT_STREAMFLAGS_EVENTCALLBACK |
            AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY,
            ms*10000LL,0,&fmt,nullptr));
        require(client->SetEventHandle(ready.value));
    }
};
}
std::vector<Endpoint> endpoints(bool input){
    std::vector<Endpoint> result{{L"",L"Windows default"}};
    Interface<IMMDeviceEnumerator> devices;
    Interface<IMMDeviceCollection> collection;
    require(CoCreateInstance(__uuidof(MMDeviceEnumerator),nullptr,CLSCTX_ALL,IID_PPV_ARGS(&devices.p)));
    require(devices->EnumAudioEndpoints(input?eCapture:eRender,DEVICE_STATE_ACTIVE,&collection.p));
    UINT n=0;
    require(collection->GetCount(&n));
    constexpr PROPERTYKEY friendly{{0xa45c254e,0xdf1c,0x4efd,{0x80,0x20,0x67,0xd1,0x46,0xa8,0x50,0xe0}},14};
    for(UINT i=0;i<n;++i){
        Interface<IMMDevice> d;
        Interface<IPropertyStore> props;
        LPWSTR raw=nullptr;
        if(FAILED(collection->Item(i,&d.p))||FAILED(d->GetId(&raw)))continue;
        Endpoint item{raw,raw};
        CoTaskMemFree(raw);
        PROPVARIANT value{};
        if(SUCCEEDED(d->OpenPropertyStore(STGM_READ,&props.p))&&
           SUCCEEDED(props->GetValue(friendly,&value))&&value.vt==VT_LPWSTR&&value.pwszVal)
            item.name=value.pwszVal;
        PropVariantClear(&value);
        result.push_back(std::move(item));
    }
    return result;
}
Audio Playback::finish(){
    stop();
    auto result=std::move(take);
    return result?result->finish():Audio{};
}
// The audio thread only swaps prebuilt graphs. The UI owns reclamation.
void Playback::collect(){
    auto old=retired.exchange(nullptr);
    while(old){auto next=old->next;delete old;old=next;}
}
void Playback::replace(const Project& p){
    if(!active()||take||done)return;
    if(p.tracks.empty()){
        for(auto& c:levels){c.left=0;c.right=0;}
        return;
    }
    auto graph=std::make_unique<Graph>(p);
    if(!graph->stream.frames())return;
    mixStream=&graph->stream;levels=graph->channels;publish(p);
    delete pending.exchange(graph.release());
    collect();
}
void Playback::stop(){
    if(active()){
        SetEvent(cancel);
        worker.join();
    }
    mixStream=nullptr;levels={};delete finished;finished=nullptr;
    delete pending.exchange(nullptr);collect();
    paused=false;
    masterL=0;masterR=0;masterRms=0;correlation=0;masterClip=false;
    peak=0;
    position=0;seek=SIZE_MAX;
}
void Playback::publish(const Project& p){
    if(mixStream)mixStream->publishBus(p.master);
    if(levels.size()!=p.tracks.size())return;
    bool solo=std::any_of(p.tracks.begin(),p.tracks.end(),[](auto& t){return t.solo;});
    for(size_t i=0;i<levels.size();++i){
        auto& t=p.tracks[i];levels[i].publish(t,!t.mute&&(!solo||t.solo));
    }
}
void Playback::start(const Project& p,const Settings& settings,bool record,size_t from){
    if(take)throw std::runtime_error("Finish the recording first");
    stop();
    if(!cancel)throw std::runtime_error("Cannot initialize transport");
    auto graph=std::make_unique<Graph>(p);
    loop=settings.loop;
    mixStream=&graph->stream;levels=graph->channels;
    publish(p);
    config=settings;
    gaps=0;
    readyToRecord=false;
    if(!record&&!graph->stream.frames()){mixStream=nullptr;levels={};throw std::runtime_error("No audible tracks");}
    if(!record&&from<graph->stream.frames()){seek=from;position=from;}
    ResetEvent(cancel);
    failed=false;
    done=false;
    if(record)take=std::make_unique<Take>(rate*300);
    try{worker=std::thread([this,owner=std::move(graph)]() mutable {
        Graph* s=owner.release();
        if(SUCCEEDED(CoInitializeEx(nullptr,COINIT_MULTITHREADED))){
            try{run(s);}catch(...){failed=true;}
            CoUninitialize();
        }else failed=true;
        finished=s;
        done=true;
    });}catch(...){mixStream=nullptr;levels={};take.reset();throw;}
}
void Playback::run(Graph*& graph){
    Interface<IMMDeviceEnumerator> devices;
    Port output,input;
    Interface<IAudioRenderClient> sink;
    Interface<IAudioCaptureClient> source;
    require(CoCreateInstance(__uuidof(MMDeviceEnumerator),nullptr,CLSCTX_ALL,IID_PPV_ARGS(&devices.p)));
    bool play=!take||(config.backing&&graph->stream.frames());
    UINT32 capacity=0;
    if(play){
        output.open(devices.p,eRender,config.output,config.bufferMs);
        require(output.client->GetService(IID_PPV_ARGS(&sink.p)));
        require(output.client->GetBufferSize(&capacity));
    }
    if(take){
        input.open(devices.p,eCapture,config.input,config.bufferMs);
        require(input.client->GetService(IID_PPV_ARGS(&source.p)));
    }

    size_t sent=0,inPass=0;
    auto pump=[&]{
        if(auto replacement=pending.exchange(nullptr)){
            auto previous=graph;graph=replacement;
            if(inPass>=graph->stream.frames())inPass=0;
            graph->stream.startAt(inPass);
            previous->next=retired.load();
            while(!retired.compare_exchange_weak(previous->next,previous)){}
        }
        auto& stream=graph->stream;
        size_t requested=seek.exchange(SIZE_MAX);
        if(!take&&requested!=SIZE_MAX){
            inPass=std::min(requested,stream.frames()-1);stream.rewind();stream.startAt(inPass);sent=inPass;
        }
        const bool looping=!take&&loop.load();
        UINT32 queued=0;
        require(output.client->GetCurrentPadding(&queued));
        if(requested==SIZE_MAX&&sent&&queued==0&&(looping||inPass<stream.frames()))++gaps;
        if(!take){position=looping&&sent>=stream.frames()?(inPass+stream.frames()-queued%stream.frames())%stream.frames():inPass-std::min<size_t>(queued,inPass);}
        UINT32 n=looping?capacity-queued:UINT32(std::min<size_t>(capacity-queued,stream.frames()-inPass));
        if(n){
            BYTE* bytes=nullptr;
            require(sink->GetBuffer(n,&bytes));
            float* dst=reinterpret_cast<float*>(bytes);
            for(size_t offset=0;offset<n;){
                if(inPass==stream.frames()){stream.rewind();inPass=0;}
                size_t block=std::min<size_t>(n-offset,stream.frames()-inPass);
                stream.read(dst+offset*2,block,graph->channels);
                offset+=block;sent+=block;inPass+=block;
            }
            float maxValue=0;
            for(size_t i=0;i<2*n;++i)maxValue=std::max(maxValue,std::abs(dst[i]));
            if(!take&&n){
                peak=std::max(maxValue,peak.load()*.9f);
                double l=0,r=0,lr=0;float a=0,b=0;
                for(size_t i=0;i<n;i++){
                    float x=dst[2*i],y=dst[2*i+1];l+=x*x;r+=y*y;lr+=x*y;
                    a=std::max(a,std::abs(x));b=std::max(b,std::abs(y));
                }
                masterL=std::max(a,.9f*masterL.load());masterR=std::max(b,.9f*masterR.load());
                masterRms=float(std::sqrt((l+r)/(2*n)));correlation=float(l*r>0?lr/std::sqrt(l*r):0);
                if(maxValue>=1)masterClip=true;
            }
            require(sink->ReleaseBuffer(n,0));
        }
        return n||queued;
    };
    if(play)pump();
    if(WaitForSingleObject(cancel,0)==WAIT_OBJECT_0)return;
    if(take){require(input.client->Start());readyToRecord=true;}
    if(play)require(output.client->Start());
    HANDLE events[]{cancel,input.ready.value,output.ready.value};
    for(;;){
        DWORD event=WaitForMultipleObjects(3,events,FALSE,2000);
        if(event==WAIT_OBJECT_0)break;
        if(event==WAIT_OBJECT_0+2&&play){
            if(!take&&paused){
                require(output.client->Stop());
                while(paused)if(WaitForSingleObject(cancel,15)!=WAIT_TIMEOUT)return;
                require(output.client->Start());
            }
            if(!pump()){
                require(output.client->Stop());
                play=false;
                if(!take)break;
            }
        }else if(event==WAIT_OBJECT_0+1&&take){
            while(!take->full()&&WaitForSingleObject(cancel,0)==WAIT_TIMEOUT){
                UINT32 n=0;
                require(source->GetNextPacketSize(&n));
                if(!n)break;
                BYTE* data=nullptr;
                DWORD flags=0;
                require(source->GetBuffer(&data,&n,&flags,nullptr,nullptr));
                if(take->frames()&&(flags&AUDCLNT_BUFFERFLAGS_DATA_DISCONTINUITY))++gaps;
                auto samples=(flags&AUDCLNT_BUFFERFLAGS_SILENT)?nullptr:reinterpret_cast<float*>(data);
                peak=std::max(take->append(samples,n,config.mono),peak.load()*.9f);
                position=take->frames();
                require(source->ReleaseBuffer(n));
            }
            if(take->full())break;
        }else if(event!=WAIT_OBJECT_0+2)throw E_FAIL;
    }
    if(play)require(output.client->Stop());
    if(take)require(input.client->Stop());
}
}
