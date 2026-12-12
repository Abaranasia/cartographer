#include <cartographer/GrainCloud.h>

#include <algorithm>
#include <cmath>

namespace cartographer {

void GrainCloud::prepare(double sampleRate, std::uint64_t seed)
{
    sr_ = std::max(sampleRate, 8000.0);
    std::size_t len = 1;
    while (static_cast<double>(len) < 2.5 * sr_) len <<= 1;
    buf_.assign(len, 0.0f);
    mask_ = static_cast<std::int64_t>(len) - 1;
    levelSm_.setup(sr_, 0.05);
    rng_.seed(Rng::mixSeed(seed, 0x6A41ULL));
    reset();
}

void GrainCloud::reseed(std::uint64_t seed) noexcept { rng_.seed(Rng::mixSeed(seed, 0x6A41ULL)); }

void GrainCloud::reset() noexcept
{
    std::fill(buf_.begin(), buf_.end(), 0.0f);
    writeIdx_ = 0;
    for (auto& g : grains_) g = Grain{};
    levelSm_.snap(0.0);
    untilNext_ = 0.0;
    scheduled_ = false;
}

void GrainCloud::setParams(const GrainParams& p) noexcept
{
    params_.density = static_cast<float>(sanitize(p.density, 0.0, 200.0, 0.0));
    params_.sizeMs = static_cast<float>(sanitize(p.sizeMs, 5.0, 500.0, 80.0));
    params_.pitchScatterSemitones = static_cast<float>(sanitize(p.pitchScatterSemitones, 0.0, 24.0, 0.0));
    params_.level = static_cast<float>(sanitize(p.level, 0.0, 1.0, 0.0));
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
    if (slot == nullptr) return;
    const int len = std::max(8, static_cast<int>(params_.sizeMs * 0.001 * sr_));
    const double inc = std::exp2(semis / 12.0);
    double delay = static_cast<double>(len) * std::max(inc, 1.0) + 4.0 + back * sr_;
    const double maxDelay = static_cast<double>(mask_) - static_cast<double>(len) * inc - 8.0;
    delay = std::min(delay, maxDelay);
    slot->active = true;
    slot->age = 0;
    slot->len = len;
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
            const double fl = std::floor(g.pos);
            const double frac = g.pos - fl;
            const auto i0 = static_cast<std::int64_t>(fl);
            const double s0 = buf_[static_cast<std::size_t>(i0 & mask_)];
            const double s1 = buf_[static_cast<std::size_t>((i0 + 1) & mask_)];
            const double s = (s0 + frac * (s1 - s0)) * w;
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
