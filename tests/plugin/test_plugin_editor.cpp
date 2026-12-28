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

namespace {

struct TabCase {
    cp::ObjectTab tab;
    const char* name;
    std::size_t visibleKnobs; // 15 global knobs plus the tab's own
};
// Belt holds Level and Radius only until the belt-ring parameters arrive.
const TabCase kTabCases[] = {{cp::ObjectTab::planet, "planet", 19}, {cp::ObjectTab::belt, "belt", 17}, {cp::ObjectTab::comets, "comets", 17}};
constexpr int kGlobalKnobs = 15;

std::unique_ptr<juce::AudioProcessorEditor> makeEditor(CartographerAudioProcessor& p, cp::CartographerEditor*& out)
{
    std::unique_ptr<juce::AudioProcessorEditor> owner(p.createEditor());
    out = dynamic_cast<cp::CartographerEditor*>(owner.get());
    return owner;
}

juce::MouseEvent mouseAt(juce::Component& c, juce::Point<float> pos)
{
    return juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(), pos, juce::ModifierKeys(), 1.0f, 0.0f, 0.0f, 0.0f,
                            0.0f, &c, &c, juce::Time::getCurrentTime(), pos, juce::Time::getCurrentTime(), 1, false);
}

std::vector<std::string> paramIdsOf(const std::vector<cp::Knob*>& knobs)
{
    std::vector<std::string> ids;
    for (const auto* k : knobs) ids.push_back(k->paramId().toStdString());
    return ids;
}

} // namespace

TEST_CASE("Every tab fits at 760x560, 900x640 and 1700x1200 without overlap", "[plugin][editor][tabs]")
{
    CartographerAudioProcessor p;
    cp::CartographerEditor* editor = nullptr;
    auto owner = makeEditor(p, editor);
    REQUIRE(editor != nullptr);

    for (const auto& size : {juce::Point<int>{760, 560}, juce::Point<int>{900, 640}, juce::Point<int>{1700, 1200}}) {
        for (const auto& tc : kTabCases) {
            editor->setSize(size.x, size.y);
            editor->setActiveTab(tc.tab);
            INFO("editor " << size.x << "x" << size.y << ", tab " << tc.name);
            const auto boxes = editor->knobBounds();
            REQUIRE(boxes.size() == tc.visibleKnobs);
            const auto bounds = editor->getLocalBounds();
            const auto panel = editor->panelBounds();
            const auto meter = editor->meterBounds();
            CHECK(panel.getHeight() >= 150);
            CHECK(bounds.contains(panel));
            CHECK(meter.getWidth() == 16);
            CHECK(bounds.contains(meter));
            CHECK_FALSE(meter.intersects(panel));
            for (std::size_t i = 0; i < boxes.size(); ++i) {
                INFO("knob " << i);
                CHECK(boxes[i].getWidth() > 0);
                CHECK(boxes[i].getHeight() > 0);
                CHECK(bounds.contains(boxes[i]));
                CHECK_FALSE(boxes[i].intersects(meter));
                // The 15 global knobs sit above the panel; the tab's own knobs sit inside it.
                if (i < static_cast<std::size_t>(kGlobalKnobs)) CHECK_FALSE(boxes[i].intersects(panel));
                else CHECK(panel.contains(boxes[i]));
                for (std::size_t j = i + 1; j < boxes.size(); ++j) {
                    INFO("vs knob " << j);
                    CHECK_FALSE(boxes[i].intersects(boxes[j]));
                }
            }
        }
    }
}

