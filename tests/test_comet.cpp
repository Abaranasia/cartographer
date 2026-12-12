// Comets: the seeded comet model (CometSystem) on its own, then its integration into the engine.
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cartographer/CometSystem.h>
#include <cartographer/Engine.h>

#include "TestUtils.h"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include <tuple>
#include <vector>

using namespace cartographer;
using Catch::Approx;

namespace {
constexpr double kChunkSec = 32.0 / 48000.0; // one engine control chunk at 48 kHz

// True when the frame is exactly the identity: no comet, no bell, no sweep, no grain boost.
bool exactlyNeutral(const CometFrame& f)
{
    return !f.active && !f.periapsis && f.x == 0.0 && f.y == 0.0 && f.r == 0.0 && f.proximity == 0.0 && f.freqMul == 1.0
        && f.cutoffOctaves == 0.0 && f.grainBoost == 0.0 && f.flash == 0.0 && f.bellCount == 0;
}
} // namespace

TEST_CASE("CometSystem: rate 0 never spawns and every frame is exactly neutral", "[comet]")
{
    for (const std::uint64_t seed : {1ULL, 7ULL, 123456ULL}) {
        CometSystem c(seed);
        for (const double level : {0.6, 1.0}) {
            for (int i = 0; i < 300 * 1500; ++i) { // 300 s
                const auto& f = c.update(kChunkSec, 16.0, 0.0, level);
                REQUIRE(exactlyNeutral(f));
            }
        }
        CHECK(c.cometCount() == 0);
        CHECK(c.bellCount() == 0);
    }
}

namespace {
struct Pass {
    double start = 0.0; // simulated real seconds when the comet became active
    double end = 0.0;   // ... and when it left
    CometOrbit orbit;
};

bool sameOrbit(const CometOrbit& a, const CometOrbit& b)
{
    return a.periapsis == b.periapsis && a.apoapsis == b.apoapsis && a.eccentricity == b.eccentricity && a.semiMajor == b.semiMajor
        && a.omega == b.omega && a.retrograde == b.retrograde && a.passSec == b.passSec && a.headDegree == b.headDegree
        && a.tailCount == b.tailCount;
}

// Runs the system for `seconds` and lists every completed pass. Also checks that never two comets are active at once.
std::vector<Pass> runPasses(CometSystem& c, double seconds, double timeScale, double rate, double level = 0.6)
{
    std::vector<Pass> passes;
    bool wasActive = false;
    double t = 0.0;
    const auto chunks = static_cast<long>(seconds / kChunkSec);
    for (long i = 0; i < chunks; ++i) {
        t += kChunkSec;
        const auto& f = c.update(kChunkSec, timeScale, rate, level);
        if (f.active && !wasActive) {
            Pass p;
            p.start = t;
            p.orbit = c.orbit();
            passes.push_back(p);
        }
        if (!f.active && wasActive) passes.back().end = t;
        const int finished = static_cast<int>(passes.size()) - (f.active ? 1 : 0);
        REQUIRE(c.cometCount() == static_cast<int>(passes.size())); // one count per started comet
        REQUIRE(finished >= 0);
        wasActive = f.active;
    }
    if (wasActive) passes.pop_back(); // unfinished at the end of the run
    return passes;
}
} // namespace

TEST_CASE("CometSystem: first comet waits for the 10 s gap and passes never overlap or crowd", "[comet]")
{
    for (const std::uint64_t seed : {1ULL, 2ULL, 3ULL, 4ULL}) {
        CometSystem c(seed);
        const auto passes = runPasses(c, 900.0, 4.0, 1.0);
        REQUIRE(passes.size() >= 3);
        CHECK(passes.front().start >= 10.0 - kChunkSec);
        for (std::size_t i = 1; i < passes.size(); ++i) {
            CHECK(passes[i].start >= passes[i - 1].end);
            CHECK(passes[i].start - passes[i - 1].end >= 10.0 - kChunkSec);
        }
    }
}

TEST_CASE("CometSystem: a higher rate brings comets sooner on average", "[comet]")
{
    int low = 0, high = 0;
    for (std::uint64_t seed = 1; seed <= 6; ++seed) {
        CometSystem a(seed), b(seed);
        low += static_cast<int>(runPasses(a, 600.0, 4.0, 0.4).size());
        high += static_cast<int>(runPasses(b, 600.0, 4.0, 1.0).size());
    }
    CHECK(low > 0);
    CHECK(high > low);
}

TEST_CASE("CometSystem: the same seed repeats the schedule, another seed differs", "[comet]")
{
    CometSystem a(42), b(42), other(43);
    const auto pa = runPasses(a, 600.0, 4.0, 1.0);
    const auto pb = runPasses(b, 600.0, 4.0, 1.0);
    const auto po = runPasses(other, 600.0, 4.0, 1.0);
    REQUIRE(pa.size() >= 2);
    REQUIRE(pa.size() == pb.size());
    for (std::size_t i = 0; i < pa.size(); ++i) {
        CHECK(pa[i].start == pb[i].start);
        CHECK(pa[i].end == pb[i].end);
        CHECK(sameOrbit(pa[i].orbit, pb[i].orbit));
    }
    REQUIRE(!po.empty());
    CHECK((po.front().start != pa.front().start || !sameOrbit(po.front().orbit, pa.front().orbit)));
}

