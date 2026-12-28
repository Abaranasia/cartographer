#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

#include <array>

namespace cartographer::plugin {

// Palette of the star chart (deep navy / black with luminous accents).
namespace palette {
inline const juce::Colour background{0xff05070f};
inline const juce::Colour backgroundLift{0xff0c1226};
inline const juce::Colour panel{0xff0a0f1d};
inline const juce::Colour ring{0xff2a3a66};
inline const juce::Colour text{0xffd6def5};
inline const juce::Colour dimText{0xff7f8bb0};
inline const juce::Colour accent{0xff7fd6ff};
inline const juce::Colour star{0xffffe9b0};
inline const juce::Colour comet{0xffbff3ff}; // icy white-cyan: head, tail and periapsis flash of a comet
inline const juce::Colour belt{0xffc9ad8a}; // dusty amber: the asteroid belt guide band and its asteroids
inline const std::array<juce::Colour, 6> planets{juce::Colour(0xff7fd6ff), juce::Colour(0xffffb86b), juce::Colour(0xffa78bfa),
                                                  juce::Colour(0xff6ee7b7), juce::Colour(0xfff472b6), juce::Colour(0xfffde047)};
} // namespace palette

class CartographerLookAndFeel : public juce::LookAndFeel_V4 {
public:
    CartographerLookAndFeel();

    void drawRotarySlider(juce::Graphics&, int x, int y, int width, int height, float sliderPos, float rotaryStartAngle,
                          float rotaryEndAngle, juce::Slider&) override;
    void drawToggleButton(juce::Graphics&, juce::ToggleButton&, bool highlighted, bool down) override;
};

} // namespace cartographer::plugin
