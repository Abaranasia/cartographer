#include "PluginProcessor.h"

#include "PluginEditor.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace cp = cartographer::plugin;

namespace {
const juce::Identifier kSchemaVersionKey{"schemaVersion"};
// Additive state property (schema version stays 1): the engine's orbit clock as one 16-digit hex word per planet,
// separated by commas. Each word is the exact bit pattern of the planet's orbital advance in turns, so the restore
// is lossless; text keeps it independent of XML number formatting.
const juce::Identifier kOrbitClockKey{"orbitClock"};

juce::String encodeOrbitClock(const cartographer::OrbitClock& clock)
{
    juce::StringArray words;
    for (const double v : clock) {
        std::uint64_t bits = 0;
        std::memcpy(&bits, &v, sizeof bits);
        words.add(juce::String::toHexString(static_cast<juce::int64>(bits)).paddedLeft('0', 16));
    }
    return words.joinIntoString(",");
}

// Strict parse: exactly one 16-digit hex word per planet, each a finite value in [0,1). Anything else (corrupt,
// negative, non-numeric, wrong count) is rejected as a whole and the caller falls back to clock 0.
bool decodeOrbitClock(const juce::String& text, cartographer::OrbitClock& out)
{
    juce::StringArray words;
    words.addTokens(text, ",", "");
    if (words.size() != cartographer::kMaxPlanets) return false;
    cartographer::OrbitClock tmp{};
    for (int i = 0; i < words.size(); ++i) {
        const auto w = words[i];
        if (w.length() != 16 || !w.containsOnly("0123456789abcdefABCDEF")) return false;
        const auto bits = static_cast<std::uint64_t>(w.getHexValue64());
        double v = 0.0;
        std::memcpy(&v, &bits, sizeof v);
        if (!std::isfinite(v) || v < 0.0 || v >= 1.0) return false;
        tmp[static_cast<std::size_t>(i)] = v;
    }
    out = tmp;
    return true;
}
} // namespace

CartographerAudioProcessor::CartographerAudioProcessor()
    : juce::AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts_(*this, nullptr, "CartographerState", cp::createParameterLayout()),
      presetManager_(apvts_, cp::PresetManager::defaultUserDirectory())
{
    auto raw = [this](const char* id) { return apvts_.getRawParameterValue(id); };
    root_ = raw(cp::kRootId);
    scaleMode_ = raw(cp::kScaleModeId);
    droneAlwaysOn_ = raw(cp::kDroneAlwaysOnId);
    droneLevel_ = raw(cp::kDroneLevelId);
    bellsLevel_ = raw(cp::kBellsLevelId);
    moonsMix_ = raw(cp::kMoonsMixId);
    grainLevel_ = raw(cp::kGrainLevelId);
    noiseLevel_ = raw(cp::kNoiseLevelId);
    solarActivity_ = raw(cp::kSolarActivityId);
    gravity_ = raw(cp::kGravityId);
    timeScale_ = raw(cp::kTimeScaleId);
    snap_ = raw(cp::kSnapId);
    reverbMix_ = raw(cp::kReverbMixId);
    reverbSize_ = raw(cp::kReverbSizeId);
    masterVolume_ = raw(cp::kMasterVolumeId);
    alignTolerance_ = raw(cp::kAlignToleranceId);
    seed_ = raw(cp::kSeedId);
    forceAlignment_ = raw(cp::kForceAlignmentId);
    cometRate_ = raw(cp::kCometRateId);
    cometLevel_ = raw(cp::kCometLevelId);
    beltLevel_ = raw(cp::kBeltLevelId);
    beltRadius_ = raw(cp::kBeltRadiusId);
    beltCount_ = raw(cp::kBeltCountId);
    beltSize_ = raw(cp::kBeltSizeId);
    beltWidth_ = raw(cp::kBeltWidthId);
    for (int i = 0; i < cp::kNumPlanets; ++i) {
        auto& p = planets_[static_cast<std::size_t>(i)];
        p.enable = raw(cp::planetParamId(i, cp::kPlanetEnableSuffix).c_str());
        p.radius = raw(cp::planetParamId(i, cp::kPlanetRadiusSuffix).c_str());
        p.phase = raw(cp::planetParamId(i, cp::kPlanetPhaseSuffix).c_str());
        p.ecc = raw(cp::planetParamId(i, cp::kPlanetEccSuffix).c_str());
        p.level = raw(cp::planetParamId(i, cp::kPlanetLevelSuffix).c_str());
        p.moons = raw(cp::planetParamId(i, cp::kPlanetMoonsSuffix).c_str());
    }
    apvts_.state.setProperty(kSchemaVersionKey, cp::kStateSchemaVersion, nullptr);
}

void CartographerAudioProcessor::prepareToPlay(double sampleRate, int /*maximumExpectedSamplesPerBlock*/)
{
    engine_.prepare(sampleRate);
}

bool CartographerAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    return layouts.getMainInputChannelSet().isDisabled() && layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