TEST_CASE("CometSystem: reset() restarts the very same schedule", "[comet]")
{
    CometSystem c(9);
    const auto first = runPasses(c, 600.0, 4.0, 1.0);
    REQUIRE(first.size() >= 2);
    c.reset();
    CHECK(c.cometCount() == 0);
    const auto again = runPasses(c, 600.0, 4.0, 1.0);
    REQUIRE(again.size() == first.size());
    for (std::size_t i = 0; i < first.size(); ++i) {
        CHECK(first[i].start == again[i].start);
        CHECK(sameOrbit(first[i].orbit, again[i].orbit));
    }
}

TEST_CASE("CometSystem: comet n keeps its orbit however the spawn times fall", "[comet]")
{
    CometSystem fast(5), slow(5);
    const auto pf = runPasses(fast, 1500.0, 4.0, 1.0);
    const auto ps = runPasses(slow, 1500.0, 4.0, 0.5);
    REQUIRE(pf.size() >= 3);
    REQUIRE(ps.size() >= 3);
    bool timesDiffer = false;
    for (std::size_t n = 0; n < 3; ++n) {
        CHECK(sameOrbit(pf[n].orbit, ps[n].orbit));
        timesDiffer = timesDiffer || pf[n].start != ps[n].start;
    }
    CHECK(timesDiffer); // the rates really produced different schedules
}

TEST_CASE("CometSystem: forceSpawn starts a comet at once, even at rate 0, and never a second one", "[comet]")
{
    CometSystem c(3);
    c.forceSpawn();
    CHECK(c.cometCount() == 1);
    CHECK(c.update(kChunkSec, 1.0, 0.0, 0.6).active);
    c.forceSpawn(); // ignored while a comet is running
    CHECK(c.cometCount() == 1);
}

namespace {
struct PassStats {
    double firstR = 0.0, lastR = 0.0, minR = 1e9, maxR = 0.0;
    double activeSec = 0.0;
    double maxRadiusMismatch = 0.0; // | hypot(x, y) - r |
    int spinSign = 0;               // sign of the angular direction around the star, measured mid-pass
};

// Forces the first comet of `seed` and follows it to the end at the given time scale.
PassStats followForcedPass(std::uint64_t seed, double timeScale, CometSystem* keep = nullptr)
{
    CometSystem local(seed);
    CometSystem& c = keep != nullptr ? *keep : local;
    c.forceSpawn();
    PassStats s;
    bool first = true;
    double px = 0.0, py = 0.0;
    for (long i = 0; i < 4000000; ++i) {
        const auto& f = c.update(kChunkSec, timeScale, 0.0, 0.6);
        if (!f.active) break;
        s.activeSec += kChunkSec;
        if (first) {
            s.firstR = f.r;
            first = false;
        }
        s.lastR = f.r;
        s.minR = std::min(s.minR, f.r);
        s.maxR = std::max(s.maxR, f.r);
        s.maxRadiusMismatch = std::max(s.maxRadiusMismatch, std::fabs(std::hypot(f.x, f.y) - f.r));
        if (f.proximity > 0.999 && s.spinSign == 0 && (px != 0.0 || py != 0.0)) {
            const double cross = px * f.y - py * f.x;
            s.spinSign = cross > 0.0 ? 1 : (cross < 0.0 ? -1 : 0);
        }
        px = f.x;
        py = f.y;
    }
    return s;
}
} // namespace

TEST_CASE("CometSystem: 50 seeds give bounded Kepler orbits that cross the whole chart", "[comet][orbit]")
{
    int prograde = 0, retrograde = 0;
    for (std::uint64_t seed = 1; seed <= 50; ++seed) {
        CometSystem c(seed);
        const auto s = followForcedPass(seed, 1.0, &c);
        const auto& o = c.orbit();
        INFO("seed " << seed);
        CHECK(o.periapsis >= 0.06);
        CHECK(o.periapsis <= 0.18);
        CHECK(o.apoapsis > 1.0);
        CHECK(o.eccentricity <= 0.951);
        CHECK(o.eccentricity == Approx((o.apoapsis - o.periapsis) / (o.apoapsis + o.periapsis)));
        // The followed path: enters at the chart edge, dives to periapsis, leaves at the edge.
        CHECK(s.firstR > 1.05);
        CHECK(s.firstR <= 1.1 + 1e-9);
        CHECK(s.lastR > 1.05);
        CHECK(s.maxR <= 1.1 + 1e-9);
        CHECK(s.minR >= o.periapsis - 1e-9);
        CHECK(s.minR <= o.periapsis + 0.01);
        CHECK(s.maxRadiusMismatch < 1e-9);
        REQUIRE(s.spinSign != 0);
        CHECK((s.spinSign < 0) == o.retrograde);
        (o.retrograde ? retrograde : prograde) += 1;
    }
    CHECK(prograde > 5);
    CHECK(retrograde > 5);
}

TEST_CASE("CometSystem: a pass lasts 20-45 s and half of that at Time Scale 2", "[comet][orbit]")
{
    for (std::uint64_t seed = 1; seed <= 10; ++seed) {
        CometSystem c1(seed), c2(seed);
        const auto s1 = followForcedPass(seed, 1.0, &c1);
        const auto s2 = followForcedPass(seed, 2.0, &c2);
        INFO("seed " << seed);
        CHECK(s1.activeSec >= 20.0 - kChunkSec);
        CHECK(s1.activeSec <= 45.0 + kChunkSec);
        CHECK(s1.activeSec == Approx(c1.orbit().passSec).margin(kChunkSec));
        CHECK(s2.activeSec == Approx(0.5 * s1.activeSec).margin(2.0 * kChunkSec));
    }
}

