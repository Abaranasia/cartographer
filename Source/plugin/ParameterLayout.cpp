#include "ParameterLayout.h"

#include <cartographer/Scales.h>

#include <cmath>
#include <memory>

namespace cartographer::plugin {

namespace {
// Phases are chosen so that no three planets start within 57 degrees of each other (no alignment at load).
constexpr std::array<PlanetDefaults, kNumPlanets> kDefaults = {{
    {true, 0.14f, 0.68f, 0.10f, 0.8f, 1},
    {true, 0.20f, 0.10f, 0.25f, 0.8f, 1},
    {true, 0.27f, 0.84f, 0.35f, 0.8f, 2},
    {true, 0.35f, 0.80f, 0.20f, 0.8f, 0},
    {false, 0.43f, 0.25f, 0.15f, 0.8f, 0},
    {false, 0.50f, 0.81f, 0.05f, 0.8f, 0},
}};

juce::ParameterID pid(const std::string& id, int versionHint = kParameterVersion) { return juce::ParameterID{id, versionHint}; }

juce::String noteText(float v)
{
    // Number first so the default text-entry parser (leading number) round-trips.
    return juce::String(juce::roundToInt(v)) + " (" + juce::MidiMessage::getMidiNoteName(juce::roundToInt(v), true, true, 4) + ")";
}

void addFloat(juce::AudioProcessorValueTreeState::ParameterLayout& layout, const std::string& id, const juce::String& name,
              float lo, float hi, float def, float interval = 0.0f, const juce::String& label = {},
              int versionHint = kParameterVersion)
{
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        pid(id, versionHint), name, juce::NormalisableRange<float>(lo, hi, interval), def,
        juce::AudioParameterFloatAttributes().withLabel(label)));
}
} // namespace

std::string planetParamId(int planetIndex, const char* suffix)
{
    return "p" + std::to_string(planetIndex + 1) + "_" + suffix;
}

const PlanetDefaults& planetDefaults(int planetIndex) noexcept
{
    return kDefaults[static_cast<std::size_t>(std::clamp(planetIndex, 0, kNumPlanets - 1))];
}

double rootNoteToHz(double midiNote) noexcept { return 440.0 * std::pow(2.0, (midiNote - 69.0) / 12.0); }