TEST_CASE("Exactly one tab is active and knobBounds lists only the visible knobs", "[plugin][editor][tabs]")
{
    CartographerAudioProcessor p;
    cp::CartographerEditor* editor = nullptr;
    auto owner = makeEditor(p, editor);
    REQUIRE(editor != nullptr);
    CHECK(editor->activeTab() == cp::ObjectTab::planet); // the default

    const std::vector<std::string> comet = {"comet_rate", "comet_level"};
    const std::vector<std::string> belt = {"belt_level", "belt_radius"};
    for (const auto& tc : kTabCases) {
        editor->setActiveTab(tc.tab);
        INFO("tab " << tc.name);
        CHECK(editor->activeTab() == tc.tab);
        int active = 0;
        for (const auto& other : kTabCases) active += editor->tabButton(other.tab).getToggleState() ? 1 : 0;
        CHECK(active == 1);
        CHECK(editor->tabButton(tc.tab).getToggleState());

        const auto ids = paramIdsOf(editor->visibleKnobs());
        REQUIRE(ids.size() == tc.visibleKnobs);
        const std::vector<std::string> own(ids.begin() + kGlobalKnobs, ids.end());
        if (tc.tab == cp::ObjectTab::belt) CHECK(own == belt);
        if (tc.tab == cp::ObjectTab::comets) CHECK(own == comet);
        if (tc.tab == cp::ObjectTab::planet) {
            const std::vector<std::string> planet1 = {"p1_radius", "p1_phase", "p1_ecc", "p1_level"};
            CHECK(own == planet1);
        }
        // Knobs of the other tabs never appear.
        for (const auto& id : own) {
            if (tc.tab != cp::ObjectTab::belt) CHECK(id.rfind("belt_", 0) != 0);
            if (tc.tab != cp::ObjectTab::comets) CHECK(id.rfind("comet_", 0) != 0);
            if (tc.tab != cp::ObjectTab::planet) CHECK(id.rfind("p1_", 0) != 0);
        }
    }
}

TEST_CASE("setPlanet through the chart activates the Planet tab", "[plugin][editor][tabs]")
{
    CartographerAudioProcessor p;
    cp::CartographerEditor* editor = nullptr;
    auto owner = makeEditor(p, editor);
    REQUIRE(editor != nullptr);
    for (const auto from : {cp::ObjectTab::belt, cp::ObjectTab::comets}) {
        editor->setActiveTab(from);
        const int target = from == cp::ObjectTab::belt ? 2 : 3;
        editor->starChart().setSelectedPlanet(target);
        CHECK(editor->activeTab() == cp::ObjectTab::planet);
        const auto ids = paramIdsOf(editor->visibleKnobs());
        REQUIRE(ids.size() == 19);
        CHECK(ids[kGlobalKnobs] == "p" + std::to_string(target + 1) + "_radius");
    }
}

TEST_CASE("Switching tabs by hand leaves chart selection and parameters unchanged", "[plugin][editor][tabs]")
{
    CartographerAudioProcessor p;
    cp::CartographerEditor* editor = nullptr;
    auto owner = makeEditor(p, editor);
    REQUIRE(editor != nullptr);
    editor->starChart().setSelectedPlanet(3);

    auto snapshot = [&p] {
        std::vector<float> values;
        for (auto* prm : p.getParameters())
            if (auto* r = dynamic_cast<juce::RangedAudioParameter*>(prm)) values.push_back(r->getValue());
        return values;
    };
    const auto before = snapshot();
    REQUIRE(before.size() == allExpectedIds(cp::kNumPlanets).size());

    for (const auto to : {cp::ObjectTab::belt, cp::ObjectTab::comets, cp::ObjectTab::planet}) {
        editor->tabButton(to).setToggleState(true, juce::sendNotificationSync); // what a click does
        CHECK(editor->activeTab() == to);
        CHECK(editor->starChart().selectedPlanet() == 3);
        CHECK(snapshot() == before);
    }
    // Back on Planet, the inspector still shows planet 4.
    CHECK(paramIdsOf(editor->visibleKnobs())[kGlobalKnobs] == "p4_radius");
}