namespace {
std::vector<CometFrame> forcedPassFrames(std::uint64_t seed, double timeScale, double level)
{
    CometSystem c(seed);
    c.forceSpawn();
    std::vector<CometFrame> frames;
    for (long i = 0; i < 4000000; ++i) {
        const auto& f = c.update(kChunkSec, timeScale, 0.0, level);
        if (!f.active) break;
        frames.push_back(f);
    }
    return frames;
}

double semitones(const CometFrame& f) { return 12.0 * std::log2(f.freqMul); }

std::size_t argMaxProximity(const std::vector<CometFrame>& v)
{
    std::size_t best = 0;
    for (std::size_t i = 0; i < v.size(); ++i)
        if (v[i].proximity > v[best].proximity) best = i;
    return best;
}
} // namespace

TEST_CASE("CometSystem: Doppler sweep is bounded by 3 semitones times level, rises on approach and falls on recession",
          "[comet][doppler]")
{
    for (const double level : {0.3, 0.6, 1.0}) {
        for (std::uint64_t seed = 1; seed <= 10; ++seed) {
            const auto frames = forcedPassFrames(seed, 1.0, level);
            REQUIRE(frames.size() > 1000);
            const auto peri = argMaxProximity(frames);
            double widest = 0.0;
            INFO("seed " << seed << " level " << level);
            for (std::size_t i = 0; i < frames.size(); ++i) {
                const auto& f = frames[i];
                CHECK(std::fabs(semitones(f)) <= 3.0 * level + 1e-9);
                widest = std::max(widest, std::fabs(semitones(f)));
                if (f.proximity > 0.05 && f.proximity < 0.95) {
                    if (i < peri) REQUIRE(f.freqMul > 1.0);
                    if (i > peri) REQUIRE(f.freqMul < 1.0);
                }
            }
            CHECK(widest >= 1.5 * level); // a real sweep, not a token one
            CHECK(frames.front().freqMul == Approx(1.0).margin(1e-6));
            CHECK(frames.back().freqMul == Approx(1.0).margin(1e-6));
            CHECK(std::fabs(semitones(frames[peri])) < 0.05); // silent at the turning point
        }
    }
}

TEST_CASE("CometSystem: level 0 keeps the sweep and filter exactly neutral; the filter opens toward periapsis",
          "[comet][doppler]")
{
    for (std::uint64_t seed = 1; seed <= 5; ++seed) {
        const auto off = forcedPassFrames(seed, 1.0, 0.0);
        REQUIRE(off.size() > 1000);
        for (const auto& f : off) {
            REQUIRE(f.freqMul == 1.0);
            REQUIRE(f.cutoffOctaves == 0.0);
        }
        const auto on = forcedPassFrames(seed, 1.0, 0.8);
        REQUIRE(on.size() == off.size());
        for (const auto& f : on) CHECK(f.cutoffOctaves == Approx(1.5 * 0.8 * f.proximity * f.proximity).margin(1e-12));
        CHECK(on[argMaxProximity(on)].cutoffOctaves > 1.0);
        CHECK(on.front().cutoffOctaves < 0.01);
    }
}

namespace {
struct TimedBell {
    double afterPeriapsisSec = 0.0;
    CometBell bell;
};

struct BellRun {
    int periapsisFrames = 0;
    std::vector<TimedBell> bells;
    double flashAtPeriapsis = 0.0;
};

BellRun forcedPassBells(std::uint64_t seed, double timeScale, double level, CometSystem* keep = nullptr)
{
    CometSystem local(seed);
    CometSystem& c = keep != nullptr ? *keep : local;
    c.forceSpawn();
    BellRun run;
    double sincePeriapsis = -1.0;
    for (long i = 0; i < 4000000; ++i) {
        const auto& f = c.update(kChunkSec, timeScale, 0.0, level);
        if (!f.active) break;
        if (f.periapsis) {
            ++run.periapsisFrames;
            sincePeriapsis = 0.0;
            run.flashAtPeriapsis = f.flash;
        } else if (sincePeriapsis >= 0.0) {
            sincePeriapsis += kChunkSec;
        }
        for (int b = 0; b < f.bellCount; ++b) run.bells.push_back({std::max(sincePeriapsis, 0.0), f.bells[static_cast<std::size_t>(b)]});
    }
    return run;
}
} // namespace

