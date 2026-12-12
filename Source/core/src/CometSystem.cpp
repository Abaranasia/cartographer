#include <cartographer/CometSystem.h>

#include <cartographer/Dsp.h>

#include <algorithm>
#include <cmath>

namespace cartographer {

namespace {
constexpr std::uint64_t kSpawnStream = 0xC0E6;
constexpr std::uint64_t kCometStream = 0xC0E7; // comet n uses kCometStream + n
constexpr double kGapSec = 10.0;               // real seconds between the end of a pass and the next start
constexpr double kHazardPerSec = 1.0 / 30.0;   // rate^2 * this = comets per (time-scaled) second once the gap is over
constexpr double kMinTimeScale = 0.05;         // a pass never stalls completely at Time Scale 0
constexpr double kEdgeRadius = 1.1;            // map radius where a comet enters and leaves the chart
constexpr double kPeriapsisMin = 0.06, kPeriapsisMax = 0.18; // map units
constexpr double kApoapsisMin = 1.4, kApoapsisMax = 2.4;     // beyond the chart edge
constexpr double kPassMinSec = 20.0, kPassMaxSec = 45.0;     // at Time Scale 1
constexpr double kMaxSweepSemitones = 3.0;     // at level 1
constexpr double kMaxCutoffOctaves = 1.5;      // at level 1, at periapsis
constexpr double kFlashTauSec = 1.5;
constexpr double kGrainTauSec = 5.0; // how slowly the grain boost fades after the comet has gone
constexpr double kSnapToZero = 1e-4;  // decaying values below this land exactly on 0
constexpr double kHeadVelocity = 0.7, kHeadT60 = 7.0, kHeadAttackSec = 0.003;
constexpr double kTailAtSec[3] = {0.45, 0.95, 1.6};     // after periapsis, real time
constexpr double kTailVelocity[3] = {0.45, 0.32, 0.22}; // times the level
constexpr double kTailT60 = 3.0, kTailAttackSec = 0.01;
constexpr int kHeadDegrees[4] = {0, 2, 4, 7};

double finiteClamp(double v, double lo, double hi) noexcept { return std::clamp(std::isfinite(v) ? v : 0.0, lo, hi); }
} // namespace

void CometSystem::reseed(std::uint64_t seed) noexcept
{
    seed_ = seed;
    spawnRng_.seed(Rng::mixSeed(seed, kSpawnStream));
    cometCount_ = 0;
    bellCount_ = 0;
    active_ = false;
    gapSec_ = kGapSec;
    edgeAnomaly_ = 0.0;
    meanAnomaly_ = 0.0;
    pan_ = 0.0;
    tail_.fill(PendingBell{});
    orbit_ = CometOrbit{};
    frame_ = CometFrame{};
}

void CometSystem::spawn() noexcept
{
    // Comet n has its own stream, so its identity does not depend on how many hazard draws preceded it.
    Rng rng(Rng::mixSeed(seed_, kCometStream + (static_cast<std::uint64_t>(cometCount_) & 0xFFFF)));
    CometOrbit o;
    o.periapsis = rng.nextRange(kPeriapsisMin, kPeriapsisMax);
    o.apoapsis = rng.nextRange(kApoapsisMin, kApoapsisMax);
    o.eccentricity = (o.apoapsis - o.periapsis) / (o.apoapsis + o.periapsis);
    o.semiMajor = 0.5 * (o.periapsis + o.apoapsis);
    o.omega = rng.nextRange(0.0, kTwoPi);
    o.retrograde = rng.nextDouble() < 0.5;
    o.passSec = rng.nextRange(kPassMinSec, kPassMaxSec);
    o.headDegree = kHeadDegrees[rng.nextInt(4)];
    o.tailCount = 2 + rng.nextInt(2);
    pan_ = rng.nextRange(-0.5, 0.5);
    orbit_ = o;
    // Where the ellipse crosses the edge radius: r = a (1 - e cos E) = kEdgeRadius.
    const double cosEdge = std::clamp((1.0 - kEdgeRadius / o.semiMajor) / o.eccentricity, -1.0, 1.0);
    const double eEdge = std::acos(cosEdge);
    edgeAnomaly_ = eEdge - o.eccentricity * std::sin(eEdge);
    meanAnomaly_ = -edgeAnomaly_;
    ++cometCount_;
    active_ = true;
}

void CometSystem::placeFrame(double level) noexcept
{
    const double sign = orbit_.retrograde ? -1.0 : 1.0;
    const auto st = ellipseState(orbit_.semiMajor, orbit_.eccentricity, sign * meanAnomaly_, orbit_.omega);
    frame_.x = st.x;
    frame_.y = st.y;
    frame_.r = st.r;
    const double p = std::clamp((kEdgeRadius - st.r) / (kEdgeRadius - orbit_.periapsis), 0.0, 1.0);
    frame_.proximity = p;

    // Doppler: v = sin(true anomaly) in [-1, 1] is the normalised radial speed (negative while approaching, whichever
    // way the comet circles), faded in with a smoothstep of the proximity so the sweep starts and ends at exactly 0.
    const double sinE = sign * std::sin(st.eccentricAnomaly);
    const double v = sinE * std::sqrt(1.0 - orbit_.eccentricity * orbit_.eccentricity) / (1.0 - orbit_.eccentricity * st.closeness);
    const double w = p * p * (3.0 - 2.0 * p);
    frame_.freqMul = std::exp2(-kMaxSweepSemitones * level * v * w / 12.0);
    frame_.cutoffOctaves = kMaxCutoffOctaves * level * p * p;
    frame_.grainBoost = std::max(frame_.grainBoost, level * p * p * p * p);
}

void CometSystem::addBell(int degree, double velocity, double pan, double t60, double attack) noexcept
{
    if (!(velocity > 0.0) || frame_.bellCount >= kMaxCometBells) return;
    frame_.bells[static_cast<std::size_t>(frame_.bellCount++)] = CometBell{degree, velocity, pan, t60, attack};
    ++bellCount_;
}

// Periapsis: the flash, the head bell now and the tail bells later, each one scale degree lower than the last.
void CometSystem::crossPeriapsis(double level) noexcept
{
    frame_.periapsis = true;
    frame_.flash = 1.0;
    addBell(orbit_.headDegree, level * kHeadVelocity, pan_, kHeadT60, kHeadAttackSec);
    for (int k = 0; k < orbit_.tailCount; ++k) {
        auto& t = tail_[static_cast<std::size_t>(k)];
        t.pending = true;
        t.timeLeftSec = kTailAtSec[k];
        t.degree = orbit_.headDegree - (k + 1);
        t.velocityScale = kTailVelocity[k];
        t.pan = (k % 2 == 0 ? -0.8 : 0.8) * pan_;
    }
}

const CometFrame& CometSystem::update(double dt, double timeScale, double rate, double level) noexcept
{
    dt = finiteClamp(dt, 0.0, 1.0);
    timeScale = finiteClamp(timeScale, 0.0, 16.0);
    rate = finiteClamp(rate, 0.0, 1.0);
    level = finiteClamp(level, 0.0, 1.0);

    frame_.periapsis = false;
    frame_.bellCount = 0;
    frame_.flash *= std::exp(-dt / kFlashTauSec);
    if (frame_.flash < kSnapToZero) frame_.flash = 0.0;
    frame_.grainBoost *= std::exp(-dt / kGrainTauSec);

    // Tail bells keep their real-time schedule even when the comet itself has already left.
    for (auto& t : tail_) {
        if (!t.pending) continue;
        t.timeLeftSec -= dt;
        if (t.timeLeftSec > 0.0) continue;
        t.pending = false;
        addBell(t.degree, level * t.velocityScale, t.pan, kTailT60, kTailAttackSec);
    }

    if (active_) {
        const double before = meanAnomaly_;
        meanAnomaly_ += 2.0 * edgeAnomaly_ * dt * std::max(timeScale, kMinTimeScale) / orbit_.passSec;
        if (before < 0.0 && meanAnomaly_ >= 0.0) crossPeriapsis(level);
        if (meanAnomaly_ >= edgeAnomaly_) {
            active_ = false;
            gapSec_ = kGapSec;
        }
    } else {
        gapSec_ = std::max(0.0, gapSec_ - dt);
        if (gapSec_ <= 0.0 && rate > 0.0) {
            const double lambda = rate * rate * kHazardPerSec;
            if (spawnRng_.nextDouble() < 1.0 - std::exp(-lambda * dt * timeScale)) spawn();
        }
    }
    frame_.active = active_;
    if (active_) {
        placeFrame(level);
    } else {
        frame_.x = frame_.y = frame_.r = frame_.proximity = 0.0;
        frame_.freqMul = 1.0;
        frame_.cutoffOctaves = 0.0;
    }
    if (frame_.grainBoost < kSnapToZero) frame_.grainBoost = 0.0;
    return frame_;
}

void CometSystem::forceSpawn() noexcept
{
    if (!active_) spawn();
}

} // namespace cartographer
