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

// Width of the right-hand control panel for an editor of the given width: clamp(w * 0.36, 330, 400). Shared by
// paint() and resized() so the divider and the layout always agree.
int rightPanelWidth(int editorWidth) noexcept;

// A rotary knob with a caption, bound to one parameter.
class Knob : public juce::Component {
public:
    Knob(juce::AudioProcessorValueTreeState& state, const juce::String& paramId, const juce::String& caption);
    void resized() override;

    const juce::String& paramId() const noexcept { return paramId_; }
    juce::Slider& slider() noexcept { return slider_; }

private:
    juce::String paramId_;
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
    // The four knobs of the shown planet (radius, phase, eccentricity, level).
    std::vector<Knob*> knobs() const;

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

// A titled row of knobs for one object tab (Belt, Comets). The knobs keep their attachments while the panel is hidden.
class KnobPanel : public juce::Component {
public:
    struct Spec {
        const char* id;
        const char* caption;
    };
    KnobPanel(juce::AudioProcessorValueTreeState& state, const juce::String& title, std::vector<Spec> specs);
    void paint(juce::Graphics&) override;
    void resized() override;
    std::vector<Knob*> knobs() const;

private:
    juce::Label title_;
    std::vector<std::unique_ptr<Knob>> knobs_;
};

// The object whose controls fill the tab panel under the global knobs.
enum class ObjectTab { planet, belt, comets };

// Compact preset browser: combo (Factory then User), previous/next, Save and Delete. All logic is in PresetManager;
// this component only presents it. The shown text and the Delete button follow the processor state (polled at 4 Hz,
// so host-driven state restores are reflected too).
class PresetBar : public juce::Component, private juce::Timer {
public:
    explicit PresetBar(CartographerAudioProcessor&);
    ~PresetBar() override;

    void resized() override;

    juce::ComboBox& combo() noexcept { return combo_; }
    bool isDeleteEnabled() const noexcept { return delete_.isEnabled(); }
    // Rebuilds the combo from the preset list and re-syncs selection and text.
    void refresh();

private:
    void timerCallback() override { updateStatus(); }
    void updateStatus();
    void comboChanged();
    void step(int direction);
    void promptSave();
    void trySave(const juce::String& name, bool overwrite);
    void confirmDelete();
    void showError(const juce::String& message);

    CartographerAudioProcessor& processor_;
    juce::ComboBox combo_;
    juce::TextButton prev_{"<"};
    juce::TextButton next_{">"};
    juce::TextButton save_{"Save"};
    juce::TextButton delete_{"Delete"};
    std::vector<PresetEntry> entries_;
    bool updating_ = false;
};

class CartographerEditor : public juce::AudioProcessorEditor {
public:
    explicit CartographerEditor(CartographerAudioProcessor&);
    ~CartographerEditor() override;

    void paint(juce::Graphics&) override;
    void resized() override;

    StarChart& starChart() noexcept { return chart_; }
    PresetBar& presetBar() noexcept { return presetBar_; }
    // Bounds, in editor coordinates, of the knobs visible now: the 15 global knobs, then the active tab's knobs.
    std::vector<juce::Rectangle<int>> knobBounds() const;
    std::vector<Knob*> visibleKnobs() const;
    // Every knob that exists, including those of hidden tabs (the current planet's inspector knobs only).
    std::vector<Knob*> allKnobs() const;
    juce::Rectangle<int> meterBounds() const { return meter_.getBounds(); }
    juce::Rectangle<int> panelBounds() const;

    ObjectTab activeTab() const noexcept { return activeTab_; }
    // Shows one tab. This never touches the chart selection or any parameter.
    void setActiveTab(ObjectTab tab);
    juce::TextButton& tabButton(ObjectTab tab) noexcept { return tabButtons_[static_cast<std::size_t>(tab)]; }

private:
    void releaseForceAlignmentSoon();
    juce::Component& panelFor(ObjectTab tab) noexcept;

    CartographerAudioProcessor& processor_;
    CartographerLookAndFeel laf_;

    PresetBar presetBar_;
    StarChart chart_;
    LevelMeter meter_;
    juce::Label title_;
    juce::ComboBox modeBox_;
    juce::ToggleButton droneAlwaysOn_{"Drone Always On"};
    juce::TextButton forceButton_{"Force Alignment"};
    std::vector<std::unique_ptr<Knob>> knobs_; // the 15 global knobs
    PlanetInspector inspector_;
    KnobPanel beltPanel_;
    KnobPanel cometPanel_;
    std::array<juce::TextButton, 3> tabButtons_;
    ObjectTab activeTab_ = ObjectTab::planet;
    std::unique_ptr<ComboAttachment> modeAttachment_;
    std::unique_ptr<ButtonAttachment> droneAttachment_;
    bool forceHeld_ = false;
};

} // namespace cartographer::plugin
