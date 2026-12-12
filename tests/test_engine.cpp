#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cartographer/Engine.h>

#include "TestUtils.h"

#include <cmath>
#include <limits>
#include <memory>

using namespace cartographer;
using testutil::binMagnitude;

namespace {
struct Out {
    std::vector<float> l, r;
};

void append(Engine& e, const EngineParams& p, Out& o, int n, int block)
{
    std::vector<float> l(static_cast<std::size_t>(block)), r(static_cast<std::size_t>(block));
    for (int done = 0; done < n;) {
        const int m = std::min(block, n - done);
        e.render(p, l.data(), r.data(), m);
        o.l.insert(o.l.end(), l.begin(), l.begin() + m);
        o.r.insert(o.r.end(), r.begin(), r.begin() + m);
        done += m;
    }
}

Out renderSeconds(Engine& e, const EngineParams& p, double seconds, double sr, int block = 256)
{
    Out o;
    append(e, p, o, static_cast<int>(seconds * sr), block);
    return o;
}

// A musical default: four planets, moons, gravity and solar activity all alive.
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

// Only planet 0 on a circular orbit, drone bus only: for clean pitch measurements.
EngineParams droneOnly()
{
    EngineParams p;
    p.planets[0].enabled = true;
    p.planets[0].radius = static_cast<float>(kReferenceRadius);
    p.planets[0].level = 1.0f;
    p.droneLevel = 1.0f;
    p.bellsLevel = 0.0f;
    p.grainLevel = 0.0f;
    p.noiseLevel = 0.0f;
    p.reverbMix = 0.0f;
    p.masterGain = 1.0f;
    p.gravity = 0.0f;
    return p;
}

// Bells only (no drone / texture / reverb), for isolating alignment chords and moon notes.
EngineParams bellsOnly()
{
    EngineParams p = richParams();
    p.droneLevel = 0.0f;
    p.grainLevel = 0.0f;
    p.noiseLevel = 0.0f;
    p.reverbMix = 0.0f;
    p.bellsLevel = 1.0f;
    p.masterGain = 1.0f;
    return p;
}
} // namespace

TEST_CASE("Engine: 10 s offline render is finite, bounded, audible and sane", "[engine][sanity]")
{
    const double sr = 48000.0;
    Engine e;
    e.prepare(sr);
    const auto p = richParams();
    const auto o = renderSeconds(e, p, 10.0, sr, 512);
    REQUIRE(testutil::allFinite(o.l));
    REQUIRE(testutil::allFinite(o.r));
    CHECK(testutil::peak(o.l) <= 1.0f);
    CHECK(testutil::peak(o.r) <= 1.0f);
    const double rmsL = testutil::rms(o.l, 48000), rmsR = testutil::rms(o.r, 48000);
    INFO("rms L " << rmsL << " R " << rmsR);
    CHECK(rmsL > 0.01);
    CHECK(rmsL < 0.5);
    CHECK(rmsR > 0.01);
    CHECK(rmsR < 0.5);
    // Stereo field: planets at different map positions, so the channels are not identical.
    double diff = 0.0;
    for (std::size_t i = 0; i < o.l.size(); ++i) diff += std::fabs(o.l[i] - o.r[i]);
    CHECK(diff > 1.0);
}

TEST_CASE("Engine: deterministic for a fixed seed, different for another", "[engine]")
{
    const double sr = 48000.0;
    auto run = [&](int seed) {
        Engine e;
        e.prepare(sr);
        auto p = richParams();
        p.seed = seed;
        return renderSeconds(e, p, 3.0, sr, 100);
    };
    const auto a = run(42), b = run(42), c = run(43);
    CHECK(a.l == b.l);
    CHECK(a.r == b.r);
    CHECK(a.l != c.l);
}

TEST_CASE("Engine: output is independent of the host block size", "[engine]")
{
    const double sr = 44100.0;
    const auto p = richParams();
    Engine ref;
    ref.prepare(sr);
    const auto a = renderSeconds(ref, p, 0.4, sr, 20000);
    for (int block : {1, 7, 32, 333}) {
        Engine e;
        e.prepare(sr);
        const auto b = renderSeconds(e, p, 0.4, sr, block);
        INFO("block " << block);
        CHECK(a.l == b.l);
        CHECK(a.r == b.r);
    }
}

