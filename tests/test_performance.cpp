// Performance MIDI controls of the engine: pitch bend, mod wheel (CC1), velocity, sustain pedal (CC64),
// CC121 (reset all controllers) and CC123 (all notes off).
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cartographer/Engine.h>

#include "TestUtils.h"

#include <cmath>
#include <limits>
#include <vector>

using namespace cartographer;
using Catch::Approx;

namespace {
constexpr double kSr = 48000.0;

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

Out renderSeconds(Engine& e, const EngineParams& p, double seconds, double sr = kSr, int block = 256)
{
    Out o;
    append(e, p, o, static_cast<int>(seconds * sr), block);
    return o;
}

// Planet 0 only, circular orbit at the reference radius (exactly the root pitch), drone bus only.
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

EngineParams gatedDrone()
{
    auto p = droneOnly();
    p.droneAlwaysOn = false;
    return p;
}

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

double gate(const Engine& e) { return e.telemetry().droneGate.load(); }
double bend(const Engine& e) { return e.telemetry().performanceBendSemitones.load(); }
double freq0(const Engine& e) { return e.telemetry().planetFreqHz[0].load(); }

// A scripted MIDI event delivered at an absolute sample position.
struct Ev {
    enum Kind { NoteOn, NoteOff, Bend, CC } kind;
    int pos;
    int a;
    int b;
    float vel;
};

void apply(Engine& e, const Ev& ev)
{
    switch (ev.kind) {
        case Ev::NoteOn: e.noteOn(ev.a, ev.vel); break;
        case Ev::NoteOff: e.noteOff(ev.a); break;
        case Ev::Bend: e.pitchBend(ev.a); break;
        case Ev::CC: e.controlChange(ev.a, ev.b); break;
    }
}

// Renders like the plugin does: host blocks of `block` samples, each split at the event positions (events sorted).
Out renderWithEvents(Engine& e, const EngineParams& p, int total, int block, const std::vector<Ev>& evs)
{
    Out o;
    std::size_t next = 0;
    for (int b0 = 0; b0 < total; b0 += block) {
        const int b1 = std::min(total, b0 + block);
        int cursor = b0;
        while (next < evs.size() && evs[next].pos < b1) {
            if (evs[next].pos > cursor) {
                append(e, p, o, evs[next].pos - cursor, block);
                cursor = evs[next].pos;
            }
            apply(e, evs[next++]);
        }
        if (cursor < b1) append(e, p, o, b1 - cursor, block);
    }
    return o;
}
} // namespace

// ---------------------------------------------------------------------------------------------------- pitch bend

TEST_CASE("Performance: pitch bend range is +-2 semitones and centre is neutral", "[engine][midi][performance][bend]")
{
    Engine e;
    e.prepare(kSr);
    const auto p = droneOnly();
    renderSeconds(e, p, 0.5);
    REQUIRE(freq0(e) == Approx(110.0).epsilon(1e-9));
    REQUIRE(bend(e) == 0.0);

    e.pitchBend(16383);
    renderSeconds(e, p, 1.5);
    CHECK(bend(e) == Approx(2.0).margin(1e-4));
    CHECK(freq0(e) == Approx(110.0 * std::exp2(2.0 / 12.0)).epsilon(1e-5));

    e.pitchBend(0);
    renderSeconds(e, p, 1.5);
    CHECK(bend(e) == Approx(-2.0).margin(1e-4));
    CHECK(freq0(e) == Approx(110.0 * std::exp2(-2.0 / 12.0)).epsilon(1e-5));

    e.pitchBend(8192 + 4096); // about half way up: +1 semitone
    renderSeconds(e, p, 1.5);
    CHECK(bend(e) == Approx(1.0).margin(5e-3));

    e.pitchBend(8192); // centre: exactly neutral again
    renderSeconds(e, p, 3.0);
    CHECK(bend(e) == 0.0);
    CHECK(freq0(e) == Approx(110.0).epsilon(1e-9));
}

