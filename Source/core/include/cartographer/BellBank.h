#pragma once
// Pool of "spectral bell" voices: inharmonic additive partials with exponential decays.
#include <cartographer/Dsp.h>

#include <cstdint>

namespace cartographer {

inline constexpr int kMaxBellVoices = 16;
inline constexpr int kBellPartials = 6;

class BellBank {
public:
    void prepare(double sampleRate) noexcept;
    void reset() noexcept;
    // Starts a bell. velocity 0..1, pan -1..1, decaySec = T60 of the fundamental, attackSec = fade-in.
    // Steals the oldest voice when the pool is full. Never allocates.
    void trigger(double freqHz, double velocity, double pan, double decaySec = 6.0, double attackSec = 0.002) noexcept;
    // Adds `n` samples into left/right.
    void process(float* left, float* right, int n) noexcept;
    int activeVoices() const noexcept;

private:
    struct Voice {
        bool active = false;
        std::uint64_t age = 0;
        double phase[kBellPartials] = {};
        double inc[kBellPartials] = {};
        double amp[kBellPartials] = {};
        double decay[kBellPartials] = {};
        double gainL = 0.0, gainR = 0.0;
        double env = 0.0, envInc = 1.0;
    };
    double sr_ = 48000.0;
    std::uint64_t counter_ = 0;
    Voice voices_[kMaxBellVoices];
};

} // namespace cartographer