TEST_CASE("Engine: stays finite and within [-1,1] at every rate and block size", "[engine]")
{
    for (double sr : {44100.0, 48000.0, 96000.0}) {
        for (int block : {1, 3, 64, 509, 2048}) {
            Engine e;
            e.prepare(sr);
            auto p = richParams();
            p.droneLevel = p.bellsLevel = p.grainLevel = p.noiseLevel = 1.0f;
            p.reverbMix = 0.8f;
            p.forceAlignment = true;
            // Keep the 1-sample-block case affordable.
            const double secs = block == 1 ? 0.15 : 1.0;
            const auto o = renderSeconds(e, p, secs, sr, block);
            INFO("sr " << sr << " block " << block);
            REQUIRE(testutil::allFinite(o.l));
            REQUIRE(testutil::allFinite(o.r));
            CHECK(testutil::peak(o.l) <= 1.0f);
            CHECK(testutil::peak(o.r) <= 1.0f);
            CHECK(testutil::peak(o.l) > 0.001f);
        }
    }
}

TEST_CASE("Engine: hostile and out-of-range parameters are survivable", "[engine]")
{
    const double nan = std::numeric_limits<double>::quiet_NaN();
    const float fnan = static_cast<float>(nan);
    Engine e;
    e.prepare(48000.0);
    EngineParams p = richParams();
    p.rootHz = fnan;
    p.scaleMode = 999;
    p.droneLevel = 50.0f;
    p.gravity = fnan;
    p.timeScale = 1e9f;
    p.snap = -4.0f;
    p.reverbSize = 7.0f;
    p.alignmentToleranceDeg = 1e6f;
    p.solarActivity = fnan;
    for (auto& pl : p.planets) {
        pl.enabled = true;
        pl.radius = fnan;
        pl.eccentricity = 9.0f;
        pl.phaseTurns = std::numeric_limits<float>::infinity();
        pl.level = 99.0f;
        pl.moons = 77;
    }
    const auto o = renderSeconds(e, p, 2.0, 48000.0, 128);
    REQUIRE(testutil::allFinite(o.l));
    REQUIRE(testutil::allFinite(o.r));
    CHECK(testutil::peak(o.l) <= 1.0f);
}

TEST_CASE("Engine: disabled planets are silent", "[engine]")
{
    Engine e;
    e.prepare(48000.0);
    EngineParams p;
    p.grainLevel = 0.0f;
    p.noiseLevel = 0.0f;
    const auto o = renderSeconds(e, p, 1.0, 48000.0);
    CHECK(testutil::peak(o.l) == 0.0f);
    CHECK(testutil::peak(o.r) == 0.0f);
}

TEST_CASE("Engine: orbital distance sets pitch through the period law", "[engine][pitch]")
{
    const double sr = 48000.0;
    auto freqFor = [&](double radius, float snap, int mode) {
        Engine e;
        e.prepare(sr);
        auto p = droneOnly();
        p.planets[0].radius = static_cast<float>(radius);
        p.snap = snap;
        p.scaleMode = mode;
        renderSeconds(e, p, 0.2, sr);
        return static_cast<double>(e.telemetry().planetFreqHz[0].load());
    };
    CHECK(freqFor(0.3, 0.0f, 0) == Catch::Approx(110.0).epsilon(0.002));
    CHECK(freqFor(0.2, 0.0f, 0) == Catch::Approx(110.0 * std::pow(1.5, 1.5)).epsilon(0.002));
    CHECK(freqFor(0.2, 1.0f, 0) == Catch::Approx(110.0 * 15.0 / 8.0).epsilon(0.002)); // Lydian 7th
    CHECK(freqFor(0.1, 0.0f, 0) > freqFor(0.5, 0.0f, 0));
}

TEST_CASE("Engine: orbits advance with Kepler's third law and Time Scale", "[engine][orbit]")
{
    const double sr = 48000.0;
    Engine e;
    e.prepare(sr);
    auto p = droneOnly();
    p.timeScale = 16.0f;
    renderSeconds(e, p, 4.0, sr);
    const double expected = std::fmod(16.0 * 4.0 / orbitalPeriodSec(kReferenceRadius), 1.0);
    CHECK(static_cast<double>(e.telemetry().planetAdvanceTurns[0].load()) == Catch::Approx(expected).margin(0.002));
    // Circular orbit: constant radius equal to the drag radius.
    CHECK(static_cast<double>(e.telemetry().planetR[0].load()) == Catch::Approx(kReferenceRadius).margin(1e-4));
}

