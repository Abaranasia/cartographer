#include "PresetManager.h"

#include <algorithm>
#include <array>
#include <cmath>

#include "ParameterLayout.h"

namespace cartographer::plugin {

namespace {

const juce::Identifier kSchemaVersionKey{"schemaVersion"};
constexpr juce::int64 kMaxPresetFileBytes = 1024 * 1024;

// ------------------------------------------------------------------ factory presets

struct PlanetDef {
    bool enabled;
    float radius;
    float phase;
    float ecc;
    float level;
    int moons;
};

// Member defaults mirror the parameter defaults (the "Init" preset is guarded against drift by a test).
struct PresetDef {
    const char* name = "";
    float root = 45.0f;
    int mode = 0;
    bool droneAlwaysOn = true;
    float drone = 0.7f;
    float bells = 0.6f;
    float moons = 0.6f;
    float grain = 0.3f;
    float noise = 0.2f;
    float solar = 0.3f;
    float gravity = 0.5f;
    float timeScale = 1.0f;
    float snap = 1.0f;
    float reverbMix = 0.3f;
    float reverbSize = 0.7f;
    float masterDb = -3.0f;
    float alignTolerance = 12.0f;
    int seed = 1;
    float cometRate = 0.0f;  // factory presets keep comets off
    float cometLevel = 0.6f;
    float beltLevel = 0.0f;  // factory presets keep the belt off
    float beltRadius = 0.3f;
    float beltCount = 8.0f;  // belt-ring trio at its defaults
    float beltSize = 200.0f;
    float beltWidth = 0.006f;
    std::array<PlanetDef, kNumPlanets> planets{};

