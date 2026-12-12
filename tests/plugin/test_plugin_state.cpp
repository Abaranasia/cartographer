#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "PluginTestUtils.h"

using namespace plugintest;
namespace cp = cartographer::plugin;

namespace {
juce::MemoryBlock saveState(CartographerAudioProcessor& p)
{
    juce::MemoryBlock mb;
    p.getStateInformation(mb);
    return mb;
}
} // namespace

TEST_CASE("State round-trips every parameter", "[plugin][state]")
{
    CartographerAudioProcessor a, defaults, b;
    setPlain(a, "root", 52.0f);
    setPlain(a, "scale_mode", 4.0f);
    setPlain(a, "drone_always_on", 0.0f);
    setPlain(a, "drone_level", 0.31f);
    setPlain(a, "bells_level", 0.22f);
    setPlain(a, "moons_mix", 0.13f);
    setPlain(a, "grain_level", 0.44f);
    setPlain(a, "noise_level", 0.55f);
    setPlain(a, "solar_activity", 0.66f);
    setPlain(a, "gravity", 0.77f);
    setPlain(a, "time_scale", 3.3f);
    setPlain(a, "snap", 0.25f);
    setPlain(a, "reverb_mix", 0.45f);
    setPlain(a, "reverb_size", 0.35f);
    setPlain(a, "master_volume", -12.5f);
    setPlain(a, "align_tolerance", 17.0f);
    setPlain(a, "seed", 4321.0f);
    for (int i = 0; i < cp::kNumPlanets; ++i) {
        setPlain(a, planetId(i, "enable"), i % 2 == 0 ? 0.0f : 1.0f);
        setPlain(a, planetId(i, "radius"), 0.12f + 0.07f * static_cast<float>(i));
        setPlain(a, planetId(i, "phase"), 0.1f + 0.13f * static_cast<float>(i));
        setPlain(a, planetId(i, "ecc"), 0.05f + 0.13f * static_cast<float>(i));
        setPlain(a, planetId(i, "level"), 0.3f + 0.1f * static_cast<float>(i));
        setPlain(a, planetId(i, "moons"), static_cast<float>(i % 3));
    }
    // The test must not pass vacuously: the values really differ from the defaults.
    int differing = 0;
    for (const auto& id : allExpectedIds(cp::kNumPlanets)) differing += raw(a, id) != raw(defaults, id) ? 1 : 0;
    CHECK(differing > 40);

    const auto blob = saveState(a);
    b.setStateInformation(blob.getData(), static_cast<int>(blob.getSize()));
    for (const auto& id : allExpectedIds(cp::kNumPlanets)) {
        INFO(id);
        CHECK(raw(b, id) == Catch::Approx(raw(a, id)).epsilon(1e-6));
    }
}

TEST_CASE("Planet positions persist and the saved XML carries a schema version", "[plugin][state]")
{
    CartographerAudioProcessor a, b;
    setPlain(a, "p1_radius", 0.47f);
    setPlain(a, "p1_phase", 0.83f);
    const auto blob = saveState(a);
    const auto xml = juce::AudioProcessor::getXmlFromBinary(blob.getData(), static_cast<int>(blob.getSize()));
    REQUIRE(xml != nullptr);
    CHECK(xml->getIntAttribute("schemaVersion", 0) == cp::kStateSchemaVersion);
    b.setStateInformation(blob.getData(), static_cast<int>(blob.getSize()));
    CHECK(raw(b, "p1_radius") == Catch::Approx(0.47f));
    CHECK(raw(b, "p1_phase") == Catch::Approx(0.83f));
}

TEST_CASE("Loading restored state reproduces the same audio", "[plugin][state]")
{
    CartographerAudioProcessor a, b;
    setPlain(a, "seed", 77.0f);
    setPlain(a, "p3_phase", 0.9f);
    setPlain(a, "p1_moons", 2.0f);
    const auto blob = saveState(a);
    b.setStateInformation(blob.getData(), static_cast<int>(blob.getSize()));
    prepare(a, 48000.0, 256);
    prepare(b, 48000.0, 256);
    const auto ra = render(a, 12000, 256);
    const auto rb = render(b, 12000, 256);
    CHECK(ra.left == rb.left);
    CHECK(ra.right == rb.right);
}

TEST_CASE("Invalid state data is ignored", "[plugin][state]")
{
    CartographerAudioProcessor p;
    setPlain(p, "root", 50.0f);
    p.setStateInformation(nullptr, 0);
    const char junk[] = "not a state blob";
    p.setStateInformation(junk, static_cast<int>(sizeof(junk)));
    juce::XmlElement wrong("SomethingElse");
    juce::MemoryBlock mb;
    juce::AudioProcessor::copyXmlToBinary(wrong, mb);
    p.setStateInformation(mb.getData(), static_cast<int>(mb.getSize()));
    CHECK(raw(p, "root") == 50.0f);
}

TEST_CASE("A preset missing newer parameters keeps their defaults", "[plugin][state]")
{
    CartographerAudioProcessor a, fresh, b;
    setPlain(a, "p6_radius", 0.5f);
    setPlain(a, "p6_level", 0.2f);
    setPlain(a, "root", 40.0f);
    auto state = a.getValueTreeState().copyState();
    // Drop every planet 6 parameter child, as an older build without them would have saved.
    for (int i = state.getNumChildren() - 1; i >= 0; --i)
        if (state.getChild(i).getProperty("id").toString().startsWith("p6_")) state.removeChild(i, nullptr);
    juce::MemoryBlock mb;
    if (const auto xml = state.createXml()) juce::AudioProcessor::copyXmlToBinary(*xml, mb);
    b.setStateInformation(mb.getData(), static_cast<int>(mb.getSize()));
    CHECK(raw(b, "root") == 40.0f);
    CHECK(raw(b, "p6_radius") == Catch::Approx(raw(fresh, "p6_radius")));
    CHECK(raw(b, "p6_level") == Catch::Approx(raw(fresh, "p6_level")));
}