TEST_CASE("Engine: a dragged planet round-trips through solveDrop and the published advance", "[engine][orbit]")
{
    const double sr = 48000.0;
    Engine e;
    e.prepare(sr);
    auto p = droneOnly();
    p.timeScale = 5.0f;
    p.planets[0].eccentricity = 0.5f;
    renderSeconds(e, p, 3.0, sr);
    // The UI drops the planet at a point; it converts it to (radius, phase) exactly like this.
    const double omega = 0.0; // planet 0
    const auto d = solveDrop(0.25, 1.0, 0.5, omega);
    const double advance = e.telemetry().planetAdvanceTurns[0].load();
    p.planets[0].radius = static_cast<float>(d.a);
    p.planets[0].phaseTurns = static_cast<float>(wrapTurns(d.meanAnomaly / testutil::kTwoPi - advance));
    // One chunk later the planet is at the dropped position (the orbit has moved a hair).
    p.timeScale = 0.0f;
    renderSeconds(e, p, 0.05, sr);
    const double x = e.telemetry().planetX[0].load(), y = e.telemetry().planetY[0].load();
    CHECK(std::hypot(x, y) == Catch::Approx(0.25).margin(0.01));
    CHECK(std::atan2(y, x) == Catch::Approx(1.0).margin(0.05));
}

TEST_CASE("Engine: gravity pulls neighbouring planets", "[engine][gravity]")
{
    const double sr = 48000.0;
    auto pullFor = [&](float gravity) {
        Engine e;
        e.prepare(sr);
        auto p = droneOnly();
        p.timeScale = 0.0f;
        p.gravity = gravity;
        p.planets[1] = p.planets[0];
        p.planets[1].radius = 0.32f;
        // Put planet 1 (periapsis direction 2.4 rad) at the same polar angle as planet 0.
        p.planets[1].phaseTurns = static_cast<float>(wrapTurns(-2.399963229728653 / testutil::kTwoPi));
        renderSeconds(e, p, 0.1, sr);
        return static_cast<double>(e.telemetry().planetPull[0].load());
    };
    CHECK(pullFor(0.0f) == 0.0);
    CHECK(pullFor(1.0f) > 0.5);
}

TEST_CASE("Engine: a rare alignment fires once, changes the mode and swells bells", "[engine][alignment]")
{
    const double sr = 48000.0;
    auto aligned = [&](bool align) {
        auto p = bellsOnly();
        p.timeScale = 0.0f; // freeze the orbits so the geometry is exact
        for (auto& pl : p.planets) pl = PlanetParams{};
        for (int i = 0; i < 3; ++i) {
            auto& pl = p.planets[static_cast<std::size_t>(i)];
            pl.enabled = true;
            pl.radius = 0.2f + 0.1f * static_cast<float>(i);
            pl.level = 0.8f;
            const double ph = align ? 0.3 - 2.399963229728653 * i / testutil::kTwoPi : 0.3;
            pl.phaseTurns = static_cast<float>(wrapTurns(ph));
        }
        return p;
    };
    {
        Engine e;
        e.prepare(sr);
        const auto o = renderSeconds(e, aligned(false), 4.0, sr);
        CHECK(e.telemetry().alignmentCount.load() == 0);
        CHECK(testutil::peak(o.l) == 0.0f); // bells only, nothing played
    }
    Engine e;
    e.prepare(sr);
    const auto p = aligned(true);
    const auto o = renderSeconds(e, p, 8.0, sr);
    CHECK(e.telemetry().alignmentCount.load() == 1); // hysteresis + cooldown: exactly once
    CHECK(e.telemetry().lastAlignmentType.load() == static_cast<int>(AlignmentType::Conjunction));
    CHECK(e.telemetry().lastAlignmentPlanets.load() == 3);
    CHECK(e.telemetry().targetMode.load() == 1);
    CHECK(e.telemetry().currentMode.load() == 1); // the 6 s crossfade has completed
    CHECK(testutil::rms(o.l, 48000 * 2, 48000 * 5) > 0.001); // chord swell
}