    explicit PresetDef(const char* n) : name(n)
    {
        for (int i = 0; i < kNumPlanets; ++i) {
            const auto& d = planetDefaults(i);
            planets[static_cast<std::size_t>(i)] = {d.enabled, d.radius, d.phase, d.ecc, d.level, d.moons};
        }
    }
};

// Phases are spread so that no three planets start close together (no alignment right at load).
std::vector<PresetDef> buildFactoryPresets()
{
    std::vector<PresetDef> v;

    v.emplace_back("Init");

    {
        PresetDef d("Pale Blue Drift"); // calm Lydian drone, slow and wide
        d.root = 45.0f; d.mode = 0; d.solar = 0.15f; d.gravity = 0.3f; d.timeScale = 0.6f;
        d.reverbMix = 0.45f; d.reverbSize = 0.85f; d.grain = 0.2f; d.noise = 0.12f; d.bells = 0.5f; d.seed = 11;
        d.planets = {{{true, 0.15f, 0.05f, 0.05f, 0.85f, 1}, {true, 0.24f, 0.37f, 0.08f, 0.75f, 1}, {true, 0.33f, 0.71f, 0.10f, 0.7f, 0},
                      {true, 0.45f, 0.54f, 0.05f, 0.6f, 0}, {false, 0.43f, 0.25f, 0.15f, 0.8f, 0}, {false, 0.50f, 0.81f, 0.05f, 0.8f, 0}}};
        v.push_back(d);
    }
    {
        PresetDef d("Event Horizon"); // dark Phrygian, heavy gravity, huge reverb
        d.root = 33.0f; d.mode = 2; d.drone = 0.85f; d.bells = 0.35f; d.moons = 0.4f; d.grain = 0.35f; d.noise = 0.35f;
        d.solar = 0.2f; d.gravity = 0.9f; d.timeScale = 0.4f; d.reverbMix = 0.5f; d.reverbSize = 0.95f; d.masterDb = -4.0f; d.seed = 666;
        d.planets = {{{true, 0.12f, 0.10f, 0.20f, 0.9f, 0}, {true, 0.30f, 0.45f, 0.30f, 0.8f, 1}, {true, 0.52f, 0.80f, 0.40f, 0.7f, 2},
                      {false, 0.35f, 0.20f, 0.20f, 0.8f, 0}, {false, 0.43f, 0.25f, 0.15f, 0.8f, 0}, {false, 0.50f, 0.81f, 0.05f, 0.8f, 0}}};
        v.push_back(d);
    }
    {
        PresetDef d("Solar Wind"); // Mixolydian, restless texture driven by solar activity
        d.root = 52.0f; d.mode = 5; d.drone = 0.55f; d.bells = 0.4f; d.moons = 0.45f; d.grain = 0.7f; d.noise = 0.5f;
        d.solar = 0.85f; d.gravity = 0.4f; d.timeScale = 2.0f; d.reverbMix = 0.35f; d.reverbSize = 0.75f; d.seed = 2024;
        d.planets = {{{true, 0.13f, 0.12f, 0.25f, 0.8f, 0}, {true, 0.19f, 0.52f, 0.30f, 0.75f, 1}, {true, 0.26f, 0.88f, 0.20f, 0.7f, 1},
                      {true, 0.36f, 0.30f, 0.35f, 0.7f, 0}, {true, 0.47f, 0.66f, 0.25f, 0.65f, 1}, {false, 0.50f, 0.81f, 0.05f, 0.8f, 0}}};
        v.push_back(d);
    }
    {
        PresetDef d("Ice Moons"); // Whole Tone, bell-forward, every planet carries two moons
        d.root = 57.0f; d.mode = 3; d.drone = 0.4f; d.bells = 0.9f; d.moons = 0.9f; d.grain = 0.15f; d.noise = 0.08f;
        d.solar = 0.1f; d.gravity = 0.35f; d.timeScale = 0.8f; d.reverbMix = 0.6f; d.reverbSize = 0.8f; d.masterDb = -4.0f; d.seed = 7;
        d.planets = {{{true, 0.14f, 0.02f, 0.10f, 0.7f, 2}, {true, 0.22f, 0.30f, 0.15f, 0.7f, 2}, {true, 0.32f, 0.62f, 0.12f, 0.7f, 2},
                      {true, 0.44f, 0.86f, 0.10f, 0.7f, 2}, {false, 0.43f, 0.25f, 0.15f, 0.8f, 0}, {false, 0.50f, 0.81f, 0.05f, 0.8f, 0}}};
        v.push_back(d);
    }
    {
        PresetDef d("Kepler's Lullaby"); // full six-planet Dorian system, gentle and balanced
        d.root = 40.0f; d.mode = 1; d.drone = 0.65f; d.bells = 0.55f; d.moons = 0.55f; d.grain = 0.25f; d.noise = 0.15f;
        d.solar = 0.3f; d.gravity = 0.6f; d.timeScale = 1.2f; d.reverbMix = 0.4f; d.reverbSize = 0.8f; d.seed = 314;
        d.planets = {{{true, 0.13f, 0.08f, 0.10f, 0.8f, 1}, {true, 0.18f, 0.41f, 0.15f, 0.7f, 1}, {true, 0.24f, 0.75f, 0.20f, 0.7f, 1},
                      {true, 0.31f, 0.25f, 0.25f, 0.7f, 1}, {true, 0.40f, 0.58f, 0.20f, 0.7f, 0}, {true, 0.51f, 0.92f, 0.15f, 0.65f, 0}}};
        v.push_back(d);
    }
    {
        PresetDef d("Nebula Choir"); // Spectral mode, loose snapping, dense grains and noise
        d.root = 48.0f; d.mode = 4; d.drone = 0.6f; d.bells = 0.45f; d.moons = 0.5f; d.grain = 0.6f; d.noise = 0.4f;
        d.solar = 0.5f; d.gravity = 0.5f; d.snap = 0.5f; d.timeScale = 0.9f; d.reverbMix = 0.6f; d.reverbSize = 0.9f; d.seed = 88;
        d.planets = {{{true, 0.14f, 0.15f, 0.30f, 0.8f, 1}, {true, 0.21f, 0.48f, 0.35f, 0.75f, 0}, {true, 0.29f, 0.82f, 0.35f, 0.75f, 1},
                      {true, 0.38f, 0.33f, 0.30f, 0.7f, 0}, {true, 0.49f, 0.67f, 0.40f, 0.7f, 1}, {false, 0.50f, 0.81f, 0.05f, 0.8f, 0}}};
        v.push_back(d);
    }
    {
        PresetDef d("Perihelion"); // Aeolian, strongly eccentric orbits, fast and tense
        d.root = 36.0f; d.mode = 6; d.drone = 0.75f; d.bells = 0.5f; d.moons = 0.5f; d.grain = 0.3f; d.noise = 0.25f;
        d.solar = 0.5f; d.gravity = 0.8f; d.timeScale = 3.0f; d.reverbMix = 0.3f; d.reverbSize = 0.6f; d.alignTolerance = 8.0f; d.seed = 1999;
        d.planets = {{{true, 0.16f, 0.20f, 0.70f, 0.8f, 1}, {true, 0.25f, 0.55f, 0.75f, 0.75f, 0}, {true, 0.36f, 0.90f, 0.65f, 0.75f, 1},
                      {true, 0.50f, 0.40f, 0.80f, 0.7f, 0}, {false, 0.43f, 0.25f, 0.15f, 0.8f, 0}, {false, 0.50f, 0.81f, 0.05f, 0.8f, 0}}};
        v.push_back(d);
    }
    return v;
}

const std::vector<PresetDef>& factoryDefs()
{
    static const std::vector<PresetDef> defs = buildFactoryPresets();
    return defs;
}

ParamValues toValues(const PresetDef& d)
{
    ParamValues v;
    auto add = [&v](const std::string& id, float value) { v.emplace_back(id, value); };
    add(kRootId, d.root);
    add(kScaleModeId, static_cast<float>(d.mode));
    add(kDroneAlwaysOnId, d.droneAlwaysOn ? 1.0f : 0.0f);
    add(kDroneLevelId, d.drone);
    add(kBellsLevelId, d.bells);
    add(kMoonsMixId, d.moons);
    add(kGrainLevelId, d.grain);
    add(kNoiseLevelId, d.noise);
    add(kSolarActivityId, d.solar);
    add(kGravityId, d.gravity);
    add(kTimeScaleId, d.timeScale);
    add(kSnapId, d.snap);
    add(kReverbMixId, d.reverbMix);
    add(kReverbSizeId, d.reverbSize);
    add(kMasterVolumeId, d.masterDb);
    add(kAlignToleranceId, d.alignTolerance);
    add(kSeedId, static_cast<float>(d.seed));
    for (int i = 0; i < kNumPlanets; ++i) {
        const auto& p = d.planets[static_cast<std::size_t>(i)];
        add(planetParamId(i, kPlanetEnableSuffix), p.enabled ? 1.0f : 0.0f);
        add(planetParamId(i, kPlanetRadiusSuffix), p.radius);
        add(planetParamId(i, kPlanetPhaseSuffix), p.phase);
        add(planetParamId(i, kPlanetEccSuffix), p.ecc);
        add(planetParamId(i, kPlanetLevelSuffix), p.level);
        add(planetParamId(i, kPlanetMoonsSuffix), static_cast<float>(p.moons));
    }
    add(kCometRateId, d.cometRate);
    add(kCometLevelId, d.cometLevel);
    add(kBeltLevelId, d.beltLevel);
    add(kBeltRadiusId, d.beltRadius);
    add(kBeltCountId, d.beltCount);
    add(kBeltSizeId, d.beltSize);
    add(kBeltWidthId, d.beltWidth);
    return v;
}

// ------------------------------------------------------------------ helpers

PresetResult fail(PresetError e, const juce::String& message) { return {e, message}; }

bool isReservedDeviceName(const juce::String& stem)
{
    const auto up = stem.trim().toUpperCase();
    if (up == "CON" || up == "PRN" || up == "AUX" || up == "NUL") return true;
    return (up.startsWith("COM") || up.startsWith("LPT")) && up.length() == 4 && up[3] >= '1' && up[3] <= '9';
}

// Strict decimal parse: rejects "nan", "inf", hex and trailing junk that juce's lenient parser would accept.
bool parseFiniteNumber(const juce::String& text, double& out)
{
    const auto t = text.trim();
    if (t.isEmpty() || !t.containsOnly("0123456789+-.eE")) return false;
    out = t.getDoubleValue();
    return std::isfinite(out);
}

bool isPresetParameter(const juce::RangedAudioParameter& p) { return p.paramID != kForceAlignmentId; }

} // namespace

// ------------------------------------------------------------------ static API

int PresetManager::numFactoryPresets() noexcept { return static_cast<int>(factoryDefs().size()); }

juce::String PresetManager::factoryPresetName(int index)
{
    if (index < 0 || index >= numFactoryPresets()) return {};
    return factoryDefs()[static_cast<std::size_t>(index)].name;
}

ParamValues PresetManager::factoryPresetValues(int index)
{
    if (index < 0 || index >= numFactoryPresets()) return {};
    return toValues(factoryDefs()[static_cast<std::size_t>(index)]);
}

int PresetManager::factoryIndexForName(const juce::String& name)
{
    for (int i = 0; i < numFactoryPresets(); ++i)
        if (name.equalsIgnoreCase(factoryPresetName(i))) return i;
    return -1;
}

juce::File PresetManager::defaultUserDirectory()
{
    return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory).getChildFile("Cartographer").getChildFile("Presets");
}

