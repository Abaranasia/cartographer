#include <cartographer/Scales.h>

#include <algorithm>
#include <cmath>

namespace cartographer {

namespace {
const ScaleTable kTables[kNumModes] = {
    {"Lydian", 7, {1.0, 9.0 / 8.0, 5.0 / 4.0, 45.0 / 32.0, 3.0 / 2.0, 27.0 / 16.0, 15.0 / 8.0, 0.0}},
    {"Dorian", 7, {1.0, 9.0 / 8.0, 6.0 / 5.0, 4.0 / 3.0, 3.0 / 2.0, 27.0 / 16.0, 16.0 / 9.0, 0.0}},
    {"Phrygian", 7, {1.0, 16.0 / 15.0, 6.0 / 5.0, 4.0 / 3.0, 3.0 / 2.0, 8.0 / 5.0, 9.0 / 5.0, 0.0}},
    {"Whole Tone", 6, {1.0, 9.0 / 8.0, 5.0 / 4.0, 45.0 / 32.0, 25.0 / 16.0, 225.0 / 128.0, 0.0, 0.0}},
    {"Spectral", 8, {1.0, 9.0 / 8.0, 5.0 / 4.0, 11.0 / 8.0, 3.0 / 2.0, 13.0 / 8.0, 7.0 / 4.0, 15.0 / 8.0}},
    {"Mixolydian", 7, {1.0, 9.0 / 8.0, 5.0 / 4.0, 4.0 / 3.0, 3.0 / 2.0, 27.0 / 16.0, 16.0 / 9.0, 0.0}},
    {"Aeolian", 7, {1.0, 9.0 / 8.0, 6.0 / 5.0, 4.0 / 3.0, 3.0 / 2.0, 8.0 / 5.0, 9.0 / 5.0, 0.0}},
};

double smoothstep(double t) noexcept
{
    t = std::clamp(t, 0.0, 1.0);
    return t * t * (3.0 - 2.0 * t);
}
} // namespace

const ScaleTable& scaleTable(int mode) noexcept { return kTables[std::clamp(mode, 0, kNumModes - 1)]; }

const char* modeName(int mode) noexcept { return scaleTable(mode).name; }

double orbitToLog2Ratio(double a) noexcept
{
    const double r = std::max(a, 1e-3);
    return 1.5 * std::log2(kReferenceOrbitRadius / r);
}

double snapLog2(double log2Ratio, int mode, double amount) noexcept
{
    if (!std::isfinite(log2Ratio)) return 0.0;
    amount = std::clamp(std::isfinite(amount) ? amount : 0.0, 0.0, 1.0);
    if (amount <= 0.0) return log2Ratio;
    const auto& t = scaleTable(mode);
    const double base = std::floor(log2Ratio);
    const double frac = log2Ratio - base;
    double best = 1.0; // the octave above the root
    double bestDist = std::fabs(frac - 1.0);
    for (int i = 0; i < t.count; ++i) {
        const double c = std::log2(t.ratio[i]);
        const double d = std::fabs(frac - c);
        if (d < bestDist) {
            bestDist = d;
            best = c;
        }
    }
    const double snapped = base + best;
    return log2Ratio + amount * (snapped - log2Ratio);
}

double degreeRatio(int mode, int index) noexcept
{
    const auto& t = scaleTable(mode);
    int oct = index / t.count;
    int rem = index % t.count;
    if (rem < 0) {
        rem += t.count;
        --oct;
    }
    return std::ldexp(t.ratio[rem], oct);
}

void ModeCrossfader::reset(int mode) noexcept
{
    from_ = to_ = std::clamp(mode, 0, kNumModes - 1);
    mix_ = 0.0;
    active_ = false;
}

void ModeCrossfader::setTarget(int mode, double seconds) noexcept
{
    mode = std::clamp(mode, 0, kNumModes - 1);
    if (active_) {
        if (mode == to_) return;
        from_ = mix_ >= 0.5 ? to_ : from_;
    } else if (mode == from_) {
        return;
    }
    to_ = mode;
    mix_ = 0.0;
    if (!(seconds > 0.0)) {
        from_ = to_;
        active_ = false;
        return;
    }
    duration_ = seconds;
    active_ = true;
    if (from_ == to_) active_ = false;
}

void ModeCrossfader::advance(double dt) noexcept
{
    if (!active_) return;
    mix_ += dt / duration_;
    if (mix_ >= 1.0) {
        from_ = to_;
        mix_ = 0.0;
        active_ = false;
    }
}

double ModeCrossfader::map(double log2Ratio, double snapAmount) const noexcept
{
    const double a = snapLog2(log2Ratio, from_, snapAmount);
    if (!active_) return a;
    const double b = snapLog2(log2Ratio, to_, snapAmount);
    return a + smoothstep(mix_) * (b - a);
}

} // namespace cartographer
