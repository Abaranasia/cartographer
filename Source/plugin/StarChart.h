#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

#include <functional>
#include <vector>

#include "PluginProcessor.h"

namespace cartographer::plugin {

// The celestial map. Reads the engine telemetry (lock-free atomics) at 30 Hz; planets are edited by dragging,
// which writes the radius/phase parameters through host change gestures.
class StarChart : public juce::Component, private juce::Timer {
public:
    explicit StarChart(CartographerAudioProcessor&);
    ~StarChart() override;

    void paint(juce::Graphics&) override;
    void mouseMove(const juce::MouseEvent&) override;
    void mouseExit(const juce::MouseEvent&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseDoubleClick(const juce::MouseEvent&) override;
    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

    int selectedPlanet() const noexcept { return selected_; }
    void setSelectedPlanet(int index);
    std::function<void(int)> onSelectionChanged;
    // Fires on every press or wheel over a planet (with its index), including the one already selected, so the
    // editor can bring that planet's tab forward even though the selection did not change.
    std::function<void(int)> onObjectPicked;
    // Fires on every press or wheel over the belt ring (not over a planet: planets win the tie), so the editor can
    // bring the Belt tab forward. A second callback rather than a -1 convention on onObjectPicked, so a planet index
    // is never overloaded with "no planet".
    std::function<void()> onBeltPicked;

    // Map units visible from the centre to the edge of the shorter side.
    static constexpr double kMapExtent = 1.1;
    juce::Point<float> mapToScreen(juce::Point<double> map) const noexcept;
    juce::Point<double> screenToMap(juce::Point<float> screen) const noexcept;
    // Screen pixels per map unit at the current size.
    float pixelsPerMapUnit() const noexcept;

    // Current planet position in map units (from the parameters plus the published orbital advance).
    juce::Point<double> planetMapPosition(int planet) const;
    // Places a planet at a map position: converts it to (radius, phase) with the inverse Kepler solution and writes
    // the parameters. Callers inside a drag wrap this in change gestures (see mouseDown/mouseUp).
    void dragPlanetTo(int planet, juce::Point<double> mapPosition);
    // Returns the planet whose disc is under the point, or -1.
    int planetAt(juce::Point<float> screen) const;

    // The belt ring. Its guide band spans belt_radius +- belt_width and is at least kMinBandPx thick; a band that thin is
    // still easy to see but not wide enough to grab, so the hit reach is clamp(width * scale, 6, 14) px each side.
    static constexpr float kMinBandPx = 2.0f;
    static float beltBandThickness(float width, float pixelsPerMapUnit) noexcept;
    static float beltHitReach(float width, float pixelsPerMapUnit) noexcept;
    // True when the point lies on the ring (tested after planetAt; callers give planets priority).
    bool beltAt(juce::Point<float> screen) const;
    // Sets belt_radius (clamped to the orbit range). Callers inside a drag wrap this in change gestures.
    void dragBeltTo(double radius);

    // One asteroid per live belt slot of the engine telemetry, read at the published angle and radius. Empty at belt
    // level 0. Alpha is sin^2(pi * age) * (0.35 + 0.65 * level) * (0.3 + 0.7 * droneGate): a closed gate dims to 30%.
    struct BeltAsteroid {
        juce::Point<float> position;
        float radiusPx;
        float alpha;
    };
    std::vector<BeltAsteroid> beltAsteroids() const;

    // End of a comet's tail in map units. The tail points away from the star (along (x, y) / r from the head) and
    // is (0.08 + 0.35 * proximity) long, so it grows as the comet nears the star. Pure and finite for any input.
    static juce::Point<double> cometTailEnd(juce::Point<double> head, double x, double y, double proximity) noexcept;

private:
    void timerCallback() override;
    float paramValue(int planet, const char* suffix) const;
    void setParam(const std::string& id, float plainValue);
    void beginGestures(int planet);
    void endGestures();
    float beltValue(const char* id) const;
    // One whole change gesture around a single parameter write (wheel edits).
    void nudgeParam(const char* id, float plainValue);

    CartographerAudioProcessor& processor_;
    int hovered_ = -1;
    int selected_ = 0;
    int dragging_ = -1;
    bool beltHovered_ = false;
    bool beltDragging_ = false;
    double beltGrabOffset_ = 0.0; // belt_radius minus the cursor radius at the press: grabbing an edge does not jump
    juce::RangedAudioParameter* beltDragParam_ = nullptr;
    juce::Point<double> lastDragMap_;
    bool dragMoved_ = false;
    std::array<juce::RangedAudioParameter*, 2> dragParams_{};
};

// Small stereo level meter driven by the engine's decaying peak telemetry.
class LevelMeter : public juce::Component, private juce::Timer {
public:
    explicit LevelMeter(const CartographerAudioProcessor& p);
    ~LevelMeter() override { stopTimer(); }
    void paint(juce::Graphics&) override;

private:
    void timerCallback() override { repaint(); }
    const CartographerAudioProcessor& processor_;
};

} // namespace cartographer::plugin
