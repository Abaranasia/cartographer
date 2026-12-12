#include <catch2/catch_test_macros.hpp>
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
