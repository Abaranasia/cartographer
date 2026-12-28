#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cartographer/Scales.h>

#include "PluginTestUtils.h"

#include <algorithm>
#include <set>

using namespace plugintest;
namespace cp = cartographer::plugin;

TEST_CASE("Parameter IDs are the frozen contract, in order", "[plugin][params]")
{
    CartographerAudioProcessor p;
    const auto expected = allExpectedIds(cp::kNumPlanets);
    const auto& params = p.getParameters();
    REQUIRE(params.size() == static_cast<int>(expected.size()));
    CHECK(expected.size() == 61);
    CHECK(expected[54] == "comet_rate"); // appended after p6_moons
    CHECK(expected[55] == "comet_level");
    CHECK(expected[56] == "belt_level"); // appended after comet_level
    CHECK(expected[57] == "belt_radius");
    CHECK(expected[58] == "belt_count"); // the belt-ring trio comes last
    CHECK(expected[59] == "belt_size");
    CHECK(expected[60] == "belt_width");
    for (int i = 0; i < params.size(); ++i) {
        auto* withId = dynamic_cast<juce::AudioProcessorParameterWithID*>(params[i]);
        REQUIRE(withId != nullptr);
        INFO("index " << i);
        CHECK(withId->paramID.toStdString() == expected[static_cast<std::size_t>(i)]);
    }
}

TEST_CASE("IDs are lowercase, unique and versioned", "[plugin][params]")
{
    CartographerAudioProcessor p;
    std::set<std::string> seen;
    for (auto* base : p.getParameters()) {
        auto* withId = dynamic_cast<juce::AudioProcessorParameterWithID*>(base);
        REQUIRE(withId != nullptr);
        const auto id = withId->paramID.toStdString();
        INFO(id);
        CHECK(id == juce::String(id).toLowerCase().toStdString());
        CHECK(seen.insert(id).second);
        // The original 54 keep version hint 1; the comet parameters were added with hint 2, belt level/radius with hint 3
        // and the belt-ring trio with hint 4 (frozen literals on purpose).
        const bool isComet = id == "comet_rate" || id == "comet_level";
        const bool isBelt = id == "belt_level" || id == "belt_radius";
        const bool isBeltRing = id == "belt_count" || id == "belt_size" || id == "belt_width";
        CHECK(withId->getVersionHint() == (isBeltRing ? 4 : (isBelt ? 3 : (isComet ? 2 : 1))));
        CHECK(withId->getName(64).isNotEmpty());
    }
}

