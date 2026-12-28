#pragma once
// Parameter contract of the Cartographer plugin. IDs are stable lowercase strings: never rename or
// reorder them once released (hosts automate by ID and by index; new parameters are appended).
#include <juce_audio_processors/juce_audio_processors.h>

#include <cartographer/Engine.h>

#include <array>
#include <string>

namespace cartographer::plugin {

inline constexpr int kNumPlanets = cartographer::kMaxPlanets;
inline constexpr int kParameterVersion = 1;
inline constexpr int kParameterVersionComets = 2; // version hint of the comet parameters (appended after the planets)
inline constexpr int kParameterVersionBelt = 3;   // version hint of the asteroid belt parameters (appended after the comets)
inline constexpr int kParameterVersionBeltRing = 4; // version hint of belt_count, belt_size and belt_width (appended after belt_radius)
inline constexpr int kStateSchemaVersion = 1;

// Global parameter IDs.
inline constexpr const char* kRootId = "root";                   // MIDI note number (A2 = 45 = 110 Hz)
inline constexpr const char* kScaleModeId = "scale_mode";
inline constexpr const char* kDroneAlwaysOnId = "drone_always_on";
inline constexpr const char* kDroneLevelId = "drone_level";
inline constexpr const char* kBellsLevelId = "bells_level";
inline constexpr const char* kMoonsMixId = "moons_mix";
inline constexpr const char* kGrainLevelId = "grain_level";
inline constexpr const char* kNoiseLevelId = "noise_level";
inline constexpr const char* kSolarActivityId = "solar_activity";
inline constexpr const char* kGravityId = "gravity";
inline constexpr const char* kTimeScaleId = "time_scale";
inline constexpr const char* kSnapId = "snap";
inline constexpr const char* kReverbMixId = "reverb_mix";
inline constexpr const char* kReverbSizeId = "reverb_size";
inline constexpr const char* kMasterVolumeId = "master_volume"; // dB
inline constexpr const char* kAlignToleranceId = "align_tolerance"; // degrees
inline constexpr const char* kSeedId = "seed";
inline constexpr const char* kForceAlignmentId = "force_alignment"; // momentary

// Comet parameters, appended after the per-planet IDs (version hint 2).
inline constexpr const char* kCometRateId = "comet_rate";   // 0 = no comets
inline constexpr const char* kCometLevelId = "comet_level"; // sweep depth, bell and grain level of a comet

// Asteroid belt parameters, appended after the comet IDs (version hint 3).
inline constexpr const char* kBeltLevelId = "belt_level";   // 0 = no belt
inline constexpr const char* kBeltRadiusId = "belt_radius"; // belt grain pitch, like a planet radius (0.3 = no transposition)

// Belt-ring parameters, appended after belt_radius (version hint 4).
inline constexpr const char* kBeltCountId = "belt_count"; // "Rocks": mean number of live belt grains at level 1
inline constexpr const char* kBeltSizeId = "belt_size";   // belt grain length, ms
inline constexpr const char* kBeltWidthId = "belt_width"; // ring half-width in map units: the pitch spread
inline constexpr float kBeltMaxWidth = 0.2f;

// Per-planet IDs: "p1_enable", "p1_radius", "p1_phase", "p1_ecc", "p1_level", "p1_moons" ... "p6_*".
inline constexpr const char* kPlanetEnableSuffix = "enable";
inline constexpr const char* kPlanetRadiusSuffix = "radius";
inline constexpr const char* kPlanetPhaseSuffix = "phase"; // turns, 0..1
inline constexpr const char* kPlanetEccSuffix = "ecc";
inline constexpr const char* kPlanetLevelSuffix = "level";
inline constexpr const char* kPlanetMoonsSuffix = "moons";

inline constexpr float kMasterMinDb = -48.0f;
inline constexpr float kMasterMaxDb = 6.0f;

std::string planetParamId(int planetIndex, const char* suffix);

struct PlanetDefaults {
    bool enabled;
    float radius;
    float phase;
    float ecc;
    float level;
    int moons;
};
const PlanetDefaults& planetDefaults(int planetIndex) noexcept;

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

double rootNoteToHz(double midiNote) noexcept;
float masterDbToGain(float db) noexcept;

} // namespace cartographer::plugin
