#include <cartographer/GrainCloud.h>

#include <cartographer/Kepler.h>
#include <cartographer/Scales.h>

#include <algorithm>
#include <cmath>

namespace cartographer {

namespace {
constexpr double kMaxBeltLog2 = 2.5;          // belt grains are transposed at most +2.5 octaves, detune included
constexpr int kMaxTaps = 6;
constexpr double kBufferSeconds = 4.25;       // history held: a 600 ms belt grain at the +2.5 octave cap needs about 4.19 s
constexpr double kRingMinRadius = 0.1, kRingMaxRadius = 0.55, kRingMaxWidth = 0.2; // the map limits of the ring
constexpr double kBeltMinMs = 40.0, kBeltMaxMs = 600.0;
constexpr double kDetuneLog2 = 0.5 / 12.0;    // largest detune around a scale step (half a semitone)
constexpr double kPanReach = 0.7;             // ring x that pans fully to one side
constexpr std::uint64_t kBeltStream = 0xA57E; // selection of belt grains (tags in use: 77, 1000..1011, 0x4E01/02, 0x6A41, ...)
}

void GrainCloud::prepare(double sampleRate, std::uint64_t seed)
{
    sr_ = std::max(sampleRate, 8000.0);
    std::size_t len = 1;
    while (static_cast<double>(len) < kBufferSeconds * sr_) len <<= 1;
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
    attempts_ = 0;
    lastSpawn_ = GrainSpawn{};
}

void beltEdgesLog2(double radius, double width, double& hi, double& lo) noexcept
{
    const double r = sanitize(radius, kRingMinRadius, kRingMaxRadius, 0.3);
    const double w = sanitize(width, 0.0, kRingMaxWidth, 0.0);
    hi = orbitToLog2Ratio(std::clamp(r - w, kRingMinRadius, kRingMaxRadius));
    lo = orbitToLog2Ratio(std::clamp(r + w, kRingMinRadius, kRingMaxRadius));
}

void GrainCloud::setParams(const GrainParams& p) noexcept
{
    params_.density = static_cast<float>(sanitize(p.density, 0.0, kMaxGrainDensity, 0.0));
    params_.sizeMs = static_cast<float>(sanitize(p.sizeMs, 5.0, 500.0, 80.0));
    params_.pitchScatterSemitones = static_cast<float>(sanitize(p.pitchScatterSemitones, 0.0, 24.0, 0.0));
    params_.level = static_cast<float>(sanitize(p.level, 0.0, 1.0, 0.0));
    auto& b = params_.belt;
    b.share = static_cast<float>(sanitize(p.belt.share, 0.0, 1.0, 0.0));
    b.radius = static_cast<float>(sanitize(p.belt.radius, kRingMinRadius, kRingMaxRadius, 0.3));
    b.width = static_cast<float>(sanitize(p.belt.width, 0.0, kRingMaxWidth, 0.0));
    b.sizeMs = static_cast<float>(sanitize(p.belt.sizeMs, kBeltMinMs, kBeltMaxMs, 200.0));
    b.snap = static_cast<float>(sanitize(p.belt.snap, 0.0, 1.0, 0.0));
    for (std::size_t k = 0; k < b.snappedLog2.size(); ++k)
        b.snappedLog2[k] = static_cast<float>(sanitize(p.belt.snappedLog2[k], -kMaxBeltLog2 - 2.0, kMaxBeltLog2 + 2.0, 0.0));
}

// pan = cos(theta) * reach, reach = r0 + (1 - r0) * sqrt(width / kRingMaxWidth), r0 = radius / kPanReach. r0 uses the grain's own
// radius (as before, so Width 0 is bit-identical to the old rule); the width term uses the ring's Width itself, not the grain's
// offset from the ring, so the spread is not counted twice. Written as r*c/reach + (1 - r0)*s*c so that s = 0 adds exactly 0.
void GrainCloud::panBeltGrain(Grain& g, double width) noexcept
{
    const double c = std::cos(kTwoPi * g.angle);
    const double s = std::sqrt(std::clamp(width / kRingMaxWidth, 0.0, 1.0));
    double l, r;
    panGains(std::clamp(g.radius * c / kPanReach + (1.0 - g.radius / kPanReach) * s * c, -1.0, 1.0), l, r);
    g.gainL = l * g.norm;
    g.gainR = r * g.norm;
}

void GrainCloud::control(double scaledDt) noexcept
{
    const double dt = sanitize(scaledDt, 0.0, 1e3, 0.0);
    const double w = static_cast<double>(params_.belt.width); // sanitised in setParams, read only for live belt grains
    for (auto& g : grains_) {
        if (!g.active || !g.belt) continue;
        g.angle += g.turnsPerSec * dt;
        g.angle -= std::floor(g.angle);
        panBeltGrain(g, w);
    }
}

void GrainCloud::snapshot(BeltSlot (&out)[kMaxGrains]) const noexcept
{
    for (int i = 0; i < kMaxGrains; ++i) {
        const auto& g = grains_[i];
        const bool live = g.active && g.belt;
        out[i] = live ? BeltSlot{true, static_cast<float>(g.age) / static_cast<float>(g.len), static_cast<float>(g.angle),
                                 static_cast<float>(g.radius)}
                      : BeltSlot{};
    }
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
    // Always advance both streams identically, even when the pool is full, for determinism: the main stream draws 3
    // values, the belt stream 2 (selection, ring start angle).
    const std::int64_t attempt = attempts_++;
    const double scatter = static_cast<double>(params_.pitchScatterSemitones);
    const double u = rng_.nextRange(-1.0, 1.0);
    const double semis = u * scatter;
    const double pan = rng_.nextRange(-0.8, 0.8);
    const double back = rng_.nextRange(0.0, 0.8);
    const double beltDraw = beltRng_.nextDouble();
    const double angleDraw = beltRng_.nextDouble();
    if (slot == nullptr) return;
    const auto& bp = params_.belt;
    const double W0 = static_cast<double>(bp.width);
    const double share = static_cast<double>(bp.share);
    const bool belt = beltDraw < share;
    const double solarSec = static_cast<double>(params_.sizeMs) * 0.001;
    const double beltSec = static_cast<double>(bp.sizeMs) * 0.001;
    const double density = static_cast<double>(params_.density);
    // Equal loudness at any density: normalise by the expected overlap. Share 0 keeps the legacy expression.
    const double overlap = share > 0.0 ? density * (1.0 - share) * solarSec + density * share * beltSec
                                       : density * static_cast<double>(params_.sizeMs) * 0.001;
    const double norm = 1.0 / std::sqrt(std::max(1.0, overlap));

    const int len = std::max(8, static_cast<int>((belt ? beltSec : solarSec) * sr_));
    double inc = std::exp2(semis / 12.0);
    double log2 = semis / 12.0, radius = 0.0;
    int taps = 1;
    if (belt) {
        // The grain's own ring radius sets its pitch through the planet mapping; Snap picks the nearest scale step from
        // the table plus a bounded detune. The pitch is capped at +2.5 octaves.
        const double R = static_cast<double>(bp.radius), W = static_cast<double>(bp.width), snap = static_cast<double>(bp.snap);
        radius = std::clamp(R + u * W, kRingMinRadius, kRingMaxRadius);
        double hi, lo;
        beltEdgesLog2(R, W, hi, lo);
        const double span = hi - lo, freeLog2 = orbitToLog2Ratio(radius);
        const int k = span > 0.0 ? std::clamp(static_cast<int>(std::lround((kBeltTableSize - 1) * (hi - freeLog2) / span)), 0, kBeltTableSize - 1) : 0;
        const double detune = std::min(kDetuneLog2, 0.5 * span);
        log2 = std::min((1.0 - snap) * freeLog2 + snap * (static_cast<double>(bp.snappedLog2[static_cast<std::size_t>(k)]) - u * detune), kMaxBeltLog2);
        inc = std::min(std::exp2(log2), (static_cast<double>(mask_) - 16.0) / static_cast<double>(len)); // safety only
        taps = std::clamp(static_cast<int>(std::ceil(inc)), 1, kMaxTaps);
    }
    double delay = static_cast<double>(len) * std::max(inc, 1.0) + 4.0 + back * sr_;
    // A belt grain at inc >= 1 only closes in on the write head, so it needs history for its start delay; below 1 it also
    // falls behind by len * (1 - inc). Other grains keep the conservative bound.
    const double maxDelay = belt ? static_cast<double>(mask_) - 8.0 - static_cast<double>(len) * std::max(0.0, 1.0 - inc)
                                 : static_cast<double>(mask_) - static_cast<double>(len) * inc - 8.0;
    delay = std::min(delay, maxDelay);
    slot->active = true;
    slot->belt = belt;
    slot->age = 0;
    slot->len = len;
    slot->taps = taps;
    maxTaps_ = std::max(maxTaps_, taps);
    minMargin_ = std::min(minMargin_, delay + static_cast<double>(len) * (1.0 - inc) - 1.0);
    slot->inc = inc;
    slot->pos = static_cast<double>(writeIdx_) - delay;
    slot->norm = norm;
    if (belt) {
        slot->radius = radius;
        slot->angle = angleDraw;
        slot->turnsPerSec = meanMotionTurnsPerSec(radius);
        panBeltGrain(*slot, W0);
    } else {
        double l, r;
        panGains(pan, l, r);
        slot->gainL = l * norm;
        slot->gainR = r * norm;
    }
    lastSpawn_ = GrainSpawn{attempt, belt, u, radius, log2, inc, angleDraw, overlap, len};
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
