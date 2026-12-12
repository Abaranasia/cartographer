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

private:
    struct Grain {
        bool active = false;
        double pos = 0.0;
        double inc = 1.0;
        int age = 0;
        int len = 1;
        double gainL = 0.0, gainR = 0.0;
    };
    void spawn() noexcept;
    void scheduleNext() noexcept;

    double sr_ = 48000.0;
    std::vector<float> buf_;
    std::int64_t mask_ = 0;
    std::int64_t writeIdx_ = 0;
    Grain grains_[kMaxGrains];
    Rng rng_;
    GrainParams params_;
    OnePole levelSm_;
    double untilNext_ = 0.0; // samples until the next grain
    bool scheduled_ = false;
};

} // namespace cartographer
