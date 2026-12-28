#include "StarChart.h"

#include "CartographerLookAndFeel.h"
#include "ParameterLayout.h"

#include <cartographer/AsteroidBelt.h>
#include <cartographer/GravityField.h>
#include <cartographer/Kepler.h>

#include <algorithm>
#include <cmath>

namespace cartographer::plugin {

namespace {
constexpr float kPi = juce::MathConstants<float>::pi;

float discRadius(float level) { return 6.0f + 6.0f * level; }

constexpr float kBeltReachMinPx = 6.0f, kBeltReachMaxPx = 14.0f; // each side of the ring centre line
constexpr float kBeltWheelStep = 0.2f;                           // fraction of the width range per unit of wheel delta
constexpr float kBeltFillAlpha = 0.10f, kBeltLineAlpha = 0.25f;  // guide band
constexpr float kAsteroidMinPx = 1.5f, kAsteroidGrowPx = 1.5f;   // asteroid radius: 1.5 + 1.5 * level
constexpr float kAsteroidMinAlpha = 0.35f, kAsteroidLevelAlpha = 0.65f;
constexpr float kGateDimFloor = 0.3f; // asteroid alpha factor at a closed gate: 0.3 + 0.7 * droneGate
} // namespace

juce::Point<double> StarChart::cometTailEnd(juce::Point<double> head, double x, double y, double proximity) noexcept
{
    const double r = std::hypot(x, y);
    if (!(r > 1.0e-9) || !std::isfinite(r)) return head; // no defined direction
    const double p = proximity > 0.0 ? std::min(proximity, 1.0) : 0.0;
    const double len = 0.08 + 0.35 * p;
    return {head.x + len * x / r, head.y + len * y / r};
}

StarChart::StarChart(CartographerAudioProcessor& p) : processor_(p)
{
    setOpaque(true);
    startTimerHz(30);
}

StarChart::~StarChart() { stopTimer(); }

float StarChart::paramValue(int planet, const char* suffix) const
{
    return processor_.getValueTreeState().getRawParameterValue(planetParamId(planet, suffix))->load(std::memory_order_relaxed);
}

void StarChart::setParam(const std::string& id, float plainValue)
{
    if (auto* p = dynamic_cast<juce::RangedAudioParameter*>(processor_.getValueTreeState().getParameter(id)))
        p->setValueNotifyingHost(p->convertTo0to1(plainValue));
}

juce::Point<float> StarChart::mapToScreen(juce::Point<double> m) const noexcept
{
    const auto b = getLocalBounds().toFloat();
    const double scale = std::min(b.getWidth(), b.getHeight()) * 0.5 / kMapExtent;
    const auto c = b.getCentre();
    return {static_cast<float>(c.x + m.x * scale), static_cast<float>(c.y - m.y * scale)};
}

juce::Point<double> StarChart::screenToMap(juce::Point<float> s) const noexcept
{
    const auto b = getLocalBounds().toFloat();
    const double scale = std::min(b.getWidth(), b.getHeight()) * 0.5 / kMapExtent;
    const auto c = b.getCentre();
    return {(static_cast<double>(s.x) - c.x) / scale, (c.y - static_cast<double>(s.y)) / scale};
}

juce::Point<double> StarChart::planetMapPosition(int planet) const
{
    const double a = paramValue(planet, kPlanetRadiusSuffix);
    const double e = paramValue(planet, kPlanetEccSuffix);
    const double phase = paramValue(planet, kPlanetPhaseSuffix);
    const double adv = processor_.getTelemetry().planetAdvanceTurns[planet].load(std::memory_order_relaxed);
    const auto s = ellipseState(a, e, 2.0 * juce::MathConstants<double>::pi * (phase + adv), planetPeriapsisAngle(planet));
    return {s.x, s.y};
}

float StarChart::pixelsPerMapUnit() const noexcept
{
    const auto b = getLocalBounds().toFloat();
    return std::min(b.getWidth(), b.getHeight()) * 0.5f / static_cast<float>(kMapExtent);
}

float StarChart::beltBandThickness(float width, float pixelsPerMapUnit) noexcept
{
    return std::max(kMinBandPx, 2.0f * width * pixelsPerMapUnit);
}

float StarChart::beltHitReach(float width, float pixelsPerMapUnit) noexcept
{
    return std::clamp(width * pixelsPerMapUnit, kBeltReachMinPx, kBeltReachMaxPx);
}

float StarChart::beltValue(const char* id) const
{
    return processor_.getValueTreeState().getRawParameterValue(id)->load(std::memory_order_relaxed);
}

bool StarChart::beltAt(juce::Point<float> screen) const
{
    const auto m = screenToMap(screen);
    const float scale = pixelsPerMapUnit();
    const float offPx = static_cast<float>(std::abs(std::hypot(m.x, m.y) - static_cast<double>(beltValue(kBeltRadiusId)))) * scale;
    return offPx <= beltHitReach(beltValue(kBeltWidthId), scale);
}

void StarChart::dragBeltTo(double radius)
{
    setParam(kBeltRadiusId, static_cast<float>(std::clamp(radius, kMinOrbitRadius, kMaxOrbitRadius)));
}

void StarChart::nudgeParam(const char* id, float plainValue)
{
    if (auto* p = dynamic_cast<juce::RangedAudioParameter*>(processor_.getValueTreeState().getParameter(id))) {
        p->beginChangeGesture();
        p->setValueNotifyingHost(p->convertTo0to1(plainValue));
        p->endChangeGesture();
    }
}

std::vector<StarChart::BeltAsteroid> StarChart::beltAsteroids() const
{
    std::vector<BeltAsteroid> out;
    const float level = std::clamp(beltValue(kBeltLevelId), 0.0f, 1.0f);
    if (!(level > 0.0f)) return out; // no ghost asteroids at level 0: the guide band is all that shows
    const auto& t = processor_.getTelemetry();
    const float gate = std::clamp(t.droneGate.load(std::memory_order_relaxed), 0.0f, 1.0f);
    const float gain = (kAsteroidMinAlpha + kAsteroidLevelAlpha * level) * (kGateDimFloor + (1.0f - kGateDimFloor) * gate);
    out.reserve(kMaxGrains);
    for (const auto& word : t.beltSlot) {
        const auto slot = unpackBeltSlot(word.load(std::memory_order_relaxed));
        if (!slot.live) continue;
        const double theta = 2.0 * juce::MathConstants<double>::pi * static_cast<double>(slot.angleTurns);
        const double r = static_cast<double>(slot.radius);
        const float fade = std::sin(kPi * slot.age01);
        out.push_back({mapToScreen({r * std::cos(theta), r * std::sin(theta)}), kAsteroidMinPx + kAsteroidGrowPx * level, fade * fade * gain});
    }
    return out;
}

int StarChart::planetAt(juce::Point<float> screen) const
{
    int best = -1;
    float bestDist = 1e9f;
    for (int i = 0; i < kNumPlanets; ++i) {
        const auto sp = mapToScreen(planetMapPosition(i));
        const float d = sp.getDistanceFrom(screen);
        const float reach = discRadius(paramValue(i, kPlanetLevelSuffix)) + 8.0f;
        if (d <= reach && d < bestDist) {
            bestDist = d;
            best = i;
        }
    }
    return best;
}

void StarChart::setSelectedPlanet(int index)
{
    index = std::clamp(index, 0, kNumPlanets - 1);
    if (index == selected_) return;
    selected_ = index;
    if (onSelectionChanged) onSelectionChanged(selected_);
    repaint();
}

void StarChart::beginGestures(int planet)
{
    auto& vts = processor_.getValueTreeState();
    dragParams_[0] = dynamic_cast<juce::RangedAudioParameter*>(vts.getParameter(planetParamId(planet, kPlanetRadiusSuffix)));
    dragParams_[1] = dynamic_cast<juce::RangedAudioParameter*>(vts.getParameter(planetParamId(planet, kPlanetPhaseSuffix)));
    for (auto* p : dragParams_)
        if (p != nullptr) p->beginChangeGesture();
}

void StarChart::endGestures()
{
    for (auto*& p : dragParams_) {
        if (p != nullptr) p->endChangeGesture();
        p = nullptr;
    }
}

void StarChart::dragPlanetTo(int planet, juce::Point<double> mapPos)
{
    if (planet < 0 || planet >= kNumPlanets) return;
    const double r = std::max(std::hypot(mapPos.x, mapPos.y), 1e-3);
    const double theta = std::atan2(mapPos.y, mapPos.x);
    const double e = paramValue(planet, kPlanetEccSuffix);
    const auto d = solveDrop(r, theta, e, planetPeriapsisAngle(planet));
    const double a = std::clamp(d.a, kMinOrbitRadius, kMaxOrbitRadius);
    const double advance = processor_.getTelemetry().planetAdvanceTurns[planet].load(std::memory_order_relaxed);
    const double phase = wrapTurns(d.meanAnomaly / (2.0 * juce::MathConstants<double>::pi) - advance);
    setParam(planetParamId(planet, kPlanetRadiusSuffix), static_cast<float>(a));
    setParam(planetParamId(planet, kPlanetPhaseSuffix), static_cast<float>(phase));
}

void StarChart::mouseMove(const juce::MouseEvent& e)
{
    const int h = planetAt(e.position);
    const bool onRing = h < 0 && beltAt(e.position);
    if (h != hovered_ || onRing != beltHovered_) {
        hovered_ = h;
        beltHovered_ = onRing;
        setMouseCursor(h >= 0 || onRing ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
        repaint();
    }
}

void StarChart::mouseExit(const juce::MouseEvent&)
{
    hovered_ = -1;
    beltHovered_ = false;
    setMouseCursor(juce::MouseCursor::NormalCursor);
    repaint();
}

void StarChart::mouseDown(const juce::MouseEvent& e)
{
    const int idx = planetAt(e.position);
    if (idx < 0) {
        if (!beltAt(e.position)) return;
        // Planets won the tie above; this press is on the ring. Remember how far the grab is from the centre line so
        // that taking the ring by its edge does not make it jump.
        const auto m = screenToMap(e.position);
        beltGrabOffset_ = static_cast<double>(beltValue(kBeltRadiusId)) - std::hypot(m.x, m.y);
        beltDragParam_ = dynamic_cast<juce::RangedAudioParameter*>(processor_.getValueTreeState().getParameter(kBeltRadiusId));
        if (beltDragParam_ != nullptr) beltDragParam_->beginChangeGesture();
        beltDragging_ = true;
        if (onBeltPicked) onBeltPicked();
        return;
    }
    setSelectedPlanet(idx);
    if (onObjectPicked) onObjectPicked(idx);
    dragging_ = idx;
    dragMoved_ = false;
    beginGestures(idx);
}

void StarChart::mouseDrag(const juce::MouseEvent& e)
{
    if (beltDragging_) {
        const auto m = screenToMap(e.position);
        dragBeltTo(std::hypot(m.x, m.y) + beltGrabOffset_);
        return;
    }
    if (dragging_ < 0) return;
    lastDragMap_ = screenToMap(e.position);
    dragMoved_ = true;
    dragPlanetTo(dragging_, lastDragMap_);
}

void StarChart::mouseUp(const juce::MouseEvent&)
{
    if (beltDragging_) {
        if (beltDragParam_ != nullptr) beltDragParam_->endChangeGesture();
        beltDragParam_ = nullptr;
        beltDragging_ = false;
        return;
    }
    if (dragging_ < 0) return;
    endGestures();
    dragging_ = -1;
}

void StarChart::mouseDoubleClick(const juce::MouseEvent& e)
{
    const int idx = planetAt(e.position);
    if (idx < 0) return;
    if (auto* p = processor_.getValueTreeState().getParameter(planetParamId(idx, kPlanetEnableSuffix))) {
        const bool on = paramValue(idx, kPlanetEnableSuffix) >= 0.5f;
        p->beginChangeGesture();
        p->setValueNotifyingHost(on ? 0.0f : 1.0f);
        p->endChangeGesture();
    }
}

void StarChart::mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    const int idx = planetAt(e.position);
    const float dy = wheel.isReversed ? -wheel.deltaY : wheel.deltaY;
    if (idx < 0) {
        if (!beltAt(e.position)) {
            juce::Component::mouseWheelMove(e, wheel);
            return;
        }
        nudgeParam(kBeltWidthId, std::clamp(beltValue(kBeltWidthId) + dy * kBeltWheelStep * kBeltMaxWidth, 0.0f, kBeltMaxWidth));
        if (onBeltPicked) onBeltPicked();
        return;
    }
    const float ecc = std::clamp(paramValue(idx, kPlanetEccSuffix) + dy * 0.5f, 0.0f, static_cast<float>(kMaxEccentricity));
    nudgeParam(planetParamId(idx, kPlanetEccSuffix).c_str(), ecc);
    setSelectedPlanet(idx);
    if (onObjectPicked) onObjectPicked(idx);
}

void StarChart::timerCallback()
{
    // Keep a dragged planet pinned under the cursor while its orbit carries it along.
    if (dragging_ >= 0 && dragMoved_) dragPlanetTo(dragging_, lastDragMap_);
    repaint();
}

void StarChart::paint(juce::Graphics& g)
{
    const auto& t = processor_.getTelemetry();
    const auto b = getLocalBounds().toFloat();
    const auto centre = b.getCentre();
    const float scale = std::min(b.getWidth(), b.getHeight()) * 0.5f / static_cast<float>(kMapExtent);
    const float intensity = t.solarIntensity.load(std::memory_order_relaxed);
    const float flare = t.solarFlare.load(std::memory_order_relaxed);
    const float flash = t.alignmentFlash.load(std::memory_order_relaxed);

    g.setGradientFill(juce::ColourGradient(palette::backgroundLift, centre.x, centre.y, palette::background, b.getX(), b.getY(), true));
    g.fillAll();

    // Concentric orbit rings.
    for (int i = 1; i <= 11; ++i) {
        const float r = 0.1f * static_cast<float>(i) * scale;
        const bool playable = i >= 1 && i <= 6;
        g.setColour(palette::ring.withAlpha(playable ? 0.45f : 0.2f));
        g.drawEllipse(centre.x - r, centre.y - r, r * 2.0f, r * 2.0f, i % 5 == 0 ? 1.4f : 0.8f);
    }
    // Radial angle ticks.
    for (int deg = 0; deg < 360; deg += 10) {
        const float a = deg * kPi / 180.0f;
        const bool major = deg % 30 == 0;
        const float r0 = (major ? 1.0f : 1.04f) * static_cast<float>(1.0) * scale;
        const float r1 = 1.08f * scale;
        g.setColour(palette::ring.withAlpha(major ? 0.9f : 0.5f));
        g.drawLine(centre.x + std::cos(a) * r0, centre.y - std::sin(a) * r0, centre.x + std::cos(a) * r1, centre.y - std::sin(a) * r1,
                   major ? 1.4f : 0.8f);
        if (major) {
            g.setColour(palette::ring.withAlpha(0.18f));
            g.drawLine(centre.x, centre.y, centre.x + std::cos(a) * r0, centre.y - std::sin(a) * r0, 0.6f);
        }
    }

    // Belt guide band (always drawn, below the orbit paths, planets and comet): radius +- width, at least 2 px thick.
    {
        const float beltR = beltValue(kBeltRadiusId) * scale;
        const float thickness = beltBandThickness(beltValue(kBeltWidthId), scale);
        g.setColour(palette::belt.withAlpha(kBeltFillAlpha));
        g.drawEllipse(centre.x - beltR, centre.y - beltR, beltR * 2.0f, beltR * 2.0f, thickness);
        g.setColour(palette::belt.withAlpha(kBeltLineAlpha));
        g.drawEllipse(centre.x - beltR, centre.y - beltR, beltR * 2.0f, beltR * 2.0f, 1.0f);
    }

    // Per-planet state.
    std::array<juce::Point<float>, kNumPlanets> pos;
    std::array<bool, kNumPlanets> on{};
    std::array<juce::Point<double>, kNumPlanets> mapPos;
    for (int i = 0; i < kNumPlanets; ++i) {
        mapPos[static_cast<std::size_t>(i)] = planetMapPosition(i);
        pos[static_cast<std::size_t>(i)] = mapToScreen(mapPos[static_cast<std::size_t>(i)]);
        on[static_cast<std::size_t>(i)] = paramValue(i, kPlanetEnableSuffix) >= 0.5f;
    }

    // Elliptical orbit paths.
    for (int i = 0; i < kNumPlanets; ++i) {
        const double a = paramValue(i, kPlanetRadiusSuffix);
        const double e = paramValue(i, kPlanetEccSuffix);
        juce::Path path;
        constexpr int kSteps = 96;
        for (int s = 0; s <= kSteps; ++s) {
            const auto st = ellipseState(a, e, 2.0 * juce::MathConstants<double>::pi * s / kSteps, planetPeriapsisAngle(i));
            const auto p = mapToScreen({st.x, st.y});
            if (s == 0)
                path.startNewSubPath(p);
            else
                path.lineTo(p);
        }
        const auto col = palette::planets[static_cast<std::size_t>(i)];
        const float alpha = (i == selected_ ? 0.55f : 0.3f) * (on[static_cast<std::size_t>(i)] ? 1.0f : 0.35f);
        g.setColour(col.withAlpha(alpha));
        g.strokePath(path, juce::PathStrokeType(i == selected_ ? 1.6f : 1.0f));
    }

    // Gravity lines between nearby planets; alpha follows the pull.
    const float gravity = processor_.getValueTreeState().getRawParameterValue(kGravityId)->load(std::memory_order_relaxed);
    for (int i = 0; i < kNumPlanets; ++i)
        for (int j = i + 1; j < kNumPlanets; ++j) {
            if (!on[static_cast<std::size_t>(i)] || !on[static_cast<std::size_t>(j)]) continue;
            const double dx = mapPos[static_cast<std::size_t>(i)].x - mapPos[static_cast<std::size_t>(j)].x;
            const double dy = mapPos[static_cast<std::size_t>(i)].y - mapPos[static_cast<std::size_t>(j)].y;
            const float pull = static_cast<float>(pairPull(std::hypot(dx, dy))) * gravity;
            if (pull < 0.03f) continue;
            g.setColour(juce::Colours::white.withAlpha(std::min(0.7f, pull * 1.2f)));
            g.drawLine({pos[static_cast<std::size_t>(i)], pos[static_cast<std::size_t>(j)]}, 1.0f + 1.5f * pull);
        }

    // Star with solar-activity glow and flare pulse.
    {
        const float r0 = 12.0f + 8.0f * intensity;
        g.setGradientFill(juce::ColourGradient(palette::star.withAlpha(0.55f + 0.4f * flare), centre.x, centre.y,
                                               palette::star.withAlpha(0.0f), centre.x + r0 * 4.0f, centre.y, true));
        g.fillEllipse(centre.x - r0 * 4.0f, centre.y - r0 * 4.0f, r0 * 8.0f, r0 * 8.0f);
        g.setColour(palette::star);
        g.fillEllipse(centre.x - r0 * 0.5f, centre.y - r0 * 0.5f, r0, r0);
        g.setColour(juce::Colours::white.withAlpha(0.9f));
        g.fillEllipse(centre.x - r0 * 0.25f, centre.y - r0 * 0.25f, r0 * 0.5f, r0 * 0.5f);
        if (flare > 0.02f) {
            const float rr = r0 * (1.5f + 5.0f * (1.0f - flare));
            g.setColour(palette::star.withAlpha(flare * 0.6f));
            g.drawEllipse(centre.x - rr, centre.y - rr, rr * 2.0f, rr * 2.0f, 1.0f + 3.0f * flare);
        }
    }

    // Asteroids: the live belt grains, between the star and the planets so that planets stay on top (and win clicks).
    for (const auto& a : beltAsteroids()) {
        g.setColour(palette::belt.brighter(0.4f).withAlpha(a.alpha));
        g.fillEllipse(a.position.x - a.radiusPx, a.position.y - a.radiusPx, a.radiusPx * 2.0f, a.radiusPx * 2.0f);
    }

    // Planets and moons.
    for (int i = 0; i < kNumPlanets; ++i) {
        const auto idx = static_cast<std::size_t>(i);
        const auto col = palette::planets[idx];
        const float level = paramValue(i, kPlanetLevelSuffix);
        const float r = discRadius(level) * (on[idx] ? 1.0f : 0.7f) + (i == hovered_ ? 2.0f : 0.0f);
        const float alpha = on[idx] ? 1.0f : 0.3f;
        const auto p = pos[idx];
        g.setGradientFill(juce::ColourGradient(col.withAlpha(0.45f * alpha), p.x, p.y, col.withAlpha(0.0f), p.x + r * 3.0f, p.y, true));
        g.fillEllipse(p.x - r * 3.0f, p.y - r * 3.0f, r * 6.0f, r * 6.0f);
        g.setGradientFill(juce::ColourGradient(col.brighter(0.6f).withAlpha(alpha), p.x - r * 0.3f, p.y - r * 0.3f,
                                               col.darker(0.4f).withAlpha(alpha), p.x + r, p.y + r, true));
        g.fillEllipse(p.x - r, p.y - r, r * 2.0f, r * 2.0f);
        if (i == selected_ || i == hovered_) {
            g.setColour(juce::Colours::white.withAlpha(i == hovered_ ? 0.9f : 0.5f));
            g.drawEllipse(p.x - r - 4.0f, p.y - r - 4.0f, (r + 4.0f) * 2.0f, (r + 4.0f) * 2.0f, 1.2f);
        }
        if (flash > 0.01f && on[idx]) {
            const float hr = r + 10.0f + 30.0f * (1.0f - flash);
            g.setColour(juce::Colours::white.withAlpha(0.6f * flash));
            g.drawEllipse(p.x - hr, p.y - hr, hr * 2.0f, hr * 2.0f, 1.5f + 3.0f * flash);
        }
        const int moons = static_cast<int>(std::lround(paramValue(i, kPlanetMoonsSuffix)));
        for (int k = 0; k < moons && on[idx]; ++k) {
            const double mx = t.moonX[i][k].load(std::memory_order_relaxed);
            const double my = t.moonY[i][k].load(std::memory_order_relaxed);
            const auto mp = mapToScreen({mapPos[idx].x + mx, mapPos[idx].y + my});
            g.setColour(col.withAlpha(0.18f));
            g.drawEllipse(p.x - 0.055f * scale, p.y - 0.055f * scale, 0.11f * scale, 0.11f * scale, 0.6f);
            g.setColour(col.brighter(0.4f));
            g.fillEllipse(mp.x - 2.5f, mp.y - 2.5f, 5.0f, 5.0f);
        }
    }

    // Comet: drawn only from telemetry, after the moons. Head, anti-sunward tail and a periapsis flash ring.
    if (t.cometActive.load(std::memory_order_relaxed)) {
        const double cx = t.cometX.load(std::memory_order_relaxed);
        const double cy = t.cometY.load(std::memory_order_relaxed);
        const float prox = std::clamp(t.cometProximity.load(std::memory_order_relaxed), 0.0f, 1.0f);
        const float cflash = std::clamp(t.cometFlash.load(std::memory_order_relaxed), 0.0f, 1.0f);
        if (std::isfinite(cx) && std::isfinite(cy)) {
            const auto head = mapToScreen({cx, cy});
            const auto tail = mapToScreen(cometTailEnd({cx, cy}, cx, cy, static_cast<double>(prox)));
            g.setGradientFill(juce::ColourGradient(palette::comet.withAlpha(0.8f), head.x, head.y, palette::comet.withAlpha(0.0f), tail.x,
                                                   tail.y, false));
            g.drawLine({head, tail}, 2.0f + 2.0f * prox);
            const float hr = 3.5f + 1.5f * prox;
            g.setGradientFill(juce::ColourGradient(palette::comet.withAlpha(0.5f), head.x, head.y, palette::comet.withAlpha(0.0f),
                                                   head.x + hr * 3.0f, head.y, true));
            g.fillEllipse(head.x - hr * 3.0f, head.y - hr * 3.0f, hr * 6.0f, hr * 6.0f);
            g.setColour(palette::comet);
            g.fillEllipse(head.x - hr, head.y - hr, hr * 2.0f, hr * 2.0f);
            g.setColour(juce::Colours::white);
            g.fillEllipse(head.x - hr * 0.5f, head.y - hr * 0.5f, hr, hr);
            if (cflash > 0.01f) {
                const float fr = hr + 6.0f + 26.0f * (1.0f - cflash);
                g.setColour(palette::comet.withAlpha(0.7f * cflash));
                g.drawEllipse(head.x - fr, head.y - fr, fr * 2.0f, fr * 2.0f, 1.0f + 2.5f * cflash);
            }
        }
    }

    // Alignment flash across the whole chart.
    if (flash > 0.01f) {
        g.setColour(juce::Colours::white.withAlpha(0.08f * flash));
        g.fillAll();
        const float rr = (1.0f - flash) * 1.1f * scale;
        g.setColour(palette::accent.withAlpha(0.6f * flash));
        g.drawEllipse(centre.x - rr, centre.y - rr, rr * 2.0f, rr * 2.0f, 2.0f + 6.0f * flash);
    }

    // Info overlay: current mode and the last alignment event.
    const int cur = t.currentMode.load(std::memory_order_relaxed);
    const int tgt = t.targetMode.load(std::memory_order_relaxed);
    juce::String modeText = "Mode: " + juce::String(cartographer::modeName(cur));
    if (cur != tgt) modeText << " -> " << cartographer::modeName(tgt);
    const auto count = t.alignmentCount.load(std::memory_order_relaxed);
    juce::String eventText = "Last alignment: ";
    if (count == 0)
        eventText << "none";
    else
        eventText << Engine::alignmentName(t.lastAlignmentType.load(std::memory_order_relaxed)) << " of "
                  << t.lastAlignmentPlanets.load(std::memory_order_relaxed) << " planets (event " << static_cast<int>(count) << ")";
    g.setFont(juce::FontOptions(15.0f));
    g.setColour(palette::text);
    g.drawText(modeText, 12, 8, getWidth() - 24, 20, juce::Justification::centredLeft);
    g.setFont(juce::FontOptions(13.0f));
    g.setColour(flash > 0.05f ? palette::accent : palette::dimText);
    g.drawText(eventText, 12, 28, getWidth() - 24, 18, juce::Justification::centredLeft);
    g.setColour(palette::dimText.withAlpha(0.8f));
    g.drawText("Ring: drag for radius, wheel for width", 12, getHeight() - 42, getWidth() - 24, 18, juce::Justification::centredLeft);
    g.drawText("Drag: move planet   Wheel: eccentricity   Double-click: enable/disable", 12, getHeight() - 24, getWidth() - 24, 18,
               juce::Justification::centredLeft);
}

LevelMeter::LevelMeter(const CartographerAudioProcessor& p) : processor_(p) { startTimerHz(30); }

void LevelMeter::paint(juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat().reduced(1.0f);
    g.setColour(palette::panel);
    g.fillRoundedRectangle(b, 3.0f);
    const auto& t = processor_.getTelemetry();
    const float peaks[2] = {t.peakL.load(std::memory_order_relaxed), t.peakR.load(std::memory_order_relaxed)};
    const float barW = (b.getWidth() - 6.0f) * 0.5f;
    for (int c = 0; c < 2; ++c) {
        const float db = 20.0f * std::log10(std::max(peaks[c], 1e-5f));
        const float norm = std::clamp((db + 60.0f) / 60.0f, 0.0f, 1.0f);
        const float h = norm * (b.getHeight() - 4.0f);
        const float x = b.getX() + 2.0f + static_cast<float>(c) * (barW + 2.0f);
        const float yBottom = b.getBottom() - 2.0f;
        g.setGradientFill(juce::ColourGradient(palette::accent, x, yBottom, juce::Colour(0xffff6b6b), x, b.getY(), false));
        g.fillRect(x, yBottom - h, barW, h);
    }
}

} // namespace cartographer::plugin