TEST_CASE("CometSystem: one head bell at periapsis, then 2-3 lower tail bells", "[comet][bells]")
{
    bool sawTwoTail = false, sawThreeTail = false;
    int headDegrees[8] = {};
    for (std::uint64_t seed = 1; seed <= 24; ++seed) {
        CometSystem c(seed);
        const auto run = forcedPassBells(seed, 1.0, 0.6, &c);
        const auto& o = c.orbit();
        INFO("seed " << seed);
        REQUIRE(run.periapsisFrames == 1);
        CHECK(run.flashAtPeriapsis == 1.0);
        REQUIRE(run.bells.size() == static_cast<std::size_t>(1 + o.tailCount));
        CHECK(run.bells.size() <= static_cast<std::size_t>(kMaxCometBells));
        CHECK(c.bellCount() == static_cast<int>(run.bells.size()));
        CHECK(o.tailCount >= 2);
        CHECK(o.tailCount <= 3);
        (o.tailCount == 2 ? sawTwoTail : sawThreeTail) = true;
        headDegrees[o.headDegree] += 1;

        const auto& head = run.bells[0];
        CHECK(head.afterPeriapsisSec == 0.0);
        CHECK(head.bell.degree == o.headDegree);
        CHECK(head.bell.velocity == Approx(0.6 * 0.7));
        CHECK(head.bell.t60 == Approx(7.0));
        const double tailAt[3] = {0.45, 0.95, 1.6};
        const double tailVel[3] = {0.45, 0.32, 0.22};
        for (int k = 0; k < o.tailCount; ++k) {
            const auto& t = run.bells[static_cast<std::size_t>(1 + k)];
            CHECK(t.afterPeriapsisSec == Approx(tailAt[k]).margin(kChunkSec + 1e-9));
            CHECK(t.bell.degree == o.headDegree - (k + 1));
            CHECK(t.bell.velocity == Approx(0.6 * tailVel[k]));
            CHECK(t.bell.t60 == Approx(3.0));
        }
    }
    CHECK(sawTwoTail);
    CHECK(sawThreeTail);
    int distinctHeads = 0;
    for (int d : headDegrees) distinctHeads += d > 0 ? 1 : 0;
    CHECK(distinctHeads >= 3); // 0, 2, 4 and 7 all occur across seeds
}

TEST_CASE("CometSystem: level 0 is silent but still flashes at periapsis; at most 4 bells in any 10 s at Time Scale 8",
          "[comet][bells]")
{
    for (std::uint64_t seed = 1; seed <= 5; ++seed) {
        CometSystem c(seed);
        const auto run = forcedPassBells(seed, 1.0, 0.0, &c);
        CHECK(run.periapsisFrames == 1);
        CHECK(run.bells.empty());
        CHECK(c.bellCount() == 0);
    }
    for (std::uint64_t seed = 1; seed <= 3; ++seed) {
        CometSystem c(seed);
        std::vector<double> times; // seconds of every bell
        double t = 0.0;
        for (long i = 0; i < static_cast<long>(600.0 / kChunkSec); ++i) {
            t += kChunkSec;
            const auto& f = c.update(kChunkSec, 8.0, 1.0, 1.0);
            for (int b = 0; b < f.bellCount; ++b) times.push_back(t);
        }
        REQUIRE(times.size() >= 8); // several passes happened
        for (std::size_t i = 0; i < times.size(); ++i) {
            std::size_t inWindow = 0;
            for (std::size_t j = i; j < times.size() && times[j] < times[i] + 10.0; ++j) ++inWindow;
            CHECK(inWindow <= 4);
        }
    }
}

namespace {
bool allFinite(const CometFrame& f)
{
    bool ok = std::isfinite(f.x) && std::isfinite(f.y) && std::isfinite(f.r) && std::isfinite(f.proximity) && std::isfinite(f.freqMul)
           && std::isfinite(f.cutoffOctaves) && std::isfinite(f.grainBoost) && std::isfinite(f.flash);
    for (int b = 0; b < f.bellCount; ++b) {
        const auto& bell = f.bells[static_cast<std::size_t>(b)];
        ok = ok && std::isfinite(bell.velocity) && std::isfinite(bell.pan) && std::isfinite(bell.t60) && std::isfinite(bell.attack);
    }
    return ok && f.bellCount >= 0 && f.bellCount <= kMaxCometBells;
}
} // namespace

TEST_CASE("CometSystem: the grain boost rises toward periapsis, decays slowly afterwards and ends at exactly 0", "[comet][grain]")
{
    for (std::uint64_t seed = 1; seed <= 6; ++seed) {
        CometSystem c(seed);
        c.forceSpawn();
        std::vector<double> boost;
        long idleChunks = 0;
        std::size_t endIndex = 0;
        for (long i = 0; i < 4000000; ++i) {
            const auto& f = c.update(kChunkSec, 1.0, 0.0, 0.6);
            boost.push_back(f.grainBoost);
            if (!f.active) {
                if (endIndex == 0) endIndex = boost.size() - 1;
                if (++idleChunks >= static_cast<long>(60.0 / kChunkSec)) break;
            }
        }
        REQUIRE(endIndex > 1000);
        INFO("seed " << seed);
        double peak = 0.0;
        std::size_t peakAt = 0;
        for (std::size_t i = 0; i < boost.size(); ++i) {
            CHECK(boost[i] >= 0.0);
            CHECK(boost[i] <= 0.6 + 1e-12);
            if (boost[i] > peak) {
                peak = boost[i];
                peakAt = i;
            }
        }
        CHECK(boost.front() < 1e-6);                 // starts at the chart edge
        CHECK(peak > 0.9 * 0.6);                     // reaches roughly level at periapsis
        CHECK(peakAt < endIndex);
        CHECK(boost[endIndex] > 0.001);              // the tail outlasts the pass (0.6 * e^(-t/5), t = 10-22 s)
        CHECK(boost[endIndex] < 0.5 * peak);
        for (std::size_t i = endIndex + 1; i < boost.size(); ++i) CHECK(boost[i] <= boost[i - 1]); // only decays
        CHECK(boost.back() == 0.0);                  // exactly baseline 60 s after the pass
    }
    CometSystem quiet(1);
    quiet.forceSpawn();
    for (long i = 0; i < 4000000; ++i) {
        const auto& f = quiet.update(kChunkSec, 1.0, 0.0, 0.0);
        REQUIRE(f.grainBoost == 0.0); // level 0 never boosts
        if (!f.active) break;
    }
}

