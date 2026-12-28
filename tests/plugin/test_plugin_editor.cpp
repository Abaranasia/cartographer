#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <set>

#include <cartographer/AsteroidBelt.h>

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
// Belt: Level, Radius, Rocks, Size, Width.
const TabCase kTabCases[] = {{cp::ObjectTab::planet, "planet", 19}, {cp::ObjectTab::belt, "belt", 20}, {cp::ObjectTab::comets, "comets", 17}};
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
    const std::vector<std::string> belt = {"belt_level", "belt_radius", "belt_count", "belt_size", "belt_width"};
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
    // 15 global, 4 planet inspector, 2 comet, 5 belt.
    REQUIRE(knobs.size() == 26);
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
    for (const auto& id : {"comet_rate", "comet_level", "belt_level", "belt_radius", "belt_count", "belt_size", "belt_width"})
        CHECK(seen.count(id) == 1);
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

namespace {

// Tests inject published belt words and gate levels the way the audio thread would write them.
cartographer::EngineTelemetry& telemetryOf(CartographerAudioProcessor& p)
{
    return const_cast<cartographer::EngineTelemetry&>(p.getTelemetry());
}

void publish(CartographerAudioProcessor& p, int slot, const cartographer::BeltSlot& s)
{
    telemetryOf(p).beltSlot[slot].store(cartographer::packBeltSlot(s), std::memory_order_relaxed);
}

struct GestureCounter : juce::AudioProcessorParameter::Listener {
    int begins = 0, ends = 0;
    void parameterValueChanged(int, float) override {}
    void parameterGestureChanged(int, bool starting) override { ++(starting ? begins : ends); }
};

juce::Point<float> ringPoint(cp::StarChart& chart, double radius, double degrees)
{
    const double a = degrees * juce::MathConstants<double>::pi / 180.0;
    return chart.mapToScreen({radius * std::cos(a), radius * std::sin(a)});
}

// An angle at which no planet's hit area touches the ring points at the given radii.
double freeAngle(cp::StarChart& chart, std::initializer_list<double> radii)
{
    for (double deg = 3.0; deg < 360.0; deg += 7.0) {
        bool free = true;
        for (const double r : radii) free = free && chart.planetAt(ringPoint(chart, r, deg)) < 0;
        if (free) return deg;
    }
    INFO("no angle is free of planets");
    REQUIRE(false);
    return 0.0;
}

juce::Image paintOf(cp::StarChart& chart) { return chart.createComponentSnapshot(chart.getLocalBounds()); }

int pixelsDiffering(const juce::Image& a, const juce::Image& b, cp::StarChart& chart, double radius)
{
    int differing = 0;
    for (double deg = 0.0; deg < 360.0; deg += 15.0) {
        const auto pt = ringPoint(chart, radius, deg);
        const int x = juce::roundToInt(pt.x), y = juce::roundToInt(pt.y);
        differing += a.getPixelAt(x, y) != b.getPixelAt(x, y) ? 1 : 0;
    }
    return differing; // out of 24
}

} // namespace

