#include "stream.hpp"
#include "studio_fx.hpp"
#include "pitch.hpp"
#include "take.hpp"
#include "edit.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <iostream>
#include <filesystem>
#include <limits>
#include <stdexcept>
using namespace vaym;
int passed=0;
void check(bool v,const char* label){if(!v)throw std::runtime_error(label);std::cout<<"PASS "<<label<<"\n";++passed;}
int main(int argc,char** argv){
    try{
        Project edit;
        Track region;region.startSeconds=.125;region.audio.samples.resize(48000);
        for(size_t i=0;i<region.audio.samples.size();++i)region.audio.samples[i]=float(i)/48000;
        edit.tracks.push_back(region);
        auto before=edit.render().samples;
        splitLane(edit,0,2345);
        check(adjacent(edit,0)&&edit.render().samples==before,"split sample alignment");
        joinLane(edit,0);
        check(edit.render().samples==before&&edit.tracks.size()==1,"join restore");
        fadeEdge(edit.tracks[0].audio,false);fadeEdge(edit.tracks[0].audio,true);
        check(edit.tracks[0].audio.samples[1]==0&&edit.tracks[0].audio.samples.back()==0&&region.audio.samples.back()>0,"fade edges preserve source");
        check(moveStart(.72,0,120,true)==.5&&moveStart(.8,0,120,true)==1&&moveStart(3600,rate,120,false)==3599,"beat snap and end bound");
        Project levelProject;
        Track constant;constant.audio.samples.assign(64,.5f);constant.gainDb=-6.020599913;
        levelProject.tracks={constant,constant};levelProject.tracks[0].mute=true;
        ChannelLevel levels[2];float data[64]{};
        Stream metered(levelProject,false);
        metered.read(data,32,levels);
        check(levels[0].peak==0&&levels[1].peak==.25f&&levels[1].rms==.25f&&data[0]==.25f,"channel peak and RMS post fader");
        Project params;
        Track steady;steady.audio.samples.assign(rate*2,.1f);params.tracks.push_back(steady);
        ChannelLevel ctrl[1];auto& chan=params.tracks.front();ctrl[0].publish(chan,true);
        Stream continuous(params,false,true);
        std::vector<float> packet(8192);
        continuous.read(packet.data(),4096,ctrl);
        chan.fx.lowDb=6;ctrl[0].publish(chan,true);
        continuous.read(packet.data(),4096,ctrl);
        check(packet[0]<.102&&packet.back()>.198,"live EQ smooth transition without resetting stream");
        chan.fx.bypassEQ=true;ctrl[0].publish(chan,true);
        continuous.read(packet.data(),4096,ctrl);
        check(std::abs(packet.back()-.1)<.00001,"live EQ bypass");
        ctrl[0].publish(chan,false);continuous.read(packet.data(),4096,ctrl);
        check(packet.back()<.00001,"live mute");
        ctrl[0].publish(chan,true);continuous.read(packet.data(),4096,ctrl);
        check(packet.back()>.0999,"live unmute");
        Audio mid;mid.samples.resize(rate*2);
        for(size_t i=0;i<mid.frames();++i)mid.samples[i*2]=mid.samples[2*i+1]=.1f*std::sin(6.283185307*1000*i/rate);
        auto base=analyze(mid);Effects boost;boost.mids[1]=9;process(mid,boost);
        check(analyze(mid).rmsDb>base.rmsDb+4,"1 kHz mid boost");
        auto shaped=levelProject;
        auto& lane=shaped.tracks[1];
        setKnot(lane,16,-12);setKnot(lane,8,-6);
        check(envelope(lane,12)==-9&&envelope(lane,0)==0&&envelope(lane,31)==0,"volume point interpolation");
        auto print=shaped.render();
        Stream checkLine(shaped,false);checkLine.startAt(16);float segment[32];
        checkLine.read(segment,16);
        check(std::equal(segment,segment+32,print.samples.begin()+32)&&segment[0]<.064f,"seek + envelope rendering parity");
        auto lineCopy=lane;excise(lineCopy,4,12);
        check(lineCopy.audio.frames()==24&&envelope(lineCopy,4)==-9,"range removal preserves points");
        Take capture(4);
        float input[]={.3f,-.5f,std::numeric_limits<float>::infinity(),.7f};
        check(capture.append(input,2,false)==.7f&&capture.frames()==2,"stereo input peak");
        check(capture.append(nullptr,1,false)==0,"silent input packet");
        capture.append(input,2,true);
        check(capture.full()&&capture.append(input,2,false)==0,"recording capacity and partial packet");
        auto recorded=capture.finish();
        check(recorded.frames()==4&&recorded.samples[0]==.3f&&recorded.samples[1]==-.5f&&recorded.samples[2]==0&&recorded.samples[3]==.7f,"input nonfinite guard");
        check(recorded.samples[4]==0&&recorded.samples[5]==0&&std::abs(recorded.samples[6]+.1f)<.00001&&recorded.samples[6]==recorded.samples[7],"mono fold and silence");
        Take interrupted(1024);
        interrupted.append(input,1,false);
        check(interrupted.finish().frames()==1,"partial take on early stop");
        Audio a; a.samples={.2f,.2f,-.2f,-.2f,.2f,.2f};
        check(std::abs(analyze(a).rmsDb+13.9794)<.001,"RMS");
        check(std::abs(analyze(a).correlation-1)<.00001,"correlation");
        Audio b=a; for(size_t i=1;i<b.samples.size();i+=2)b.samples[i]*=-1;
        check(std::abs(analyze(b).correlation+1)<.00001,"inverted correlation");
        Project p; Track t1,t2; t1.name="A";t2.name="B";t1.audio=t2.audio=a;p.tracks={t1,t2};
        check(std::abs(p.render().samples[0]-.4)<.00001,"mix sum");
        p.tracks[1].mute=true; check(std::abs(p.render().samples[0]-.2)<.00001,"mute");
        p.tracks[1].mute=false;p.tracks[1].solo=true;p.tracks[1].gainDb=-6.020599913;
        check(std::abs(p.render().samples[0]-.1)<.00001,"solo and gain");
        p.tracks[1].startSeconds=.01;
        check(p.render().frames()==483&&p.render().samples[0]==0&&std::abs(p.render().samples[960]-.1)<.00001,"clip timing");
        auto q=demo(); auto mix=q.render();check(mix.frames()==rate*8&&analyze(mix).peakDb<0,"original synth demo");
        Audio loud; loud.samples={2,-2,.8f,-.8f,std::numeric_limits<float>::quiet_NaN(),0};
        limit(loud,-1);
        check(analyze(loud).peakDb<=-0.99999&&std::isfinite(loud.samples[4]),"sample limiter and NaN");
        Audio low,hi;for(int i=0;i<rate;++i){float lo=.1f*std::sin(2*3.141592653589793*50*i/rate),h=.1f*std::sin(2*3.141592653589793*8000*i/rate);low.samples.insert(low.samples.end(),{lo,lo});hi.samples.insert(hi.samples.end(),{h,h});}
        auto lx=analyze(low).rmsDb,hx=analyze(hi).rmsDb; Effects fx;fx.lowDb=6;process(low,fx);process(hi,fx);
        check(analyze(low).rmsDb-lx>5&&analyze(hi).rmsDb-hx<1,"low EQ");
        fx={};fx.ratio=4;fx.thresholdDb=-30;auto prior=analyze(low).rmsDb;process(low,fx);check(analyze(low).rmsDb<prior-4,"compressor");
        Audio impulse;impulse.samples.resize(rate*2);impulse.samples[0]=impulse.samples[1]=.5;fx={};fx.delayMix=.5;process(impulse,fx);check(impulse.samples[2*size_t(rate*.27)]>.2,"delay");
        auto q2=q;autoMix(q2);check(q2.tracks[0].gainDb!=q.tracks[0].gainDb,"auto level mix");
        autoMaster(q2);check(q2.master.enabled&&analyze(q2.render()).peakDb<=-.99999,"auto mastering");
        auto live=q2;
        live.tracks[1].startSeconds=.013;
        live.tracks[0].fx={2,-3,-18,3,.3,.2};
        live.tracks[2].mute=true;live.tracks[0].fx.mids={-2,4,1};live.tracks[2].fx.bypassEQ=true;
        auto expected=live.render();
        auto priorMeters=analyze(expected),blockMeters=measureSession(live);
        check(priorMeters.peakDb==blockMeters.peakDb&&priorMeters.rmsDb==blockMeters.rmsDb&&priorMeters.correlation==blockMeters.correlation,"bounded memory session meters");
        check(measureSession(Project{}).peakDb==-200,"empty session meter");
        limit(expected,-1);
        Audio vowel;vowel.samples.resize(rate*2);
        for(int i=0;i<rate;i++)vowel.samples[2*i]=vowel.samples[2*i+1]=float(.5*std::sin(2*std::numbers::pi*200*i/rate));
        auto freq=tuneNote(vowel,0,rate,100);int crossings=0;
        for(int i=rate/10;i<9*rate/10;i++)if(vowel.samples[i*2]<0&&vowel.samples[i*2+2]>=0)++crossings;
        check(std::abs(freq-200)<1&&std::abs(crossings/.8-211.89)<2&&vowel.frames()==rate,"pitch +100 cents preserves duration");
        Audio silence;silence.samples.resize(rate);
        bool refused=false;try{tuneNote(silence,0,rate/2,50);}catch(...){refused=true;}
        check(refused,"reject unvoiced selection");
        Project studio;studio.tracks.resize(1);auto& vocal=studio.tracks.front();vocal.name="Voice";
        auto& unit=vocal.fx;unit.bellHz=2500;unit.bellDb=6;unit.q=2;
        auto z=std::polar(1.,-2*std::numbers::pi*unit.bellHz/rate);
        check(std::abs(20*std::log10(std::abs(Bell(unit).response(z)))-6)<1e-6,"parametric center gain");
        for(int i=0;i<4;i++){
            auto note=instrument(i,60,.2);
            check(note.frames()==9600&&*std::max_element(note.samples.begin(),note.samples.end())>.05,"synth energy");
        }
        vocal.audio.samples.assign(2048,.0001f);unit.gate=true;
        check(studio.render().samples==std::vector<float>(2048,0),"gate attenuates noise");
        unit.gate=false;unit.bypassEQ=true;
        for(int i=0;i<1024;i++)vocal.audio.samples[i*2]=i%2?.5f:-.5f;
        unit.deess=true;check(std::abs(studio.render().samples[1800])<.4f,"de-esser attenuates sibilance");
        unit.bypassEQ=false;unit.gate=true;vocal.curve={{256,-8}};
        for(int i=1;i<=3;i++){
            unit.space=i;
            auto wet=studio.render();Stream realtime(studio,false);
            std::vector<float> output(wet.samples.size());
            auto actual=realtime.read(output.data(),wet.frames());
            if(wet.samples!=output){auto pos=std::mismatch(output.begin(),output.end(),wet.samples.begin()).first-output.begin();std::cerr<<pos<<" got "<<output[pos]<<" expected "<<wet.samples[pos]<<" frames "<<actual<<"\n";}
            check(actual==1024+i*rate&&wet.samples==output,"room playback/export parity");
            check(std::any_of(output.begin()+2048,output.end(),[](float v){return std::abs(v)>1e-6;}),"reverb tail");
        }
        MixMeter loudness;
        for(int k=0;k<rate*3;k++){float x[]{float(.1*std::sin(2*std::numbers::pi*k/48)),0};loudness.push(x);}
        check(std::abs(loudness.integrated+23)<.12&&std::abs(loudness.shortTerm+23)<.12&&std::abs(loudness.moment+23)<.12,"K weighted 1 kHz mono reference");
        check(std::abs(loudness.truePeak-.1)<.002,"4x peak reference");
        Project desk;desk.tracks.resize(1);auto& deskInput=desk.tracks[0];deskInput.name="Input";
        deskInput.audio.samples.resize(4800*2);deskInput.audio.samples[0]=.5f;
        deskInput.strip.width=0;deskInput.strip.invert=true;
        auto monoSignal=desk.render();check(monoSignal.samples[0]==-.25f&&monoSignal.samples[1]==-.25f,"pre polarity and width");
        deskInput.strip={};deskInput.strip.group=2;desk.master.buses[1].db=-6;
        check(std::abs(desk.render().samples[0]-.2505936)<1e-5,"group fader");
        desk.master.buses[1].mute=true;
        deskInput.strip.sends[0]={true,true,-3,0};desk.master.buses[4].effect=4;
        deskInput.gainDb=-60;
        auto routed=desk.render();check(routed.samples[25920]>.15&&routed.samples[0]==0,"pre send with dry group muted");
        deskInput.strip.sends[0].pre=false;check(desk.render().samples[25920]<.001,"post send follows fader");
        deskInput.gainDb=0;deskInput.strip.rack[15]={4,false,true};desk.master.mono=true;
        auto printMix=desk.render();Stream busStream(desk,false);
        std::vector<float> verify(printMix.samples.size()+512);
        for(size_t k=0;k<printMix.frames();k+=251)busStream.read(verify.data()+2*k,251);
        check(std::equal(printMix.samples.begin(),printMix.samples.end(),verify.begin())&&printMix.samples[25920]==printMix.samples[25921],"bus partition parity and monoSignal");
        deskInput.strip.rack[15].bypass=true;check(desk.render().samples!=printMix.samples,"insert slot 16 bypass");
        {
            Project many;many.tracks.resize(32);
            for(auto& t:many.tracks){t.audio=instrument(0,64,1);t.gainDb=-36;t.strip.group=1;t.strip.sends[0].on=true;}
            Stream load(many,true,true);
            float packet[1024]{};
            auto start=std::chrono::steady_clock::now();
            size_t total=0;while(total<rate)total+=load.read(packet,512);
            auto ms=std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-start).count();
            std::cout<<"32 tracks, 1 group + FX, 1 s audio: "<<ms<<" ms\n";
            check(total>=rate&&std::isfinite(packet[0]),"32-channel render");
        }
        Stream stream(live);
        std::vector<float> block(514);
        size_t pos=0;
        while(auto count=stream.read(block.data(),257)){
            if(!std::equal(block.begin(),block.begin()+2*count,expected.samples.begin()+2*pos))
                throw std::runtime_error("DSP mismatch");
            if(!std::all_of(block.begin()+2*count,block.end(),[](float v){return v==0;}))
                throw std::runtime_error("Final block not padded");
            pos+=count;
        }
        check(pos==expected.frames()&&pos==stream.frames(),"stream matches offline FX and preview limiter");
        check(std::all_of(block.begin(),block.end(),[](float v){return v==0;}),"silence after EOF");
        stream.rewind();
        std::vector<float> repeated(expected.samples.size());
        check(stream.read(repeated.data(),expected.frames())==expected.frames()&&repeated==expected.samples,"loop reset including delay and limiter");
        Stream solo(p,false);
        check(solo.read(block.data(),257)==257&&solo.read(block.data(),257)==226&&std::abs(block[446]-.1)<.00001,"stream solo offset and partial block");
#ifdef _WIN32
        auto folder=std::filesystem::temp_directory_path()/std::filesystem::path("vaym-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        if(!std::filesystem::create_directory(folder))throw std::runtime_error("Test directory unavailable");
        auto file=folder/"test.vaym";
        live.tracks[0].name="Kick one";setKnot(live.tracks[0],30000,-6);
        saveSession(file,desk);auto loadedDesk=loadSession(file);
        check(loadedDesk.tracks[0].strip==deskInput.strip&&loadedDesk.master.buses==desk.master.buses&&loadedDesk.render().samples==desk.render().samples,"v5 mixer recall");
        saveSession(file,studio);
        auto restored=loadSession(file);
        check(restored.tracks[0].curve.size()==1&&restored.render().samples==studio.render().samples,"v4 session FX and volume");
        saveSession(file,live);
        auto loadedProject=loadSession(file);
        check(loadedProject.render().samples==live.render().samples&&loadedProject.tracks[0].name=="Kick one"&&loadedProject.tracks[2].mute&&loadedProject.tracks[2].fx.bypassEQ,"session v2 EQ roundtrip");
        saveSession(file,p);
        check(loadSession(folder/"test.vaym.bak").tracks.size()==3&&loadSession(file).tracks.size()==2,"session backup");
        std::filesystem::resize_file(file,45);
        bool rejected=false;
        try{loadSession(file);}catch(const std::exception&){rejected=true;}
        check(rejected,"reject truncated session");
        std::filesystem::remove(file);std::filesystem::remove(folder/"test.vaym.bak");std::filesystem::remove(folder);
#endif
        auto f=std::filesystem::path(argc>1?argv[1]:"vaym_test.wav");writeWav(f,mix);
        auto loaded=readWav(f);check(loaded.frames()==mix.frames()&&std::abs(loaded.samples[222]-mix.samples[222])<.00005,"PCM WAV round trip");
        writeFloat(f,mix);check(readWav(f).samples==mix.samples,"float WAV exact roundtrip");
        std::filesystem::remove(f);
        auto rs=resample(a,48000,96000);check(rs.frames()==6,"resample length");
        bool missing=false;try{readWav(f);}catch(const std::runtime_error&){missing=true;}check(missing,"missing file rejected");
        std::cout<<passed<<" checks passed\n";
    }catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<"\n";return 1;}
}
