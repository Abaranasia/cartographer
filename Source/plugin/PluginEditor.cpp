#include "PluginEditor.h"

#include <cartographer/Scales.h>

#include <algorithm>

namespace cartographer::plugin {

int rightPanelWidth(int editorWidth) noexcept { return std::clamp(static_cast<int>(static_cast<float>(editorWidth) * 0.36f), 330, 400); }

// ---------------------------------------------------------------- Knob

Knob::Knob(juce::AudioProcessorValueTreeState& state, const juce::String& paramId, const juce::String& caption)
{
    slider_.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 56, 16);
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

// ---------------------------------------------------------------- PresetBar

PresetBar::PresetBar(CartographerAudioProcessor& p) : processor_(p)
{
    combo_.setTextWhenNothingSelected("No preset");
    combo_.onChange = [this] { comboChanged(); };
    addAndMakeVisible(combo_);
    prev_.onClick = [this] { step(-1); };
    next_.onClick = [this] { step(+1); };
    save_.onClick = [this] { promptSave(); };
    delete_.onClick = [this] { confirmDelete(); };
    for (auto* b : {&prev_, &next_, &save_, &delete_}) addAndMakeVisible(*b);
    refresh();
    startTimerHz(4);
}

PresetBar::~PresetBar()
{
    stopTimer();
    combo_.onChange = nullptr;
}

void PresetBar::resized()
{
    auto r = getLocalBounds();
    prev_.setBounds(r.removeFromLeft(26));
    r.removeFromLeft(3);
    delete_.setBounds(r.removeFromRight(56));
    r.removeFromRight(3);
    save_.setBounds(r.removeFromRight(50));
    r.removeFromRight(3);
    next_.setBounds(r.removeFromRight(26));
    r.removeFromRight(3);
    combo_.setBounds(r);
}

void PresetBar::refresh()
{
    const juce::ScopedValueSetter<bool> guard(updating_, true);
    entries_ = processor_.getPresetManager().list();
    combo_.clear(juce::dontSendNotification);
    bool addedUserHeading = false;
    combo_.addSectionHeading("Factory");
    for (std::size_t i = 0; i < entries_.size(); ++i) {
        if (!entries_[i].factory && !addedUserHeading) {
            combo_.addSectionHeading("User");
            addedUserHeading = true;
        }
        combo_.addItem(entries_[i].name, static_cast<int>(i) + 1);
    }
    updateStatus();
}

void PresetBar::updateStatus()
{
    const juce::ScopedValueSetter<bool> guard(updating_, true);
    const auto& mgr = processor_.getPresetManager();
    const auto name = mgr.currentPresetName();
    int id = 0;
    bool isUser = false;
    for (std::size_t i = 0; i < entries_.size() && name.isNotEmpty(); ++i)
        if (entries_[i].name.equalsIgnoreCase(name)) {
            id = static_cast<int>(i) + 1;
            isUser = !entries_[i].factory;
            break;
        }
    combo_.setSelectedId(id, juce::dontSendNotification);
    if (id != 0 && mgr.isModified())
        combo_.setText(name + " (modified)", juce::dontSendNotification);
    else if (id == 0 && name.isNotEmpty())
        combo_.setText(name, juce::dontSendNotification); // saved by another instance; not in the list yet
    delete_.setEnabled(isUser);
}

void PresetBar::comboChanged()
{
    if (updating_) return;
    const int id = combo_.getSelectedId();
    if (id < 1 || id > static_cast<int>(entries_.size())) return;
    const auto res = processor_.getPresetManager().load(entries_[static_cast<std::size_t>(id) - 1]);
    updateStatus();
    if (!res.ok()) showError(res.message);
}

void PresetBar::step(int direction)
{
    const auto res = direction > 0 ? processor_.getPresetManager().loadNext() : processor_.getPresetManager().loadPrevious();
    updateStatus();
    if (!res.ok()) showError(res.message);
}

void PresetBar::showError(const juce::String& message)
{
    juce::AlertWindow::showAsync(juce::MessageBoxOptions()
                                     .withIconType(juce::MessageBoxIconType::WarningIcon)
                                     .withTitle("Cartographer presets")
                                     .withMessage(message)
                                     .withButton("OK"),
                                 [](int) {});
}

void PresetBar::promptSave()
{
    const auto current = processor_.getPresetManager().currentPresetName();
    const bool currentIsUser = delete_.isEnabled();
    auto* window = new juce::AlertWindow("Save preset", "Preset name:", juce::MessageBoxIconType::NoIcon, this);
    window->addTextEditor("name", currentIsUser ? current : juce::String(), "Name");
    window->addButton("Save", 1, juce::KeyPress(juce::KeyPress::returnKey));
    window->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));
    juce::Component::SafePointer<PresetBar> self(this);
    window->enterModalState(true,
                            juce::ModalCallbackFunction::create([self, window](int result) {
                                if (result != 1 || self == nullptr) return;
                                self->trySave(window->getTextEditorContents("name"), false);
                            }),
                            true);
}

