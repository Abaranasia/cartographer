#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cartographer/AsteroidBelt.h>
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
constexpr double kSr = 48000.0;
constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();
constexpr double kInf = std::numeric_limits<double>::infinity();

struct Out {
    std::vector<float> l, r;
};

bool sameBits(const std::vector<float>& a, const std::vector<float>& b)
{
    return a.size() == b.size() && std::memcmp(a.data(), b.data(), a.size() * sizeof(float)) == 0;
}
bool sameBits(const Out& a, const Out& b) { return sameBits(a.l, b.l) && sameBits(a.r, b.r); }

// Renders `seconds` (whole seconds) in host blocks of `block` samples with a fresh engine.
Out render(const EngineParams& p, double seconds, int block = 256)
{
    Engine e;
    e.prepare(kSr);
    Out o;
    std::vector<float> l(static_cast<std::size_t>(block)), r(static_cast<std::size_t>(block));
    const int total = static_cast<int>(seconds * kSr);
    for (int done = 0; done < total;) {
        const int m = std::min(block, total - done);
        e.render(p, l.data(), r.data(), m);
        o.l.insert(o.l.end(), l.begin(), l.begin() + m);
        o.r.insert(o.r.end(), r.begin(), r.begin() + m);
        done += m;
    }
    return o;
}

// A musical default: four planets, a lively Solar state.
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
} // namespace

// ---------------------------------------------------------------------------------------------------------------------
// Phase 1: the compiler-independent reference
// ---------------------------------------------------------------------------------------------------------------------
TEST_CASE("Belt reference: a render of the default parameters is deterministic across two engines", "[belt]")
{
    const EngineParams p;
    const auto a = render(p, 2.0);
    const auto b = render(p, 2.0);
    REQUIRE(a.l.size() == 96000);
    CHECK(testutil::peak(a.l) > 0.001f); // the reference is not trivially silent
    CHECK(sameBits(a, b));
    // ... and a different seed differs, so the comparison can fail.
    EngineParams other = p;
    other.seed = 2;
    CHECK_FALSE(sameBits(a, render(other, 2.0)));
}

// ---------------------------------------------------------------------------------------------------------------------
// Phase 2: the belt frame
// ---------------------------------------------------------------------------------------------------------------------
TEST_CASE("AsteroidBelt: level 0 is the exact identity frame", "[belt]")
{
    for (const double centre : {0.0, 2.38, -1.31, kNaN}) {
        const auto f = asteroidBelt(0.0, centre);
        CHECK(f.densityAdd == 0.0);
        CHECK(f.levelAdd == 0.0);
        CHECK(f.centreLog2 == 0.0);
    }
}

TEST_CASE("AsteroidBelt: the offsets are bounded by 40 grains/s and 0.25 level and grow with the level", "[belt]")
{
    const auto full = asteroidBelt(1.0, 1.0);
    CHECK(full.densityAdd == Approx(kBeltMaxDensity));
    CHECK(full.levelAdd == Approx(kBeltMaxLevel));
    CHECK(kBeltMaxDensity == 40.0);
    CHECK(kBeltMaxLevel == 0.25);
    const auto half = asteroidBelt(0.5, 1.0);
    CHECK(half.densityAdd == Approx(20.0));
    CHECK(half.levelAdd == Approx(0.125));
    CHECK(half.centreLog2 == Approx(1.0));
    for (const double level : {-3.0, 2.0, 1e9, kInf, -kInf, kNaN}) {
        const auto f = asteroidBelt(level, 0.5);
        INFO("level " << level);
        CHECK(f.densityAdd >= 0.0);
        CHECK(f.densityAdd <= kBeltMaxDensity);
        CHECK(f.levelAdd >= 0.0);
        CHECK(f.levelAdd <= kBeltMaxLevel);
    }
}

TEST_CASE("AsteroidBelt: a non-finite or out-of-range centre is sanitised to a finite value in +-2.5 octaves", "[belt]")
{
    CHECK(asteroidBelt(1.0, kNaN).centreLog2 == 0.0);
    CHECK(asteroidBelt(1.0, 99.0).centreLog2 == Approx(2.5));
    CHECK(asteroidBelt(1.0, kInf).centreLog2 == 0.0); // non-finite falls back to no transposition
    CHECK(asteroidBelt(1.0, -99.0).centreLog2 == Approx(-2.5));
    CHECK(asteroidBelt(1.0, 1.25).centreLog2 == Approx(1.25));
}