TEST_CASE("The belt guide band is always drawn, at least 2 px thick, and spans radius +- width", "[plugin][editor][belt]")
{
    CartographerAudioProcessor p; // belt level 0
    cp::CartographerEditor* editor = nullptr;
    auto owner = makeEditor(p, editor);
    REQUIRE(editor != nullptr);
    auto& chart = editor->starChart();
    const float scale = chart.pixelsPerMapUnit();
    REQUIRE(scale > 100.0f);

    CHECK(cp::StarChart::beltBandThickness(0.0f, scale) == 2.0f);   // never thinner than 2 px
    CHECK(cp::StarChart::beltBandThickness(0.002f, scale) == 2.0f); // 0.002 * 2 * scale is under 2 px at this size
    CHECK(cp::StarChart::beltBandThickness(0.1f, 200.0f) == Catch::Approx(40.0f)); // otherwise the full R +- w span

    // Level 0, no asteroid: the band at radius 0.25 changes the pixels on that radius against a band far away.
    setPlain(p, "belt_radius", 0.25f);
    setPlain(p, "belt_width", 0.0f);
    const auto thin = paintOf(chart);
    setPlain(p, "belt_radius", 0.5f);
    const auto away = paintOf(chart);
    CHECK(pixelsDiffering(thin, away, chart, 0.25) >= 22);
    CHECK(chart.beltAsteroids().empty());

    // A wide band covers 0.25 +- 0.1 and nothing beyond it.
    setPlain(p, "belt_radius", 0.25f);
    setPlain(p, "belt_width", 0.1f);
    const auto wide = paintOf(chart);
    CHECK(pixelsDiffering(wide, away, chart, 0.33) >= 22); // inside the band
    CHECK(pixelsDiffering(wide, away, chart, 0.17) >= 20); // planets and the star glow cover a few samples
    CHECK(pixelsDiffering(wide, away, chart, 0.37) == 0);  // outside it
}

TEST_CASE("Asteroids are exactly the live belt slots, at their published angle and radius", "[plugin][editor][belt]")
{
    CartographerAudioProcessor p;
    setPlain(p, "belt_level", 0.5f);
    cp::CartographerEditor* editor = nullptr;
    auto owner = makeEditor(p, editor);
    REQUIRE(editor != nullptr);
    auto& chart = editor->starChart();
    telemetryOf(p).droneGate.store(1.0f);
    REQUIRE(chart.beltAsteroids().empty()); // nothing published yet

    const cartographer::BeltSlot a{true, 0.5f, 0.25f, 0.30f}, b{true, 0.25f, 0.5f, 0.45f}, c{true, 0.0f, 0.0f, 0.10f};
    publish(p, 0, a);
    publish(p, 7, b); // the published radius is drawn, not belt_radius (0.3)
    publish(p, 47, c);
    publish(p, 9, cartographer::BeltSlot{}); // a dead slot draws nothing

    const auto items = chart.beltAsteroids();
    REQUIRE(items.size() == 3);
    const cartographer::BeltSlot* slots[] = {&a, &b, &c};
    for (std::size_t i = 0; i < items.size(); ++i) {
        INFO("asteroid " << i);
        const double theta = 2.0 * juce::MathConstants<double>::pi * static_cast<double>(slots[i]->angleTurns);
        const auto expected = chart.mapToScreen({slots[i]->radius * std::cos(theta), slots[i]->radius * std::sin(theta)});
        CHECK(items[i].position.getDistanceFrom(expected) < 0.6f);
        CHECK(items[i].radiusPx == Catch::Approx(1.5f + 1.5f * 0.5f)); // 1.5 + 1.5 * level
    }
    // Alpha: sin^2(pi * age) * (0.35 + 0.65 * level) * (0.3 + 0.7 * gate), gate open.
    CHECK(items[0].alpha == Catch::Approx(0.675f).margin(1e-3));            // age 0.5
    CHECK(items[1].alpha == Catch::Approx(0.5f * 0.675f).margin(5e-3));     // age 0.25 (8-bit): sin^2(pi / 4)
    CHECK(items[2].alpha == Catch::Approx(0.0f).margin(1e-6));              // age 0: the grain fades in from nothing

    // Level 0: the same live words draw no ghost asteroids.
    setPlain(p, "belt_level", 0.0f);
    CHECK(chart.beltAsteroids().empty());
}