void PresetBar::trySave(const juce::String& name, bool overwrite)
{
    auto& mgr = processor_.getPresetManager();
    const auto res = mgr.saveUser(name, overwrite);
    if (res.error == PresetError::alreadyExists) {
        juce::Component::SafePointer<PresetBar> self(this);
        juce::AlertWindow::showAsync(juce::MessageBoxOptions()
                                         .withIconType(juce::MessageBoxIconType::QuestionIcon)
                                         .withTitle("Overwrite preset?")
                                         .withMessage("A preset named \"" + PresetManager::sanitizeName(name) + "\" already exists.")
                                         .withButton("Overwrite")
                                         .withButton("Cancel"),
                                     [self, name](int result) {
                                         if (result == 1 && self != nullptr) self->trySave(name, true);
                                     });
        return;
    }
    refresh();
    if (!res.ok()) showError(res.message);
}

void PresetBar::confirmDelete()
{
    const auto name = processor_.getPresetManager().currentPresetName();
    if (!delete_.isEnabled() || name.isEmpty()) return;
    juce::Component::SafePointer<PresetBar> self(this);
    juce::AlertWindow::showAsync(juce::MessageBoxOptions()
                                     .withIconType(juce::MessageBoxIconType::QuestionIcon)
                                     .withTitle("Delete preset?")
                                     .withMessage("Delete the user preset \"" + name + "\"?")
                                     .withButton("Delete")
                                     .withButton("Cancel"),
                                 [self, name](int result) {
                                     if (result != 1 || self == nullptr) return;
                                     const auto res = self->processor_.getPresetManager().deleteUser(name);
                                     self->refresh();
                                     if (!res.ok()) self->showError(res.message);
                                 });
}

// ---------------------------------------------------------------- Editor

CartographerEditor::CartographerEditor(CartographerAudioProcessor& p)
    : juce::AudioProcessorEditor(&p),
      processor_(p),
      presetBar_(p),
      chart_(p),
      meter_(p),
      inspector_(p.getValueTreeState())
{
    setLookAndFeel(&laf_);
    auto& state = p.getValueTreeState();

    addAndMakeVisible(presetBar_);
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
                          {kMasterVolumeId, "Master"}, {kAlignToleranceId, "Align Tol"}, {kSeedId, "Seed"},
                          {kCometRateId, "Comet Rate"}, {kCometLevelId, "Comet Lvl"},
                          {kBeltLevelId, "Belt Lvl"},  {kBeltRadiusId, "Belt Rad"}};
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

std::vector<juce::Rectangle<int>> CartographerEditor::knobBounds() const
{
    std::vector<juce::Rectangle<int>> bounds;
    bounds.reserve(knobs_.size());
    for (const auto& k : knobs_) bounds.push_back(k->getBounds());
    return bounds;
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
    const int panelW = rightPanelWidth(getWidth());
    g.setColour(palette::ring.withAlpha(0.5f));
    g.drawVerticalLine(getWidth() - panelW, 8.0f, static_cast<float>(getHeight() - 8));
}

void CartographerEditor::resized()
{
    auto r = getLocalBounds();
    const int panelW = rightPanelWidth(getWidth());
    auto right = r.removeFromRight(panelW).reduced(8);
    auto left = r.reduced(6);
    presetBar_.setBounds(left.removeFromTop(26));
    left.removeFromTop(4);
    chart_.setBounds(left);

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
    const int cols = 5, rows = 4; // 19 knobs, the level meter takes the last cell (20)
    const int cw = grid.getWidth() / cols, ch = grid.getHeight() / rows;
    for (std::size_t i = 0; i < knobs_.size(); ++i) {
        const int cx = static_cast<int>(i) % cols, cy = static_cast<int>(i) / cols;
        knobs_[i]->setBounds(grid.getX() + cx * cw, grid.getY() + cy * ch, cw, ch);
    }
    // Last grid cell: the level meter.
    meter_.setBounds(grid.getX() + 4 * cw + cw / 2 - 10, grid.getY() + 3 * ch + 6, 20, ch - 12);

    right.removeFromTop(6);
    inspector_.setBounds(right);
}

} // namespace cartographer::plugin