TEST_CASE("Engine: Force Alignment cycles the mode and swells a bell chord", "[engine][alignment]")
{
    const double sr = 48000.0;
    Engine e;
    e.prepare(sr);
    auto p = bellsOnly();
    p.timeScale = 0.0f;
    for (auto& pl : p.planets) pl.moons = 0;
    // Two planets cannot align (needs three), so nothing but the forced event can happen.
    p.planets[2].enabled = false;
    p.planets[3].enabled = false;
    CHECK(testutil::peak(renderSeconds(e, p, 1.0, sr).l) == 0.0f);
    CHECK(e.telemetry().targetMode.load() == 0);
    p.forceAlignment = true;
    const auto o = renderSeconds(e, p, 9.0, sr);
    CHECK(e.telemetry().alignmentCount.load() == 1);
    CHECK(e.telemetry().targetMode.load() == 1);
    CHECK(e.telemetry().currentMode.load() == 1);
    CHECK(e.telemetry().alignmentFlash.load() < 0.05f); // the flash has decayed again
    CHECK(testutil::rms(o.l, 48000 * 2, 48000 * 5) > 0.001);
    CHECK(testutil::allFinite(o.l));
    // Holding the force flag does not retrigger; a new rising edge does.
    renderSeconds(e, p, 1.0, sr);
    CHECK(e.telemetry().alignmentCount.load() == 1);
    p.forceAlignment = false;
    renderSeconds(e, p, 0.1, sr);
    p.forceAlignment = true;
    renderSeconds(e, p, 0.1, sr);
    CHECK(e.telemetry().alignmentCount.load() == 2);
    CHECK(e.telemetry().targetMode.load() == 2);
}

TEST_CASE("Engine: Scale Mode parameter crossfades without clicks", "[engine][mode]")
{
    const double sr = 48000.0;
    Engine e;
    e.prepare(sr);
    auto p = droneOnly();
    p.planets[0].radius = 0.22f;
    auto o = renderSeconds(e, p, 1.0, sr);
    const float steady = testutil::maxStep(o.l, 24000);
    p.scaleMode = 4;
    const auto o2 = renderSeconds(e, p, 5.0, sr);
    CHECK(e.telemetry().currentMode.load() == 4);
    CHECK(testutil::maxStep(o2.l) < 6.0f * steady + 0.02f);
    CHECK(testutil::allFinite(o2.l));
}

TEST_CASE("Engine: MIDI note-on transposes the whole system", "[engine][midi]")
{
    const double sr = 48000.0;
    auto ratio = [&](bool withNote, int note) {
        Engine e;
        e.prepare(sr);
        const auto p = droneOnly();
        if (withNote) e.noteOn(note, 1.0f);
        const auto o = renderSeconds(e, p, 5.0, sr);
        const std::size_t from = 48000 * 4;
        return binMagnitude(o.l, sr, 220.0, from) / std::max(1e-12, binMagnitude(o.l, sr, 110.0, from));
    };
    CHECK(ratio(false, 60) < 0.5);  // root 110 Hz: energy at 110 Hz, sub at 55 Hz
    CHECK(ratio(true, 60) < 0.5);   // C4 = neutral
    CHECK(ratio(true, 72) > 2.0);   // an octave up: fundamental 220 Hz
}

TEST_CASE("Engine: drone gate follows the keys when Drone Always On is off", "[engine][midi]")
{
    const double sr = 48000.0;
    Engine e;
    e.prepare(sr);
    auto p = droneOnly();
    p.droneAlwaysOn = false;
    auto o = renderSeconds(e, p, 3.0, sr);
    CHECK(testutil::rms(o.l, 48000 * 2) < 1e-4);
    CHECK(testutil::peak(o.l) < 1e-6f); // starts closed, no fade from a wrong state
    e.noteOn(60, 1.0f);
    o = renderSeconds(e, p, 4.0, sr);
    CHECK(testutil::rms(o.l, 48000 * 3) > 0.01);
    e.noteOff(60);
    o = renderSeconds(e, p, 8.0, sr);
    CHECK(testutil::rms(o.l, 48000 * 7) < 1e-3);
    // Always-on ignores the keyboard entirely.
    Engine f;
    f.prepare(sr);
    p.droneAlwaysOn = true;
    CHECK(testutil::rms(renderSeconds(f, p, 2.0, sr).l, 48000) > 0.01);
}