TEST_CASE("A closed gate dims asteroids to 30 percent, an open gate leaves them at full alpha", "[plugin][editor][belt]")
{
    CartographerAudioProcessor p;
    setPlain(p, "belt_level", 1.0f);
    cp::CartographerEditor* editor = nullptr;
    auto owner = makeEditor(p, editor);
    REQUIRE(editor != nullptr);
    auto& chart = editor->starChart();
    publish(p, 3, cartographer::BeltSlot{true, 0.5f, 0.1f, 0.3f});

    float alphaAt[3] = {};
    const float gates[3] = {1.0f, 0.0f, 0.5f};
    for (int i = 0; i < 3; ++i) {
        telemetryOf(p).droneGate.store(gates[i]);
        const auto items = chart.beltAsteroids();
        REQUIRE(items.size() == 1);
        alphaAt[i] = items[0].alpha;
    }
    CHECK(alphaAt[0] == Catch::Approx(1.0f).margin(1e-3)); // level 1, age 0.5, gate open
    CHECK(alphaAt[1] == Catch::Approx(0.3f).margin(1e-3));
    CHECK(alphaAt[1] / alphaAt[0] == Catch::Approx(0.3f).margin(1e-3));
    CHECK(alphaAt[2] == Catch::Approx(0.65f).margin(1e-3)); // 0.3 + 0.7 * 0.5

    // Out-of-range gate values never push alpha outside 0.3..1.
    telemetryOf(p).droneGate.store(7.0f);
    CHECK(chart.beltAsteroids()[0].alpha == Catch::Approx(1.0f).margin(1e-3));
    telemetryOf(p).droneGate.store(-3.0f);
    CHECK(chart.beltAsteroids()[0].alpha == Catch::Approx(0.3f).margin(1e-3));
}

TEST_CASE("The chart draws one asteroid per live slot of a real render, dimmed with the gate closed", "[plugin][editor][belt]")
{
    auto liveWords = [](const CartographerAudioProcessor& p) {
        int live = 0;
        for (const auto& w : p.getTelemetry().beltSlot) live += cartographer::unpackBeltSlot(w.load()).live ? 1 : 0;
        return live;
    };
    auto maxAlpha = [](cp::StarChart& chart) {
        float m = 0.0f;
        for (const auto& item : chart.beltAsteroids()) m = std::max(m, item.alpha);
        return m;
    };
    for (const bool gateOpen : {true, false}) {
        CartographerAudioProcessor p;
        setPlain(p, "belt_level", 1.0f);
        setPlain(p, "drone_always_on", gateOpen ? 1.0f : 0.0f);
        prepare(p, 48000.0, 512);
        render(p, 3 * 48000, 512);
        cp::CartographerEditor* editor = nullptr;
        auto owner = makeEditor(p, editor);
        REQUIRE(editor != nullptr);
        auto& chart = editor->starChart();
        INFO("gate open: " << gateOpen);
        const int live = liveWords(p);
        REQUIRE(live > 0);
        CHECK(static_cast<int>(chart.beltAsteroids().size()) == live);
        CHECK(p.getTelemetry().droneGate.load() == (gateOpen ? 1.0f : 0.0f));
        // Every alpha is at most the gate factor; an open gate reaches well past the closed-gate ceiling of 0.3.
        if (gateOpen)
            CHECK(maxAlpha(chart) > 0.3f);
        else
            CHECK(maxAlpha(chart) <= 0.3f + 1e-6f);
    }
}

