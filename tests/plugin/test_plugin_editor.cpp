#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <set>

#include "PluginEditor.h"
#include "PluginTestUtils.h"

using namespace plugintest;
namespace cp = cartographer::plugin;

TEST_CASE("Editor opens at the default size, resizes and paints a non-blank star chart", "[plugin][editor]")
{
    CartographerAudioProcessor p;
    prepare(p, 48000.0, 256);
    render(p, 4800, 256);
    std::unique_ptr<juce::AudioProcessorEditor> editor(p.createEditor());
    REQUIRE(editor != nullptr);
    CHECK(editor->getWidth() == 900);
    CHECK(editor->getHeight() == 640);
    CHECK(editor->isResizable());

    auto image = editor->createComponentSnapshot(editor->getLocalBounds());
    REQUIRE(image.isValid());
    CHECK(image.getWidth() == 900);
    // The chart is not a flat colour: count distinct pixel colours on a coarse grid.
    std::set<juce::uint32> colours;
    for (int y = 0; y < image.getHeight(); y += 7)
        for (int x = 0; x < image.getWidth(); x += 7) colours.insert(image.getPixelAt(x, y).getARGB());
    CHECK(colours.size() > 50);

    editor->setSize(1200, 800);
    editor->setSize(760, 560);
    auto small = editor->createComponentSnapshot(editor->getLocalBounds());
    CHECK(small.isValid());
}

TEST_CASE("Planets are hit-testable at their drawn position and selection drives the inspector", "[plugin][editor]")
{
    CartographerAudioProcessor p;
    prepare(p, 48000.0, 256);
    render(p, 4800, 256);
    auto* editor = dynamic_cast<cp::CartographerEditor*>(p.createEditor());
    REQUIRE(editor != nullptr);
    std::unique_ptr<juce::AudioProcessorEditor> owner(editor);
    auto& chart = editor->starChart();
    for (int i = 0; i < 4; ++i) {
        const auto screen = chart.mapToScreen(chart.planetMapPosition(i));
        CHECK(chart.planetAt(screen) == i);
        const auto back = chart.screenToMap(screen);
        const auto pos = chart.planetMapPosition(i);
        CHECK(std::abs(back.x - pos.x) < 1e-3);
        CHECK(std::abs(back.y - pos.y) < 1e-3);
    }
    CHECK(chart.planetAt({-50.0f, -50.0f}) == -1);
    chart.setSelectedPlanet(4);
    CHECK(chart.selectedPlanet() == 4);
    chart.setSelectedPlanet(99); // clamped
    CHECK(chart.selectedPlanet() == cp::kNumPlanets - 1);
    CHECK(editor->createComponentSnapshot(editor->getLocalBounds()).isValid());
}

TEST_CASE("Editor can be destroyed while audio keeps running", "[plugin][editor]")
{
    CartographerAudioProcessor p;
    prepare(p, 48000.0, 256);
    {
        std::unique_ptr<juce::AudioProcessorEditor> editor(p.createEditor());
        render(p, 2400, 256);
    }
    const auto r = render(p, 4800, 256);
    CHECK(allFinite(r.left));
}

TEST_CASE("The right panel width is clamp(w * 0.36, 330, 400)", "[plugin][editor]")
{
    CHECK(cp::rightPanelWidth(760) == 330);  // 273.6 clamps up
    CHECK(cp::rightPanelWidth(900) == 330);  // 324 clamps up
    CHECK(cp::rightPanelWidth(1000) == 360);
    CHECK(cp::rightPanelWidth(1200) == 400); // 432 clamps down
    CHECK(cp::rightPanelWidth(1700) == 400);
}

TEST_CASE("All 19 knobs fit inside the editor without overlapping the level meter or each other", "[plugin][editor][comet][belt]")
{
    CartographerAudioProcessor p;
    auto* editor = dynamic_cast<cp::CartographerEditor*>(p.createEditor());
    REQUIRE(editor != nullptr);
    std::unique_ptr<juce::AudioProcessorEditor> owner(editor);

    for (const auto& size : {juce::Point<int>{760, 560}, juce::Point<int>{900, 640}, juce::Point<int>{1700, 1200}}) {
        editor->setSize(size.x, size.y);
        INFO("editor " << size.x << "x" << size.y);
        const auto boxes = editor->knobBounds();
        REQUIRE(boxes.size() == 19); // 15 existing knobs plus Comet Rate / Level and Belt Lvl / Rad
        const auto bounds = editor->getLocalBounds();
        for (std::size_t i = 0; i < boxes.size(); ++i) {
            INFO("knob " << i);
            CHECK(boxes[i].getWidth() > 0);
            CHECK(boxes[i].getHeight() > 0);
            CHECK(bounds.contains(boxes[i]));
            for (std::size_t j = i + 1; j < boxes.size(); ++j) {
                INFO("vs knob " << j);
                CHECK_FALSE(boxes[i].intersects(boxes[j]));
            }
        }
    }
}

