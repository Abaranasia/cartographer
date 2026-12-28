#include "PluginEditor.h"

#include <cartographer/Scales.h>

#include <algorithm>

namespace cartographer::plugin {

namespace {
constexpr int kMaxKnobRowHeight = 84;
constexpr int kGridCols = 5;
constexpr int kGridRows = 3;
constexpr int kMeterStripWidth = 16;
constexpr int kTabsGap = 6;
constexpr int kTabStripHeight = 26;
constexpr int kMinPanelHeight = 150;
constexpr int kTabRadioGroup = 0x7461; // "ta"
} // namespace

int rightPanelWidth(int editorWidth) noexcept { return std::clamp(static_cast<int>(static_cast<float>(editorWidth) * 0.36f), 330, 400); }

// ---------------------------------------------------------------- Knob

Knob::Knob(juce::AudioProcessorValueTreeState& state, const juce::String& paramId, const juce::String& caption)
    : paramId_(paramId)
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

namespace {
constexpr int kMinPanelSlots = 4; // a panel with fewer knobs keeps the planet inspector's knob width

void paintPanelFrame(juce::Graphics& g, juce::Rectangle<float> bounds)
{
    g.setColour(palette::panel);
    g.fillRoundedRectangle(bounds, 6.0f);
    g.setColour(palette::ring.withAlpha(0.6f));
    g.drawRoundedRectangle(bounds.reduced(0.5f), 6.0f, 1.0f);
}
} // namespace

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
    paintPanelFrame(g, getLocalBounds().toFloat());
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

std::vector<Knob*> PlanetInspector::knobs() const
{
    std::vector<Knob*> out;
    for (const auto& k : knobs_)
        if (k) out.push_back(k.get());
    return out;
}

// ---------------------------------------------------------------- KnobPanel

KnobPanel::KnobPanel(juce::AudioProcessorValueTreeState& state, const juce::String& title, std::vector<Spec> specs)
{
    title_.setText(title, juce::dontSendNotification);
    title_.setFont(juce::FontOptions(15.0f, juce::Font::bold));
    title_.setColour(juce::Label::textColourId, palette::accent);
    addAndMakeVisible(title_);
    for (const auto& s : specs) {
        knobs_.push_back(std::make_unique<Knob>(state, s.id, s.caption));
        addAndMakeVisible(*knobs_.back());
    }
}

void KnobPanel::paint(juce::Graphics& g) { paintPanelFrame(g, getLocalBounds().toFloat()); }

void KnobPanel::resized()
{
    auto r = getLocalBounds().reduced(8, 6);
    title_.setBounds(r.removeFromTop(24));
    r.removeFromTop(4);
    const int w = r.getWidth() / std::max(kMinPanelSlots, static_cast<int>(knobs_.size()));
    for (auto& k : knobs_) k->setBounds(r.removeFromLeft(w));
}

std::vector<Knob*> KnobPanel::knobs() const
{
    std::vector<Knob*> out;
    for (const auto& k : knobs_) out.push_back(k.get());
    return out;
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
      inspector_(p.getValueTreeState()),
      beltPanel_(p.getValueTreeState(), "Belt",
                 {{kBeltLevelId, "Level"}, {kBeltRadiusId, "Radius"}, {kBeltCountId, "Rocks"}, {kBeltSizeId, "Size"}, {kBeltWidthId, "Width"}}),
      cometPanel_(p.getValueTreeState(), "Comets", {{kCometRateId, "Rate"}, {kCometLevelId, "Level"}})
{
    setLookAndFeel(&laf_);
    auto& state = p.getValueTreeState();

    addAndMakeVisible(presetBar_);
    addAndMakeVisible(chart_);
    chart_.onSelectionChanged = [this](int idx) {
        inspector_.setPlanet(idx);
        setActiveTab(ObjectTab::planet);
    };
    chart_.onObjectPicked = [this](int) { setActiveTab(ObjectTab::planet); };
    chart_.onBeltPicked = [this] { setActiveTab(ObjectTab::belt); };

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
    addChildComponent(inspector_);
    addChildComponent(beltPanel_);
    addChildComponent(cometPanel_);

    const char* tabNames[] = {"Planet", "Belt", "Comets"};
    for (std::size_t i = 0; i < tabButtons_.size(); ++i) {
        auto& b = tabButtons_[i];
        b.setButtonText(tabNames[i]);
        b.setRadioGroupId(kTabRadioGroup);
        b.setClickingTogglesState(true);
        b.onClick = [this, i] { setActiveTab(static_cast<ObjectTab>(i)); };
        addAndMakeVisible(b);
    }
    setActiveTab(ObjectTab::planet);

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
    chart_.onObjectPicked = nullptr;
    chart_.onBeltPicked = nullptr;
    setLookAndFeel(nullptr);
}

juce::Component& CartographerEditor::panelFor(ObjectTab tab) noexcept
{
    if (tab == ObjectTab::belt) return beltPanel_;
    if (tab == ObjectTab::comets) return cometPanel_;
    return inspector_;
}

// The bounds of the active tab's own panel, so the answer stays right if the panels ever stop sharing one rectangle.
juce::Rectangle<int> CartographerEditor::panelBounds() const
{
    switch (activeTab_) {
        case ObjectTab::belt: return beltPanel_.getBounds();
        case ObjectTab::comets: return cometPanel_.getBounds();
        case ObjectTab::planet: break;
    }
    return inspector_.getBounds();
}

void CartographerEditor::setActiveTab(ObjectTab tab)
{
    activeTab_ = tab;
    for (const auto t : {ObjectTab::planet, ObjectTab::belt, ObjectTab::comets}) {
        panelFor(t).setVisible(t == tab);
        tabButton(t).setToggleState(t == tab, juce::dontSendNotification);
    }
}

std::vector<Knob*> CartographerEditor::visibleKnobs() const
{
    std::vector<Knob*> out;
    for (const auto& k : knobs_) out.push_back(k.get());
    const auto own = activeTab_ == ObjectTab::belt ? beltPanel_.knobs()
                     : activeTab_ == ObjectTab::comets ? cometPanel_.knobs()
                                                       : inspector_.knobs();
    out.insert(out.end(), own.begin(), own.end());
    return out;
}

std::vector<Knob*> CartographerEditor::allKnobs() const
{
    std::vector<Knob*> out;
    for (const auto& k : knobs_) out.push_back(k.get());
    for (const auto& group : {inspector_.knobs(), beltPanel_.knobs(), cometPanel_.knobs()}) out.insert(out.end(), group.begin(), group.end());
    return out;
}

std::vector<juce::Rectangle<int>> CartographerEditor::knobBounds() const
{
    std::vector<juce::Rectangle<int>> bounds;
    for (const auto* k : visibleKnobs()) bounds.push_back(getLocalArea(k, k->getLocalBounds()));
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

    // 15 global knobs in a 5x3 grid with the level meter as a narrow strip on its right, then the tab strip and the
    // tab panel. The rows shrink (never below the point where the panel stays 150 px) on short editors.
    const int rowH = std::min(kMaxKnobRowHeight, (right.getHeight() - kTabsGap - kTabStripHeight - kMinPanelHeight) / kGridRows);
    auto grid = right.removeFromTop(rowH * kGridRows);
    meter_.setBounds(grid.removeFromRight(kMeterStripWidth));
    const int cw = grid.getWidth() / kGridCols;
    for (std::size_t i = 0; i < knobs_.size(); ++i) {
        const int cx = static_cast<int>(i) % kGridCols, cy = static_cast<int>(i) / kGridCols;
        knobs_[i]->setBounds(grid.getX() + cx * cw, grid.getY() + cy * rowH, cw, rowH);
    }

    right.removeFromTop(kTabsGap);
    auto tabs = right.removeFromTop(kTabStripHeight);
    const int tw = tabs.getWidth() / static_cast<int>(tabButtons_.size());
    for (std::size_t i = 0; i < tabButtons_.size(); ++i)
        tabButtons_[i].setBounds(i + 1 == tabButtons_.size() ? tabs : tabs.removeFromLeft(tw));
    for (const auto t : {ObjectTab::planet, ObjectTab::belt, ObjectTab::comets}) panelFor(t).setBounds(right);
}

} // namespace cartographer::plugin
