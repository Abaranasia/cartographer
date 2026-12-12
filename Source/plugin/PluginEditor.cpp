#include "PluginEditor.h"

#include <cartographer/Scales.h>

#include <algorithm>

namespace cartographer::plugin {

// ---------------------------------------------------------------- Knob

Knob::Knob(juce::AudioProcessorValueTreeState& state, const juce::String& paramId, const juce::String& caption)
{
    slider_.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 64, 16);
    slider_.setPopupDisplayEnabled(false, false, nullptr);
    addAndMakeVisible(slider_);
    label_.setText(caption, juce::dontSendNotification);
    label_.setJustificationType(juce::Justification::centred);
    label_.setFont(juce::FontOptions(12.0f));
    label_.setColour(juce::Label::textColourId, palette::dimText);
    addAndMakeVisible(label_);
    attachment_ = std::make_unique<SliderAttachment>(state, paramId, slider_);
    if (auto* p = state.getParameter(paramId))
        slider_.setDoubleClickReturnValue(true, static_cast<double>(p->convertFrom0to1(p->getDefaultValue())));
}

void Knob::resized()
{
    auto r = getLocalBounds();
    label_.setBounds(r.removeFromBottom(14));
    slider_.setBounds(r);
}

// ---------------------------------------------------------------- PlanetInspector

PlanetInspector::PlanetInspector(juce::AudioProcessorValueTreeState& state) : state_(state)
{
    title_.setFont(juce::FontOptions(15.0f, juce::Font::bold));
    addAndMakeVisible(title_);
    addAndMakeVisible(enable_);
    moonsLabel_.setText("Moons", juce::dontSendNotification);
    moonsLabel_.setJustificationType(juce::Justification::centredRight);
    addAndMakeVisible(moonsLabel_);
    moons_.addItem("0", 1);
    moons_.addItem("1", 2);
    moons_.addItem("2", 3);
    addAndMakeVisible(moons_);
    setPlanet(0);
}

void PlanetInspector::setPlanet(int planetIndex)
{
    planet_ = std::clamp(planetIndex, 0, kNumPlanets - 1);
    // Drop the old attachments before creating new ones (a component never has two attachments at once).
    enableAttachment_.reset();
    moonsAttachment_.reset();
    for (auto& k : knobs_) k.reset();

    title_.setText("Planet " + juce::String(planet_ + 1), juce::dontSendNotification);
    title_.setColour(juce::Label::textColourId, palette::planets[static_cast<std::size_t>(planet_)]);
    enableAttachment_ = std::make_unique<ButtonAttachment>(state_, planetParamId(planet_, kPlanetEnableSuffix), enable_);
    moonsAttachment_ = std::make_unique<ComboAttachment>(state_, planetParamId(planet_, kPlanetMoonsSuffix), moons_);
    const char* suffixes[4] = {kPlanetRadiusSuffix, kPlanetPhaseSuffix, kPlanetEccSuffix, kPlanetLevelSuffix};
    const char* captions[4] = {"Radius", "Phase", "Eccentricity", "Level"};
    for (int i = 0; i < 4; ++i) {
        knobs_[static_cast<std::size_t>(i)] = std::make_unique<Knob>(state_, planetParamId(planet_, suffixes[i]), captions[i]);
        addAndMakeVisible(*knobs_[static_cast<std::size_t>(i)]);
    }
    resized();
    repaint();
}

void PlanetInspector::paint(juce::Graphics& g)
{
    g.setColour(palette::panel);
    g.fillRoundedRectangle(getLocalBounds().toFloat(), 6.0f);
    g.setColour(palette::ring.withAlpha(0.6f));
    g.drawRoundedRectangle(getLocalBounds().toFloat().reduced(0.5f), 6.0f, 1.0f);
}

void PlanetInspector::resized()
{
    auto r = getLocalBounds().reduced(8, 6);
    auto top = r.removeFromTop(24);
    title_.setBounds(top.removeFromLeft(90));
    enable_.setBounds(top.removeFromLeft(90));
    moons_.setBounds(top.removeFromRight(50));
    moonsLabel_.setBounds(top);
    r.removeFromTop(4);
    const int w = r.getWidth() / 4;
    for (int i = 0; i < 4; ++i)
        if (knobs_[static_cast<std::size_t>(i)]) knobs_[static_cast<std::size_t>(i)]->setBounds(r.removeFromLeft(w));
}

// ---------------------------------------------------------------- Editor