TEST_CASE("The ring is drawn below the planets and below the comet", "[plugin][editor][belt]")
{
    CartographerAudioProcessor p;
    cp::CartographerEditor* editor = nullptr;
    auto owner = makeEditor(p, editor);
    REQUIRE(editor != nullptr);
    auto& chart = editor->starChart();
    auto& t = telemetryOf(p);
    t.cometActive.store(true);
    t.cometX.store(0.4f);
    t.cometY.store(0.0f);
    t.cometProximity.store(0.0f);
    t.cometFlash.store(0.0f);

    const auto planet = chart.mapToScreen(chart.planetMapPosition(0));
    const auto comet = chart.mapToScreen({0.4, 0.0});
    const double planetRadius = std::hypot(chart.planetMapPosition(0).x, chart.planetMapPosition(0).y);

    auto shotWithRing = [&](double radius, float width) {
        setPlain(p, "belt_radius", static_cast<float>(radius));
        setPlain(p, "belt_width", width);
        return paintOf(chart);
    };
    const auto clear = shotWithRing(0.55, 0.0f);
    auto pixel = [](const juce::Image& image, juce::Point<float> pt) { return image.getPixelAt(juce::roundToInt(pt.x), juce::roundToInt(pt.y)); };

    // A wide band over the planet leaves the planet's centre pixel as it is, so the planet is drawn after the ring.
    const auto overPlanet = shotWithRing(planetRadius, 0.2f);
    CHECK(pixel(overPlanet, planet) == pixel(clear, planet));
    CHECK(pixel(overPlanet, chart.mapToScreen({planetRadius * 0.5, 0.0})) != pixel(clear, chart.mapToScreen({planetRadius * 0.5, 0.0})));

    // The same for the comet head.
    const auto overComet = shotWithRing(0.4, 0.2f);
    CHECK(pixel(overComet, comet) == pixel(clear, comet));
    CHECK(pixel(overComet, comet).getBrightness() > 0.85f); // the comet's white core
    int ringChangedItsSurroundings = 0;
    for (const auto& off : {juce::Point<double>{0.4, 0.15}, juce::Point<double>{0.4, -0.15}, juce::Point<double>{0.33, 0.1}})
        ringChangedItsSurroundings += pixel(overComet, chart.mapToScreen(off)) != pixel(clear, chart.mapToScreen(off)) ? 1 : 0;
    CHECK(ringChangedItsSurroundings >= 2);
}

TEST_CASE("Dragging the ring sets belt_radius in one gesture, clamped, also at level 0", "[plugin][editor][belt]")
{
    for (const float level : {0.0f, 1.0f}) {
        CartographerAudioProcessor p;
        setPlain(p, "belt_level", level);
        cp::CartographerEditor* editor = nullptr;
        auto owner = makeEditor(p, editor);
        REQUIRE(editor != nullptr);
        auto& chart = editor->starChart();
        INFO("belt level " << level);
        GestureCounter gestures;
        param(p, "belt_radius").addListener(&gestures);
        const double deg = freeAngle(chart, {0.3, 0.4, 0.45});

        chart.mouseDown(mouseAt(chart, ringPoint(chart, 0.3, deg)));
        CHECK(raw(p, "belt_radius") == Catch::Approx(0.3f)); // a press alone does not move the ring
        chart.mouseDrag(mouseAt(chart, ringPoint(chart, 0.4, deg)));
        chart.mouseDrag(mouseAt(chart, ringPoint(chart, 0.45, deg)));
        chart.mouseUp(mouseAt(chart, ringPoint(chart, 0.45, deg)));
        CHECK(raw(p, "belt_radius") == Catch::Approx(0.45f).margin(2e-3));
        CHECK(gestures.begins == 1);
        CHECK(gestures.ends == 1);

        chart.mouseDown(mouseAt(chart, ringPoint(chart, 0.45, deg)));
        chart.mouseDrag(mouseAt(chart, ringPoint(chart, 0.9, deg)));
        CHECK(raw(p, "belt_radius") == Catch::Approx(0.55f));
        chart.mouseDrag(mouseAt(chart, ringPoint(chart, 0.02, deg)));
        CHECK(raw(p, "belt_radius") == Catch::Approx(0.1f));
        chart.mouseUp(mouseAt(chart, ringPoint(chart, 0.02, deg)));
        CHECK(gestures.begins == 2);
        CHECK(gestures.ends == 2);
        param(p, "belt_radius").removeListener(&gestures);
    }
}

TEST_CASE("Grabbing the ring by its edge does not make it jump", "[plugin][editor][belt]")
{
    CartographerAudioProcessor p;
    setPlain(p, "belt_width", 0.1f);
    cp::CartographerEditor* editor = nullptr;
    auto owner = makeEditor(p, editor);
    REQUIRE(editor != nullptr);
    auto& chart = editor->starChart();
    const double edge = 12.0 / static_cast<double>(chart.pixelsPerMapUnit()); // 12 px off the centre line, inside the 14 px reach
    const double deg = freeAngle(chart, {0.3 + edge, 0.35 + edge});
    const auto grab = ringPoint(chart, 0.3 + edge, deg);
    REQUIRE(chart.beltAt(grab));

    chart.mouseDown(mouseAt(chart, grab));
    CHECK(raw(p, "belt_radius") == Catch::Approx(0.3f));
    chart.mouseDrag(mouseAt(chart, ringPoint(chart, 0.35 + edge, deg))); // moved by 0.05 map units
    chart.mouseUp(mouseAt(chart, ringPoint(chart, 0.35 + edge, deg)));
    CHECK(raw(p, "belt_radius") == Catch::Approx(0.35f).margin(2e-3));
}