TEST_CASE("Performance: pitch bend is smoothed, not stepped", "[engine][midi][performance][bend]")
{
    Engine e;
    e.prepare(kSr);
    const auto p = droneOnly();
    renderSeconds(e, p, 0.2);
    e.pitchBend(16383);
    renderSeconds(e, p, 32.0 / kSr); // exactly one control chunk
    CHECK(bend(e) > 0.0);
    CHECK(bend(e) < 1.0);
}

TEST_CASE("Performance: pitch bend is clamped to the 14-bit range", "[engine][midi][performance][bend]")
{
    Engine e;
    e.prepare(kSr);
    const auto p = droneOnly();
    e.pitchBend(1000000);
    renderSeconds(e, p, 2.0);
    CHECK(bend(e) == Approx(2.0).margin(1e-4));
    e.pitchBend(-1000000);
    renderSeconds(e, p, 2.0);
    CHECK(bend(e) == Approx(-2.0).margin(1e-4));
    e.pitchBend(std::numeric_limits<int>::max());
    e.pitchBend(std::numeric_limits<int>::min());
    renderSeconds(e, p, 2.0);
    CHECK(bend(e) == Approx(-2.0).margin(1e-4));
}

TEST_CASE("Performance: pitch bend combines with the note transposition", "[engine][midi][performance][bend]")
{
    Engine e;
    e.prepare(kSr);
    const auto p = droneOnly();
    e.noteOn(67, 1.0f); // +7 semitones
    e.pitchBend(16383); // +2 semitones
    renderSeconds(e, p, 5.0);
    CHECK(freq0(e) == Approx(110.0 * std::exp2(9.0 / 12.0)).epsilon(1e-5));
    e.pitchBend(0);
    renderSeconds(e, p, 5.0);
    CHECK(freq0(e) == Approx(110.0 * std::exp2(5.0 / 12.0)).epsilon(1e-5));
}

TEST_CASE("Performance: bend moves the whole system and keeps its snapped intervals", "[engine][midi][performance][bend]")
{
    auto p = droneOnly();
    p.planets[1].enabled = true;
    p.planets[1].radius = 0.2f;
    p.planets[1].level = 1.0f;
    p.snap = 1.0f;
    Engine e;
    e.prepare(kSr);
    renderSeconds(e, p, 1.0);
    const double ratio0 = e.telemetry().planetFreqHz[1].load() / freq0(e);
    e.pitchBend(16383);
    renderSeconds(e, p, 3.0);
    const double ratio1 = e.telemetry().planetFreqHz[1].load() / freq0(e);
    CHECK(freq0(e) > 110.0 * 1.12);
    CHECK(ratio1 == Approx(ratio0).epsilon(1e-9));
}

TEST_CASE("Performance: bend is audible as a pitch change", "[engine][midi][performance][bend]")
{
    auto p = droneOnly();
    auto measure = [&](int value) {
        Engine e;
        e.prepare(kSr);
        e.pitchBend(value);
        const auto o = renderSeconds(e, p, 4.0);
        return testutil::estimateFrequencyHz(o.l, kSr, static_cast<std::size_t>(kSr * 3));
    };
    const double centre = measure(8192);
    const double up = measure(16383);
    INFO("centre " << centre << " up " << up);
    CHECK(up / centre == Approx(std::exp2(2.0 / 12.0)).epsilon(0.01));
}

// ---------------------------------------------------------------------------------------------------- mod wheel

TEST_CASE("Performance: mod wheel adds to Solar Activity and Gravity inside the engine", "[engine][midi][performance][mod]")
{
    Engine e;
    e.prepare(kSr);
    auto p = droneOnly();
    p.solarActivity = 0.3f;
    p.gravity = 0.2f;
    renderSeconds(e, p, 0.5);
    CHECK(e.telemetry().performanceModWheel.load() == 0.0f);
    CHECK(e.telemetry().performanceSolarActivity.load() == Approx(0.3).margin(1e-6));
    CHECK(e.telemetry().performanceGravity.load() == Approx(0.2).margin(1e-6));

    e.controlChange(1, 127);
    renderSeconds(e, p, 3.0);
    CHECK(e.telemetry().performanceModWheel.load() == Approx(1.0).margin(1e-5));
    CHECK(e.telemetry().performanceSolarActivity.load() == Approx(0.3 + kModSolarDepth).margin(1e-5));
    CHECK(e.telemetry().performanceGravity.load() == Approx(0.2 + kModGravityDepth).margin(1e-5));

    e.controlChange(1, 0);
    renderSeconds(e, p, 5.0);
    CHECK(e.telemetry().performanceSolarActivity.load() == Approx(0.3).margin(1e-6));
    CHECK(e.telemetry().performanceGravity.load() == Approx(0.2).margin(1e-6));
}