juce::String PresetManager::sanitizeName(const juce::String& name)
{
    juce::String s;
    for (const auto c : name) {
        if (c < 32 || c == 127) continue; // control characters are dropped
        const bool illegal = c == '<' || c == '>' || c == ':' || c == '"' || c == '/' || c == '\\' || c == '|' || c == '?' || c == '*';
        s += juce::String::charToString(illegal ? juce::juce_wchar('_') : c);
    }
    constexpr const char* kTrim = ". \t";
    s = s.trimCharactersAtStart(kTrim).trimCharactersAtEnd(kTrim);
    if (s.isEmpty()) return {};
    if (isReservedDeviceName(s.upToFirstOccurrenceOf(".", false, false))) s = "_" + s;
    if (s.length() > kMaxNameLength) s = s.substring(0, kMaxNameLength);
    return s.trimCharactersAtEnd(kTrim);
}

// ------------------------------------------------------------------ instance API

PresetManager::PresetManager(juce::AudioProcessorValueTreeState& state, juce::File userDirectory)
    : state_(state), userDir_(std::move(userDirectory))
{
}

void PresetManager::setUserDirectory(juce::File directory)
{
    userDir_ = std::move(directory);
    cacheValid_ = false;
}

std::vector<PresetEntry> PresetManager::list() const
{
    std::vector<PresetEntry> entries;
    for (int i = 0; i < numFactoryPresets(); ++i) entries.push_back({factoryPresetName(i), true, {}});

    auto files = userDir_.findChildFiles(juce::File::findFiles, false, juce::String("*") + kFileExtension);
    std::vector<juce::File> user(files.begin(), files.end());
    std::sort(user.begin(), user.end(), [](const juce::File& a, const juce::File& b) {
        const int c = a.getFileNameWithoutExtension().compareIgnoreCase(b.getFileNameWithoutExtension());
        return c != 0 ? c < 0 : a.getFileName() < b.getFileName();
    });
    for (const auto& f : user) {
        const auto name = f.getFileNameWithoutExtension();
        if (factoryIndexForName(name) >= 0) continue; // would be ambiguous with a factory preset
        entries.push_back({name, false, f});
    }
    return entries;
}

