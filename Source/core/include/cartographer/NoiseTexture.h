#pragma once
// Coloured noise bed (pink-ish noise through a moving lowpass), driven by solar intensity.
#include <cartographer/Dsp.h>
#include <cartographer/Rng.h>

#include <cstdint>

namespace cartographer {

struct NoiseParams {
    float level = 0.0f;     // 0..1
    float color = 0.5f;     // 0 dark .. 1 bright
    float intensity = 0.0f; // 0..1 solar intensity: louder and brighter
};

class NoiseTexture {
public:
    void prepare(double sampleRate, std::uint64_t seed) noexcept;
    void reseed(std::uint64_t seed) noexcept;
    void setParams(const NoiseParams& p) noexcept;
    void snapToParams() noexcept;
    // ADDS stereo noise into left/right.
    void process(float* left, float* right, int n) noexcept;

private:
    struct Channel {
        Rng rng;
        double b[7] = {};
        double ic1 = 0.0, ic2 = 0.0;
        double dcX = 0.0, dcY = 0.0;
        double sample(double g) noexcept;
    };
    double sr_ = 48000.0;
    Channel ch_[2];
    double tLevel_ = 0.0, tLogCut_ = 8.0, tIntensity_ = 0.0;
    OnePole sLevel_, sLogCut_, sIntensity_;
};

} // namespace cartographer