cartographer::EngineParams CartographerAudioProcessor::readEngineParams() const noexcept
{
    auto v = [](const std::atomic<float>* a) { return a->load(std::memory_order_relaxed); };
    cartographer::EngineParams p;
    p.rootHz = static_cast<float>(cp::rootNoteToHz(static_cast<double>(v(root_))));
    p.scaleMode = static_cast<int>(std::lround(v(scaleMode_)));
    p.droneAlwaysOn = v(droneAlwaysOn_) >= 0.5f;
    p.droneLevel = v(droneLevel_);
    p.bellsLevel = v(bellsLevel_);
    p.moonsMix = v(moonsMix_);
    p.grainLevel = v(grainLevel_);
    p.noiseLevel = v(noiseLevel_);
    p.solarActivity = v(solarActivity_);
    p.gravity = v(gravity_);
    p.timeScale = v(timeScale_);
    p.snap = v(snap_);
    p.reverbMix = v(reverbMix_);
    p.reverbSize = v(reverbSize_);
    p.masterGain = cp::masterDbToGain(v(masterVolume_));
    p.alignmentToleranceDeg = v(alignTolerance_);
    p.seed = static_cast<int>(std::lround(v(seed_)));
    p.forceAlignment = v(forceAlignment_) >= 0.5f;
    p.cometRate = v(cometRate_);
    p.cometLevel = v(cometLevel_);
    p.beltLevel = v(beltLevel_);
    p.beltRadius = v(beltRadius_);
    p.beltCount = static_cast<float>(std::lround(v(beltCount_))); // an int parameter: JUCE's default arrives as 7.9999995
    p.beltSizeMs = v(beltSize_);
    p.beltWidth = v(beltWidth_);
    for (std::size_t i = 0; i < planets_.size(); ++i) {
        const auto& q = planets_[i];
        auto& d = p.planets[i];
        d.enabled = v(q.enable) >= 0.5f;
        d.radius = v(q.radius);
        d.phaseTurns = v(q.phase);
        d.eccentricity = v(q.ecc);
        d.level = v(q.level);
        d.moons = static_cast<int>(std::lround(v(q.moons)));
    }
    return p;
}

void CartographerAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int numSamples = buffer.getNumSamples();
    if (buffer.getNumChannels() < 2 || numSamples <= 0) {
        buffer.clear();
        midi.clear();
        return;
    }
    for (int ch = 2; ch < buffer.getNumChannels(); ++ch) buffer.clear(ch, 0, numSamples);

    const auto params = readEngineParams();
    float* left = buffer.getWritePointer(0);
    float* right = buffer.getWritePointer(1);

    // Render in segments split at the MIDI event positions. The engine stores each event and applies it on its
    // 32-sample control grid, so the result is independent of the host block size. Omni: the channel is ignored.
    int pos = 0;
    for (const auto meta : midi) {
        const int t = std::clamp(meta.samplePosition, pos, numSamples);
        if (t > pos) {
            engine_.render(params, left + pos, right + pos, t - pos);
            pos = t;
        }
        const auto msg = meta.getMessage();
        if (msg.isNoteOn())
            engine_.noteOn(msg.getNoteNumber(), msg.getFloatVelocity());
        else if (msg.isNoteOff())
            engine_.noteOff(msg.getNoteNumber());
        else if (msg.isPitchWheel())
            engine_.pitchBend(msg.getPitchWheelValue());
        else if (msg.isController())
            engine_.controlChange(msg.getControllerNumber(), msg.getControllerValue()); // CC1, 64, 120-123; others ignored
    }
    if (pos < numSamples) engine_.render(params, left + pos, right + pos, numSamples - pos);
    midi.clear();
}

juce::AudioProcessorEditor* CartographerAudioProcessor::createEditor() { return new cartographer::plugin::CartographerEditor(*this); }

void CartographerAudioProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    // Planet positions are the radius/phase parameters, so the APVTS state carries them.
    auto state = apvts_.copyState();
    state.setProperty(kSchemaVersionKey, cp::kStateSchemaVersion, nullptr);
    // The orbit clock is session state, not a parameter: it only ever lives in the saved copy, never in the live
    // APVTS tree, so presets (which read the tree) cannot carry or change it.
    cartographer::OrbitClock clock{};
    if (engine_.getOrbitClock(clock)) state.setProperty(kOrbitClockKey, encodeOrbitClock(clock), nullptr);
    if (const auto xml = state.createXml()) copyXmlToBinary(*xml, destData);
}

void CartographerAudioProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    if (data == nullptr || sizeInBytes <= 0) return;
    const auto xml = getXmlFromBinary(data, sizeInBytes);
    if (xml == nullptr || !xml->hasTagName(apvts_.state.getType())) return;
    // Unknown (newer) properties are ignored by the APVTS; parameters missing from an older preset keep their defaults.
    auto loaded = juce::ValueTree::fromXml(*xml);
    // A missing or invalid clock means "start the orbits at 0", exactly as an old state always did.
    cartographer::OrbitClock clock{};
    if (!loaded.hasProperty(kOrbitClockKey) || !decodeOrbitClock(loaded.getProperty(kOrbitClockKey).toString(), clock)) clock.fill(0.0);
    loaded.removeProperty(kOrbitClockKey, nullptr);
    apvts_.replaceState(loaded);
    apvts_.state.setProperty(kSchemaVersionKey, cp::kStateSchemaVersion, nullptr);
    engine_.setOrbitClock(clock); // applied by the audio thread at its next control tick
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new CartographerAudioProcessor(); }
