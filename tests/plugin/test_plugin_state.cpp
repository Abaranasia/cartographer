#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "PluginTestUtils.h"

#include <memory>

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
    setPlain(a, "comet_rate", 0.5f);
    setPlain(a, "comet_level", 0.2f);
    setPlain(a, "belt_level", 0.5f);
    setPlain(a, "belt_radius", 0.2f);
    setPlain(a, "belt_count", 16.0f);
    setPlain(a, "belt_size", 90.0f);
    setPlain(a, "belt_width", 0.12f);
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
    CHECK(raw(b, "comet_rate") == Catch::Approx(0.5f));
    CHECK(raw(b, "comet_level") == Catch::Approx(0.2f));
    CHECK(raw(b, "belt_level") == Catch::Approx(0.5f));
    CHECK(raw(b, "belt_radius") == Catch::Approx(0.2f));
    CHECK(raw(b, "belt_count") == 16.0f);
    CHECK(raw(b, "belt_size") == Catch::Approx(90.0f));
    CHECK(raw(b, "belt_width") == Catch::Approx(0.12f));
}

TEST_CASE("A 58-parameter state saved before the belt ring loads the new defaults and renders as before at level 0",
          "[plugin][state][belt]")
{
    CartographerAudioProcessor a, b, reference;
    setPlain(a, "root", 40.0f);
    setPlain(a, "belt_count", 20.0f); // to be dropped below, like a project written by an older build
    setPlain(a, "belt_size", 500.0f);
    setPlain(a, "belt_width", 0.15f);
    auto state = a.getValueTreeState().copyState();
    int dropped = 0;
    for (int i = state.getNumChildren() - 1; i >= 0; --i) {
        const auto id = state.getChild(i).getProperty("id").toString();
        if (id == "belt_count" || id == "belt_size" || id == "belt_width") {
            state.removeChild(i, nullptr);
            ++dropped;
        }
    }
    REQUIRE(dropped == 3);
    juce::MemoryBlock mb;
    if (const auto xml = state.createXml()) juce::AudioProcessor::copyXmlToBinary(*xml, mb);
    setPlain(b, "belt_count", 3.0f); // a stale non-default value must not survive a legacy load
    setPlain(b, "belt_size", 60.0f);
    setPlain(b, "belt_width", 0.19f);
    b.setStateInformation(mb.getData(), static_cast<int>(mb.getSize()));
    CHECK(raw(b, "root") == 40.0f);
    CHECK(raw(b, "belt_count") == 8.0f);
    CHECK(raw(b, "belt_size") == Catch::Approx(200.0f));
    CHECK(raw(b, "belt_width") == Catch::Approx(0.006f));

    // At level 0 it renders exactly like the same project at the defaults.
    setPlain(reference, "root", 40.0f);
    prepare(b, 48000.0, 512);
    prepare(reference, 48000.0, 512);
    const auto rb = render(b, 48000, 512), rr = render(reference, 48000, 512);
    CHECK(rb.left == rr.left);
    CHECK(rb.right == rr.right);
    CHECK(peak(rb.left) > 0.001f);
}

TEST_CASE("A 56-parameter state saved before the belt existed loads with the belt off and renders as before", "[plugin][state][belt]")
{
    CartographerAudioProcessor a, b, reference;
    setPlain(a, "root", 40.0f);
    setPlain(a, "belt_level", 0.9f);  // to be dropped below, like a project written by an older build
    setPlain(a, "belt_radius", 0.12f);
    auto state = a.getValueTreeState().copyState();
    for (int i = state.getNumChildren() - 1; i >= 0; --i)
        if (state.getChild(i).getProperty("id").toString().startsWith("belt_")) state.removeChild(i, nullptr);
    juce::MemoryBlock mb;
    if (const auto xml = state.createXml()) juce::AudioProcessor::copyXmlToBinary(*xml, mb);
    setPlain(b, "belt_level", 0.7f); // a stale non-default value must not survive a legacy load
    setPlain(b, "belt_radius", 0.5f);
    b.setStateInformation(mb.getData(), static_cast<int>(mb.getSize()));
    CHECK(raw(b, "root") == 40.0f);
    CHECK(raw(b, "belt_level") == 0.0f);
    CHECK(raw(b, "belt_radius") == Catch::Approx(0.3f));
    CHECK(b.readEngineParams().beltLevel == 0.0f);

    // It renders exactly like the same project without any belt parameters set.
    setPlain(reference, "root", 40.0f);
    prepare(b, 48000.0, 512);
    prepare(reference, 48000.0, 512);
    const auto rb = render(b, 48000, 512), rr = render(reference, 48000, 512);
    CHECK(rb.left == rr.left);
    CHECK(rb.right == rr.right);
    CHECK(peak(rb.left) > 0.001f);
}