TEST_CASE("Pressing off the ring grabs nothing, and a planet wins the tie where the ring crosses it", "[plugin][editor][belt]")
{
    CartographerAudioProcessor p;
    cp::CartographerEditor* editor = nullptr;
    auto owner = makeEditor(p, editor);
    REQUIRE(editor != nullptr);
    auto& chart = editor->starChart();
    GestureCounter gestures;
    param(p, "belt_radius").addListener(&gestures);

    SECTION("off the ring")
    {
        const double deg = freeAngle(chart, {0.3, 0.45});
        REQUIRE_FALSE(chart.beltAt(ringPoint(chart, 0.45, deg)));
        chart.mouseDown(mouseAt(chart, ringPoint(chart, 0.45, deg)));
        chart.mouseDrag(mouseAt(chart, ringPoint(chart, 0.5, deg)));
        chart.mouseUp(mouseAt(chart, ringPoint(chart, 0.5, deg)));
        CHECK(raw(p, "belt_radius") == Catch::Approx(0.3f));
        CHECK(gestures.begins == 0);
    }
    SECTION("a planet on the ring")
    {
        const auto pos = chart.planetMapPosition(2);
        setPlain(p, "belt_radius", static_cast<float>(std::hypot(pos.x, pos.y)));
        const float ring = raw(p, "belt_radius");
        gestures = {};
        const auto onPlanet = chart.mapToScreen(pos);
        REQUIRE(chart.planetAt(onPlanet) == 2);
        REQUIRE(chart.beltAt(onPlanet)); // the point really is on the ring too
        editor->setActiveTab(cp::ObjectTab::comets);
        chart.mouseDown(mouseAt(chart, onPlanet));
        chart.mouseDrag(mouseAt(chart, onPlanet + juce::Point<float>(30.0f, 10.0f)));
        chart.mouseUp(mouseAt(chart, onPlanet + juce::Point<float>(30.0f, 10.0f)));
        CHECK(chart.selectedPlanet() == 2);
        CHECK(editor->activeTab() == cp::ObjectTab::planet);
        CHECK(raw(p, "belt_radius") == ring);
        CHECK(gestures.begins == 0);
    }
    param(p, "belt_radius").removeListener(&gestures);
}