TEST_CASE("Defaults and ranges", "[plugin][params]")
{
    CartographerAudioProcessor p;
    CHECK(raw(p, "root") == 45.0f);
    CHECK(raw(p, "scale_mode") == 0.0f);
    CHECK(raw(p, "drone_always_on") == 1.0f);
    CHECK(raw(p, "time_scale") == Catch::Approx(1.0f));
    CHECK(raw(p, "snap") == 1.0f);
    CHECK(raw(p, "seed") == 1.0f);
    CHECK(raw(p, "force_alignment") == 0.0f);

    CHECK(raw(p, "comet_rate") == 0.0f); // comets are off by default
    CHECK(raw(p, "comet_level") == Catch::Approx(0.6f));
    CHECK(raw(p, "belt_level") == 0.0f); // the belt is off by default
    CHECK(raw(p, "belt_radius") == Catch::Approx(0.3f));
    CHECK(raw(p, "belt_count") == Catch::Approx(8.0f)); // JUCE reports the int default as 7.9999995
    CHECK(raw(p, "belt_size") == Catch::Approx(200.0f));
    CHECK(raw(p, "belt_width") == Catch::Approx(0.006f));

    auto range = [&](const char* id) { return param(p, id).getNormalisableRange(); };
    CHECK(range("time_scale").start == Catch::Approx(0.05f));
    CHECK(range("time_scale").end == Catch::Approx(8.0f));
    CHECK(range("seed").end == 9999.0f);
    CHECK(range("p3_moons").end == 2.0f);
    CHECK(range("p1_ecc").end == Catch::Approx(0.9f));
    CHECK(range("p1_radius").start == Catch::Approx(0.1f));
    CHECK(range("p1_radius").end == Catch::Approx(0.55f));
    CHECK(range("align_tolerance").start == Catch::Approx(2.0f));
    CHECK(range("align_tolerance").end == Catch::Approx(30.0f));
    CHECK(range("root").start == 24.0f);
    CHECK(range("comet_rate").start == 0.0f);
    CHECK(range("comet_rate").end == 1.0f);
    CHECK(range("comet_level").start == 0.0f);
    CHECK(range("comet_level").end == 1.0f);
    CHECK(range("belt_level").start == 0.0f);
    CHECK(range("belt_level").end == 1.0f);
    CHECK(range("belt_radius").start == Catch::Approx(0.1f));
    CHECK(range("belt_radius").end == Catch::Approx(0.55f));
    CHECK(range("belt_count").start == 1.0f);
    CHECK(range("belt_count").end == 24.0f);
    CHECK(range("belt_size").start == Catch::Approx(40.0f));
    CHECK(range("belt_size").end == Catch::Approx(600.0f));
    CHECK(range("belt_width").start == 0.0f);
    CHECK(range("belt_width").end == Catch::Approx(0.2f));

    for (int i = 0; i < cp::kNumPlanets; ++i) {
        const auto& d = cp::planetDefaults(i);
        CHECK(raw(p, planetId(i, "enable")) == (d.enabled ? 1.0f : 0.0f));
        CHECK(raw(p, planetId(i, "radius")) == Catch::Approx(d.radius));
        CHECK(raw(p, planetId(i, "phase")) == Catch::Approx(d.phase));
        CHECK(raw(p, planetId(i, "ecc")) == Catch::Approx(d.ecc));
        CHECK(raw(p, planetId(i, "moons")) == static_cast<float>(d.moons));
    }
}

TEST_CASE("Scale Mode choices mirror the core's modes", "[plugin][params]")
{
    CartographerAudioProcessor p;
    auto* choice = dynamic_cast<juce::AudioParameterChoice*>(p.getValueTreeState().getParameter("scale_mode"));
    REQUIRE(choice != nullptr);
    REQUIRE(choice->choices.size() == cartographer::kNumModes);
    for (int i = 0; i < cartographer::kNumModes; ++i) CHECK(choice->choices[i].toStdString() == cartographer::modeName(i));
}

TEST_CASE("Unit conversions", "[plugin][params]")
{
    CHECK(cp::rootNoteToHz(45.0) == Catch::Approx(110.0));
    CHECK(cp::rootNoteToHz(69.0) == Catch::Approx(440.0));
    CHECK(cp::masterDbToGain(0.0f) == Catch::Approx(1.0f));
    CHECK(cp::masterDbToGain(cp::kMasterMinDb) == 0.0f);
    CHECK(cp::masterDbToGain(6.0f) == Catch::Approx(1.9953f).epsilon(0.001));
}

TEST_CASE("readEngineParams maps the parameters to the engine snapshot", "[plugin][params]")
{
    CartographerAudioProcessor p;
    setPlain(p, "root", 57.0f);
    setPlain(p, "scale_mode", 3.0f);
    setPlain(p, "drone_always_on", 0.0f);
    setPlain(p, "seed", 1234.0f);
    setPlain(p, "master_volume", -6.0f);
    setPlain(p, "p2_radius", 0.41f);
    setPlain(p, "p2_moons", 2.0f);
    setPlain(p, "p2_enable", 0.0f);
    const auto e = p.readEngineParams();
    CHECK(e.rootHz == Catch::Approx(220.0f));
    CHECK(e.scaleMode == 3);
    CHECK_FALSE(e.droneAlwaysOn);
    CHECK(e.seed == 1234);
    CHECK(e.masterGain == Catch::Approx(0.5012f).epsilon(0.01));
    CHECK(e.planets[1].radius == Catch::Approx(0.41f));
    CHECK(e.planets[1].moons == 2);
    CHECK_FALSE(e.planets[1].enabled);
    CHECK(e.planets[0].enabled);
}

