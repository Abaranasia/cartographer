#pragma once
// Master bus: lush stereo reverb (Freeverb-style comb/allpass network, preallocated), master gain,
// DC blocker and a bounded soft limiter. Output is always finite and within [-1, 1].
#include <cartographer/Dsp.h>

#include <vector>

namespace cartographer {

// Transparent below 0.8, smoothly saturating to +-1 above. Non-finite input yields 0.
float softLimit(float x) noexcept;

struct MasterParams {
    float reverbMix = 0.3f;  // 0..1
    float reverbSize = 0.7f; // 0..1 (decay time)
    float masterGain = 1.0f; // linear
};

class MasterStage {
public:
    void prepare(double sampleRate);
    void reset() noexcept;
    void setParams(const MasterParams& p) noexcept;
    void snapToParams() noexcept;
    // In-place stereo processing.
    void process(float* left, float* right, int n) noexcept;

private:
    static constexpr int kCombs = 8;
    static constexpr int kAllpasses = 4;
    struct Comb {
        std::vector<float> buf;
        std::size_t idx = 0;
        float store = 0.0f;
    };
    struct Allpass {
        std::vector<float> buf;
        std::size_t idx = 0;
    };
    double sr_ = 48000.0;
    Comb combL_[kCombs], combR_[kCombs];
    Allpass apL_[kAllpasses], apR_[kAllpasses];
    double tMix_ = 0.3, tSize_ = 0.7, tGain_ = 1.0;
    OnePole sMix_, sSize_, sGain_;
    double dcXL_ = 0.0, dcYL_ = 0.0, dcXR_ = 0.0, dcYR_ = 0.0;
};

} // namespace cartographer