TEST_CASE("CometSystem: NaN, Inf, negative and zero inputs keep every output finite", "[comet][safety]")
{
    const double nan = std::numeric_limits<double>::quiet_NaN();
    const double inf = std::numeric_limits<double>::infinity();
    const double dts[] = {kChunkSec, 0.0, -1.0, nan, inf, 1e9, 0.5};
    const double scales[] = {1.0, 0.0, -3.0, nan, inf, 16.0, 1e9};
    const double rates[] = {1.0, 0.0, nan, inf, -1.0, 0.5};
    const double levels[] = {0.6, 0.0, nan, inf, -2.0, 1.0};

    CometSystem c(11);
    long step = 0;
    int activeSeen = 0, bellsSeen = 0;
    for (long i = 0; i < 20000; ++i) {
        const double dt = i % 5 == 0 ? dts[static_cast<std::size_t>(step++ % 7)] : kChunkSec;
        const double ts = scales[static_cast<std::size_t>(i / 3 % 7)];
        const double rate = rates[static_cast<std::size_t>(i / 7 % 6)];
        const double level = levels[static_cast<std::size_t>(i / 11 % 6)];
        if (i % 997 == 0) c.forceSpawn();
        const auto& f = c.update(dt, ts, rate, level);
        REQUIRE(allFinite(f));
        REQUIRE(std::fabs(12.0 * std::log2(f.freqMul)) <= 3.0 + 1e-9);
        activeSeen += f.active ? 1 : 0;
        bellsSeen += f.bellCount;
    }
    CHECK(activeSeen > 0); // the hostile inputs did run an active comet
    CHECK(bellsSeen > 0);

    // dt = 0 does not move anything.
    CometSystem z(5);
    z.forceSpawn();
    const auto first = z.update(0.0, 1.0, 0.0, 0.6);
    REQUIRE(first.active);
    for (int i = 0; i < 100; ++i) {
        const auto& f = z.update(0.0, 1.0, 0.0, 0.6);
        REQUIRE(f.x == first.x);
        REQUIRE(f.y == first.y);
        REQUIRE(f.grainBoost == first.grainBoost);
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// Engine integration
// ---------------------------------------------------------------------------------------------------------------------
namespace {
constexpr double kSr = 48000.0;

struct Out {
    std::vector<float> l, r;
};

bool sameBits(const std::vector<float>& a, const std::vector<float>& b)
{
    return a.size() == b.size() && std::memcmp(a.data(), b.data(), a.size() * sizeof(float)) == 0;
}
bool sameBits(const Out& a, const Out& b) { return sameBits(a.l, b.l) && sameBits(a.r, b.r); }

// A musical default with the comet switched on: fast time so that a comet passes within half a minute.
EngineParams richParams()
{
    EngineParams p;
    const float radii[4] = {0.14f, 0.22f, 0.32f, 0.46f};
    for (int i = 0; i < 4; ++i) {
        auto& pl = p.planets[static_cast<std::size_t>(i)];
        pl.enabled = true;
        pl.radius = radii[i];
        pl.phaseTurns = 0.17f * static_cast<float>(i);
        pl.eccentricity = 0.15f + 0.2f * static_cast<float>(i);
        pl.level = 0.8f;
        pl.moons = i % 3;
    }
    p.solarActivity = 0.6f;
    p.timeScale = 3.0f;
    return p;
}

// No moons: at Time Scale 8 their notes would fill the 16 bell voices and the (polite) comet bells would never sound.
EngineParams cometParams()
{
    auto p = richParams();
    for (auto& pl : p.planets) pl.moons = 0;
    p.timeScale = 8.0f;
    p.cometRate = 1.0f;
    p.cometLevel = 1.0f;
    return p;
}

// Only the comet can make sound: no moons, grains, noise or reverb; the drone gate is closed.
EngineParams cometBellsOnly()
{
    auto p = cometParams();
    for (std::size_t i = 1; i < p.planets.size(); ++i) p.planets[i].enabled = false; // a single planet: no alignment chords
    p.droneAlwaysOn = false;
    p.moonsMix = 0.0f;
    p.grainLevel = 0.0f;
    p.noiseLevel = 0.0f;
    p.reverbMix = 0.0f;
    p.droneLevel = 1.0f;
    p.bellsLevel = 1.0f;
    p.masterGain = 1.0f;
    return p;
}

struct CometTrace {
    std::vector<float> x, y, r, proximity, flash;
    std::vector<int> active;
    std::vector<std::uint32_t> count, bells;
    bool operator==(const CometTrace& o) const
    {
        return x == o.x && y == o.y && r == o.r && proximity == o.proximity && flash == o.flash && active == o.active && count == o.count
            && bells == o.bells;
    }
    void sample(const EngineTelemetry& t)
    {
        x.push_back(t.cometX.load());
        y.push_back(t.cometY.load());
        r.push_back(t.cometR.load());
        proximity.push_back(t.cometProximity.load());
        flash.push_back(t.cometFlash.load());
        active.push_back(t.cometActive.load() ? 1 : 0);
        count.push_back(t.cometCount.load());
        bells.push_back(t.cometBellCount.load());
    }
};

struct Run {
    Out out;
    CometTrace trace;
};

// Renders in 1 s segments (a multiple of the 32-sample control grid), each cut into `block`-sample host blocks, and
// samples the comet telemetry after every segment.
Run renderRun(Engine& e, const EngineParams& p, double seconds, int block)
{
    Run run;
    std::vector<float> l(static_cast<std::size_t>(block)), r(static_cast<std::size_t>(block));
    for (int seg = 0; seg < static_cast<int>(seconds); ++seg) {
        for (int done = 0; done < static_cast<int>(kSr);) {
            const int m = std::min(block, static_cast<int>(kSr) - done);
            e.render(p, l.data(), r.data(), m);
            run.out.l.insert(run.out.l.end(), l.begin(), l.begin() + m);
            run.out.r.insert(run.out.r.end(), r.begin(), r.begin() + m);
            done += m;
        }
        run.trace.sample(e.telemetry());
    }
    return run;
}

Run freshRun(const EngineParams& p, double seconds, int block = 256)
{
    Engine e;
    e.prepare(kSr);
    return renderRun(e, p, seconds, block);
}
} // namespace

TEST_CASE("Engine comets: output and comet telemetry are bit-identical for any host block size", "[engine][comet]")
{
    const auto p = cometParams();
    const auto ref = freshRun(p, 30.0, 4096);
    REQUIRE(ref.trace.count.back() >= 1);   // a comet really passed within the render
    REQUIRE(ref.trace.bells.back() >= 1);   // ... and rang
    REQUIRE(testutil::peak(ref.out.l) > 0.01f);
    for (const int block : {1, 7, 32, 33}) {
        const auto run = freshRun(p, 30.0, block);
        INFO("block " << block);
        CHECK(sameBits(run.out, ref.out));
        CHECK(run.trace == ref.trace);
    }
}

TEST_CASE("Engine comets: level 0 and rate 0 leave the output untouched", "[engine][comet]")
{
    auto off = richParams();
    off.timeScale = 8.0f;                 // rate 0 (default), level 0.6 (default)
    const auto base = freshRun(off, 30.0);

    auto levelUp = off;
    levelUp.cometLevel = 1.0f;            // rate still 0: level is irrelevant
    const auto a = freshRun(levelUp, 30.0);
    CHECK(sameBits(a.out, base.out));
    CHECK(a.trace == base.trace);
    for (std::size_t i = 0; i < base.trace.active.size(); ++i) {
        CHECK(base.trace.active[i] == 0);
        CHECK(base.trace.proximity[i] == 0.0f);
        CHECK(base.trace.flash[i] == 0.0f);
        CHECK(base.trace.count[i] == 0u);
    }

    auto silentComet = off;
    silentComet.cometRate = 1.0f;
    silentComet.cometLevel = 0.0f;        // a comet flies but changes nothing audible
    const auto b = freshRun(silentComet, 30.0);
    CHECK(b.trace.count.back() >= 1);     // it did fly
    CHECK(sameBits(b.out, base.out));
}

TEST_CASE("Engine comets: rate 0 never starts a comet, even at Time Scale 16 for three minutes", "[engine][comet]")
{
    EngineParams p;
    p.planets[0].enabled = true;
    p.timeScale = 16.0f;
    p.cometLevel = 1.0f; // rate stays 0
    const auto run = freshRun(p, 180.0);
    for (std::size_t i = 0; i < run.trace.count.size(); ++i) {
        REQUIRE(run.trace.count[i] == 0u);
        REQUIRE(run.trace.active[i] == 0);
        REQUIRE(run.trace.flash[i] == 0.0f);
    }
    CHECK(run.trace.count.size() == 180);
}

TEST_CASE("Engine comets: the periapsis bell sounds with the drone gate closed and no key held", "[engine][comet]")
{
    const auto quiet = freshRun([] { auto p = cometBellsOnly(); p.cometRate = 0.0f; return p; }(), 30.0);
    CHECK(testutil::peak(quiet.out.l) == 0.0f); // nothing else can sound in this setup

    Engine e;
    e.prepare(kSr);
    const auto p = cometBellsOnly();
    const auto run = renderRun(e, p, 30.0, 256);
    CHECK(run.trace.bells.back() >= 1);
    CHECK(testutil::peak(run.out.l) > 1e-3f);
    CHECK(testutil::peak(run.out.r) > 1e-3f);
    CHECK(e.telemetry().droneGate.load() == 0.0f);
    CHECK(testutil::allFinite(run.out.l));
}

namespace {
// Renders in single control chunks (32 samples), calling `visit` after each one.
template <class Visit>
void renderChunks(Engine& e, const EngineParams& p, double seconds, Visit visit)
{
    float l[32], r[32];
    const long chunks = static_cast<long>(seconds * kSr / 32.0);
    for (long i = 0; i < chunks; ++i) {
        e.render(p, l, r, 32);
        visit(i, l, r);
    }
}

// The same moon note walk with a fast comet pass: planets, moons and gravity all alive.
struct MoonTrace {
    std::vector<std::uint32_t> notes;
    std::vector<float> noteHz;
    std::vector<float> planet0Hz;
    std::vector<int> active;
};

MoonTrace traceMoons(const EngineParams& p, double seconds)
{
    Engine e;
    e.prepare(kSr);
    MoonTrace t;
    renderChunks(e, p, seconds, [&](long, const float*, const float*) {
        const auto& tel = e.telemetry();
        t.notes.push_back(tel.moonNoteCount.load());
        t.noteHz.push_back(tel.lastMoonNoteHz.load());
        t.planet0Hz.push_back(tel.planetFreqHz[0].load());
        t.active.push_back(tel.cometActive.load() ? 1 : 0);
    });
    return t;
}

// Hz of the first comet bell (the head bell) of a run, 0 if none rang.
double firstCometBellHz(Engine& e, const EngineParams& p, double seconds)
{
    double hz = 0.0;
    renderChunks(e, p, seconds, [&](long, const float*, const float*) {
        if (hz == 0.0 && e.telemetry().cometBellCount.load() >= 1) hz = e.telemetry().lastCometBellHz.load();
    });
    return hz;
}
} // namespace

TEST_CASE("Engine comets: the sweep moves the drone but never a moon note", "[engine][comet]")
{
    auto off = richParams();
    off.timeScale = 8.0f;
    auto on = off;
    on.cometRate = 1.0f;
    on.cometLevel = 1.0f;
    const auto a = traceMoons(off, 30.0);
    const auto b = traceMoons(on, 30.0);
    REQUIRE(a.notes.size() == b.notes.size());
    REQUIRE(a.notes.back() > 10); // moons really played
    CHECK(a.notes == b.notes);
    CHECK(a.noteHz == b.noteHz);
    double widest = 0.0;
    for (std::size_t i = 0; i < a.planet0Hz.size(); ++i) {
        if (!b.active[i]) CHECK(b.planet0Hz[i] == a.planet0Hz[i]); // idle comet: exactly the same drone
        widest = std::max(widest, std::fabs(static_cast<double>(b.planet0Hz[i]) / a.planet0Hz[i] - 1.0));
    }
    CHECK(widest > 0.02); // the drone really swept (3 semitones is 19 %)
    CHECK(widest < 0.2);
}

TEST_CASE("Engine comets: the head bell follows MIDI transposition and pitch bend", "[engine][comet]")
{
    auto p = cometBellsOnly();
    p.droneAlwaysOn = true; // keys only transpose here
    Engine plain, up7, bent;
    for (auto* e : {&plain, &up7, &bent}) e->prepare(kSr);
    up7.noteOn(67, 1.0f);   // +7 semitones from C4
    bent.pitchBend(16383);  // +2 semitones (full bend)
    const double f0 = firstCometBellHz(plain, p, 30.0);
    const double f7 = firstCometBellHz(up7, p, 30.0);
    const double fb = firstCometBellHz(bent, p, 30.0);
    REQUIRE(f0 > 40.0);
    CHECK(f7 / f0 == Approx(std::exp2(7.0 / 12.0)).epsilon(1e-5));
    CHECK(fb / f0 == Approx(std::exp2(2.0 / 12.0)).epsilon(1e-5));
}

TEST_CASE("Engine comets: bells never steal a voice; a full pool keeps them out and a free one lets them in", "[engine][comet]")
{
    auto crowded = cometParams();
    crowded.timeScale = 16.0f;
    for (int i = 0; i < kMaxPlanets; ++i) {
        auto& pl = crowded.planets[static_cast<std::size_t>(i)];
        pl.enabled = true;
        pl.radius = 0.12f + 0.08f * static_cast<float>(i);
        pl.level = 1.0f;
        pl.moons = 2;
    }
    crowded.moonsMix = 1.0f;
    crowded.bellsLevel = 1.0f;

    auto measure = [](const EngineParams& p) {
        Engine e;
        e.prepare(kSr);
        float maxFlash = 0.0f;
        renderChunks(e, p, 40.0, [&](long, const float*, const float*) { maxFlash = std::max(maxFlash, e.telemetry().cometFlash.load()); });
        return std::make_pair(maxFlash, e.telemetry().cometBellCount.load());
    };
    const auto full = measure(crowded);
    CHECK(full.first > 0.9f);   // the comet did reach periapsis
    CHECK(full.second == 0u);   // ... but 16 moon bells were already sounding, so it stayed out of their way

    auto free = crowded;
    free.moonsMix = 0.0f;
    const auto roomy = measure(free);
    CHECK(roomy.first > 0.9f);
    CHECK(roomy.second >= 1u);
}

TEST_CASE("Engine comets: a forced alignment chord during the tail neither fails nor silences the rest of the tail", "[engine][comet]")
{
    auto p = cometBellsOnly();
    Engine e;
    e.prepare(kSr);
    bool seenHead = false;
    renderChunks(e, p, 40.0, [&](long, const float*, const float*) { seenHead = seenHead || e.telemetry().cometBellCount.load() >= 1; });
    REQUIRE(seenHead);

    // A second engine: stop right after the head bell and force an alignment while the tail is still pending.
    Engine f;
    f.prepare(kSr);
    float l[32], r[32];
    for (int i = 0; i < 60 * 1500 && f.telemetry().cometBellCount.load() < 1; ++i) f.render(p, l, r, 32);
    REQUIRE(f.telemetry().cometBellCount.load() == 1u);
    const auto alignmentsBefore = f.telemetry().alignmentCount.load();
    auto forced = p;
    forced.forceAlignment = true;
    f.render(forced, l, r, 32);
    CHECK(f.telemetry().alignmentCount.load() == alignmentsBefore + 1);
    float peak = 0.0f;
    renderChunks(f, p, 3.0, [&](long, const float* a, const float*) {
        for (int i = 0; i < 32; ++i) peak = std::max(peak, std::fabs(a[i]));
    });
    CHECK(peak > 0.01f);
    CHECK(f.telemetry().cometBellCount.load() >= 3u); // head plus its 2-3 tail bells still came
}

TEST_CASE("Engine comets: the grain texture thickens around periapsis", "[engine][comet]")
{
    auto grains = cometParams();
    grains.droneLevel = 0.0f;
    grains.bellsLevel = 0.0f;
    grains.moonsMix = 0.0f;
    grains.noiseLevel = 0.0f;
    grains.reverbMix = 0.0f;
    grains.grainLevel = 0.5f;
    grains.masterGain = 1.0f;
    auto baseline = grains;
    baseline.cometRate = 0.0f;

    std::vector<char> near; // per chunk: the comet is close
    std::vector<float> withComet, without;
    {
        Engine e;
        e.prepare(kSr);
        renderChunks(e, grains, 30.0, [&](long, const float* l, const float*) {
            near.push_back(e.telemetry().cometProximity.load() > 0.7f ? 1 : 0);
            withComet.insert(withComet.end(), l, l + 32);
        });
    }
    {
        Engine e;
        e.prepare(kSr);
        renderChunks(e, baseline, 30.0, [&](long, const float* l, const float*) { without.insert(without.end(), l, l + 32); });
    }
    double sumWith = 0.0, sumWithout = 0.0;
    std::size_t nearSamples = 0;
    for (std::size_t c = 0; c < near.size(); ++c) {
        if (!near[c]) continue;
        for (std::size_t i = c * 32; i < c * 32 + 32; ++i) {
            sumWith += static_cast<double>(withComet[i]) * withComet[i];
            sumWithout += static_cast<double>(without[i]) * without[i];
        }
        nearSamples += 32;
    }
    REQUIRE(nearSamples > 0);
    CHECK(std::sqrt(sumWith / static_cast<double>(nearSamples)) > 1.25 * std::sqrt(sumWithout / static_cast<double>(nearSamples)));
}

TEST_CASE("Engine comets: reset() restarts the comet like a fresh engine and the orbit clock keeps its 6 words", "[engine][comet]")
{
    static_assert(std::tuple_size<OrbitClock>::value == 6, "the orbit clock must stay exactly 6 words");
    const auto p = cometParams();
    Engine a;
    a.prepare(kSr);
    float l[32], r[32];
    for (int i = 0; i < 60 * 1500 && !a.telemetry().cometActive.load(); ++i) a.render(p, l, r, 32);
    REQUIRE(a.telemetry().cometActive.load()); // reset in the middle of a pass
    a.reset();
    const auto afterReset = renderRun(a, p, 20.0, 256);
    const auto fresh = freshRun(p, 20.0, 256);
    CHECK(sameBits(afterReset.out, fresh.out));
    CHECK(afterReset.trace == fresh.trace);

    OrbitClock clockA{}, clockB{};
    Engine b;
    b.prepare(kSr);
    renderRun(b, p, 20.0, 256);
    CHECK(a.getOrbitClock(clockA));
    CHECK(b.getOrbitClock(clockB));
    CHECK(clockA == clockB);
    auto noComet = p;
    noComet.cometRate = 0.0f;
    Engine c;
    c.prepare(kSr);
    renderRun(c, noComet, 20.0, 256);
    OrbitClock clockC{};
    CHECK(c.getOrbitClock(clockC));
    CHECK(clockC == clockA); // comets never touch the orbital clock
}

TEST_CASE("Engine comets: extreme parameters stay finite and bounded for 60 s", "[engine][comet]")
{
    EngineParams p;
    for (int i = 0; i < kMaxPlanets; ++i) {
        auto& pl = p.planets[static_cast<std::size_t>(i)];
        pl.enabled = true;
        pl.radius = 0.1f + 0.08f * static_cast<float>(i);
        pl.eccentricity = 0.9f;
        pl.level = 1.0f;
        pl.moons = 2;
    }
    p.timeScale = 16.0f;
    p.solarActivity = 1.0f;
    p.gravity = 2.0f;
    p.cometRate = 1.0f;
    p.cometLevel = 1.0f;
    p.droneAlwaysOn = false;
    p.grainLevel = 1.0f;
    p.noiseLevel = 1.0f;
    p.bellsLevel = 1.0f;
    Engine e;
    e.prepare(kSr);
    e.noteOn(36, 1.0f);
    e.pitchBend(0);
    const auto run = renderRun(e, p, 60.0, 480);
    CHECK(run.trace.count.back() >= 3u);
    CHECK(testutil::allFinite(run.out.l));
    CHECK(testutil::allFinite(run.out.r));
    CHECK(testutil::peak(run.out.l) <= 1.0f);
    CHECK(testutil::peak(run.out.r) <= 1.0f);
}