juce::String PresetManager::currentPresetName() const { return state_.state.getProperty(kPresetNameProperty).toString(); }

void PresetManager::applyValues(const ParamValues& values, const juce::String& presetName)
{
    // Every preset parameter is written (missing ones fall back to their defaults) so a preset fully defines the
    // sound. Writes go through the host-notifying API with a gesture, which is the message-thread contract.
    for (auto* base : state_.processor.getParameters()) {
        auto* p = dynamic_cast<juce::RangedAudioParameter*>(base);
        if (p == nullptr || !isPresetParameter(*p)) continue;
        float target = p->getDefaultValue();
        const auto it = std::find_if(values.begin(), values.end(), [p](const auto& kv) { return kv.first == p->paramID.toStdString(); });
        if (it != values.end()) target = p->convertTo0to1(it->second);
        if (std::abs(p->getValue() - target) < 1.0e-9f && it == values.end()) continue;
        p->beginChangeGesture();
        p->setValueNotifyingHost(target);
        p->endChangeGesture();
    }
    state_.state.setProperty(kSchemaVersionKey, kStateSchemaVersion, nullptr);
    state_.state.setProperty(kPresetNameProperty, presetName, nullptr);
    cacheValid_ = false;
}

PresetResult PresetManager::loadFactory(int index)
{
    if (index < 0 || index >= numFactoryPresets()) return fail(PresetError::outOfRange, "No such factory preset");
    applyValues(factoryPresetValues(index), factoryPresetName(index));
    return {};
}

