#include <cartographer/GrainCloud.h>

#include <algorithm>
#include <cmath>

namespace cartographer {

namespace {
constexpr double kMaxCentreLog2 = 2.5;        // belt grains are transposed at most +2.5 octaves, scatter included
constexpr int kMaxTaps = 6;
constexpr std::uint64_t kBeltStream = 0xA57E; // selection of belt grains (tags in use: 77, 1000..1011, 0x4E01/02, 0x6A41, ...)
}

void GrainCloud::prepare(double sampleRate, std::uint64_t seed)
{
    sr_ = std::max(sampleRate, 8000.0);
    std::size_t len = 1;
    while (static_cast<double>(len) < 2.5 * sr_) len <<= 1;
    buf_.assign(len, 0.0f);
    mask_ = static_cast<std::int64_t>(len) - 1;
    levelSm_.setup(sr_, 0.05);
    rng_.seed(Rng::mixSeed(seed, 0x6A41ULL));
    beltRng_.seed(Rng::mixSeed(seed, kBeltStream));
    reset();
}

void GrainCloud::reseed(std::uint64_t seed) noexcept
{
    rng_.seed(Rng::mixSeed(seed, 0x6A41ULL));
    beltRng_.seed(Rng::mixSeed(seed, kBeltStream));
}

void GrainCloud::reset() noexcept
{
    std::fill(buf_.begin(), buf_.end(), 0.0f);
    writeIdx_ = 0;
    for (auto& g : grains_) g = Grain{};
    levelSm_.snap(0.0);
    untilNext_ = 0.0;
    scheduled_ = false;
    maxTaps_ = 1;
    minMargin_ = 1e18;
}

void GrainCloud::setParams(const GrainParams& p) noexcept
{
    params_.density = static_cast<float>(sanitize(p.density, 0.0, 200.0, 0.0));
    params_.sizeMs = static_cast<float>(sanitize(p.sizeMs, 5.0, 500.0, 80.0));
    params_.pitchScatterSemitones = static_cast<float>(sanitize(p.pitchScatterSemitones, 0.0, 24.0, 0.0));
    params_.level = static_cast<float>(sanitize(p.level, 0.0, 1.0, 0.0));
    params_.pitchCentreLog2 = static_cast<float>(sanitize(p.pitchCentreLog2, -kMaxCentreLog2, kMaxCentreLog2, 0.0));
    params_.pitchCentreShare = static_cast<float>(sanitize(p.pitchCentreShare, 0.0, 1.0, 0.0));
}

int GrainCloud::activeGrains() const noexcept
{
    int c = 0;
    for (const auto& g : grains_) c += g.active ? 1 : 0;
    return c;
}

void GrainCloud::scheduleNext() noexcept
{
    const double u = std::max(rng_.nextDouble(), 1e-9);
    untilNext_ = -std::log(u) / static_cast<double>(params_.density) * sr_;
    scheduled_ = true;
}

void GrainCloud::spawn() noexcept
{
    Grain* slot = nullptr;
    for (auto& g : grains_)
        if (!g.active) {
            slot = &g;
            break;
        }
    // Always advance the RNG identically, even when the pool is full, for determinism.
    const double scatter = static_cast<double>(params_.pitchScatterSemitones);
    const double semis = rng_.nextRange(-1.0, 1.0) * scatter;
    const double pan = rng_.nextRange(-0.8, 0.8);
    const double back = rng_.nextRange(0.0, 0.8);
    const double beltDraw = beltRng_.nextDouble();
    if (slot == nullptr) return;
    const int len = std::max(8, static_cast<int>(params_.sizeMs * 0.001 * sr_));
    // Belt grains carry the pitch centre, capped at +2.5 octaves (scatter included) and so that the grain's whole read
    // span (2 * len * inc samples of history) fits in the buffer. All other grains keep their pitch and one tap.
    const bool belt = beltDraw < static_cast<double>(params_.pitchCentreShare);
    double inc = std::exp2(semis / 12.0);
    int taps = 1;
    if (belt) {
        const double capped = std::exp2(std::min(semis / 12.0 + static_cast<double>(params_.pitchCentreLog2), kMaxCentreLog2));
        inc = std::min(capped, (static_cast<double>(mask_) - 16.0) / (2.0 * static_cast<double>(len)));
        taps = std::clamp(static_cast<int>(std::ceil(inc)), 1, kMaxTaps);
    }
    double delay = static_cast<double>(len) * std::max(inc, 1.0) + 4.0 + back * sr_;
    const double maxDelay = static_cast<double>(mask_) - static_cast<double>(len) * inc - 8.0;
    delay = std::min(delay, maxDelay);
    slot->active = true;
    slot->age = 0;
    slot->len = len;
    slot->taps = taps;
    maxTaps_ = std::max(maxTaps_, taps);
    minMargin_ = std::min(minMargin_, delay + static_cast<double>(len) * (1.0 - inc) - 1.0);
    slot->inc = inc;
    slot->pos = static_cast<double>(writeIdx_) - delay;
    double l, r;
    panGains(pan, l, r);
    // Equal loudness at any density: normalise by the expected overlap.
    const double overlap = static_cast<double>(params_.density) * static_cast<double>(params_.sizeMs) * 0.001;
    const double norm = 1.0 / std::sqrt(std::max(1.0, overlap));
    slot->gainL = l * norm;
    slot->gainR = r * norm;
}

double GrainCloud::readLinear(double pos) const noexcept
{
    const double fl = std::floor(pos);
    const double frac = pos - fl;
    const auto i0 = static_cast<std::int64_t>(fl);
    const double s0 = buf_[static_cast<std::size_t>(i0 & mask_)];
    const double s1 = buf_[static_cast<std::size_t>((i0 + 1) & mask_)];
    return s0 + frac * (s1 - s0);
}

void GrainCloud::process(const float* in, float* left, float* right, int n) noexcept
{
    for (int i = 0; i < n; ++i) {
        float x = in[i];
        if (!std::isfinite(x)) x = 0.0f;
        buf_[static_cast<std::size_t>(writeIdx_ & mask_)] = x;

        if (params_.density > 0.0f) {
            if (!scheduled_) scheduleNext();
            untilNext_ -= 1.0;
            if (untilNext_ <= 0.0) {
                spawn();
                scheduleNext();
            }
        } else {
            scheduled_ = false;
        }

        const double level = levelSm_.next(static_cast<double>(params_.level));
        double l = 0.0, r = 0.0;
        for (auto& g : grains_) {
            if (!g.active) continue;
            const double w = 0.5 - 0.5 * std::cos(kTwoPi * (static_cast<double>(g.age) + 0.5) / static_cast<double>(g.len));
            double s;
            if (g.taps > 1) {
                // Belt grain read faster than 1x: average several reads across the step to tame the aliasing.
                double acc = 0.0;
                for (int k = 0; k < g.taps; ++k)
                    acc += readLinear(g.pos + ((static_cast<double>(k) + 0.5) / static_cast<double>(g.taps) - 0.5) * g.inc);
                s = acc / static_cast<double>(g.taps) * w;
            } else {
                s = readLinear(g.pos) * w;
            }
            l += s * g.gainL;
            r += s * g.gainR;
            g.pos += g.inc;
            if (++g.age >= g.len) g.active = false;
        }
        left[i] += static_cast<float>(l * level);
        right[i] += static_cast<float>(r * level);
        ++writeIdx_;
    }
}

} // namespace cartographer
