#include <cartographer/NoiseTexture.h>

#include <algorithm>
#include <cmath>

namespace cartographer {

double NoiseTexture::Channel::sample(double g) noexcept
{
    // Paul Kellet's economy pink filter on uniform white noise.
    const double w = rng.nextDouble() * 2.0 - 1.0;
    b[0] = 0.99886 * b[0] + w * 0.0555179;
    b[1] = 0.99332 * b[1] + w * 0.0750759;
    b[2] = 0.96900 * b[2] + w * 0.1538520;
    b[3] = 0.86650 * b[3] + w * 0.3104856;
    b[4] = 0.55000 * b[4] + w * 0.5329522;
    b[5] = -0.7616 * b[5] - w * 0.0168980;
    const double pink = (b[0] + b[1] + b[2] + b[3] + b[4] + b[5] + b[6] + w * 0.5362) * 0.11;
    b[6] = w * 0.115926;

    // TPT lowpass (Q = 0.707); g = tan(pi fc / sr).
    const double k = 1.4142135623730951;
    const double a1 = 1.0 / (1.0 + g * (g + k));
    const double a2 = g * a1;
    const double a3 = g * a2;
    const double v3 = pink - ic2;
    const double v1 = a1 * ic1 + a2 * v3;
    const double v2 = ic2 + a2 * ic1 + a3 * v3;
    ic1 = flushDenormal(2.0 * v1 - ic1);
    ic2 = flushDenormal(2.0 * v2 - ic2);

    // DC blocker (~20 Hz).
    const double y = v2 - dcX + 0.997 * dcY;
    dcX = v2;
    dcY = flushDenormal(y);
    return y;
}

void NoiseTexture::prepare(double sampleRate, std::uint64_t seed) noexcept
{
    sr_ = std::max(sampleRate, 8000.0);
    sLevel_.setup(sr_, 0.05);
    sLogCut_.setup(sr_, 0.2);
    sIntensity_.setup(sr_, 0.3);
    reseed(seed);
    snapToParams();
}

void NoiseTexture::reseed(std::uint64_t seed) noexcept
{
    ch_[0] = Channel{};
    ch_[1] = Channel{};
    ch_[0].rng.seed(Rng::mixSeed(seed, 0x4E01ULL));
    ch_[1].rng.seed(Rng::mixSeed(seed, 0x4E02ULL));
}

void NoiseTexture::setParams(const NoiseParams& p) noexcept
{
    tLevel_ = sanitize(p.level, 0.0, 1.0, 0.0);
    const double color = sanitize(p.color, 0.0, 1.0, 0.5);
    tIntensity_ = sanitize(p.intensity, 0.0, 1.0, 0.0);
    // 250 Hz (dark) .. ~8 kHz (bright), opened further by solar intensity.
    tLogCut_ = std::log2(250.0) + 5.0 * color + 1.5 * tIntensity_;
}

void NoiseTexture::snapToParams() noexcept
{
    sLevel_.snap(tLevel_);
    sLogCut_.snap(tLogCut_);
    sIntensity_.snap(tIntensity_);
}

void NoiseTexture::process(float* left, float* right, int n) noexcept
{
    if (tLevel_ == 0.0 && sLevel_.value() == 0.0) return; // settled silence: skip the work
    const double fMax = 0.45 * sr_;
    for (int i = 0; i < n; ++i) {
        const double level = sLevel_.next(tLevel_);
        const double cut = std::min(std::exp2(sLogCut_.next(tLogCut_)), fMax);
        const double inten = sIntensity_.next(tIntensity_);
        const double g = std::tan(kPi * cut / sr_);
        const double gain = level * (0.2 + 0.8 * inten) * 0.8;
        left[i] += static_cast<float>(gain * ch_[0].sample(g));
        right[i] += static_cast<float>(gain * ch_[1].sample(g));
    }
}

} // namespace cartographer