TEST_CASE("Performance: mod wheel offsets scale with the controller value", "[engine][midi][performance][mod]")
{
    Engine e;
    e.prepare(kSr);
    auto p = droneOnly();
    p.solarActivity = 0.0f;
    e.controlChange(1, 64);
    renderSeconds(e, p, 4.0);
    CHECK(e.telemetry().performanceModWheel.load() == Approx(64.0 / 127.0).margin(1e-5));
    CHECK(e.telemetry().performanceSolarActivity.load() == Approx(kModSolarDepth * 64.0 / 127.0).margin(1e-5));
}

TEST_CASE("Performance: mod wheel offsets are clamped to the valid range", "[engine][midi][performance][mod]")
{
    Engine e;
    e.prepare(kSr);
    auto p = droneOnly();
    p.solarActivity = 0.9f;
    p.gravity = 0.9f;
    e.controlChange(1, 127);
    renderSeconds(e, p, 4.0);
    CHECK(e.telemetry().performanceSolarActivity.load() == Approx(1.0).margin(1e-6));
    CHECK(e.telemetry().performanceGravity.load() == Approx(1.0).margin(1e-6));
    // Out-of-range controller data bytes are clamped, never extrapolated.
    e.controlChange(1, 100000);
    renderSeconds(e, p, 4.0);
    CHECK(e.telemetry().performanceModWheel.load() == Approx(1.0).margin(1e-5));
    e.controlChange(1, -50);
    renderSeconds(e, p, 6.0);
    CHECK(e.telemetry().performanceModWheel.load() == 0.0f);
    CHECK(e.telemetry().performanceSolarActivity.load() == Approx(0.9).margin(1e-6));
}

TEST_CASE("Performance: the mod wheel never lowers a parameter that is already above the range", "[engine][midi][performance][mod]")
{
    Engine e;
    e.prepare(kSr);
    auto p = droneOnly();
    p.gravity = 1.5f; // beyond the parameter range, but accepted by the core
    e.controlChange(1, 127);
    renderSeconds(e, p, 4.0);
    CHECK(e.telemetry().performanceGravity.load() == Approx(1.5).margin(1e-6));
}

TEST_CASE("Performance: mod wheel makes the solar model more active", "[engine][midi][performance][mod]")
{
    auto run = [&](int cc) {
        Engine e;
        e.prepare(kSr);
        auto p = droneOnly();
        p.solarActivity = 0.0f;
        e.controlChange(1, cc);
        renderSeconds(e, p, 20.0);
        return e.telemetry().solarIntensity.load();
    };
    CHECK(run(127) > run(0) + 0.1f);
}

// ---------------------------------------------------------------------------------------------------- velocity

TEST_CASE("Performance: velocity curve is bounded by a floor and by the current level", "[engine][midi][performance][velocity]")
{
    CHECK(velocityToGate(0.0) == Approx(kVelocityFloor));
    CHECK(velocityToGate(1.0) == Approx(1.0));
    CHECK(velocityToGate(0.5) == Approx(0.3 + 0.7 * 0.5));
    double prev = 0.0;
    for (int i = 0; i <= 100; ++i) {
        const double g = velocityToGate(i / 100.0);
        CHECK(g >= kVelocityFloor - 1e-12);
        CHECK(g <= 1.0);
        CHECK(g >= prev);
        prev = g;
    }
    CHECK(velocityToGate(-3.0) == Approx(kVelocityFloor));
    CHECK(velocityToGate(7.0) == Approx(1.0));
    CHECK(velocityToGate(std::numeric_limits<double>::quiet_NaN()) >= kVelocityFloor);
    CHECK(velocityToGate(std::numeric_limits<double>::quiet_NaN()) <= 1.0);
    CHECK(velocityToGate(std::numeric_limits<double>::infinity()) <= 1.0);
}

