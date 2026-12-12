#include <cartographer/DroneVoice.h>

#include <algorithm>
#include <cmath>

namespace cartographer {

namespace {
constexpr double kHarmAmp[4] = {0.35, 0.25, 0.18, 0.12}; // partials 2..5 at morph = 1
constexpr double kSubAmp = 0.35;
constexpr double kOutGain = 0.3;

double polyBlep(double t, double dt) noexcept
{
    if (t < dt) {
        const double x = t / dt;
        return x + x - x * x - 1.0;
    }
    if (t > 1.0 - dt) {
        const double x = (t - 1.0) / dt;
        return x * x + x + x + 1.0;
    }
    return 0.0;
}
} // namespace

void DroneVoice::prepare(double sampleRate) noexcept
{
    sr_ = std::max(sampleRate, 8000.0);
    sLogF_.setup(sr_, 0.08);
    sLevel_.setup(sr_, 0.02);
    sLogCut_.setup(sr_, 0.15);
    sMorph_.setup(sr_, 0.1);
    sFm_.setup(sr_, 0.1);
    sSaw_.setup(sr_, 0.05);
    reset();
    snapToParams();
}

void DroneVoice::reset() noexcept
{
    phase_ = subPhase_ = 0.0;
    ic1_ = ic2_ = 0.0;
}

void DroneVoice::setParams(const DroneParams& p) noexcept
{
    const double fMax = 0.45 * sr_;
    if (std::isfinite(p.freqHz)) tLogF_ = std::log2(std::clamp(p.freqHz, 8.0, fMax));
    tLevel_ = sanitize(p.level, 0.0, 1.0, 0.0);
    tLogCut_ = std::log2(sanitize(p.cutoffHz, 20.0, fMax, 2000.0));
    tMorph_ = sanitize(p.morph, 0.0, 1.0, 0.0);
    tFm_ = sanitize(p.fmDepth, 0.0, 1.0, 0.0);
    tSaw_ = sanitize(p.sawBlend, 0.0, 1.0, 0.0);
}

void DroneVoice::snapToParams() noexcept
{
    sLogF_.snap(tLogF_);
    sLevel_.snap(tLevel_);
    sLogCut_.snap(tLogCut_);
    sMorph_.snap(tMorph_);
    sFm_.snap(tFm_);
    sSaw_.snap(tSaw_);
}

void DroneVoice::process(float* out, int n) noexcept
{
    const double fMax = 0.45 * sr_;
    const double fadeBand = 0.05 * sr_;
    for (int i = 0; i < n; ++i) {
        const double f = std::exp2(sLogF_.next(tLogF_));
        const double level = sLevel_.next(tLevel_);
        const double cutoff = std::exp2(sLogCut_.next(tLogCut_));
        const double morph = sMorph_.next(tMorph_);
        const double fm = sFm_.next(tFm_);
        const double sb = sSaw_.next(tSaw_);

        const double inc = f / sr_;
        phase_ += inc;
        if (phase_ >= 1.0) phase_ -= 1.0;
        subPhase_ += 0.5 * inc;
        if (subPhase_ >= 1.0) subPhase_ -= 1.0;

        const double th = kTwoPi * phase_;
        const double core = std::sin(th + 2.0 * fm * std::sin(th));
        const double saw = 2.0 * phase_ - 1.0 - polyBlep(phase_, inc);
        double s = (1.0 - sb) * core + sb * 0.6 * saw;
        if (morph > 0.0) {
            for (int k = 2; k <= 5; ++k) {
                const double fade = std::clamp((fMax - k * f) / fadeBand, 0.0, 1.0);
                if (fade > 0.0) s += morph * kHarmAmp[k - 2] * fade * std::sin(k * th);
            }
        }
        s += kSubAmp * std::sin(kTwoPi * subPhase_);

        // TPT state-variable lowpass (Q = 0.707).
        const double g = std::tan(kPi * std::min(cutoff, fMax) / sr_);
        const double k = 1.4142135623730951;
        const double a1 = 1.0 / (1.0 + g * (g + k));
        const double a2 = g * a1;
        const double a3 = g * a2;
        const double v3 = s - ic2_;
        const double v1 = a1 * ic1_ + a2 * v3;
        const double v2 = ic2_ + a2 * ic1_ + a3 * v3;
        ic1_ = flushDenormal(2.0 * v1 - ic1_);
        ic2_ = flushDenormal(2.0 * v2 - ic2_);

        out[i] += static_cast<float>(kOutGain * level * v2);
    }
}

} // namespace cartographer