float masterDbToGain(float db) noexcept
{
    if (!(db > kMasterMinDb + 0.05f)) return 0.0f;
    return std::pow(10.0f, std::min(db, kMasterMaxDb) / 20.0f);
}

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    layout.add(std::make_unique<juce::AudioParameterFloat>(
        pid(kRootId), "Root", juce::NormalisableRange<float>(24.0f, 72.0f, 1.0f), 45.0f,
        juce::AudioParameterFloatAttributes().withLabel("note").withStringFromValueFunction(
            [](float v, int) { return noteText(v); })));

    juce::StringArray modes;
    for (int i = 0; i < cartographer::kNumModes; ++i) modes.add(cartographer::modeName(i));
    layout.add(std::make_unique<juce::AudioParameterChoice>(pid(kScaleModeId), "Scale Mode", modes, 0));
    layout.add(std::make_unique<juce::AudioParameterBool>(pid(kDroneAlwaysOnId), "Drone Always On", true));

    addFloat(layout, kDroneLevelId, "Drone", 0.0f, 1.0f, 0.7f);
    addFloat(layout, kBellsLevelId, "Bells", 0.0f, 1.0f, 0.6f);
    addFloat(layout, kMoonsMixId, "Moons", 0.0f, 1.0f, 0.6f);
    addFloat(layout, kGrainLevelId, "Grains", 0.0f, 1.0f, 0.3f);
    addFloat(layout, kNoiseLevelId, "Noise", 0.0f, 1.0f, 0.2f);
    addFloat(layout, kSolarActivityId, "Solar Activity", 0.0f, 1.0f, 0.3f);
    addFloat(layout, kGravityId, "Gravity", 0.0f, 1.0f, 0.5f);

    {
        juce::NormalisableRange<float> r(0.05f, 8.0f, 0.0f);
        r.setSkewForCentre(1.0f);
        layout.add(std::make_unique<juce::AudioParameterFloat>(
            pid(kTimeScaleId), "Time Scale", r, 1.0f, juce::AudioParameterFloatAttributes().withLabel("x")));
    }
    addFloat(layout, kSnapId, "Snap", 0.0f, 1.0f, 1.0f);
    addFloat(layout, kReverbMixId, "Reverb Mix", 0.0f, 1.0f, 0.3f);
    addFloat(layout, kReverbSizeId, "Reverb Size", 0.0f, 1.0f, 0.7f);
    addFloat(layout, kMasterVolumeId, "Master", kMasterMinDb, kMasterMaxDb, -3.0f, 0.1f, "dB");
    addFloat(layout, kAlignToleranceId, "Align Tolerance", 2.0f, 30.0f, 12.0f, 0.1f, "deg");
    layout.add(std::make_unique<juce::AudioParameterInt>(pid(kSeedId), "Seed", 0, 9999, 1));
    layout.add(std::make_unique<juce::AudioParameterBool>(pid(kForceAlignmentId), "Force Alignment", false));

    for (int i = 0; i < kNumPlanets; ++i) {
        const auto& d = planetDefaults(i);
        const juce::String name = "Planet " + juce::String(i + 1) + " ";
        layout.add(std::make_unique<juce::AudioParameterBool>(pid(planetParamId(i, kPlanetEnableSuffix)), name + "Enable", d.enabled));
        addFloat(layout, planetParamId(i, kPlanetRadiusSuffix), name + "Radius", static_cast<float>(cartographer::kMinOrbitRadius),
                 static_cast<float>(cartographer::kMaxOrbitRadius), d.radius);
        addFloat(layout, planetParamId(i, kPlanetPhaseSuffix), name + "Phase", 0.0f, 1.0f, d.phase, 0.0f, "turn");
        addFloat(layout, planetParamId(i, kPlanetEccSuffix), name + "Eccentricity", 0.0f,
                 static_cast<float>(cartographer::kMaxEccentricity), d.ecc);
        addFloat(layout, planetParamId(i, kPlanetLevelSuffix), name + "Level", 0.0f, 1.0f, d.level);
        layout.add(std::make_unique<juce::AudioParameterInt>(pid(planetParamId(i, kPlanetMoonsSuffix)), name + "Moons", 0, 2, d.moons));
    }

    // Appended after the planet loop so existing indices and IDs never move.
    addFloat(layout, kCometRateId, "Comet Rate", 0.0f, 1.0f, 0.0f, 0.0f, {}, kParameterVersionComets);
    addFloat(layout, kCometLevelId, "Comet Level", 0.0f, 1.0f, 0.6f, 0.0f, {}, kParameterVersionComets);
    addFloat(layout, kBeltLevelId, "Belt Level", 0.0f, 1.0f, 0.0f, 0.0f, {}, kParameterVersionBelt);
    addFloat(layout, kBeltRadiusId, "Belt Radius", static_cast<float>(cartographer::kMinOrbitRadius),
             static_cast<float>(cartographer::kMaxOrbitRadius), 0.3f, 0.0f, {}, kParameterVersionBelt);

    // Belt ring (hint 4). The skews put the defaults (200 ms, 0.006) near the middle and at about 28% of the knob travel.
    layout.add(std::make_unique<juce::AudioParameterInt>(pid(kBeltCountId, kParameterVersionBeltRing), "Belt Rocks", 1, 24, 8));
    {
        juce::NormalisableRange<float> r(40.0f, 600.0f, 0.0f);
        r.setSkewForCentre(200.0f);
        layout.add(std::make_unique<juce::AudioParameterFloat>(pid(kBeltSizeId, kParameterVersionBeltRing), "Belt Size", r, 200.0f,
                                                               juce::AudioParameterFloatAttributes().withLabel("ms")));
    }
    {
        juce::NormalisableRange<float> r(0.0f, kBeltMaxWidth, 0.001f);
        r.setSkewForCentre(0.03f);
        layout.add(std::make_unique<juce::AudioParameterFloat>(pid(kBeltWidthId, kParameterVersionBeltRing), "Belt Width", r, 0.006f));
    }
    return layout;
}

} // namespace cartographer::plugin