TEST_CASE("Performance: velocity scales the drone gate of a held-note session", "[engine][midi][performance][velocity]")
{
    auto settled = [&](float vel) {
        Engine e;
        e.prepare(kSr);
        const auto p = gatedDrone();
        renderSeconds(e, p, 0.2);
        e.noteOn(60, vel);
        renderSeconds(e, p, 8.0);
        return gate(e);
    };
    CHECK(settled(1.0f) == Approx(1.0).margin(1e-3));
    CHECK(settled(0.5f) == Approx(0.65).margin(1e-3));
    CHECK(settled(0.0f) == Approx(kVelocityFloor).margin(1e-3));
    CHECK(settled(0.0f) > 0.25); // a soft note is quiet, never silent
    CHECK(settled(5.0f) == Approx(1.0).margin(1e-3));
    CHECK(settled(std::numeric_limits<float>::quiet_NaN()) <= 1.0);
    CHECK(settled(std::numeric_limits<float>::quiet_NaN()) >= kVelocityFloor - 1e-3);
}

TEST_CASE("Performance: a softer note is quieter in the output", "[engine][midi][performance][velocity]")
{
    auto level = [&](float vel) {
        Engine e;
        e.prepare(kSr);
        const auto p = gatedDrone();
        renderSeconds(e, p, 0.2);
        e.noteOn(60, vel);
        const auto o = renderSeconds(e, p, 8.0);
        return testutil::rms(o.l, static_cast<std::size_t>(kSr * 7));
    };
    const double soft = level(0.1f), loud = level(1.0f);
    CHECK(soft > 0.2 * loud);
    CHECK(soft < 0.8 * loud);
}

TEST_CASE("Performance: velocity follows the key stack and is ignored with Drone Always On", "[engine][midi][performance][velocity]")
{
    Engine e;
    e.prepare(kSr);
    const auto p = gatedDrone();
    renderSeconds(e, p, 0.2);
    e.noteOn(60, 1.0f);
    e.noteOn(64, 0.0f);
    renderSeconds(e, p, 8.0);
    CHECK(gate(e) == Approx(kVelocityFloor).margin(1e-3));
    e.noteOff(64); // back to the first key and its velocity
    renderSeconds(e, p, 8.0);
    CHECK(gate(e) == Approx(1.0).margin(1e-3));

    Engine f;
    f.prepare(kSr);
    auto on = droneOnly();
    f.noteOn(60, 0.0f);
    renderSeconds(f, on, 4.0);
    CHECK(gate(f) == 1.0);
}

// ---------------------------------------------------------------------------------------------------- sustain

TEST_CASE("Performance: sustain keeps the gate open after note-off until released", "[engine][midi][performance][sustain]")
{
    Engine e;
    e.prepare(kSr);
    const auto p = gatedDrone();
    renderSeconds(e, p, 0.2);
    e.controlChange(64, 127);
    e.noteOn(60, 1.0f);
    renderSeconds(e, p, 4.0);
    e.noteOff(60);
    const auto held = renderSeconds(e, p, 8.0);
    CHECK(gate(e) > 0.99);
    CHECK(testutil::rms(held.l, static_cast<std::size_t>(kSr * 7)) > 0.01);
    e.controlChange(64, 0);
    renderSeconds(e, p, 8.0);
    CHECK(gate(e) < 0.01);
}