namespace {
GrainParams solarBaseline(double inten = 0.0)
{
    GrainParams g;
    g.density = static_cast<float>(3.0 + 40.0 * inten);
    g.sizeMs = static_cast<float>(220.0 - 150.0 * inten);
    g.pitchScatterSemitones = static_cast<float>(0.5 + 9.0 * inten);
    g.level = 0.3f;
    return g;
}
} // namespace

TEST_CASE("applyBelt: a zero offset leaves the grain parameters untouched", "[belt]")
{
    for (const double inten : {0.0, 0.7}) {
        const auto before = solarBaseline(inten);
        auto g = before;
        applyBelt(asteroidBelt(0.0, 2.0), g);
        CHECK(g.density == before.density);
        CHECK(g.level == before.level);
        CHECK(g.sizeMs == before.sizeMs);
        CHECK(g.pitchScatterSemitones == before.pitchScatterSemitones);
        CHECK(g.pitchCentreLog2 == 0.0f);
        CHECK(g.pitchCentreShare == 0.0f);
    }
}

TEST_CASE("applyBelt: adds density and level, leaves size and scatter, and sets the belt share", "[belt]")
{
    auto g = solarBaseline(0.0);
    applyBelt(asteroidBelt(1.0, 1.5), g);
    CHECK(g.density == Approx(43.0f));
    CHECK(g.level == Approx(0.55f));
    CHECK(g.sizeMs == solarBaseline(0.0).sizeMs);
    CHECK(g.pitchScatterSemitones == solarBaseline(0.0).pitchScatterSemitones);
    CHECK(g.pitchCentreLog2 == Approx(1.5f));
    CHECK(g.pitchCentreShare == Approx(40.0 / 43.0));

    // A different Solar state: same offsets, a smaller share, size and scatter still untouched.
    auto h = solarBaseline(1.0);
    applyBelt(asteroidBelt(0.5, -1.0), h);
    CHECK(h.density == Approx(63.0f));
    CHECK(h.pitchCentreShare == Approx(20.0 / 63.0));
    CHECK(h.pitchCentreLog2 == Approx(-1.0f));
    CHECK(h.sizeMs == solarBaseline(1.0).sizeMs);
    CHECK(h.pitchScatterSemitones == solarBaseline(1.0).pitchScatterSemitones);
}

TEST_CASE("applyBelt: the level is capped at 1 and never lowered", "[belt]")
{
    auto g = solarBaseline(0.0);
    g.level = 0.9f;
    applyBelt(asteroidBelt(1.0, 0.0), g);
    CHECK(g.level == Approx(1.0f));
    auto h = solarBaseline(0.0);
    h.level = 1.0f;
    applyBelt(asteroidBelt(1.0, 0.0), h);
    CHECK(h.level == 1.0f);
}

TEST_CASE("applyBelt: the share is taken after the Solar and comet terms and ignores the flare", "[belt]")
{
    // Density already holds the Solar baseline plus a full comet boost (30): the belt adds 40 on top.
    auto g = solarBaseline(0.0);
    g.density += 30.0f;
    applyBelt(asteroidBelt(1.0, 1.0), g);
    CHECK(g.density == Approx(73.0f));
    CHECK(g.pitchCentreShare == Approx(40.0 / 73.0));
    // The offset itself does not depend on the Solar state (a flare only raises the baseline).
    auto calm = solarBaseline(0.0), flare = solarBaseline(1.0);
    applyBelt(asteroidBelt(0.5, 1.0), calm);
    applyBelt(asteroidBelt(0.5, 1.0), flare);
    CHECK(calm.density - solarBaseline(0.0).density == Approx(20.0f));
    CHECK(flare.density - solarBaseline(1.0).density == Approx(20.0f));
}

