#include "CartographerLookAndFeel.h"

namespace cartographer::plugin {

CartographerLookAndFeel::CartographerLookAndFeel()
{
    using namespace palette;
    setColour(juce::ResizableWindow::backgroundColourId, background);
    setColour(juce::Label::textColourId, text);
    setColour(juce::Slider::textBoxTextColourId, text);
    setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour(juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    setColour(juce::Slider::rotarySliderFillColourId, accent);
    setColour(juce::Slider::rotarySliderOutlineColourId, ring);
    setColour(juce::ComboBox::backgroundColourId, panel);
    setColour(juce::ComboBox::textColourId, text);
    setColour(juce::ComboBox::outlineColourId, ring);
    setColour(juce::ComboBox::arrowColourId, accent);
    setColour(juce::PopupMenu::backgroundColourId, panel);
    setColour(juce::PopupMenu::textColourId, text);
    setColour(juce::PopupMenu::highlightedBackgroundColourId, ring);
    setColour(juce::TextButton::buttonColourId, panel);
    setColour(juce::TextButton::buttonOnColourId, ring);
    setColour(juce::TextButton::textColourOffId, text);
    setColour(juce::TextButton::textColourOnId, text);
    setColour(juce::ToggleButton::textColourId, text);
    setColour(juce::ToggleButton::tickColourId, accent);
    setColour(juce::ToggleButton::tickDisabledColourId, dimText);
}

void CartographerLookAndFeel::drawRotarySlider(juce::Graphics& g, int x, int y, int width, int height, float sliderPos,
                                               float startAngle, float endAngle, juce::Slider& slider)
{
    const auto bounds = juce::Rectangle<float>(static_cast<float>(x), static_cast<float>(y), static_cast<float>(width),
                                               static_cast<float>(height)).reduced(4.0f);
    const float radius = juce::jmin(bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const auto centre = bounds.getCentre();
    const float arcRadius = radius - 3.0f;
    const float angle = startAngle + sliderPos * (endAngle - startAngle);
    const bool enabled = slider.isEnabled();
    const auto accent = slider.findColour(juce::Slider::rotarySliderFillColourId).withMultipliedAlpha(enabled ? 1.0f : 0.4f);

    // Body: dark disc with a faint lift.
    g.setGradientFill(juce::ColourGradient(palette::backgroundLift, centre.x, centre.y - radius, palette::background, centre.x,
                                           centre.y + radius, false));
    g.fillEllipse(centre.x - radius + 5.0f, centre.y - radius + 5.0f, (radius - 5.0f) * 2.0f, (radius - 5.0f) * 2.0f);

    juce::Path track;
    track.addCentredArc(centre.x, centre.y, arcRadius, arcRadius, 0.0f, startAngle, endAngle, true);
    g.setColour(slider.findColour(juce::Slider::rotarySliderOutlineColourId));
    g.strokePath(track, juce::PathStrokeType(3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    juce::Path value;
    value.addCentredArc(centre.x, centre.y, arcRadius, arcRadius, 0.0f, startAngle, angle, true);
    g.setColour(accent.withAlpha(0.25f));
    g.strokePath(value, juce::PathStrokeType(7.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded)); // glow
    g.setColour(accent);
    g.strokePath(value, juce::PathStrokeType(3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    const float pointerLen = radius * 0.55f;
    juce::Path pointer;
    pointer.startNewSubPath(0.0f, -radius * 0.18f);
    pointer.lineTo(0.0f, -pointerLen);
    g.setColour(palette::text);
    g.strokePath(pointer, juce::PathStrokeType(2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded),
                 juce::AffineTransform::rotation(angle).translated(centre.x, centre.y));
}

void CartographerLookAndFeel::drawToggleButton(juce::Graphics& g, juce::ToggleButton& button, bool highlighted, bool /*down*/)
{
    const auto b = button.getLocalBounds().toFloat();
    const float d = juce::jmin(16.0f, b.getHeight() - 4.0f);
    const auto box = juce::Rectangle<float>(b.getX() + 2.0f, b.getCentreY() - d * 0.5f, d, d);
    g.setColour(highlighted ? palette::accent : palette::ring);
    g.drawEllipse(box, 1.5f);
    if (button.getToggleState()) {
        g.setColour(palette::accent.withAlpha(0.3f));
        g.fillEllipse(box.expanded(2.0f));
        g.setColour(palette::accent);
        g.fillEllipse(box.reduced(3.5f));
    }
    g.setColour(button.findColour(juce::ToggleButton::textColourId));
    g.setFont(juce::FontOptions(13.0f));
    g.drawText(button.getButtonText(), b.withTrimmedLeft(d + 8.0f), juce::Justification::centredLeft, true);
}

} // namespace cartographer::plugin