TEST_CASE("Performance: sustain edge cases", "[engine][midi][performance][sustain]")
{
    const auto p = gatedDrone();

    SECTION("pedal down with no notes opens nothing")
    {
        Engine e;
        e.prepare(kSr);
        renderSeconds(e, p, 0.2);
        e.controlChange(64, 127);
        renderSeconds(e, p, 4.0);
        CHECK(gate(e) < 0.01);
    }
    SECTION("releasing the pedal while keys are still held keeps the gate open")
    {
        Engine e;
        e.prepare(kSr);
        renderSeconds(e, p, 0.2);
        e.noteOn(60, 1.0f);
        e.controlChange(64, 127);
        renderSeconds(e, p, 2.0);
        e.controlChange(64, 0);
        renderSeconds(e, p, 8.0);
        CHECK(gate(e) > 0.99);
        e.noteOff(60);
        renderSeconds(e, p, 8.0);
        CHECK(gate(e) < 0.01);
    }
    SECTION("keys played while the pedal is down are sustained")
    {
        Engine e;
        e.prepare(kSr);
        renderSeconds(e, p, 0.2);
        e.controlChange(64, 127);
        renderSeconds(e, p, 0.5);
        e.noteOn(60, 1.0f);
        e.noteOn(64, 1.0f);
        e.noteOff(60);
        e.noteOff(64);
        renderSeconds(e, p, 8.0);
        CHECK(gate(e) > 0.99);
    }
    SECTION("a key held when the pedal goes down is sustained after its release")
    {
        Engine e;
        e.prepare(kSr);
        renderSeconds(e, p, 0.2);
        e.noteOn(60, 1.0f);
        renderSeconds(e, p, 2.0);
        e.controlChange(64, 127);
        e.noteOff(60);
        renderSeconds(e, p, 8.0);
        CHECK(gate(e) > 0.99);
        e.controlChange(64, 0);
        renderSeconds(e, p, 8.0);
        CHECK(gate(e) < 0.01);
    }
    SECTION("the pedal threshold is 64")
    {
        Engine e;
        e.prepare(kSr);
        renderSeconds(e, p, 0.2);
        e.controlChange(64, 63);
        e.noteOn(60, 1.0f);
        e.noteOff(60);
        renderSeconds(e, p, 8.0);
        CHECK(gate(e) < 0.01);
        e.controlChange(64, 64);
        e.noteOn(60, 1.0f);
        e.noteOff(60);
        renderSeconds(e, p, 8.0);
        CHECK(gate(e) > 0.99);
    }
    SECTION("a note released before the pedal went down is not sustained")
    {
        Engine e;
        e.prepare(kSr);
        renderSeconds(e, p, 0.2);
        e.noteOn(60, 1.0f);
        renderSeconds(e, p, 2.0);
        e.noteOff(60);
        e.controlChange(64, 127);
        renderSeconds(e, p, 8.0);
        CHECK(gate(e) < 0.01);
    }
    SECTION("sustain does not change anything with Drone Always On")
    {
        Engine e;
        e.prepare(kSr);
        auto on = droneOnly();
        e.controlChange(64, 127);
        renderSeconds(e, on, 2.0);
        CHECK(gate(e) == 1.0);
    }
}

// ---------------------------------------------------------------------------------------------------- resets

