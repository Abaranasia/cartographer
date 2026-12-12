#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "PluginTestUtils.h"
#include "StarChart.h"

#include <chrono>

using namespace plugintest;
namespace cp = cartographer::plugin;

TEST_CASE("Only a stereo output bus is supported", "[plugin][audio]")
{
    CartographerAudioProcessor p;
    juce::AudioProcessor::BusesLayout stereo, mono, withInput;
    stereo.outputBuses.add(juce::AudioChannelSet::stereo());
    mono.outputBuses.add(juce::AudioChannelSet::mono());
    withInput.outputBuses.add(juce::AudioChannelSet::stereo());
    withInput.inputBuses.add(juce::AudioChannelSet::stereo());
    CHECK(p.isBusesLayoutSupported(stereo));
    CHECK_FALSE(p.isBusesLayoutSupported(mono));
    CHECK_FALSE(p.isBusesLayoutSupported(withInput));
    CHECK(p.acceptsMidi());
    CHECK_FALSE(p.producesMidi());
}

TEST_CASE("Default patch is a finite, bounded, audible drone at every rate and block size", "[plugin][audio]")
{
    for (double sr : kRates) {
        for (int block : kBlocks) {
            CartographerAudioProcessor p;
            prepare(p, sr, block);
            const int total = block == 1 ? static_cast<int>(sr * 0.2) : static_cast<int>(sr * 1.5);
            const auto r = render(p, total, block);
            INFO("sr " << sr << " block " << block);
            REQUIRE(allFinite(r.left));
            REQUIRE(allFinite(r.right));
            CHECK(peak(r.left) <= 1.0f);
            CHECK(peak(r.right) <= 1.0f);
            CHECK(rms(r.left, static_cast<std::size_t>(total / 2)) > 0.005);
        }
    }
}

TEST_CASE("Output does not depend on the host block size", "[plugin][audio]")
{
    CartographerAudioProcessor a, b;
    prepare(a, 48000.0, 480);
    prepare(b, 48000.0, 64);
    const auto ra = render(a, 9600, 480);
    const auto rb = render(b, 9600, 64);
    CHECK(ra.left == rb.left);
    CHECK(ra.right == rb.right);
}

TEST_CASE("Orbital radius automation changes the pitch (period law)", "[plugin][audio]")
{
    CartographerAudioProcessor p;
    configureDroneOnly(p);
    setPlain(p, "snap", 0.0f);
    setPlain(p, "p1_radius", 0.2f);
    prepare(p, 48000.0, 256);
    render(p, 12000, 256);
    const double f = p.getTelemetry().planetFreqHz[0].load();
    CHECK(f == Catch::Approx(110.0 * std::pow(1.5, 1.5)).epsilon(0.003));
    setPlain(p, "p1_radius", 0.3f);
    render(p, 12000, 256);
    CHECK(p.getTelemetry().planetFreqHz[0].load() == Catch::Approx(110.0).epsilon(0.003));
}

TEST_CASE("MIDI note-on transposes the whole system and is sample-accurate in a block", "[plugin][audio]")
{
    auto ratio = [](int note) {
        CartographerAudioProcessor p;
        configureDroneOnly(p);
        prepare(p, 48000.0, 512);
        juce::MidiBuffer midi;
        midi.addEvent(juce::MidiMessage::noteOn(1, note, 1.0f), 100);
        const auto r = render(p, 48000 * 5, 512, midi);
        const std::size_t from = 48000 * 4;
        return binMagnitude(r.left, 48000.0, 220.0, from) / std::max(1e-12, binMagnitude(r.left, 48000.0, 110.0, from));
    };
    CHECK(ratio(60) < 0.5);
    CHECK(ratio(72) > 2.0);
}

TEST_CASE("Drone Always On off: silent until a key is held", "[plugin][audio]")
{
    CartographerAudioProcessor p;
    configureDroneOnly(p);
    setPlain(p, "drone_always_on", 0.0f);
    prepare(p, 48000.0, 512);
    CHECK(peak(render(p, 48000, 512).left) < 1e-6f);
    juce::MidiBuffer on;
    on.addEvent(juce::MidiMessage::noteOn(1, 60, 1.0f), 0);
    CHECK(rms(render(p, 48000 * 3, 512, on).left, 48000 * 2) > 0.01);
    juce::MidiBuffer off;
    off.addEvent(juce::MidiMessage::noteOff(1, 60), 0);
    CHECK(rms(render(p, 48000 * 8, 512, off).left, 48000 * 7) < 1e-3);
}

