// Performance MIDI (pitch bend, mod wheel, sustain pedal) through the real processor.
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "PluginTestUtils.h"

using namespace plugintest;
using Catch::Approx;

namespace {
constexpr double kSr = 48000.0;

struct TimedMsg {
    int pos;
    juce::MidiMessage msg;
};

// Delivers each message at its absolute sample position, in host blocks of `block` samples.
Rendered renderWithMidi(CartographerAudioProcessor& p, int total, int block, const std::vector<TimedMsg>& msgs)
{
    Rendered r;
    juce::AudioBuffer<float> buffer(2, block);
    for (int done = 0; done < total;) {
        const int n = std::min(block, total - done);
        buffer.setSize(2, n, false, false, true);
        buffer.clear();
        juce::MidiBuffer midi;
        for (const auto& m : msgs)
            if (m.pos >= done && m.pos < done + n) midi.addEvent(m.msg, m.pos - done);
        p.processBlock(buffer, midi);
        r.left.insert(r.left.end(), buffer.getReadPointer(0), buffer.getReadPointer(0) + n);
        r.right.insert(r.right.end(), buffer.getReadPointer(1), buffer.getReadPointer(1) + n);
        done += n;
    }
    return r;
}

juce::MemoryBlock stateOf(CartographerAudioProcessor& p)
{
    juce::MemoryBlock mb;
    p.getStateInformation(mb);
    return mb;
}

std::vector<TimedMsg> performanceMidi()
{
    using M = juce::MidiMessage;
    return {
        {100, M::noteOn(1, 60, 0.5f)},         {900, M::pitchWheel(1, 14000)},     {1500, M::controllerEvent(3, 1, 100)},
        {2000, M::controllerEvent(1, 64, 127)}, {3001, M::noteOn(5, 67, 1.0f)},     {5000, M::noteOff(1, 60)},
        {6000, M::noteOff(5, 67)},              {9000, M::controllerEvent(1, 64, 0)}, {12000, M::pitchWheel(2, 3000)},
        {15000, M::controllerEvent(1, 1, 0)},
    };
}
} // namespace

TEST_CASE("Pitch bend through the processor bends the system", "[plugin][midi]")
{
    CartographerAudioProcessor p;
    configureDroneOnly(p);
    prepare(p, kSr, 256);
    render(p, 12000, 256);
    REQUIRE(p.getTelemetry().planetFreqHz[0].load() == Approx(110.0).epsilon(1e-6));

    const auto r = renderWithMidi(p, 48000, 256, {{0, juce::MidiMessage::pitchWheel(1, 16383)}});
    CHECK(allFinite(r.left));
    CHECK(p.getTelemetry().planetFreqHz[0].load() == Approx(110.0 * std::exp2(2.0 / 12.0)).epsilon(1e-4));
    renderWithMidi(p, 48000, 256, {{0, juce::MidiMessage::pitchWheel(1, 8192)}});
    CHECK(p.getTelemetry().planetFreqHz[0].load() == Approx(110.0).epsilon(1e-6));
}

TEST_CASE("Mod wheel through the processor adds to Solar Activity and Gravity without touching the parameters", "[plugin][midi]")
{
    CartographerAudioProcessor p;
    prepare(p, kSr, 256);
    const float solar = raw(p, "solar_activity"), gravity = raw(p, "gravity");
    renderWithMidi(p, 48000, 256, {{0, juce::MidiMessage::controllerEvent(9, 1, 127)}});
    const auto& t = p.getTelemetry();
    CHECK(t.performanceModWheel.load() == Approx(1.0).margin(1e-4));
    CHECK(t.performanceSolarActivity.load() == Approx(std::min(1.0, solar + cartographer::kModSolarDepth)).margin(1e-4));
    CHECK(t.performanceGravity.load() == Approx(std::min(1.0, gravity + cartographer::kModGravityDepth)).margin(1e-4));
    CHECK(raw(p, "solar_activity") == solar);
    CHECK(raw(p, "gravity") == gravity);
}

TEST_CASE("Sustain pedal through the processor keeps a gated drone open", "[plugin][midi]")
{
    using M = juce::MidiMessage;
    auto level = [&](bool pedal) {
        CartographerAudioProcessor p;
        configureDroneOnly(p);
        setPlain(p, "drone_always_on", 0.0f);
        prepare(p, kSr, 256);
        std::vector<TimedMsg> msgs;
        if (pedal) msgs.push_back({0, M::controllerEvent(1, 64, 127)});
        msgs.push_back({10, M::noteOn(1, 60, 1.0f)});
        msgs.push_back({20, M::noteOff(1, 60)});
        const auto r = renderWithMidi(p, static_cast<int>(kSr * 8), 512, msgs);
        return rms(r.left, static_cast<std::size_t>(kSr * 7));
    };
    CHECK(level(true) > 0.01);
    CHECK(level(false) < 1e-3);
}

TEST_CASE("Performance MIDI is deterministic and independent of the host block size", "[plugin][midi]")
{
    const auto msgs = performanceMidi();
    auto run = [&](int block, bool withMidi) {
        CartographerAudioProcessor p;
        setPlain(p, "drone_always_on", 0.0f);
        prepare(p, kSr, block);
        return renderWithMidi(p, 20000, block, withMidi ? msgs : std::vector<TimedMsg>{});
    };
    const auto a = run(480, true);
    const auto b = run(480, true);
    const auto c = run(64, true);
    const auto d = run(7, true);
    REQUIRE(allFinite(a.left));
    CHECK(a.left == b.left);
    CHECK(a.right == b.right);
    CHECK(a.left == c.left);
    CHECK(a.right == c.right);
    CHECK(a.left == d.left);
    CHECK(a.right == d.right);
    const auto none = run(480, false);
    CHECK(a.left != none.left);
}

TEST_CASE("Performance MIDI is transient: saved state is unchanged by it", "[plugin][midi][state]")
{
    CartographerAudioProcessor played, quiet;
    prepare(played, kSr, 256);
    prepare(quiet, kSr, 256);
    renderWithMidi(played, 20000, 256, performanceMidi());
    renderWithMidi(quiet, 20000, 256, {});
    CHECK(stateOf(played) == stateOf(quiet));
    for (const auto& id : allExpectedIds(6)) CHECK(raw(played, id) == raw(quiet, id));

    // Loading a state does not touch the controllers either: they are not part of it.
    renderWithMidi(played, 24000, 256, {{0, juce::MidiMessage::controllerEvent(1, 1, 127)}});
    const auto saved = stateOf(quiet);
    played.setStateInformation(saved.getData(), static_cast<int>(saved.getSize()));
    renderWithMidi(played, 24000, 256, {});
    CHECK(played.getTelemetry().performanceModWheel.load() == Approx(1.0).margin(1e-4));
}

TEST_CASE("prepareToPlay clears the performance controllers", "[plugin][midi]")
{
    CartographerAudioProcessor p;
    prepare(p, kSr, 256);
    renderWithMidi(p, 24000, 256, {{0, juce::MidiMessage::pitchWheel(1, 16383)}, {1, juce::MidiMessage::controllerEvent(1, 1, 127)}});
    REQUIRE(p.getTelemetry().performanceBendSemitones.load() > 1.9f);
    prepare(p, kSr, 256);
    render(p, 4800, 256);
    CHECK(p.getTelemetry().performanceBendSemitones.load() == 0.0f);
    CHECK(p.getTelemetry().performanceModWheel.load() == 0.0f);
}