TEST_CASE("Performance: CC123 closes the gate and CC121 resets the controllers", "[engine][midi][performance][reset]")
{
    const auto p = gatedDrone();
    SECTION("all notes off releases held and sustained notes")
    {
        Engine e;
        e.prepare(kSr);
        renderSeconds(e, p, 0.2);
        e.noteOn(60, 1.0f);
        e.noteOn(64, 1.0f);
        renderSeconds(e, p, 4.0);
        REQUIRE(gate(e) > 0.99);
        e.controlChange(123, 0);
        renderSeconds(e, p, 8.0);
        CHECK(gate(e) < 0.01);

        e.controlChange(64, 127);
        e.noteOn(60, 1.0f);
        e.noteOff(60);
        renderSeconds(e, p, 4.0);
        REQUIRE(gate(e) > 0.99);
        e.controlChange(123, 0);
        renderSeconds(e, p, 8.0);
        CHECK(gate(e) < 0.01);
    }
    SECTION("all sound off (CC120) behaves like all notes off")
    {
        Engine e;
        e.prepare(kSr);
        renderSeconds(e, p, 0.2);
        e.noteOn(60, 1.0f);
        renderSeconds(e, p, 4.0);
        e.controlChange(120, 0);
        renderSeconds(e, p, 8.0);
        CHECK(gate(e) < 0.01);
    }
    SECTION("reset all controllers centres the bend, zeroes the wheel and lifts the pedal")
    {
        Engine e;
        e.prepare(kSr);
        auto q = p;
        q.solarActivity = 0.2f;
        renderSeconds(e, q, 0.2);
        e.pitchBend(16383);
        e.controlChange(1, 127);
        e.controlChange(64, 127);
        e.noteOn(60, 1.0f);
        e.noteOff(60);
        renderSeconds(e, q, 4.0);
        REQUIRE(bend(e) > 1.9);
        REQUIRE(gate(e) > 0.99);
        e.controlChange(121, 0);
        renderSeconds(e, q, 8.0);
        CHECK(bend(e) == Approx(0.0).margin(1e-6));
        CHECK(e.telemetry().performanceModWheel.load() == Approx(0.0).margin(1e-6));
        CHECK(e.telemetry().performanceSolarActivity.load() == Approx(0.2).margin(1e-6));
        CHECK(gate(e) < 0.01);
    }
    SECTION("reset all controllers leaves held keys and the transposition alone")
    {
        Engine e;
        e.prepare(kSr);
        auto q = p;
        renderSeconds(e, q, 0.2);
        e.noteOn(67, 1.0f);
        e.controlChange(121, 0);
        renderSeconds(e, q, 8.0);
        CHECK(gate(e) > 0.99);
        CHECK(freq0(e) == Approx(110.0 * std::exp2(7.0 / 12.0)).epsilon(1e-5));
    }
}

TEST_CASE("Performance: unknown controllers are ignored", "[engine][midi][performance]")
{
    const auto p = droneOnly();
    Engine a, b;
    a.prepare(kSr);
    b.prepare(kSr);
    for (const int cc : {0, 2, 7, 10, 11, 74, 91, 119, 122, 124, 127, 128, 1000, -1}) a.controlChange(cc, 127);
    const auto oa = renderSeconds(a, p, 1.0);
    const auto ob = renderSeconds(b, p, 1.0);
    CHECK(oa.l == ob.l);
    CHECK(oa.r == ob.r);
}

TEST_CASE("Performance: reset() and prepare() clear the controllers", "[engine][midi][performance][reset]")
{
    const auto p = gatedDrone();
    Engine fresh;
    fresh.prepare(kSr);
    const auto expected = renderSeconds(fresh, p, 1.0);

    Engine e;
    e.prepare(kSr);
    e.pitchBend(16383);
    e.controlChange(1, 127);
    e.controlChange(64, 127);
    e.noteOn(72, 0.1f);
    renderSeconds(e, p, 2.0);
    e.reset();
    const auto afterReset = renderSeconds(e, p, 1.0);
    CHECK(afterReset.l == expected.l);
    CHECK(afterReset.r == expected.r);
    CHECK(bend(e) == 0.0);
    CHECK(e.telemetry().performanceModWheel.load() == 0.0f);

    e.pitchBend(0);
    e.controlChange(1, 127);
    e.controlChange(64, 127);
    e.prepare(kSr);
    const auto afterPrepare = renderSeconds(e, p, 1.0);
    CHECK(afterPrepare.l == expected.l);
    CHECK(afterPrepare.r == expected.r);
}

// ------------------------------------------------------------------------------------------- determinism and safety

namespace {
std::vector<Ev> timeline()
{
    return {
        {Ev::NoteOn, 100, 60, 0, 0.5f},     {Ev::Bend, 1000, 12000, 0, 0.0f},   {Ev::CC, 1500, 1, 100, 0.0f},
        {Ev::CC, 2000, 64, 127, 0.0f},      {Ev::NoteOn, 3001, 67, 0, 1.0f},    {Ev::NoteOff, 5000, 60, 0, 0.0f},
        {Ev::NoteOff, 6000, 67, 0, 0.0f},   {Ev::CC, 9000, 64, 0, 0.0f},        {Ev::Bend, 10000, 3000, 0, 0.0f},
        {Ev::CC, 11000, 1, 0, 0.0f},        {Ev::CC, 12000, 1, 127, 0.0f},      {Ev::CC, 15000, 121, 0, 0.0f},
        {Ev::NoteOn, 20000, 48, 0, 0.2f},   {Ev::Bend, 21000, 16383, 0, 0.0f},  {Ev::CC, 25000, 123, 0, 0.0f},
    };
}
} // namespace

