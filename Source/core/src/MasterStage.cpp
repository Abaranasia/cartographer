#include <cartographer/MasterStage.h>

#include <algorithm>
#include <cmath>

namespace cartographer {

namespace {
constexpr int kCombTuning[8] = {1116, 1188, 1277, 1356, 1422, 1491, 1557, 1617};
constexpr int kAllpassTuning[4] = {556, 441, 341, 225};
constexpr int kStereoSpread = 23;
constexpr float kDamp = 0.3f;
constexpr float kInputGain = 0.015f;
constexpr float kWetGain = 3.0f;
} // namespace

float softLimit(float x) noexcept
{
    if (!std::isfinite(x)) return 0.0f;
    const float a = std::fabs(x);
    constexpr float knee = 0.8f;
    if (a <= knee) return x;
    const float y = std::min(1.0f, knee + (1.0f - knee) * std::tanh((a - knee) / (1.0f - knee)));
    return x < 0.0f ? -y : y;
}

void MasterStage::prepare(double sampleRate)
{
    sr_ = std::max(sampleRate, 8000.0);
    const double scale = sr_ / 44100.0;
    for (int i = 0; i < kCombs; ++i) {
        combL_[i].buf.assign(static_cast<std::size_t>(std::max(8.0, std::round(kCombTuning[i] * scale))), 0.0f);
        combR_[i].buf.assign(static_cast<std::size_t>(std::max(8.0, std::round((kCombTuning[i] + kStereoSpread) * scale))), 0.0f);
    }
    for (int i = 0; i < kAllpasses; ++i) {
        apL_[i].buf.assign(static_cast<std::size_t>(std::max(8.0, std::round(kAllpassTuning[i] * scale))), 0.0f);
        apR_[i].buf.assign(static_cast<std::size_t>(std::max(8.0, std::round((kAllpassTuning[i] + kStereoSpread) * scale))), 0.0f);
    }
    sMix_.setup(sr_, 0.05);
    sSize_.setup(sr_, 0.3);
    sGain_.setup(sr_, 0.03);
    reset();
    snapToParams();
}

void MasterStage::reset() noexcept
{
    for (auto& c : combL_) { std::fill(c.buf.begin(), c.buf.end(), 0.0f); c.idx = 0; c.store = 0.0f; }
    for (auto& c : combR_) { std::fill(c.buf.begin(), c.buf.end(), 0.0f); c.idx = 0; c.store = 0.0f; }
    for (auto& a : apL_) { std::fill(a.buf.begin(), a.buf.end(), 0.0f); a.idx = 0; }
    for (auto& a : apR_) { std::fill(a.buf.begin(), a.buf.end(), 0.0f); a.idx = 0; }
    dcXL_ = dcYL_ = dcXR_ = dcYR_ = 0.0;
}

void MasterStage::setParams(const MasterParams& p) noexcept
{
    tMix_ = sanitize(p.reverbMix, 0.0, 1.0, 0.0);
    tSize_ = sanitize(p.reverbSize, 0.0, 1.0, 0.5);
    tGain_ = sanitize(p.masterGain, 0.0, 8.0, 1.0);
}

void MasterStage::snapToParams() noexcept
{
    sMix_.snap(tMix_);
    sSize_.snap(tSize_);
    sGain_.snap(tGain_);
}

void MasterStage::process(float* left, float* right, int n) noexcept
{
    for (int i = 0; i < n; ++i) {
        float inL = std::isfinite(left[i]) ? std::clamp(left[i], -100.0f, 100.0f) : 0.0f;
        float inR = std::isfinite(right[i]) ? std::clamp(right[i], -100.0f, 100.0f) : 0.0f;
        const float mix = static_cast<float>(sMix_.next(tMix_));
        const float feedback = static_cast<float>(0.7 + 0.28 * sSize_.next(tSize_));
        const float gain = static_cast<float>(sGain_.next(tGain_));

        const float send = (inL + inR) * kInputGain;
        float wetL = 0.0f, wetR = 0.0f;
        for (int c = 0; c < kCombs; ++c) {
            auto& cl = combL_[c];
            const float ol = cl.buf[cl.idx];
            cl.store = flushDenormal(ol * (1.0f - kDamp) + cl.store * kDamp);
            cl.buf[cl.idx] = flushDenormal(send + cl.store * feedback);
            if (++cl.idx >= cl.buf.size()) cl.idx = 0;
            wetL += ol;

            auto& cr = combR_[c];
            const float orr = cr.buf[cr.idx];
            cr.store = flushDenormal(orr * (1.0f - kDamp) + cr.store * kDamp);
            cr.buf[cr.idx] = flushDenormal(send + cr.store * feedback);
            if (++cr.idx >= cr.buf.size()) cr.idx = 0;
            wetR += orr;
        }
        for (int a = 0; a < kAllpasses; ++a) {
            auto& al = apL_[a];
            const float bl = al.buf[al.idx];
            const float yl = -wetL + bl;
            al.buf[al.idx] = flushDenormal(wetL + bl * 0.5f);
            if (++al.idx >= al.buf.size()) al.idx = 0;
            wetL = yl;

            auto& ar = apR_[a];
            const float br = ar.buf[ar.idx];
            const float yr = -wetR + br;
            ar.buf[ar.idx] = flushDenormal(wetR + br * 0.5f);
            if (++ar.idx >= ar.buf.size()) ar.idx = 0;
            wetR = yr;
        }
        const float dry = 1.0f - 0.4f * mix;
        float outL = (inL * dry + wetL * kWetGain * mix) * gain;
        float outR = (inR * dry + wetR * kWetGain * mix) * gain;

        // DC blocker (~3.5 Hz) then the limiter.
        const double yL = outL - dcXL_ + 0.9995 * dcYL_;
        dcXL_ = outL;
        dcYL_ = flushDenormal(yL);
        const double yR = outR - dcXR_ + 0.9995 * dcYR_;
        dcXR_ = outR;
        dcYR_ = flushDenormal(yR);
        left[i] = softLimit(static_cast<float>(yL));
        right[i] = softLimit(static_cast<float>(yR));
    }
}

} // namespace cartographer