TEST_CASE("applyBelt: the effective centre (share * centre) is 0 at level 0 and grows continuously from it", "[belt]")
{
    const double centre = 2.38; // radius 0.1, unsnapped
    double prev = 0.0;
    for (const double level : {0.0, 0.001, 0.01, 0.1, 1.0}) {
        auto g = solarBaseline(0.0);
        applyBelt(asteroidBelt(level, centre), g);
        const double eff = static_cast<double>(g.pitchCentreShare) * static_cast<double>(g.pitchCentreLog2);
        INFO("level " << level);
        if (level == 0.0) {
            CHECK(eff == 0.0);
        } else {
            CHECK(eff > prev);
        }
        prev = eff;
    }
    auto tiny = solarBaseline(0.0), full = solarBaseline(0.0);
    applyBelt(asteroidBelt(0.001, centre), tiny);
    applyBelt(asteroidBelt(1.0, centre), full);
    CHECK(static_cast<double>(tiny.pitchCentreShare) * tiny.pitchCentreLog2
          < 0.05 * static_cast<double>(full.pitchCentreShare) * full.pitchCentreLog2);
}

TEST_CASE("applyBelt: a 0 to 0.05 level ramp over 1 s moves the effective centre <= 0.02 semitones per chunk", "[belt]")
{
    const double centre = 2.38;
    const int chunks = static_cast<int>(kSr / 32.0);
    double prevEff = 0.0, worst = 0.0;
    for (int c = 1; c <= chunks; ++c) {
        auto g = solarBaseline(0.0); // worst case: the lowest baseline density (3 grains/s)
        applyBelt(asteroidBelt(0.05 * c / chunks, centre), g);
        const double eff = static_cast<double>(g.pitchCentreShare) * static_cast<double>(g.pitchCentreLog2) * 12.0;
        worst = std::max(worst, std::fabs(eff - prevEff));
        prevEff = eff;
    }
    CHECK(prevEff > 0.1);  // the ramp really moved the centre
    CHECK(worst <= 0.02);
    CHECK(worst > 0.0);
}

// ---------------------------------------------------------------------------------------------------------------------
// Phase 4: engine integration
// ---------------------------------------------------------------------------------------------------------------------
namespace {
// With comets: fast time so that a comet passes within half a minute; no moons so their notes cannot fill the bell pool.
EngineParams cometParams()
{
    auto p = richParams();
    for (auto& pl : p.planets) pl.moons = 0;
    p.timeScale = 8.0f;
    p.cometRate = 1.0f;
    p.cometLevel = 1.0f;
    return p;
}

// Only the grain cloud can make sound: one planet, no bells, moons, noise or reverb.
EngineParams grainsOnly()
{
    EngineParams p;
    p.planets[0].enabled = true;
    p.planets[0].radius = 0.3f;
    p.planets[0].level = 0.9f;
    p.solarActivity = 0.0f;
    p.droneLevel = 0.0f;
    p.bellsLevel = 0.0f;
    p.moonsMix = 0.0f;
    p.noiseLevel = 0.0f;
    p.reverbMix = 0.0f;
    p.grainLevel = 1.0f;
    p.masterGain = 1.0f;
    return p;
}

// Frequency (Hz) of the strongest component between 150 and 1500 Hz in the second half of a render (5 Hz steps).
double peakHz(const std::vector<float>& v)
{
    double best = 0.0, bestHz = 0.0;
    for (double hz = 150.0; hz <= 1500.0; hz += 5.0) {
        const double m = testutil::binMagnitude(v, kSr, hz, v.size() / 2);
        if (m > best) {
            best = m;
            bestHz = hz;
        }
    }
    return bestHz;
}
} // namespace

TEST_CASE("Engine belt: level 0 equals the default parameters at any radius, with and without comets", "[engine][belt]")
{
    for (const bool comets : {false, true}) {
        const auto base = comets ? cometParams() : richParams();
        const auto ref = render(base, 10.0);
        REQUIRE(testutil::peak(ref.l) > 0.01f);
        for (const float radius : {0.1f, 0.3f, 0.55f, std::numeric_limits<float>::quiet_NaN()}) {
            auto p = base;
            p.beltLevel = 0.0f;
            p.beltRadius = radius;
            INFO("comets " << comets << " radius " << radius);
            CHECK(sameBits(render(p, 10.0), ref));
        }
    }
}