TEST_CASE("Performance: output is bit-identical for any host block size", "[engine][midi][performance][determinism]")
{
    const double sr = 44100.0;
    auto p = richParams();
    p.droneAlwaysOn = false;
    const int total = 30000;
    const auto evs = timeline();
    Engine ref;
    ref.prepare(sr);
    const auto a = renderWithEvents(ref, p, total, total, evs);
    REQUIRE(testutil::allFinite(a.l));
    CHECK(testutil::rms(a.l, 2000) > 1e-4);
    for (const int block : {1, 7, 32, 33, 333, 4096}) {
        Engine e;
        e.prepare(sr);
        const auto b = renderWithEvents(e, p, total, block, evs);
        INFO("block " << block);
        CHECK(a.l == b.l);
        CHECK(a.r == b.r);
    }
}

TEST_CASE("Performance: events are quantised to the 32-sample control grid", "[engine][midi][performance][determinism]")
{
    // Everything that lands inside one control chunk takes effect at the same boundary, wherever in the chunk it is.
    auto run = [&](int offset) {
        Engine e;
        e.prepare(kSr);
        auto p = richParams();
        p.droneAlwaysOn = false;
        const std::vector<Ev> evs = {
            {Ev::NoteOn, 32 + offset, 64, 0, 0.3f},
            {Ev::Bend, 32 + offset, 14000, 0, 0.0f},
            {Ev::CC, 32 + offset, 1, 90, 0.0f},
            {Ev::CC, 32 + offset, 64, 127, 0.0f},
        };
        return renderWithEvents(e, p, 24000, 256, evs);
    };
    // Rendering is per-sample, so a gate or transposition applied at the boundary gives the same audio.
    const auto a = run(1), b = run(31);
    CHECK(a.l == b.l);
    CHECK(a.r == b.r);
    // Events at a later chunk are a different timeline: the output must differ (the events do have an effect).
    const auto c = run(32 * 100);
    CHECK(a.l != c.l);
}

TEST_CASE("Performance: extreme MIDI input keeps the output finite and bounded", "[engine][midi][performance][safety]")
{
    auto p = richParams();
    p.droneAlwaysOn = false;
    p.gravity = 1.0f;
    p.solarActivity = 1.0f;
    Engine e;
    e.prepare(kSr);
    const float nan = std::numeric_limits<float>::quiet_NaN();
    const float inf = std::numeric_limits<float>::infinity();
    const int big = std::numeric_limits<int>::max();
    const int small = std::numeric_limits<int>::min();
    Out o;
    const float vels[] = {nan, inf, -inf, -1.0f, 5.0f, 0.0f};
    int i = 0;
    for (const int note : {small, -1, 0, 127, 128, big}) {
        e.noteOn(note, vels[i++ % 6]);
        e.pitchBend(i % 2 ? big : small);
        e.controlChange(1, i % 2 ? big : small);
        e.controlChange(64, i % 2 ? big : small);
        e.controlChange(small, big);
        e.controlChange(121 + (i % 3) * 1, big);
        append(e, p, o, 4800, 100);
        e.noteOff(note);
    }
    e.controlChange(123, small);
    append(e, p, o, 4800, 480);
    REQUIRE(testutil::allFinite(o.l));
    REQUIRE(testutil::allFinite(o.r));
    CHECK(testutil::peak(o.l) <= 1.0f);
    CHECK(testutil::peak(o.r) <= 1.0f);
    CHECK(std::isfinite(freq0(e)));
    CHECK(std::isfinite(bend(e)));
}
