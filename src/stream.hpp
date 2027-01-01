#pragma once
#include "audio.hpp"
#include "mixmeter.hpp"
#include <memory>
#include <atomic>
#include <span>

namespace vaym {
// The session and its media must stay immutable until playback stops.
struct ChannelLevel {
    std::atomic<float> band[5]{};
    std::atomic<float> left{1},right{1};
    std::atomic<float> threshold{1},ratio{1},drive{0},wet{0};
    std::atomic<float> hz{1600},db{0},width{1};
    void publish(const Track& t,bool audible);
    std::atomic<float> trim{1},stereoWidth{1},peakL{0},peakR{0};std::atomic<bool> clip{false};
    std::atomic<float> peak{0},rms{0};
};
static_assert(std::atomic<float>::is_always_lock_free);
class Stream {
    struct State;
    std::unique_ptr<State> state;
public:
    explicit Stream(const Project&, bool protect = true,bool live=false);
    ~Stream();
    void bypassMaster();
    void publishBus(const Master& m);
    struct BusLevel {std::atomic<float> l{0},r{0},rms{0};std::atomic<bool> clip{false};};
    BusLevel meters[13];
    MixMeter analyzer;
    void startAt(size_t frame) noexcept;
    void rewind() noexcept;
    size_t frames() const noexcept;
    // Interleaved float stereo. Zero pads the final block.
    size_t read(float* output, size_t count, std::span<ChannelLevel> levels={}) noexcept;
};
}