TEST_CASE("A state saved before comets existed loads with comets off", "[plugin][state][comet]")
{
    CartographerAudioProcessor a, b;
    setPlain(a, "root", 40.0f);
    auto state = a.getValueTreeState().copyState();
    // Drop the comet parameter children, as a build that predates them would have saved.
    for (int i = state.getNumChildren() - 1; i >= 0; --i)
        if (state.getChild(i).getProperty("id").toString().startsWith("comet_")) state.removeChild(i, nullptr);
    juce::MemoryBlock mb;
    if (const auto xml = state.createXml()) juce::AudioProcessor::copyXmlToBinary(*xml, mb);
    setPlain(b, "comet_rate", 0.9f); // a stale non-default value must not survive a legacy load
    b.setStateInformation(mb.getData(), static_cast<int>(mb.getSize()));
    CHECK(raw(b, "root") == 40.0f);
    CHECK(raw(b, "comet_rate") == 0.0f);
    CHECK(raw(b, "comet_level") == Catch::Approx(0.6f));
    CHECK(b.readEngineParams().cometRate == 0.0f);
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

// ---- Orbit clock persistence ------------------------------------------------------------------------------

namespace {
const char* const kClockKey = "orbitClock";

std::unique_ptr<juce::XmlElement> xmlOf(const juce::MemoryBlock& mb)
{
    return juce::AudioProcessor::getXmlFromBinary(mb.getData(), static_cast<int>(mb.getSize()));
}

juce::MemoryBlock withClockAttribute(const juce::MemoryBlock& blob, const juce::String& value)
{
    auto xml = xmlOf(blob);
    REQUIRE(xml != nullptr);
    if (value.isEmpty()) xml->removeAttribute(kClockKey);
    else xml->setAttribute(kClockKey, value);
    juce::MemoryBlock out;
    juce::AudioProcessor::copyXmlToBinary(*xml, out);
    return out;
}

void load(CartographerAudioProcessor& p, const juce::MemoryBlock& blob)
{
    p.setStateInformation(blob.getData(), static_cast<int>(blob.getSize()));
}

// A processor with every planet moving, rendered for a whole number of 32-sample control ticks.
void configureMoving(CartographerAudioProcessor& p)
{
    setPlain(p, "seed", 5.0f);
    setPlain(p, "time_scale", 4.0f);
    for (int i = 0; i < cp::kNumPlanets; ++i) {
        setPlain(p, planetId(i, "enable"), 1.0f);
        setPlain(p, planetId(i, "radius"), 0.14f + 0.06f * static_cast<float>(i));
    }
}

constexpr int kTicksSamples = 12000; // 375 control ticks
} // namespace

TEST_CASE("State carries the orbit clock as an additive property and keeps schema version 1", "[plugin][state][orbitclock]")
{
    CartographerAudioProcessor a;
    configureMoving(a);
    prepare(a, 48000.0, 256);
    render(a, kTicksSamples, 256);
    const auto xml = xmlOf(saveState(a));
    REQUIRE(xml != nullptr);
    CHECK(xml->getIntAttribute("schemaVersion", 0) == 1);
    REQUIRE(xml->hasAttribute(kClockKey));
    CHECK(xml->getStringAttribute(kClockKey).isNotEmpty());
}

TEST_CASE("State round trip restores the orbit clock exactly", "[plugin][state][orbitclock]")
{
    CartographerAudioProcessor a, b;
    configureMoving(a);
    prepare(a, 48000.0, 256);
    render(a, kTicksSamples, 256);
    const auto blob = saveState(a);
    const auto fresh = xmlOf(saveState(b));
    REQUIRE(fresh != nullptr);
    CHECK(fresh->getStringAttribute(kClockKey) != xmlOf(blob)->getStringAttribute(kClockKey)); // not vacuous

    SECTION("loaded before prepare")
    {
        load(b, blob);
        prepare(b, 48000.0, 256);
        CHECK(xmlOf(saveState(b))->getStringAttribute(kClockKey) == xmlOf(blob)->getStringAttribute(kClockKey));
    }
    SECTION("loaded after prepare")
    {
        prepare(b, 48000.0, 256);
        load(b, blob);
        CHECK(xmlOf(saveState(b))->getStringAttribute(kClockKey) == xmlOf(blob)->getStringAttribute(kClockKey));
    }
}

TEST_CASE("A restored processor resumes at the same planet positions and renders deterministically", "[plugin][state][orbitclock]")
{
    CartographerAudioProcessor a, b, c, fresh;
    configureMoving(a);
    prepare(a, 48000.0, 256);
    render(a, kTicksSamples, 256);
    const auto blob = saveState(a);
    render(a, 32, 32); // A continues one control tick

    for (auto* p : {&b, &c, &fresh}) {
        if (p != &fresh) load(*p, blob);
        else load(*p, withClockAttribute(blob, {})); // same parameters, no clock
        prepare(*p, 48000.0, 256);
    }
    const auto rb = render(b, 32, 32);
    const auto rf = render(fresh, 32, 32);
    (void)rb;
    (void)rf;
    for (int i = 0; i < cp::kNumPlanets; ++i) {
        INFO("planet " << i);
        CHECK(b.getTelemetry().planetAdvanceTurns[i].load() == a.getTelemetry().planetAdvanceTurns[i].load());
        CHECK(b.getTelemetry().planetX[i].load() == a.getTelemetry().planetX[i].load());
        CHECK(b.getTelemetry().planetY[i].load() == a.getTelemetry().planetY[i].load());
        CHECK(fresh.getTelemetry().planetAdvanceTurns[i].load() != a.getTelemetry().planetAdvanceTurns[i].load());
    }

    // Two restored processors render bit-identical audio whatever the host block size.
    CartographerAudioProcessor d, e;
    load(d, blob);
    load(e, blob);
    prepare(d, 48000.0, 512);
    prepare(e, 48000.0, 7);
    const auto rd = render(d, 20000, 512);
    const auto re = render(e, 20000, 7);
    CHECK(rd.left == re.left);
    CHECK(rd.right == re.right);
    // ...and that audio differs from a processor that restarted its orbits.
    CartographerAudioProcessor z;
    load(z, withClockAttribute(blob, {}));
    prepare(z, 48000.0, 512);
    CHECK(render(z, 20000, 512).left != rd.left);
}

TEST_CASE("Old states without an orbit clock load with the clock at zero", "[plugin][state][orbitclock]")
{
    CartographerAudioProcessor a, b;
    configureMoving(a);
    prepare(a, 48000.0, 256);
    render(a, kTicksSamples, 256);
    const auto old = withClockAttribute(saveState(a), {});
    // b has been running too: loading a clock-less state restarts the orbits, like a fresh load.
    configureMoving(b);
    prepare(b, 48000.0, 256);
    render(b, 6400, 256);
    load(b, old);
    CartographerAudioProcessor untouched;
    CHECK(xmlOf(saveState(b))->getStringAttribute(kClockKey) == xmlOf(saveState(untouched))->getStringAttribute(kClockKey));
    CHECK(raw(b, "time_scale") == Catch::Approx(4.0f)); // the parameters still load
}

TEST_CASE("Corrupt orbit clock values are ignored (clock 0) while parameters still load", "[plugin][state][orbitclock]")
{
    CartographerAudioProcessor a;
    configureMoving(a);
    prepare(a, 48000.0, 256);
    render(a, kTicksSamples, 256);
    const auto good = saveState(a);
    const auto goodText = xmlOf(good)->getStringAttribute(kClockKey);
    CartographerAudioProcessor untouched;
    const auto zeroText = xmlOf(saveState(untouched))->getStringAttribute(kClockKey);
    REQUIRE(goodText != zeroText);

    const juce::String nan = "7ff8000000000000", inf = "7ff0000000000000", neg = "bfd0000000000000", big = "3ffc000000000000";
    const juce::String ok = "3fe0000000000000";
    const juce::StringArray corrupt{
        "garbage",
        "-5",
        "12345",
        "0",
        " ",
        ok + "," + ok,                                                    // too few words
        ok + "," + ok + "," + ok + "," + ok + "," + ok + "," + ok + "," + ok, // too many
        nan + "," + ok + "," + ok + "," + ok + "," + ok + "," + ok,       // NaN
        ok + "," + inf + "," + ok + "," + ok + "," + ok + "," + ok,       // infinity
        ok + "," + ok + "," + neg + "," + ok + "," + ok + "," + ok,       // negative
        ok + "," + ok + "," + ok + "," + big + "," + ok + "," + ok,       // >= 1
        ok + "," + ok + "," + ok + "," + ok + "," + ok + ",zzzzzzzzzzzzzzzz", // not hex
        ok + "," + ok + "," + ok + "," + ok + "," + ok + ",3fe00000"};      // wrong width
    for (const auto& text : corrupt) {
        INFO("value '" << text << "'");
        CartographerAudioProcessor b;
        prepare(b, 48000.0, 256);
        load(b, withClockAttribute(good, text));
        CHECK(xmlOf(saveState(b))->getStringAttribute(kClockKey) == zeroText);
        CHECK(raw(b, "time_scale") == Catch::Approx(4.0f));
        const auto r = render(b, 2048, 256);
        CHECK(allFinite(r.left));
    }
}

TEST_CASE("Presets never change the orbit clock", "[plugin][state][orbitclock]")
{
    CartographerAudioProcessor a;
    configureMoving(a);
    prepare(a, 48000.0, 256);
    render(a, kTicksSamples, 256);
    const auto before = xmlOf(saveState(a))->getStringAttribute(kClockKey);
    REQUIRE(before.isNotEmpty());

    auto& pm = a.getPresetManager();
    REQUIRE(cp::PresetManager::numFactoryPresets() > 0);
    for (int i = 0; i < cp::PresetManager::numFactoryPresets(); ++i) {
        INFO("factory preset " << i);
        REQUIRE(pm.loadFactory(i).ok());
        CHECK(xmlOf(saveState(a))->getStringAttribute(kClockKey) == before);
    }
    // The clock is also left alone while audio keeps running with the preset's parameters.
    render(a, 32, 32);
    CHECK(xmlOf(saveState(a))->getStringAttribute(kClockKey) != before);
}
