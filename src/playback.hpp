#pragma once
#include "stream.hpp"
#include "take.hpp"
#include <atomic>
#include <thread>
#include <windows.h>

namespace vaym {
struct Endpoint {std::wstring id,name;};
std::vector<Endpoint> endpoints(bool input);
struct Settings {
    Endpoint input{L"",L"Windows default"},output{L"",L"Windows default"};
    int bufferMs=40;
    bool mono=false,backing=false,loop=false;
};
class Playback {
    HANDLE cancel=CreateEventW(nullptr,TRUE,FALSE,nullptr);
    std::thread worker;
    std::unique_ptr<Take> take;
    Settings config;
    struct Graph {
        Project session;
        Stream stream;
        std::vector<ChannelLevel> channels;
        Graph* next=nullptr;
        explicit Graph(const Project& p):session(p),stream(session,true,true),channels(p.tracks.size()){}
    };
    Graph* finished=nullptr;
    std::atomic<Graph*> pending{nullptr},retired{nullptr};
    void collect();
    void run(Graph*&);
public:
    Stream* mixStream=nullptr;
    std::span<ChannelLevel> levels;
    std::atomic<bool> loop{false};
    void replace(const Project&);
    std::atomic<size_t> position{0},seek{SIZE_MAX};
    std::atomic<float> masterL{0},masterR{0},masterRms{0},correlation{0};std::atomic<bool> masterClip{false};
    std::atomic<float> peak{0};
    std::atomic<bool> paused{false};
    std::atomic<bool> done{false},failed{false};
    bool active()const{return worker.joinable();}
    std::atomic<unsigned> gaps{0};
    std::atomic<bool> readyToRecord{false};
    bool recording()const{return bool(take);}
    void publish(const Project&);
    void start(const Project&,const Settings& settings={},bool record=false,size_t from=0);
    Audio finish();
    void stop();
    ~Playback(){stop();if(cancel)CloseHandle(cancel);}
};
}
