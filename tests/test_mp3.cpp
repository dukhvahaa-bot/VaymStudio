#include "audio.hpp"
#include <windows.h>
#include <objbase.h>
#include <iostream>
#include <cmath>

int main(int argc,char** argv){
    using namespace vaym;
    if(FAILED(CoInitializeEx(nullptr,COINIT_MULTITHREADED)))return 2;
    try{
        auto a=demo().render();
        for(int k:{128,192,320}){
            auto file=std::filesystem::temp_directory_path()/(L"vaym-"+std::to_wstring(GetCurrentProcessId())+L"-тест-"+std::to_wstring(k)+L".mp3");
            if(std::filesystem::exists(file))return 3;
            writeMp3(file,a,k);
            auto decoded=readMp3(file);
            auto size=std::filesystem::file_size(file);
            std::filesystem::remove(file);
            auto delta=std::abs(analyze(a).rmsDb-analyze(decoded).rmsDb);
            std::cout<<k<<" kbps, "<<size<<" bytes, "<<decoded.frames()<<" frames, RMS difference "<<delta<<" dB\n";
            if(std::abs(double(decoded.frames())-a.frames())>rate*.15||delta>2||std::abs(double(size)/1000-k)>k*.05)return 4;
        }
        if(argc>1)std::cout<<"Input frames: "<<readMp3(argv[1]).frames()<<"\n";
    }catch(const std::exception& e){std::cerr<<e.what();return 1;}
    CoUninitialize();
}
