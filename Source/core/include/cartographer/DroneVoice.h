#pragma once
// One planet's drone: sine/saw blend with a sub-octave, additive harmonic morph, light phase modulation
// and a slow-moving state-variable lowpass. Mono, additive into the output buffer.
#include <cartographer/Dsp.h>

namespace cartographer {

struct DroneParams {
    double freqHz = 110.0;   // glides (exponentially) to the target
    float level = 0.0f;      // 0..1 linear
    float cutoffHz = 2000.0f;
    float morph = 0.0f;      // 0..1 amount of harmonics 2..5
    float fmDepth = 0.0f;    // 0..1 phase-modulation depth
    float sawBlend = 0.0f;   // 0 = sine, 1 = polyBLEP saw
};

class DroneVoice {
public:
    void prepare(double sampleRate) noexcept;
    void reset() noexcept;
    void setParams(const DroneParams& p) noexcept;
    // Jumps all smoothers to the current targets (use at start or after prepare).
    void snapToParams() noexcept;
    // Adds `n` samples into `out`.
    void process(float* out, int n) noexcept;
    // True when the voice outputs exact silence and will keep doing so (level settled at 0).
    bool silent() const noexcept { return tLevel_ == 0.0 && sLevel_.value() == 0.0; }

private:
    double sr_ = 48000.0;
    double phase_ = 0.0;
    double subPhase_ = 0.0;
    // Targets
    double tLogF_ = 6.8;
    double tLevel_ = 0.0;
    double tLogCut_ = 11.0;
    double tMorph_ = 0.0, tFm_ = 0.0, tSaw_ = 0.0;
    // Smoothers
    OnePole sLogF_, sLevel_, sLogCut_, sMorph_, sFm_, sSaw_;
    // SVF state
    double ic1_ = 0.0, ic2_ = 0.0;
};

} // namespace cartographer