TEST_CASE("The comet parameters reach the engine snapshot", "[plugin][params][comet]")
{
    CartographerAudioProcessor p;
    const auto defaults = p.readEngineParams();
    CHECK(defaults.cometRate == 0.0f);
    CHECK(defaults.cometLevel == Catch::Approx(0.6f));
    setPlain(p, "comet_rate", 0.5f);
    setPlain(p, "comet_level", 0.2f);
    const auto e = p.readEngineParams();
    CHECK(e.cometRate == Catch::Approx(0.5f));
    CHECK(e.cometLevel == Catch::Approx(0.2f));
}

TEST_CASE("The belt parameters reach the engine snapshot", "[plugin][params][belt]")
{
    CartographerAudioProcessor p;
    const auto defaults = p.readEngineParams();
    CHECK(defaults.beltLevel == 0.0f);
    CHECK(defaults.beltRadius == Catch::Approx(0.3f));
    setPlain(p, "belt_level", 0.75f);
    setPlain(p, "belt_radius", 0.15f);
    const auto e = p.readEngineParams();
    CHECK(e.beltLevel == Catch::Approx(0.75f));
    CHECK(e.beltRadius == Catch::Approx(0.15f));
}

TEST_CASE("The belt-ring parameters reach the engine, clamp to their ranges and skew their knobs", "[plugin][params][belt]")
{
    CartographerAudioProcessor p;
    const auto defaults = p.readEngineParams();
    CHECK(defaults.beltCount == 8.0f);
    CHECK(defaults.beltSizeMs == Catch::Approx(200.0f));
    CHECK(defaults.beltWidth == Catch::Approx(0.006f));

    setPlain(p, "belt_count", 16.0f);
    setPlain(p, "belt_size", 90.0f);
    setPlain(p, "belt_width", 0.12f);
    const auto e = p.readEngineParams();
    CHECK(e.beltCount == 16.0f);
    CHECK(e.beltSizeMs == Catch::Approx(90.0f));
    CHECK(e.beltWidth == Catch::Approx(0.12f));

    // Out-of-range plain values clamp to the range, below and above.
    setPlain(p, "belt_count", 0.0f);
    setPlain(p, "belt_size", 5.0f);
    setPlain(p, "belt_width", -1.0f);
    auto lo = p.readEngineParams();
    CHECK(lo.beltCount == 1.0f);
    CHECK(lo.beltSizeMs == Catch::Approx(40.0f));
    CHECK(lo.beltWidth == 0.0f);
    setPlain(p, "belt_count", 99.0f);
    setPlain(p, "belt_size", 9000.0f);
    setPlain(p, "belt_width", 5.0f);
    auto hi = p.readEngineParams();
    CHECK(hi.beltCount == 24.0f);
    CHECK(hi.beltSizeMs == Catch::Approx(600.0f));
    CHECK(hi.beltWidth == Catch::Approx(0.2f));

    // The skew puts the default near the middle of the knob travel (without it, Width 0.006 would sit at 3%).
    CHECK(param(p, "belt_size").convertTo0to1(200.0f) == Catch::Approx(0.5f).margin(0.01));
    CHECK(param(p, "belt_width").convertTo0to1(0.03f) == Catch::Approx(0.5f).margin(0.01));
    CHECK(param(p, "belt_width").convertTo0to1(0.006f) > 0.2f);
    CHECK(param(p, "belt_width").convertTo0to1(0.006f) < 0.35f);
}