TEST_CASE("The wheel over the ring edits belt_width within 0..0.2, and over a planet edits the planet", "[plugin][editor][belt]")
{
    CartographerAudioProcessor p;
    setPlain(p, "belt_width", 0.05f);
    cp::CartographerEditor* editor = nullptr;
    auto owner = makeEditor(p, editor);
    REQUIRE(editor != nullptr);
    auto& chart = editor->starChart();
    GestureCounter gestures;
    param(p, "belt_width").addListener(&gestures);
    const double deg = freeAngle(chart, {0.3});
    const auto onRing = ringPoint(chart, 0.3, deg);
    auto wheel = [](float dy) { return juce::MouseWheelDetails{0.0f, dy, false, false, false}; };

    chart.mouseWheelMove(mouseAt(chart, onRing), wheel(0.1f));
    const float up = raw(p, "belt_width");
    CHECK(up > 0.05f);
    CHECK(up <= 0.2f);
    CHECK(gestures.begins == 1);
    CHECK(gestures.ends == 1);
    chart.mouseWheelMove(mouseAt(chart, onRing), wheel(-0.1f));
    CHECK(raw(p, "belt_width") < up);
    chart.mouseWheelMove(mouseAt(chart, onRing), wheel(50.0f));
    CHECK(raw(p, "belt_width") == Catch::Approx(0.2f));
    chart.mouseWheelMove(mouseAt(chart, onRing), wheel(-50.0f));
    CHECK(raw(p, "belt_width") == 0.0f);
    CHECK(raw(p, "belt_radius") == Catch::Approx(0.3f)); // the wheel never touches the radius
    param(p, "belt_width").removeListener(&gestures);

    // Over a planet that sits on the ring the planet is edited, not the belt.
    const auto pos = chart.planetMapPosition(2);
    setPlain(p, "belt_radius", static_cast<float>(std::hypot(pos.x, pos.y)));
    setPlain(p, "belt_width", 0.05f);
    const float eccBefore = raw(p, "p3_ecc");
    const auto onPlanet = chart.mapToScreen(pos);
    REQUIRE(chart.planetAt(onPlanet) == 2);
    REQUIRE(chart.beltAt(onPlanet));
    chart.mouseWheelMove(mouseAt(chart, onPlanet), wheel(0.1f));
    CHECK(raw(p, "p3_ecc") != eccBefore);
    CHECK(raw(p, "belt_width") == Catch::Approx(0.05f));
}

TEST_CASE("Pressing or wheeling over the ring selects the Belt tab and leaves the planet selection alone", "[plugin][editor][tabs][belt]")
{
    CartographerAudioProcessor p;
    cp::CartographerEditor* editor = nullptr;
    auto owner = makeEditor(p, editor);
    REQUIRE(editor != nullptr);
    auto& chart = editor->starChart();
    chart.setSelectedPlanet(3);
    const double deg = freeAngle(chart, {0.3, 0.45});
    const auto onRing = ringPoint(chart, 0.3, deg);

    for (const auto from : {cp::ObjectTab::planet, cp::ObjectTab::comets}) {
        editor->setActiveTab(from);
        chart.mouseDown(mouseAt(chart, onRing));
        chart.mouseUp(mouseAt(chart, onRing));
        CHECK(editor->activeTab() == cp::ObjectTab::belt);
        CHECK(chart.selectedPlanet() == 3);

        editor->setActiveTab(from);
        chart.mouseWheelMove(mouseAt(chart, onRing), juce::MouseWheelDetails{0.0f, 0.1f, false, false, false});
        CHECK(editor->activeTab() == cp::ObjectTab::belt);
    }
    // Pressing beside the ring does not switch.
    editor->setActiveTab(cp::ObjectTab::comets);
    chart.mouseDown(mouseAt(chart, ringPoint(chart, 0.45, deg)));
    chart.mouseUp(mouseAt(chart, ringPoint(chart, 0.45, deg)));
    CHECK(editor->activeTab() == cp::ObjectTab::comets);
}

TEST_CASE("Restoring state or loading a preset never switches the tab or the chart selection", "[plugin][editor][tabs]")
{
    CartographerAudioProcessor p, other;
    cp::CartographerEditor* editor = nullptr;
    auto owner = makeEditor(p, editor);
    REQUIRE(editor != nullptr);
    editor->starChart().setSelectedPlanet(3);
    editor->setActiveTab(cp::ObjectTab::belt);

    setPlain(other, "p1_radius", 0.2f);
    setPlain(other, "belt_width", 0.15f);
    juce::MemoryBlock blob;
    other.getStateInformation(blob);
    p.setStateInformation(blob.getData(), static_cast<int>(blob.getSize()));
    REQUIRE(raw(p, "belt_width") == Catch::Approx(0.15f)); // the restore really happened
    CHECK(editor->activeTab() == cp::ObjectTab::belt);
    CHECK(editor->starChart().selectedPlanet() == 3);

    REQUIRE(p.getPresetManager().loadFactory(1).ok());
    CHECK(editor->activeTab() == cp::ObjectTab::belt);
    CHECK(editor->starChart().selectedPlanet() == 3);
}