TEST_CASE("The tabs add no parameters and every knob, visible or not, still drives its own ID", "[plugin][editor][tabs]")
{
    CartographerAudioProcessor p;
    cp::CartographerEditor* editor = nullptr;
    auto owner = makeEditor(p, editor);
    REQUIRE(editor != nullptr);

    std::vector<std::string> ids;
    for (auto* prm : p.getParameters())
        if (auto* r = dynamic_cast<juce::RangedAudioParameter*>(prm)) ids.push_back(r->getParameterID().toStdString());
    CHECK(ids == allExpectedIds(cp::kNumPlanets));

    editor->setActiveTab(cp::ObjectTab::planet); // Belt and Comets are hidden now
    const auto knobs = editor->allKnobs();
    // 15 global, 4 planet inspector, 2 comet, 2 belt.
    REQUIRE(knobs.size() == 23);
    std::set<std::string> seen;
    for (auto* k : knobs) {
        const auto id = k->paramId().toStdString();
        INFO("knob " << id);
        CHECK(seen.insert(id).second); // no two knobs share a parameter
        auto& slider = k->slider();
        const double mid = 0.5 * (slider.getMinimum() + slider.getMaximum());
        const double target = slider.getValue() < mid ? slider.getMaximum() : slider.getMinimum();
        slider.setValue(target, juce::sendNotificationSync);
        const auto& prm = param(p, id);
        CHECK(static_cast<double>(prm.convertFrom0to1(prm.getValue())) ==
              Catch::Approx(target).epsilon(0.01).margin(0.01 * (slider.getMaximum() - slider.getMinimum())));
    }
    for (const auto& id : {"comet_rate", "comet_level", "belt_level", "belt_radius"}) CHECK(seen.count(id) == 1);
}

TEST_CASE("Pressing or wheeling over a planet, even the selected one, returns to the Planet tab", "[plugin][editor][tabs]")
{
    CartographerAudioProcessor p;
    cp::CartographerEditor* editor = nullptr;
    auto owner = makeEditor(p, editor);
    REQUIRE(editor != nullptr);
    auto& chart = editor->starChart();
    REQUIRE(chart.selectedPlanet() == 0);
    const auto onPlanet0 = chart.mapToScreen(chart.planetMapPosition(0));
    REQUIRE(chart.planetAt(onPlanet0) == 0);

    SECTION("press on the already selected planet")
    {
        editor->setActiveTab(cp::ObjectTab::belt);
        chart.mouseDown(mouseAt(chart, onPlanet0));
        chart.mouseUp(mouseAt(chart, onPlanet0));
        CHECK(chart.selectedPlanet() == 0);
        CHECK(editor->activeTab() == cp::ObjectTab::planet);
    }
    SECTION("wheel on the already selected planet")
    {
        editor->setActiveTab(cp::ObjectTab::comets);
        chart.mouseWheelMove(mouseAt(chart, onPlanet0), juce::MouseWheelDetails{0.0f, 0.1f, false, false, false});
        CHECK(chart.selectedPlanet() == 0);
        CHECK(editor->activeTab() == cp::ObjectTab::planet);
    }
    SECTION("press on another planet selects it and the tab")
    {
        editor->setActiveTab(cp::ObjectTab::belt);
        const auto onPlanet2 = chart.mapToScreen(chart.planetMapPosition(2));
        REQUIRE(chart.planetAt(onPlanet2) == 2);
        chart.mouseDown(mouseAt(chart, onPlanet2));
        chart.mouseUp(mouseAt(chart, onPlanet2));
        CHECK(chart.selectedPlanet() == 2);
        CHECK(editor->activeTab() == cp::ObjectTab::planet);
    }
    SECTION("press on empty space leaves the active tab alone")
    {
        editor->setActiveTab(cp::ObjectTab::comets);
        REQUIRE(chart.planetAt({-50.0f, -50.0f}) == -1);
        chart.mouseDown(mouseAt(chart, {-50.0f, -50.0f}));
        chart.mouseUp(mouseAt(chart, {-50.0f, -50.0f}));
        CHECK(editor->activeTab() == cp::ObjectTab::comets);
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