TEST_CASE("Engine: moons play a reproducible seeded note sequence", "[engine][moons]")
{
    const double sr = 48000.0;
    auto sequence = [&](int seed) {
        Engine e;
        e.prepare(sr);
        auto p = bellsOnly();
        p.seed = seed;
        p.timeScale = 8.0f;
        for (auto& pl : p.planets) pl.moons = 2;
        std::vector<float> notes;
        std::uint32_t seen = 0;
        std::vector<float> l(kControlBlock), r(kControlBlock);
        for (int i = 0; i < static_cast<int>(12.0 * sr / kControlBlock); ++i) {
            e.render(p, l.data(), r.data(), kControlBlock);
            const auto c = e.telemetry().moonNoteCount.load();
            if (c != seen) {
                seen = c;
                notes.push_back(e.telemetry().lastMoonNoteHz.load());
            }
        }
        return notes;
    };
    const auto a = sequence(5), b = sequence(5), c = sequence(6);
    CHECK(a.size() > 20);
    CHECK(a == b);
    CHECK(a != c);
    for (float f : a) {
        CHECK(f >= 80.0f);
        CHECK(f <= 6000.0f);
    }
}

TEST_CASE("Engine: moon notes come from the current scale", "[engine][moons]")
{
    const double sr = 48000.0;
    Engine e;
    e.prepare(sr);
    auto p = bellsOnly();
    p.timeScale = 8.0f;
    p.snap = 1.0f;
    p.planets[0].moons = 2;
    for (std::size_t i = 1; i < p.planets.size(); ++i) p.planets[i].enabled = false;
    p.planets[0].radius = 0.3f; // planet pitch = root = 110 Hz
    std::vector<float> l(kControlBlock), r(kControlBlock);
    std::uint32_t seen = 0;
    int checked = 0;
    for (int i = 0; i < static_cast<int>(12.0 * sr / kControlBlock); ++i) {
        e.render(p, l.data(), r.data(), kControlBlock);
        const auto c = e.telemetry().moonNoteCount.load();
        if (c == seen) continue;
        seen = c;
        const double f = e.telemetry().lastMoonNoteHz.load();
        // Express the note relative to the root (octave-reduced) and check it is a Lydian degree.
        double ratio = f / 110.0;
        while (ratio >= 2.0) ratio *= 0.5;
        while (ratio < 1.0) ratio *= 2.0;
        bool found = false;
        const auto& t = scaleTable(0);
        for (int k = 0; k < t.count; ++k) found = found || std::fabs(ratio - t.ratio[k]) < 1e-3 * t.ratio[k];
        CHECK(found);
        ++checked;
    }
    CHECK(checked > 5);
}

TEST_CASE("Engine: solar activity drives flares and texture", "[engine][solar]")
{
    const double sr = 48000.0;
    auto flares = [&](float activity) {
        Engine e;
        e.prepare(sr);
        EngineParams p; // no planets: only the (cheap) solar model runs
        p.solarActivity = activity;
        p.grainLevel = 0.0f;
        p.noiseLevel = 0.0f;
        std::vector<float> l(256), r(256);
        for (int i = 0; i < static_cast<int>(300.0 * sr / 256.0); ++i) e.render(p, l.data(), r.data(), 256);
        return e.telemetry().flareCount.load();
    };
    CHECK(flares(0.0f) == 0);
    CHECK(flares(1.0f) > 0);
}

TEST_CASE("Engine: abrupt planet drags do not click", "[engine][click]")
{
    const double sr = 48000.0;
    Engine e;
    e.prepare(sr);
    auto p = richParams();
    p.droneLevel = 1.0f;
    p.bellsLevel = 0.0f;
    p.grainLevel = 0.0f;
    p.noiseLevel = 0.0f;
    p.reverbMix = 0.0f;
    for (auto& pl : p.planets) pl.moons = 0;
    auto o = renderSeconds(e, p, 2.0, sr);
    const float steady = testutil::maxStep(o.l, 4800);
    // Teleport and toggle planets mid-stream.
    p.planets[0].radius = 0.52f;
    p.planets[1].phaseTurns = 0.9f;
    p.planets[2].enabled = false;
    p.planets[3].eccentricity = 0.9f;
    p.planets[3].level = 0.1f;
    const auto o2 = renderSeconds(e, p, 3.0, sr, 100);
    CHECK(testutil::allFinite(o2.l));
    CHECK(testutil::maxStep(o2.l) < 4.0f * steady + 0.03f);
    CHECK(testutil::maxStep(o2.r) < 4.0f * steady + 0.03f);
}