TEST_CASE("Engine belt: a raised level is audible, with Grains at 0 too", "[engine][belt]")
{
    auto off = richParams();
    const auto ref = render(off, 6.0);
    auto on = off;
    on.beltLevel = 1.0f;
    on.beltRadius = 0.2f;
    const auto a = render(on, 6.0);
    CHECK_FALSE(sameBits(a, ref));
    CHECK(testutil::allFinite(a.l));

    off.grainLevel = 0.0f;
    on.grainLevel = 0.0f;
    CHECK_FALSE(sameBits(render(on, 6.0), render(off, 6.0))); // the belt lifts the grain level offset by itself
}

TEST_CASE("Engine belt: bit-identical for any host block size, reset() equals a fresh engine, the clock keeps 6 words", "[engine][belt]")
{
    static_assert(std::tuple_size<OrbitClock>::value == 6, "the orbit clock must stay exactly 6 words");
    auto p = richParams();
    p.beltLevel = 0.8f;
    p.beltRadius = 0.15f;
    const auto ref = render(p, 5.0, 4096);
    REQUIRE(testutil::peak(ref.l) > 0.01f);
    for (const int block : {1, 7, 32, 33, 256}) {
        INFO("block " << block);
        CHECK(sameBits(render(p, 5.0, block), ref));
    }

    Engine e;
    e.prepare(kSr);
    std::vector<float> l(48000), r(48000);
    e.render(p, l.data(), r.data(), 48000);
    OrbitClock before{};
    REQUIRE(e.getOrbitClock(before));
    e.reset();
    std::vector<float> l2(48000), r2(48000);
    e.render(p, l2.data(), r2.data(), 48000);
    CHECK(sameBits(l, l2));
    CHECK(sameBits(r, r2));
    OrbitClock after{};
    REQUIRE(e.getOrbitClock(after));
    CHECK(after == before); // same schedule after a reset

    auto off = p;
    off.beltLevel = 0.0f;
    Engine f;
    f.prepare(kSr);
    e.reset();
    f.prepare(kSr);
    std::vector<float> l3(48000), r3(48000);
    e.render(p, l3.data(), r3.data(), 48000);
    f.render(off, l3.data(), r3.data(), 48000);
    OrbitClock withBelt{}, withoutBelt{};
    REQUIRE(e.getOrbitClock(withBelt));
    REQUIRE(f.getOrbitClock(withoutBelt));
    CHECK(withBelt == withoutBelt); // the belt never touches the orbital clock
}

TEST_CASE("Engine belt: a radius outside 0.1..0.55 is clamped and the output stays finite", "[engine][belt]")
{
    auto p = richParams();
    p.beltLevel = 1.0f;
    auto at = [&](float radius) {
        auto q = p;
        q.beltRadius = radius;
        return render(q, 4.0);
    };
    const auto lo = at(0.1f), hi = at(0.55f);
    CHECK_FALSE(sameBits(lo, hi)); // the radius matters
    CHECK(sameBits(at(2.0f), hi));
    CHECK(sameBits(at(-1.0f), lo));
    CHECK(testutil::allFinite(at(2.0f).l));
    CHECK(testutil::allFinite(at(-1.0f).r));
}

TEST_CASE("Belt pitch mapping: radius 0.3 is neutral, smaller is higher, larger is lower, Snap quantises", "[engine][belt]")
{
    ModeCrossfader xf;
    for (int mode = 0; mode < kNumModes; ++mode) {
        xf.reset(mode);
        CHECK(xf.map(orbitToLog2Ratio(0.3), 0.0) == Approx(0.0).margin(1e-12));
        CHECK(xf.map(orbitToLog2Ratio(0.3), 1.0) == Approx(0.0).margin(1e-12));
        double prev = 1e9;
        for (const double a : {0.1, 0.2, 0.3, 0.45, 0.55}) {
            const double c = xf.map(orbitToLog2Ratio(a), 0.0);
            INFO("mode " << mode << " radius " << a);
            CHECK(c < prev);
            CHECK((a < 0.3 ? c > 0.0 : (a > 0.3 ? c < 0.0 : c == Approx(0.0).margin(1e-12))));
            prev = c;
        }
        prev = 1e9;
        for (const double a : {0.1, 0.2, 0.3, 0.45, 0.55}) {
            const double c = xf.map(orbitToLog2Ratio(a), 1.0);
            CHECK(c <= prev);
            prev = c;
        }
    }
    xf.reset(0);
    CHECK(orbitToLog2Ratio(0.1) == Approx(2.38).margin(0.01)); // the figures quoted by the design
    CHECK(orbitToLog2Ratio(0.55) == Approx(-1.31).margin(0.01));
}

