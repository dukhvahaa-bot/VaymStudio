#pragma once
#include <vector>
#include <array>
#include <string>
#include <filesystem>
#include <cstdint>

namespace vaym {
constexpr int rate = 48000;
struct Audio {
    std::vector<float> samples; // interleaved stereo, project rate
    size_t frames() const { return samples.size()/2; }
};
struct Effects {
    double lowDb = 0, highDb = 0, thresholdDb = 0, ratio = 1, drive = 0, delayMix = 0;
    std::array<double,3> mids{};
    bool bypassEQ=false;
    int space=0;
    bool deess=false,gate=false;
    double bellHz=1600,bellDb=0,q=1;
};
struct Knot {uint64_t frame;double db;};
struct Insert {int type=0;bool bypass=false,post=false;bool operator==(const Insert&)const=default;};
using Rack=std::array<Insert,16>;
struct Send {bool on=false,pre=false;double db=-12,pan=0;bool operator==(const Send&)const=default;};
struct Strip {
    double trim=0,width=1;bool invert=false,read=true;
    int group=0;unsigned color=0;
    Rack rack{};std::array<Send,8> sends{};
    bool operator==(const Strip&)const=default;
};
struct Bus {double db=0;bool mute=false;int effect=0;bool operator==(const Bus&)const=default;};
struct Track {
    std::string name;
    Audio audio;
    double startSeconds = 0, gainDb = 0, pan = 0;
    bool mute = false, solo = false;
    Effects fx;
    std::vector<Knot> curve;
    Strip strip;
};
double envelope(const Track&,size_t frame) noexcept;
struct Master {
    bool enabled = false;
    Effects fx;
    double outputDb = 0, ceilingDb = -1;
    bool mono=false;Rack rack{};std::array<Bus,12> buses{};
};
struct Analysis { double peakDb, rmsDb, correlation; };
struct Project {
    std::vector<Track> tracks;
    Master master;
    Audio render(bool useMaster = true) const;
};
Audio readWav(const std::filesystem::path&);
void writeFloat(const std::filesystem::path&,const Audio&);
void writeWav(const std::filesystem::path&, const Audio&);
Audio resample(const Audio&, int sourceRate, int targetRate);
void process(Audio&, const Effects&);
void limit(Audio&, double ceilingDb);
Analysis measureSession(const Project&);
Analysis analyze(const Audio&);
void autoMix(Project&);
void autoMaster(Project&);
Project demo();
#ifdef _WIN32
Audio readMp3(const std::filesystem::path&);
void writeMp3(const std::filesystem::path&,const Audio&,int);
Project loadSession(const std::filesystem::path&);
void saveSession(const std::filesystem::path&,Project&);
#endif
}
