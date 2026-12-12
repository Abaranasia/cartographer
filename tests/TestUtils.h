#pragma once
// Helpers for the core tests. Test code only: allocation is fine here.
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

namespace testutil {

inline constexpr double kPi = 3.14159265358979323846;
inline constexpr double kTwoPi = 2.0 * kPi;

inline bool allFinite(const std::vector<float>& v)
{
    return std::all_of(v.begin(), v.end(), [](float x) { return std::isfinite(x); });
}

inline float peak(const std::vector<float>& v, std::size_t from = 0)
{
    float m = 0.0f;
    for (std::size_t i = from; i < v.size(); ++i) m = std::max(m, std::fabs(v[i]));
    return m;
}

inline double rms(const std::vector<float>& v, std::size_t from = 0, std::size_t to = static_cast<std::size_t>(-1))
{
    to = std::min(to, v.size());
    if (to <= from) return 0.0;
    double acc = 0.0;
    for (std::size_t i = from; i < to; ++i) acc += static_cast<double>(v[i]) * v[i];
    return std::sqrt(acc / static_cast<double>(to - from));
}

// Largest absolute sample-to-sample step (click detector).
inline float maxStep(const std::vector<float>& v, std::size_t from = 0)
{
    float m = 0.0f;
    for (std::size_t i = from + 1; i < v.size(); ++i) m = std::max(m, std::fabs(v[i] - v[i - 1]));
    return m;
}

// Frequency from positive-going zero crossings with linear interpolation.
inline double estimateFrequencyHz(const std::vector<float>& v, double sampleRate, std::size_t from = 0)
{
    double first = 0.0, last = 0.0;
    int crossings = 0;
    for (std::size_t i = from + 1; i < v.size(); ++i) {
        if (v[i - 1] < 0.0f && v[i] >= 0.0f) {
            const double t = static_cast<double>(i - 1)
                             + static_cast<double>(-v[i - 1]) / static_cast<double>(v[i] - v[i - 1]);
            if (crossings++ == 0) first = t;
            last = t;
        }
    }
    return crossings < 2 ? 0.0 : (crossings - 1) * sampleRate / (last - first);
}

// Energy of a signal at one frequency (single-bin DFT magnitude, normalised by length).
inline double binMagnitude(const std::vector<float>& v, double sampleRate, double hz, std::size_t from = 0)
{
    double re = 0.0, im = 0.0;
    for (std::size_t i = from; i < v.size(); ++i) {
        const double ph = kTwoPi * hz * static_cast<double>(i) / sampleRate;
        re += v[i] * std::cos(ph);
        im += v[i] * std::sin(ph);
    }
    return std::sqrt(re * re + im * im) / static_cast<double>(v.size() - from);
}

} // namespace testutil