PresetResult PresetManager::readUserFile(const juce::File& file, ParamValues& out) const
{
    if (!file.existsAsFile()) return fail(PresetError::notFound, "Preset file not found");
    if (file.getSize() <= 0 || file.getSize() > kMaxPresetFileBytes) return fail(PresetError::corrupt, "Preset file is empty or too large");
    const auto xml = juce::parseXML(file);
    if (xml == nullptr) return fail(PresetError::corrupt, "Preset file is not valid XML");
    if (!xml->hasTagName(state_.state.getType())) return fail(PresetError::corrupt, "Not a Cartographer preset");
    if (!xml->hasAttribute(kSchemaVersionKey.toString())) return fail(PresetError::corrupt, "Preset has no schema version");
    const int version = xml->getIntAttribute(kSchemaVersionKey.toString(), 0);
    if (version > kStateSchemaVersion) return fail(PresetError::unsupportedVersion, "Preset was saved by a newer version of Cartographer");
    if (version < 1) return fail(PresetError::corrupt, "Preset has an invalid schema version");

    ParamValues values;
    for (const auto* child : xml->getChildWithTagNameIterator("PARAM")) {
        const auto id = child->getStringAttribute("id");
        double v = 0.0;
        if (id.isEmpty() || !child->hasAttribute("value") || !parseFiniteNumber(child->getStringAttribute("value"), v))
            return fail(PresetError::corrupt, "Preset contains an invalid parameter entry");
        const auto key = id.toStdString();
        const auto it = std::find_if(values.begin(), values.end(), [&key](const auto& kv) { return kv.first == key; });
        if (it != values.end())
            it->second = static_cast<float>(v);
        else
            values.emplace_back(key, static_cast<float>(v));
    }
    out = std::move(values);
    return {};
}

PresetResult PresetManager::load(const PresetEntry& entry)
{
    if (entry.factory) return loadFactory(factoryIndexForName(entry.name));
    if (entry.file.getParentDirectory() != userDir_ || !entry.file.hasFileExtension(kFileExtension))
        return fail(PresetError::invalidName, "Preset is not in the user preset folder");
    ParamValues values;
    if (auto r = readUserFile(entry.file, values); !r.ok()) return r;
    applyValues(values, entry.file.getFileNameWithoutExtension());
    return {};
}

PresetResult PresetManager::step(int direction)
{
    const auto entries = list();
    const int n = static_cast<int>(entries.size());
    const auto current = currentPresetName();
    int idx = -1;
    for (int i = 0; i < n; ++i)
        if (current.isNotEmpty() && entries[static_cast<std::size_t>(i)].name.equalsIgnoreCase(current)) idx = i;
    int pos = idx >= 0 ? idx : (direction > 0 ? n - 1 : 0); // so the first step lands on the first / last entry
    PresetResult last = fail(PresetError::notFound, "No presets");
    for (int tries = 0; tries < n; ++tries) {
        pos = ((pos + direction) % n + n) % n;
        last = load(entries[static_cast<std::size_t>(pos)]);
        if (last.ok()) return last;
    }
    return last;
}