CartographerEditor::CartographerEditor(CartographerAudioProcessor& p)
    : juce::AudioProcessorEditor(&p),
      processor_(p),
      chart_(p),
      meter_(p),
      inspector_(p.getValueTreeState())
{
    setLookAndFeel(&laf_);
    auto& state = p.getValueTreeState();

    addAndMakeVisible(chart_);
    chart_.onSelectionChanged = [this](int idx) { inspector_.setPlanet(idx); };

    title_.setText("CARTOGRAPHER", juce::dontSendNotification);
    title_.setFont(juce::FontOptions(20.0f, juce::Font::bold));
    title_.setColour(juce::Label::textColourId, palette::accent);
    addAndMakeVisible(title_);

    for (int i = 0; i < kNumModes; ++i) modeBox_.addItem(cartographer::modeName(i), i + 1);
    addAndMakeVisible(modeBox_);
    modeAttachment_ = std::make_unique<ComboAttachment>(state, kScaleModeId, modeBox_);

    addAndMakeVisible(droneAlwaysOn_);
    droneAttachment_ = std::make_unique<ButtonAttachment>(state, kDroneAlwaysOnId, droneAlwaysOn_);

    // Force Alignment is momentary: held at 1 while pressed (and for a moment after release so that the audio
    // thread sees it even for a quick click), written as a host gesture.
    forceButton_.onStateChange = [this] {
        const bool down = forceButton_.isDown();
        if (down == forceHeld_) return;
        auto* param = processor_.getValueTreeState().getParameter(kForceAlignmentId);
        if (param == nullptr) return;
        if (down) {
            forceHeld_ = true;
            param->beginChangeGesture();
            param->setValueNotifyingHost(1.0f);
        } else {
            releaseForceAlignmentSoon();
        }
    };
    addAndMakeVisible(forceButton_);

    struct Spec {
        const char* id;
        const char* caption;
    };
    const Spec specs[] = {{kRootId, "Root"},           {kDroneLevelId, "Drone"},      {kBellsLevelId, "Bells"},
                          {kMoonsMixId, "Moons"},      {kGrainLevelId, "Grains"},     {kNoiseLevelId, "Noise"},
                          {kSolarActivityId, "Solar"}, {kGravityId, "Gravity"},       {kTimeScaleId, "Time"},
                          {kSnapId, "Snap"},           {kReverbMixId, "Reverb"},      {kReverbSizeId, "Size"},
                          {kMasterVolumeId, "Master"}, {kAlignToleranceId, "Align Tol"}, {kSeedId, "Seed"}};
    for (const auto& s : specs) {
        knobs_.push_back(std::make_unique<Knob>(state, s.id, s.caption));
        addAndMakeVisible(*knobs_.back());
    }
    addAndMakeVisible(meter_);
    addAndMakeVisible(inspector_);

    setResizable(true, true);
    setResizeLimits(760, 560, 1700, 1200);
    setSize(900, 640);
}

CartographerEditor::~CartographerEditor()
{
    // Never leave the momentary parameter latched or a gesture open.
    if (forceHeld_) {
        if (auto* param = processor_.getValueTreeState().getParameter(kForceAlignmentId)) {
            param->setValueNotifyingHost(0.0f);
            param->endChangeGesture();
        }
        forceHeld_ = false;
    }
    chart_.onSelectionChanged = nullptr;
    setLookAndFeel(nullptr);
}

void CartographerEditor::releaseForceAlignmentSoon()
{
    juce::Component::SafePointer<CartographerEditor> self(this);
    juce::Timer::callAfterDelay(150, [self] {
        if (self == nullptr || !self->forceHeld_) return;
        if (auto* param = self->processor_.getValueTreeState().getParameter(kForceAlignmentId)) {
            param->setValueNotifyingHost(0.0f);
            param->endChangeGesture();
        }
        self->forceHeld_ = false;
    });
}

void CartographerEditor::paint(juce::Graphics& g)
{
    g.fillAll(palette::background);
    const int panelW = std::clamp(static_cast<int>(getWidth() * 0.34f), 290, 360);
    g.setColour(palette::ring.withAlpha(0.5f));
    g.drawVerticalLine(getWidth() - panelW, 8.0f, static_cast<float>(getHeight() - 8));
}

void CartographerEditor::resized()
{
    auto r = getLocalBounds();
    const int panelW = std::clamp(static_cast<int>(getWidth() * 0.34f), 290, 360);
    auto right = r.removeFromRight(panelW).reduced(8);
    chart_.setBounds(r.reduced(6));

    title_.setBounds(right.removeFromTop(28));
    right.removeFromTop(2);
    modeBox_.setBounds(right.removeFromTop(26));
    right.removeFromTop(4);
    auto row = right.removeFromTop(26);
    forceButton_.setBounds(row.removeFromRight(row.getWidth() / 2 - 2));
    droneAlwaysOn_.setBounds(row);
    right.removeFromTop(6);

    const int inspectorH = std::max(150, right.getHeight() - 4 * 84);
    auto grid = right.removeFromTop(right.getHeight() - inspectorH - 6);
    const int cols = 4, rows = 4;
    const int cw = grid.getWidth() / cols, ch = grid.getHeight() / rows;
    for (std::size_t i = 0; i < knobs_.size(); ++i) {
        const int cx = static_cast<int>(i) % cols, cy = static_cast<int>(i) / cols;
        knobs_[i]->setBounds(grid.getX() + cx * cw, grid.getY() + cy * ch, cw, ch);
    }
    // Last grid cell: the level meter.
    meter_.setBounds(grid.getX() + 3 * cw + cw / 2 - 10, grid.getY() + 3 * ch + 6, 20, ch - 12);

    right.removeFromTop(6);
    inspector_.setBounds(right);
}

} // namespace cartographer::plugin