TEST_CASE("Engine: a seed change reseeds without breaking output", "[engine]")
{
    Engine e;
    e.prepare(48000.0);
    auto p = richParams();
    renderSeconds(e, p, 1.0, 48000.0);
    p.seed = 999;
    const auto o = renderSeconds(e, p, 1.0, 48000.0, 77);
    CHECK(testutil::allFinite(o.l));
    CHECK(testutil::peak(o.l) <= 1.0f);
}

TEST_CASE("Engine: reset returns to a fresh deterministic state", "[engine]")
{
    const double sr = 48000.0;
    Engine e;
    e.prepare(sr);
    const auto p = richParams();
    const auto a = renderSeconds(e, p, 1.0, sr);
    e.reset();
    const auto b = renderSeconds(e, p, 1.0, sr);
    CHECK(a.l == b.l);
}

TEST_CASE("Engine telemetry is published", "[engine][telemetry]")
{
    Engine e;
    e.prepare(48000.0);
    auto p = richParams();
    renderSeconds(e, p, 1.0, 48000.0);
    const auto& t = e.telemetry();
    CHECK(t.timeSec.load() == Catch::Approx(1.0).margin(0.01));
    CHECK(t.peakL.load() > 0.0f);
    CHECK(std::hypot(t.planetX[1].load(), t.planetY[1].load()) == Catch::Approx(t.planetR[1].load()).margin(1e-4));
    CHECK(std::string(Engine::alignmentName(1)) == "Conjunction");
}

// ---- Orbit clock (persisted orbital advance) -------------------------------------------------------------

namespace {
bool sameClock(const OrbitClock& a, const OrbitClock& b)
{
    for (std::size_t i = 0; i < a.size(); ++i)
        if (a[i] != b[i]) return false; // exact: the clock is restored bit for bit
    return true;
}

void renderControlTicks(Engine& e, const EngineParams& p, int ticks, int block)
{
    Out sink;
    append(e, p, sink, ticks * kControlBlock, block);
}
} // namespace

TEST_CASE("Engine orbit clock: a fresh engine reads all zeros", "[engine][orbitclock]")
{
    Engine e;
    e.prepare(48000.0);
    OrbitClock c;
    c.fill(0.5);
    REQUIRE(e.getOrbitClock(c));
    for (double v : c) CHECK(v == 0.0);
}

TEST_CASE("Engine orbit clock: a restored engine resumes at the same planet positions", "[engine][orbitclock]")
{
    const double sr = 48000.0;
    const auto p = richParams();
    for (int block : {1, 7, 32, 100, 512, 2048}) {
        INFO("block " << block);
        Engine a;
        a.prepare(sr);
        renderControlTicks(a, p, 1500, 512);
        OrbitClock saved{};
        REQUIRE(a.getOrbitClock(saved));
        bool anyAdvanced = false;
        for (double v : saved) anyAdvanced = anyAdvanced || v > 0.0;
        REQUIRE(anyAdvanced); // not vacuous

        Engine b;
        b.prepare(sr);
        b.setOrbitClock(saved);
        // Both engines advance 10 more control ticks; B is split into the block size under test.
        renderControlTicks(a, p, 10, 512);
        renderControlTicks(b, p, 10, block);
        const auto& ta = a.telemetry();
        const auto& tb = b.telemetry();
        for (int i = 0; i < kMaxPlanets; ++i) {
            CHECK(tb.planetAdvanceTurns[i].load() == ta.planetAdvanceTurns[i].load());
            CHECK(tb.planetX[i].load() == ta.planetX[i].load());
            CHECK(tb.planetY[i].load() == ta.planetY[i].load());
            CHECK(tb.planetAngle[i].load() == ta.planetAngle[i].load());
        }
        OrbitClock ca{}, cb{};
        REQUIRE(a.getOrbitClock(ca));
        REQUIRE(b.getOrbitClock(cb));
        CHECK(sameClock(ca, cb));
    }
}