PresetResult PresetManager::loadNext() { return step(+1); }
PresetResult PresetManager::loadPrevious() { return step(-1); }

PresetResult PresetManager::saveUser(const juce::String& name, bool overwrite)
{
    const auto safe = sanitizeName(name);
    if (safe.isEmpty()) return fail(PresetError::invalidName, "Please enter a preset name");
    if (factoryIndexForName(safe) >= 0) return fail(PresetError::nameReserved, "That name belongs to a factory preset");
    const auto file = userDir_.getChildFile(safe + kFileExtension);
    if (file.getParentDirectory() != userDir_) return fail(PresetError::invalidName, "Invalid preset name");
    if (file.exists() && !overwrite) return fail(PresetError::alreadyExists, "A preset with that name already exists");
    if (!userDir_.isDirectory() && !userDir_.createDirectory().wasOk()) return fail(PresetError::ioError, "Could not create the preset folder");

    state_.state.setProperty(kPresetNameProperty, safe, nullptr);
    auto tree = state_.copyState(); // flushes parameter values into the tree first
    tree.setProperty(kSchemaVersionKey, kStateSchemaVersion, nullptr);
    tree.setProperty(kPresetNameProperty, safe, nullptr);
    for (int i = tree.getNumChildren() - 1; i >= 0; --i) // the momentary parameter is never stored
        if (tree.getChild(i).getProperty("id").toString() == kForceAlignmentId) tree.removeChild(i, nullptr);
    const auto xml = tree.createXml();
    if (xml == nullptr) return fail(PresetError::ioError, "Could not serialise the preset");

    juce::TemporaryFile tmp(file);
    if (!xml->writeTo(tmp.getFile()) || !tmp.overwriteTargetFileWithTemporary()) return fail(PresetError::ioError, "Could not write the preset file");
    cacheValid_ = false;
    return {};
}

PresetResult PresetManager::deleteUser(const juce::String& name)
{
    const auto safe = sanitizeName(name);
    if (safe.isEmpty()) return fail(PresetError::invalidName, "Invalid preset name");
    if (factoryIndexForName(safe) >= 0) return fail(PresetError::readOnly, "Factory presets cannot be deleted");
    const auto file = userDir_.getChildFile(safe + kFileExtension);
    if (file.getParentDirectory() != userDir_ || !file.existsAsFile()) return fail(PresetError::notFound, "Preset not found");
    if (!file.deleteFile()) return fail(PresetError::ioError, "Could not delete the preset file");
    if (currentPresetName().equalsIgnoreCase(safe)) state_.state.removeProperty(kPresetNameProperty, nullptr);
    cacheValid_ = false;
    return {};
}

bool PresetManager::resolveValues(const juce::String& name, ParamValues& out) const
{
    if (const int f = factoryIndexForName(name); f >= 0) {
        out = factoryPresetValues(f);
        return true;
    }
    const auto safe = sanitizeName(name);
    if (safe.isEmpty()) return false;
    return readUserFile(userDir_.getChildFile(safe + kFileExtension), out).ok();
}

bool PresetManager::isModified() const
{
    const auto name = currentPresetName();
    if (name.isEmpty()) return false;
    if (!cacheValid_ || cachedName_ != name) {
        cachedValues_.clear();
        cacheValid_ = resolveValues(name, cachedValues_);
        cachedName_ = name;
        if (!cacheValid_) return false; // reference unavailable (e.g. file removed): nothing to compare against
    }
    for (auto* base : state_.processor.getParameters()) {
        auto* p = dynamic_cast<juce::RangedAudioParameter*>(base);
        if (p == nullptr || !isPresetParameter(*p)) continue;
        float expected = p->getDefaultValue();
        const auto it = std::find_if(cachedValues_.begin(), cachedValues_.end(), [p](const auto& kv) { return kv.first == p->paramID.toStdString(); });
        if (it != cachedValues_.end()) expected = p->convertTo0to1(it->second);
        if (std::abs(p->getValue() - expected) > 1.0e-5f) return true;
    }
    return false;
}

} // namespace cartographer::plugin
