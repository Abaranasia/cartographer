#pragma once
// Small shared DSP helpers (header-only, allocation-free).
#include <algorithm>
#include <cmath>

namespace cartographer {

inline constexpr double kPi = 3.14159265358979323846;
inline constexpr double kTwoPi = 2.0 * kPi;

// Flushes values small enough to become denormal in feedback paths.
inline float flushDenormal(float x) noexcept { return std::fabs(x) < 1e-20f ? 0.0f : x; }
inline double flushDenormal(double x) noexcept { return std::fabs(x) < 1e-30 ? 0.0 : x; }

// One-pole smoother toward a target. setup(sr, tau): tau <= 0 means no smoothing.
struct OnePole {
    double z = 0.0;
    double a = 1.0;

    void setup(double sampleRate, double tauSeconds) noexcept
    {
        a = tauSeconds <= 0.0 ? 1.0 : 1.0 - std::exp(-1.0 / (tauSeconds * sampleRate));
    }
    void snap(double v) noexcept { z = v; }
    double next(double target) noexcept
    {
        z += a * (target - z);
        if (std::fabs(target - z) < 1e-9) z = target; // settle exactly, avoids denormal tails
        return z;
    }
    double value() const noexcept { return z; }
};

// Equal-power pan, pan in [-1, 1] (non-finite -> centre).
inline void panGains(double pan, double& left, double& right) noexcept
{
    const double p = std::isfinite(pan) ? std::clamp(pan, -1.0, 1.0) : 0.0;
    const double ang = (p + 1.0) * kPi * 0.25;
    left = std::cos(ang);
    right = std::sin(ang);
}

// Sanitises a parameter: non-finite -> fallback, then clamped.
inline double sanitize(double v, double lo, double hi, double fallback) noexcept
{
    if (!std::isfinite(v)) v = fallback;
    return std::clamp(v, lo, hi);
}

} // namespace cartographer
