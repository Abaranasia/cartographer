#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <memory>
#include <vector>

#include "CartographerLookAndFeel.h"
#include "ParameterLayout.h"
#include "PluginProcessor.h"
#include "StarChart.h"

namespace cartographer::plugin {

using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
using ComboAttachment = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;

// A rotary knob with a caption, bound to one parameter.
class Knob : public juce::Component {
public:
    Knob(juce::AudioProcessorValueTreeState& state, const juce::String& paramId, const juce::String& caption);
    void resized() override;

private:
    juce::Slider slider_{juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow};
    juce::Label label_;
    std::unique_ptr<SliderAttachment> attachment_;
};

// Inspector of the selected planet: enable, moons, radius, phase, eccentricity and level.
class PlanetInspector : public juce::Component {
public:
    explicit PlanetInspector(juce::AudioProcessorValueTreeState& state);
    void setPlanet(int planetIndex);
    void paint(juce::Graphics&) override;
    void resized() override;

private:
    juce::AudioProcessorValueTreeState& state_;
    juce::Label title_;
    juce::ToggleButton enable_{"Enabled"};
    juce::Label moonsLabel_;
    juce::ComboBox moons_;
    std::unique_ptr<ButtonAttachment> enableAttachment_;
    std::unique_ptr<ComboAttachment> moonsAttachment_;
    std::array<std::unique_ptr<Knob>, 4> knobs_;
    int planet_ = 0;
};

class CartographerEditor : public juce::AudioProcessorEditor {
public:
    explicit CartographerEditor(CartographerAudioProcessor&);
    ~CartographerEditor() override;

    void paint(juce::Graphics&) override;
    void resized() override;

    StarChart& starChart() noexcept { return chart_; }

private:
    void releaseForceAlignmentSoon();

    CartographerAudioProcessor& processor_;
    CartographerLookAndFeel laf_;

    StarChart chart_;
    LevelMeter meter_;
    juce::Label title_;
    juce::ComboBox modeBox_;
    juce::ToggleButton droneAlwaysOn_{"Drone Always On"};
    juce::TextButton forceButton_{"Force Alignment"};
    std::vector<std::unique_ptr<Knob>> knobs_;
    PlanetInspector inspector_;
    std::unique_ptr<ComboAttachment> modeAttachment_;
    std::unique_ptr<ButtonAttachment> droneAttachment_;
    bool forceHeld_ = false;
};

} // namespace cartographer::plugin
