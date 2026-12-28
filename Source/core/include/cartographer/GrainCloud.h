#pragma once
// Granular texture engine: grains sampled from a short circular buffer that is fed with the planet drone
// mix. Preallocated grain pool, seeded RNG, no allocation after prepare().
#include <cartographer/Dsp.h>
#include <cartographer/Rng.h>

#include <cstdint>
#include <vector>

namespace cartographer {

inline constexpr int kMaxGrains = 48;

struct GrainParams {
    float density = 10.0f;               // grains per second (clamped 0..200)
    float sizeMs = 80.0f;                // grain length (clamped 5..500)
    float pitchScatterSemitones = 0.0f;  // +- random transposition (clamped 0..24)
    float level = 0.0f;                  // 0..1
    float pitchCentreLog2 = 0.0f;        // pitch centre of the belt grains, octaves (clamped +-2.5)
    float pitchCentreShare = 0.0f;       // share of spawned grains that are belt grains (clamped 0..1)
};

class GrainCloud {
public:
    void prepare(double sampleRate, std::uint64_t seed);
    void reseed(std::uint64_t seed) noexcept;
    void reset() noexcept;
    void setParams(const GrainParams& p) noexcept;
    // Feeds `in` into the buffer and ADDS the grain cloud into left/right.
    void process(const float* in, float* left, float* right, int n) noexcept;
    int activeGrains() const noexcept;
    // Diagnostics of the spawn path (since the last reset): the most interpolation taps any grain was given, and the
    // smallest distance in samples between the end of a grain's read span and the write head (negative = overrun).
    int maxTapsSpawned() const noexcept { return maxTaps_; }
    double readMarginSamples() const noexcept { return minMargin_; }

private:
    struct Grain {
        bool active = false;
        double pos = 0.0;
        double inc = 1.0;
        int age = 0;
        int len = 1;
        int taps = 1; // linear-interpolated reads averaged per output sample (belt grains read faster than 1x)
        double gainL = 0.0, gainR = 0.0;
    };
    void spawn() noexcept;
    void scheduleNext() noexcept;
    double readLinear(double pos) const noexcept;

    double sr_ = 48000.0;
    std::vector<float> buf_;
    std::int64_t mask_ = 0;
    std::int64_t writeIdx_ = 0;
    Grain grains_[kMaxGrains];
    Rng rng_;
    Rng beltRng_; // its own stream: one draw per spawn attempt decides whether a grain is a belt grain
    GrainParams params_;
    OnePole levelSm_;
    double untilNext_ = 0.0; // samples until the next grain
    bool scheduled_ = false;
    int maxTaps_ = 1;
    double minMargin_ = 1e18;
};

} // namespace cartographer