TEST_CASE("Engine belt: the radius sets the pitch of the grain stream through the planet mapping, snapped or free", "[engine][belt]")
{
    for (const float snap : {0.0f, 1.0f}) {
        auto p = grainsOnly(); // a single planet at the reference radius 0.3 plays the root, 110 Hz
        p.snap = snap;
        p.scaleMode = 0;
        p.beltLevel = 1.0f;
        ModeCrossfader xf;
        xf.reset(0);
        double prevPeak = 1e9;
        for (const float radius : {0.1f, 0.2f}) {
            auto q = p;
            q.beltRadius = radius;
            const double expected = 110.0 * std::exp2(xf.map(orbitToLog2Ratio(static_cast<double>(radius)), static_cast<double>(snap)));
            const double peak = peakHz(render(q, 2.0).l);
            INFO("snap " << snap << " radius " << radius << " expected " << expected << " peak " << peak);
            CHECK(peak > 0.92 * expected);
            CHECK(peak < 1.08 * expected);
            CHECK(peak < prevPeak); // a larger radius is lower
            prevPeak = peak;
        }
    }
}

TEST_CASE("Engine belt: with the gate closed the belt is silent and equals the belt-off render", "[engine][belt]")
{
    auto p = grainsOnly();
    p.droneAlwaysOn = false; // no key held
    p.droneLevel = 1.0f;
    p.beltRadius = 0.1f;
    auto on = p;
    on.beltLevel = 1.0f;
    const auto a = render(p, 20.0), b = render(on, 20.0);
    const std::vector<float> tailA(a.l.end() - 5 * 48000, a.l.end()), tailB(b.l.end() - 5 * 48000, b.l.end());
    CHECK(testutil::peak(tailB) == 0.0f);
    CHECK(sameBits(tailA, tailB));

    // The same setup with the gate open is not silent, and the belt changes it.
    p.droneAlwaysOn = true;
    on.droneAlwaysOn = true;
    const auto open0 = render(p, 4.0), open1 = render(on, 4.0);
    CHECK(testutil::peak(open0.l) > 0.001f);
    CHECK_FALSE(sameBits(open0, open1));
}

TEST_CASE("Engine belt: coexists with a comet and the belt off equals the comets-only render", "[engine][belt]")
{
    auto comets = cometParams();
    const auto ref = render(comets, 30.0);
    Engine probe;
    probe.prepare(kSr);
    {
        std::vector<float> l(48000), r(48000);
        for (int s = 0; s < 30; ++s) probe.render(comets, l.data(), r.data(), 48000);
    }
    REQUIRE(probe.telemetry().cometCount.load() >= 1u); // a comet really flew within the render

    auto offBelt = comets;
    offBelt.beltLevel = 0.0f;
    offBelt.beltRadius = 0.12f;
    CHECK(sameBits(render(offBelt, 30.0), ref));
    auto withBelt = comets;
    withBelt.beltLevel = 1.0f;
    withBelt.beltRadius = 0.12f;
    const auto mixed = render(withBelt, 30.0);
    CHECK_FALSE(sameBits(mixed, ref));
    CHECK(testutil::allFinite(mixed.l));
}

TEST_CASE("Engine belt: 60 s at level 1, radius 0.1, maximum Solar and Time Scale stays finite and bounded", "[engine][belt]")
{
    auto p = richParams();
    p.solarActivity = 1.0f;
    p.timeScale = 16.0f;
    p.grainLevel = 1.0f;
    p.beltLevel = 1.0f;
    p.beltRadius = 0.1f;
    p.cometRate = 1.0f;
    const auto o = render(p, 60.0);
    CHECK(testutil::allFinite(o.l));
    CHECK(testutil::allFinite(o.r));
    CHECK(testutil::peak(o.l) > 0.01f);
    CHECK(testutil::peak(o.l) <= 1.0f);
}