TEST_CASE("Engine orbit clock: rendering after a restore is bit-identical for any host block size", "[engine][orbitclock]")
{
    const double sr = 48000.0;
    const auto p = richParams();
    Engine a;
    a.prepare(sr);
    renderControlTicks(a, p, 777, 512);
    OrbitClock saved{};
    REQUIRE(a.getOrbitClock(saved));

    Out ref;
    {
        Engine r;
        r.prepare(sr);
        r.setOrbitClock(saved);
        append(r, p, ref, 20000, 512);
    }
    for (int block : {1, 13, 64, 333, 4096}) {
        INFO("block " << block);
        Engine b;
        b.prepare(sr);
        b.setOrbitClock(saved);
        Out o;
        append(b, p, o, 20000, block);
        CHECK(o.l == ref.l);
        CHECK(o.r == ref.r);
    }
    // The clock really matters: an engine without it sounds different.
    Engine z;
    z.prepare(sr);
    Out zero;
    append(z, p, zero, 20000, 512);
    CHECK(zero.l != ref.l);
}

TEST_CASE("Engine orbit clock: a request is applied at the next control-grid boundary", "[engine][orbitclock]")
{
    const double sr = 48000.0;
    const auto p = richParams();
    OrbitClock target{};
    for (std::size_t i = 0; i < target.size(); ++i) target[i] = 0.1 + 0.1 * static_cast<double>(i);

    Engine ref;
    ref.prepare(sr);
    ref.setOrbitClock(target);
    renderControlTicks(ref, p, 1, 32); // applied, then one tick advanced
    OrbitClock expected{};
    REQUIRE(ref.getOrbitClock(expected));

    Engine e;
    e.prepare(sr);
    Out sink;
    append(e, p, sink, 10, 10); // mid-chunk
    e.setOrbitClock(target);
    OrbitClock pending{};
    REQUIRE(e.getOrbitClock(pending));
    CHECK(sameClock(pending, target)); // an unapplied request is what a state save must see
    append(e, p, sink, 22, 22); // completes the running chunk: the old clock keeps advancing
    OrbitClock mid{};
    REQUIRE(e.getOrbitClock(mid));
    CHECK(sameClock(mid, target)); // still pending
    append(e, p, sink, 32, 32); // next boundary: applied, then one tick advanced
    OrbitClock after{};
    REQUIRE(e.getOrbitClock(after));
    CHECK(sameClock(after, expected));
}

TEST_CASE("Engine orbit clock: a request made before prepare survives it", "[engine][orbitclock]")
{
    const double sr = 48000.0;
    const auto p = richParams();
    OrbitClock target{};
    target.fill(0.25);
    Engine e;
    e.setOrbitClock(target);
    e.prepare(sr); // prepare() resets the engine but must keep the pending request
    renderControlTicks(e, p, 1, 32);
    Engine ref;
    ref.prepare(sr);
    ref.setOrbitClock(target);
    renderControlTicks(ref, p, 1, 32);
    OrbitClock a{}, b{};
    REQUIRE(e.getOrbitClock(a));
    REQUIRE(ref.getOrbitClock(b));
    CHECK(sameClock(a, b));
    CHECK(a[0] > 0.25);
}

TEST_CASE("Engine orbit clock: invalid values are sanitised", "[engine][orbitclock]")
{
    const double sr = 48000.0;
    auto p = richParams();
    p.timeScale = 0.0f; // frozen orbits: the sanitised clock is read back unchanged
    OrbitClock bad{};
    bad[0] = std::numeric_limits<double>::quiet_NaN();
    bad[1] = std::numeric_limits<double>::infinity();
    bad[2] = -0.25;
    bad[3] = 1.75;
    bad[4] = 0.5;
    bad[5] = -std::numeric_limits<double>::infinity();
    Engine e;
    e.prepare(sr);
    e.setOrbitClock(bad);
    Out o;
    append(e, p, o, 4096, 512);
    CHECK(testutil::allFinite(o.l));
    OrbitClock c{};
    REQUIRE(e.getOrbitClock(c));
    CHECK(c[0] == 0.0);
    CHECK(c[1] == 0.0);
    CHECK(c[2] == Catch::Approx(0.75));
    CHECK(c[3] == Catch::Approx(0.75));
    CHECK(c[4] == 0.5);
    CHECK(c[5] == 0.0);
}

TEST_CASE("Engine orbit clock: reset returns the clock to zero", "[engine][orbitclock]")
{
    Engine e;
    e.prepare(48000.0);
    const auto p = richParams();
    renderControlTicks(e, p, 100, 512);
    e.reset();
    OrbitClock c{};
    REQUIRE(e.getOrbitClock(c));
    for (double v : c) CHECK(v == 0.0);
}