TEST_CASE("Force Alignment triggers one event and a mode change", "[plugin][audio]")
{
    CartographerAudioProcessor p;
    prepare(p, 48000.0, 256);
    render(p, 4800, 256);
    CHECK(p.getTelemetry().alignmentCount.load() == 0);
    setPlain(p, "force_alignment", 1.0f);
    render(p, 4800, 256);
    setPlain(p, "force_alignment", 0.0f);
    render(p, 4800, 256);
    CHECK(p.getTelemetry().alignmentCount.load() == 1);
    CHECK(p.getTelemetry().targetMode.load() == 1);
}

TEST_CASE("Dragging a planet writes radius/phase that round-trip through the parameters", "[plugin][audio][drag]")
{
    CartographerAudioProcessor p;
    prepare(p, 48000.0, 256);
    setPlain(p, "time_scale", 8.0f);
    render(p, 48000, 256); // let the orbits advance so the phase compensation matters
    cp::StarChart chart(p);
    chart.setSize(600, 600);
    for (int planet : {0, 2}) {
        for (juce::Point<double> target : {juce::Point<double>(0.3, 0.2), juce::Point<double>(-0.25, -0.1), juce::Point<double>(0.0, 0.45)}) {
            chart.dragPlanetTo(planet, target);
            const auto pos = chart.planetMapPosition(planet);
            INFO("planet " << planet << " target " << target.x << "," << target.y);
            CHECK(pos.x == Catch::Approx(target.x).margin(2e-3));
            CHECK(pos.y == Catch::Approx(target.y).margin(2e-3));
        }
    }
    // After the engine runs on, its own position matches the one the UI derives from the same parameters.
    chart.dragPlanetTo(1, {0.28, -0.12});
    render(p, 4800, 256);
    const auto ui = chart.planetMapPosition(1);
    CHECK(p.getTelemetry().planetX[1].load() == Catch::Approx(ui.x).margin(0.01));
    CHECK(p.getTelemetry().planetY[1].load() == Catch::Approx(ui.y).margin(0.01));
    // Out-of-range drags clamp to the allowed orbit radii.
    chart.dragPlanetTo(0, {5.0, 0.0});
    CHECK(raw(p, "p1_radius") == Catch::Approx(0.55f));
    chart.dragPlanetTo(0, {0.001, 0.0});
    CHECK(raw(p, "p1_radius") == Catch::Approx(0.1f));
}

TEST_CASE("Moves made through the chart are reported as parameter changes to the host", "[plugin][audio][drag]")
{
    struct Listener : juce::AudioProcessorParameter::Listener {
        int changes = 0;
        void parameterValueChanged(int, float) override { ++changes; }
        void parameterGestureChanged(int, bool) override {}
    } listener;
    CartographerAudioProcessor p;
    auto& radius = param(p, "p1_radius");
    radius.addListener(&listener);
    cp::StarChart chart(p);
    chart.setSize(600, 600);
    chart.dragPlanetTo(0, {0.4, 0.1});
    radius.removeListener(&listener);
    CHECK(listener.changes >= 1);
}

TEST_CASE("Rendering stays within a realtime budget (release builds)", "[plugin][cpu]")
{
#ifdef NDEBUG
    CartographerAudioProcessor p;
    setPlain(p, "p5_enable", 1.0f);
    setPlain(p, "p6_enable", 1.0f);
    for (int i = 0; i < 6; ++i) setPlain(p, planetId(i, "moons"), 2.0f);
    setPlain(p, "solar_activity", 1.0f);
    prepare(p, 48000.0, 256);
    const auto t0 = std::chrono::steady_clock::now();
    const auto r = render(p, 48000 * 5, 256);
    const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    INFO("5 s of audio rendered in " << secs << " s");
    CHECK(secs < 2.5); // at least 2x realtime on a busy full-load patch
    CHECK(allFinite(r.left));
#else
    SUCCEED("CPU budget is only asserted in optimised builds");
#endif
}