TEST_CASE("The comet tail points away from the star and grows with proximity", "[plugin][editor][comet]")
{
    using cp::StarChart;
    const juce::Point<double> head{0.6, 0.0};
    const auto far = StarChart::cometTailEnd(head, 0.6, 0.0, 0.0);
    const auto near = StarChart::cometTailEnd(head, 0.6, 0.0, 1.0);
    // Anti-sunward: the tail end is farther from the star than the head, on the same ray.
    CHECK(far.x == Catch::Approx(0.6 + 0.08).margin(1e-9));
    CHECK(near.x == Catch::Approx(0.6 + 0.08 + 0.35).margin(1e-9));
    CHECK(far.y == Catch::Approx(0.0).margin(1e-9));
    CHECK(near.y == Catch::Approx(0.0).margin(1e-9));
    CHECK(head.getDistanceFrom(near) > head.getDistanceFrom(far));

    // Any direction: length (0.08 + 0.35 p) along (x, y) / r.
    const juce::Point<double> h2{-0.3, 0.4}; // r = 0.5
    const auto t = StarChart::cometTailEnd(h2, h2.x, h2.y, 0.5);
    const double len = 0.08 + 0.35 * 0.5;
    CHECK(h2.getDistanceFrom(t) == Catch::Approx(len).margin(1e-9));
    CHECK(t.x == Catch::Approx(h2.x + len * (-0.6)).margin(1e-9));
    CHECK(t.y == Catch::Approx(h2.y + len * 0.8).margin(1e-9));
    CHECK(std::hypot(t.x, t.y) > std::hypot(h2.x, h2.y));

    // Degenerate inputs stay finite.
    const auto d = StarChart::cometTailEnd({0.0, 0.0}, 0.0, 0.0, 1.0);
    CHECK(std::isfinite(d.x));
    CHECK(std::isfinite(d.y));
    const auto c = StarChart::cometTailEnd(head, 0.6, 0.0, 7.0); // proximity is clamped to 0..1
    CHECK(c.x == Catch::Approx(near.x).margin(1e-9));
}

TEST_CASE("An active comet is drawn from telemetry on the star chart", "[plugin][editor][comet]")
{
    CartographerAudioProcessor p;
    setPlain(p, "comet_rate", 1.0f);
    setPlain(p, "time_scale", 8.0f);
    prepare(p, 48000.0, 512);
    const auto& t = p.getTelemetry();
    int blocks = 0;
    while (!t.cometActive.load() && blocks < 6000) { // up to ~64 s of audio
        render(p, 512, 512);
        ++blocks;
    }
    REQUIRE(t.cometActive.load());

    auto* editor = dynamic_cast<cp::CartographerEditor*>(p.createEditor());
    REQUIRE(editor != nullptr);
    std::unique_ptr<juce::AudioProcessorEditor> owner(editor);
    auto& chart = editor->starChart();
    const auto head = chart.mapToScreen({static_cast<double>(t.cometX.load()), static_cast<double>(t.cometY.load())});
    auto image = editor->createComponentSnapshot(chart.getBounds());
    REQUIRE(image.isValid());
    const int hx = juce::roundToInt(head.x), hy = juce::roundToInt(head.y);
    REQUIRE(image.getBounds().contains(hx, hy));
    // The head has a near-white core; nothing else is that bright at the comet position.
    CHECK(image.getPixelAt(hx, hy).getBrightness() > 0.85f);

    // The comet colour is part of the palette.
    CHECK(cp::palette::comet.getAlpha() == 0xff);
}

TEST_CASE("The star chart draws nothing for the belt", "[plugin][editor][belt]")
{
    auto snapshotOf = [](float beltLevel, float beltRadius) {
        CartographerAudioProcessor p;
        setPlain(p, "belt_level", beltLevel);
        setPlain(p, "belt_radius", beltRadius);
        prepare(p, 48000.0, 512);
        render(p, 48000, 512); // identical engine state apart from the belt: same planets and Solar, no comet
        auto* editor = dynamic_cast<cp::CartographerEditor*>(p.createEditor());
        REQUIRE(editor != nullptr);
        std::unique_ptr<juce::AudioProcessorEditor> owner(editor);
        editor->setSize(900, 640);
        return editor->createComponentSnapshot(editor->starChart().getBounds());
    };
    const auto off = snapshotOf(0.0f, 0.3f);
    const auto on = snapshotOf(1.0f, 0.1f);
    REQUIRE(off.isValid());
    REQUIRE(on.isValid());
    REQUIRE(on.getBounds() == off.getBounds());
    int differing = 0;
    for (int y = 0; y < off.getHeight(); ++y)
        for (int x = 0; x < off.getWidth(); ++x) differing += off.getPixelAt(x, y) != on.getPixelAt(x, y) ? 1 : 0;
    CHECK(differing == 0);
}
