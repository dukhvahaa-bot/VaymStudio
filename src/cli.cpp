#include "audio.hpp"
#include <iostream>
#include <filesystem>
#include <string>
int main(int argc,char** argv){
    try{
        if(argc<3){std::cout<<"Usage: vaym_render OUTPUT.wav --demo | INPUT.wav [INPUT.wav ...]\n";return 1;}
        vaym::Project p;
        if(std::string(argv[2])=="--demo")p=vaym::demo();
        else for(int i=2;i<argc;++i){auto f=std::filesystem::path(argv[i]);vaym::Track t;t.name=f.stem().string();t.audio=vaym::readWav(f);p.tracks.push_back(std::move(t));}
        vaym::autoMix(p);vaym::autoMaster(p);auto out=p.render();if(!out.frames())throw std::runtime_error("No audio to export");
        vaym::writeWav(std::filesystem::path(argv[1]),out);auto a=vaym::analyze(out);
        std::cout<<"Rendered "<<out.frames()/double(vaym::rate)<<" seconds | "<<a.peakDb<<" dBFS sample peak | "<<a.rmsDb<<" dBFS RMS\n";
    }catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}
}
