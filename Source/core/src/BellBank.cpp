#include <cartographer/BellBank.h>

#include <algorithm>
#include <cmath>

namespace cartographer {

namespace {
constexpr double kRatio[kBellPartials] = {1.0, 2.76, 5.40, 8.93, 13.34, 18.64};
constexpr double kAmp[kBellPartials] = {1.0, 0.7, 0.5, 0.35, 0.25, 0.18};
constexpr double kOutGain = 0.15;
constexpr double kKillAmp = 1e-5;
} // namespace

void BellBank::prepare(double sampleRate) noexcept
{
    sr_ = std::max(sampleRate, 8000.0);
    reset();
}

void BellBank::reset() noexcept
{
    for (auto& v : voices_) v = Voice{};
    counter_ = 0;
}

void BellBank::trigger(double freqHz, double velocity, double pan, double decaySec, double attackSec) noexcept
{
    if (!std::isfinite(freqHz) || freqHz <= 0.0) return;
    const double f0 = std::clamp(freqHz, 20.0, 0.44 * sr_);
    const double vel = sanitize(velocity, 0.0, 1.0, 0.0);
    const double t60 = sanitize(decaySec, 0.05, 60.0, 6.0);
    const double att = sanitize(attackSec, 0.0005, 20.0, 0.002);

    Voice* slot = nullptr;
    for (auto& v : voices_)
        if (!v.active) {
            slot = &v;
            break;
        }
    if (slot == nullptr) {
        slot = &voices_[0];
        for (auto& v : voices_)
            if (v.age < slot->age) slot = &v;
    }
    Voice& v = *slot;
    v = Voice{};
    v.active = true;
    v.age = ++counter_;
    double l, r;
    panGains(pan, l, r);
    v.gainL = l * vel * kOutGain;
    v.gainR = r * vel * kOutGain;
    v.env = 0.0;
    v.envInc = 1.0 / (att * sr_);
    for (int k = 0; k < kBellPartials; ++k) {
        const double f = f0 * kRatio[k];
        if (f >= 0.45 * sr_) continue; // amp stays 0: above Nyquist guard
        v.inc[k] = f / sr_;
        v.amp[k] = kAmp[k];
        const double t60k = t60 / (1.0 + 0.8 * k);
        v.decay[k] = std::exp(-6.907755278982137 / (t60k * sr_));
    }
}

void BellBank::process(float* left, float* right, int n) noexcept
{
    for (auto& v : voices_) {
        if (!v.active) continue;
        for (int i = 0; i < n; ++i) {
            double s = 0.0;
            for (int k = 0; k < kBellPartials; ++k) {
                if (v.amp[k] <= 0.0) continue;
                s += v.amp[k] * std::sin(kTwoPi * v.phase[k]);
                v.phase[k] += v.inc[k];
                if (v.phase[k] >= 1.0) v.phase[k] -= 1.0;
                v.amp[k] *= v.decay[k];
            }
            v.env = std::min(1.0, v.env + v.envInc);
            s *= v.env;
            left[i] += static_cast<float>(s * v.gainL);
            right[i] += static_cast<float>(s * v.gainR);
            if (v.amp[0] < kKillAmp) {
                v.active = false;
                break;
            }
        }
    }
}

int BellBank::activeVoices() const noexcept
{
    int c = 0;
    for (const auto& v : voices_) c += v.active ? 1 : 0;
    return c;
}

} // namespace cartographer
