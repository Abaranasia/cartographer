#pragma once
// Preset handling for the plugin layer (needs JUCE, so it lives here and not in cartographer_core).
//
// A preset is the APVTS state (same XML as getStateInformation, including `schemaVersion`) plus a preset name.
// Factory presets are hand-authored tables embedded in code; user presets are `*.cartographerpreset` XML files in
// a per-user directory. Loading is done by writing every parameter through the host-notifying parameter API, so
// it must happen on the message thread (never the audio thread). The engine's orbit time is not part of a preset.
//
// All members are message-thread only. Failed loads and saves return an error and leave the state untouched.
#include <juce_audio_processors/juce_audio_processors.h>

#include <string>
#include <utility>
#include <vector>

namespace cartographer::plugin {

enum class PresetError {
    none,
    invalidName,        // empty after sanitisation
    nameReserved,       // collides with a factory preset
    alreadyExists,      // save without overwrite
    notFound,
    readOnly,           // factory presets cannot be deleted or replaced
    ioError,
    corrupt,            // unreadable, foreign or malformed file
    unsupportedVersion, // written by a newer schema
    outOfRange          // factory index out of range
};

struct PresetResult {
    PresetError error = PresetError::none;
    juce::String message;
    bool ok() const noexcept { return error == PresetError::none; }
};

struct PresetEntry {
    juce::String name;
    bool factory = false;
    juce::File file; // user presets only
};

// Plain (denormalised) parameter values by parameter ID.
using ParamValues = std::vector<std::pair<std::string, float>>;

class PresetManager {
public:
    static inline const juce::Identifier kPresetNameProperty{"presetName"};
    static constexpr int kMaxNameLength = 64;
    static constexpr const char* kFileExtension = ".cartographerpreset";

    PresetManager(juce::AudioProcessorValueTreeState& state, juce::File userDirectory);

    // <user application data>/Cartographer/Presets (nothing is created until the first save).
    static juce::File defaultUserDirectory();

    // Makes a name safe as a file name (no separators, reserved characters, device names, leading or trailing
    // dots/spaces; at most kMaxNameLength characters). Returns an empty string if nothing usable is left.
    static juce::String sanitizeName(const juce::String& name);

    static int numFactoryPresets() noexcept;
    static juce::String factoryPresetName(int index);
    // Every preset parameter (all except the momentary Force Alignment) in plain units.
    static ParamValues factoryPresetValues(int index);

    void setUserDirectory(juce::File directory);
    juce::File userDirectory() const { return userDir_; }

    // Factory presets in table order, then user presets sorted by name.
    std::vector<PresetEntry> list() const;

    PresetResult loadFactory(int index);
    PresetResult load(const PresetEntry& entry);
    // Wrap around the list; entries that fail to load (corrupt files) are skipped.
    PresetResult loadNext();
    PresetResult loadPrevious();

    PresetResult saveUser(const juce::String& name, bool overwrite);
    PresetResult deleteUser(const juce::String& name);

    // Name stored in the plugin state (empty when none).
    juce::String currentPresetName() const;
    // True when a named preset is current and some parameter differs from it.
    bool isModified() const;

private:
    PresetResult readUserFile(const juce::File& file, ParamValues& out) const;
    void applyValues(const ParamValues& values, const juce::String& presetName);
    bool resolveValues(const juce::String& name, ParamValues& out) const;
    PresetResult step(int direction);
    static int factoryIndexForName(const juce::String& name);

    juce::AudioProcessorValueTreeState& state_;
    juce::File userDir_;

    // Cached reference values for isModified().
    mutable juce::String cachedName_;
    mutable ParamValues cachedValues_;
    mutable bool cacheValid_ = false;
};

} // namespace cartographer::plugin
