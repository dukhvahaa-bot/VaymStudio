#include "audio.hpp"
#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <wrl/client.h>
#include <algorithm>
#include <cmath>
#include <stdexcept>
namespace vaym {
using Microsoft::WRL::ComPtr;
namespace {
#define check(hr) validate(hr,__LINE__)
void validate(HRESULT hr,int line){
    if(FAILED(hr)){
        char msg[100];
        snprintf(msg,sizeof msg,"Windows MP3 codec error 0x%08lX at %d",static_cast<unsigned long>(hr),line);
        throw std::runtime_error(msg);
    }
}
struct Media {
    Media(){check(MFStartup(MF_VERSION));}
    ~Media(){MFShutdown();}
};
ComPtr<IMFMediaType> type(bool mp3,int kbps=0){
    ComPtr<IMFMediaType> t;
    if(mp3){
        ComPtr<IMFCollection> formats;
        check(MFTranscodeGetAudioOutputAvailableTypes(MFAudioFormat_MP3,MFT_ENUM_FLAG_ALL,nullptr,&formats));
        DWORD n=0;check(formats->GetElementCount(&n));
        for(DWORD i=0;i<n;++i){
            ComPtr<IUnknown> obj;check(formats->GetElement(i,&obj));check(obj.As(&t));
            if(MFGetAttributeUINT32(t.Get(),MF_MT_AUDIO_SAMPLES_PER_SECOND,0)==rate&&
               MFGetAttributeUINT32(t.Get(),MF_MT_AUDIO_NUM_CHANNELS,0)==2&&
               MFGetAttributeUINT32(t.Get(),MF_MT_AUDIO_AVG_BYTES_PER_SECOND,0)==UINT32(kbps*125))return t;
        }
        throw std::runtime_error("MP3 bitrate unavailable");
    }
    check(MFCreateMediaType(&t));
    check(t->SetGUID(MF_MT_MAJOR_TYPE,MFMediaType_Audio));
    check(t->SetGUID(MF_MT_SUBTYPE,MFAudioFormat_PCM));
    check(t->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS,2));
    check(t->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND,rate));
    check(t->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE,16));
    check(t->SetUINT32(MF_MT_AUDIO_BLOCK_ALIGNMENT,4));
    check(t->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND,rate*4));
    return t;
}
void encode(const std::filesystem::path& path,const Audio& audio,int kbps){
    ComPtr<IMFSinkWriter> writer;
    check(MFCreateSinkWriterFromURL(path.c_str(),nullptr,nullptr,&writer));
    DWORD stream=0;
    check(writer->AddStream(type(true,kbps).Get(),&stream));
    check(writer->SetInputMediaType(stream,type(false).Get(),nullptr));
    check(writer->BeginWriting());
    for(size_t pos=0;pos<audio.frames();pos+=4608){
        DWORD n=DWORD(std::min<size_t>(4608,audio.frames()-pos));
        ComPtr<IMFMediaBuffer> buf;ComPtr<IMFSample> sample;
        check(MFCreateMemoryBuffer(n*4,&buf));
        BYTE* data=nullptr;check(buf->Lock(&data,nullptr,nullptr));
        for(size_t j=0;j<n*2;++j){
            float v=audio.samples[2*pos+j];
            reinterpret_cast<short*>(data)[j]=std::isfinite(v)?short(std::lround(32767*std::clamp(v,-1.f,1.f))):0;
        }
        check(buf->Unlock());check(buf->SetCurrentLength(n*4));
        check(MFCreateSample(&sample));check(sample->AddBuffer(buf.Get()));
        auto time=[](size_t frame){return frame*10000000LL/rate;};
        check(sample->SetSampleTime(time(pos)));
        check(sample->SetSampleDuration(time(pos+n)-time(pos)));
        check(writer->WriteSample(stream,sample.Get()));
    }
    check(writer->Finalize());
}
}
void writeMp3(const std::filesystem::path& path,const Audio& a,int kbps){
    Media media;
    if(!a.frames()||(kbps!=128&&kbps!=192&&kbps!=320))throw std::runtime_error("Invalid MP3 export");
    GUID id{};check(CoCreateGuid(&id));wchar_t name[40]{};StringFromGUID2(id,name,40);
    auto tmp=path.parent_path()/(std::wstring(name)+L".mp3");
    try{
        encode(tmp,a,kbps);
        if(!std::filesystem::file_size(tmp)||!MoveFileExW(tmp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))
            throw std::runtime_error("Cannot save MP3");
    }catch(...){DeleteFileW(tmp.c_str());throw;}
}
Audio readMp3(const std::filesystem::path& path){
    if(!std::filesystem::is_regular_file(path))throw std::runtime_error("Cannot open local MP3");
    Media media;
    ComPtr<IMFSourceReader> reader;
    check(MFCreateSourceReaderFromURL(path.c_str(),nullptr,&reader));
    constexpr DWORD stream=MF_SOURCE_READER_FIRST_AUDIO_STREAM;
    ComPtr<IMFMediaType> t;
    check(MFCreateMediaType(&t));
    check(t->SetGUID(MF_MT_MAJOR_TYPE,MFMediaType_Audio));
    check(t->SetGUID(MF_MT_SUBTYPE,MFAudioFormat_PCM));
    check(reader->SetCurrentMediaType(stream,nullptr,t.Get()));
    ComPtr<IMFMediaType> format;
    check(reader->GetCurrentMediaType(stream,&format));
    UINT32 sr=0,ch=0,bits=0;
    check(format->GetUINT32(MF_MT_AUDIO_NUM_CHANNELS,&ch));
    check(format->GetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND,&sr));
    check(format->GetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE,&bits));
    if((ch!=1&&ch!=2)||bits!=16||sr<8000||sr>48000)throw std::runtime_error("Unsupported MP3 format");
    Audio a;
    for(;;){
        DWORD flags=0;ComPtr<IMFSample> sample;
        check(reader->ReadSample(stream,0,nullptr,&flags,nullptr,&sample));
        if(flags&(MF_SOURCE_READERF_ERROR|MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED))throw std::runtime_error("MP3 stream changed or damaged");
        if(sample){
            ComPtr<IMFMediaBuffer> buf;check(sample->ConvertToContiguousBuffer(&buf));
            DWORD bytes=0;check(buf->GetCurrentLength(&bytes));
            size_t n=bytes/(2*ch),start=a.frames();
            if(bytes%(2*ch)||start+n>size_t(sr)*3600)throw std::runtime_error("MP3 too long or damaged");
            a.samples.resize((start+n)*2);
            BYTE* data=nullptr;check(buf->Lock(&data,nullptr,nullptr));
            auto src=reinterpret_cast<const short*>(data);
            for(size_t i=0;i<n;++i){
                a.samples[2*(start+i)]=src[i*ch]/32768.f;
                a.samples[2*(start+i)+1]=src[i*ch+ch-1]/32768.f;
            }
            check(buf->Unlock());
        }
        if(flags&MF_SOURCE_READERF_ENDOFSTREAM)break;
    }
    if(!a.frames())throw std::runtime_error("Empty MP3");
    if(sr==rate)return a;
    return resample(a,sr,rate);
}
}
