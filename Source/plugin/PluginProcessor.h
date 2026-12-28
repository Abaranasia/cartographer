#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

#include <cartographer/Engine.h>

#include <array>
#include <atomic>

#include "ParameterLayout.h"
#include "PresetManager.h"

class CartographerAudioProcessor : public juce::AudioProcessor {
public:
    CartographerAudioProcessor();

    void prepareToPlay(double sampleRate, int maximumExpectedSamplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 8.0; } // reverb tail

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int index) override { return index == 0 ? "Default" : juce::String(); }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState& getValueTreeState() noexcept { return apvts_; }
    // Preset browser backend (message thread only). The current preset name lives in the APVTS state.
    cartographer::plugin::PresetManager& getPresetManager() noexcept { return presetManager_; }
    // Lock-free engine snapshot for the editor (relaxed atomics written by the audio thread).
    const cartographer::EngineTelemetry& getTelemetry() const noexcept { return engine_.telemetry(); }

    // Builds the engine parameter snapshot from the current parameter values (atomic reads only; any thread).
    cartographer::EngineParams readEngineParams() const noexcept;

private:
    struct PlanetPointers {
        std::atomic<float>* enable = nullptr;
        std::atomic<float>* radius = nullptr;
        std::atomic<float>* phase = nullptr;
        std::atomic<float>* ecc = nullptr;
        std::atomic<float>* level = nullptr;
        std::atomic<float>* moons = nullptr;
    };

    juce::AudioProcessorValueTreeState apvts_;
    cartographer::plugin::PresetManager presetManager_;
    std::array<PlanetPointers, cartographer::plugin::kNumPlanets> planets_{};
    std::atomic<float>* root_ = nullptr;
    std::atomic<float>* scaleMode_ = nullptr;
    std::atomic<float>* droneAlwaysOn_ = nullptr;
    std::atomic<float>* droneLevel_ = nullptr;
    std::atomic<float>* bellsLevel_ = nullptr;
    std::atomic<float>* moonsMix_ = nullptr;
    std::atomic<float>* grainLevel_ = nullptr;
    std::atomic<float>* noiseLevel_ = nullptr;
    std::atomic<float>* solarActivity_ = nullptr;
    std::atomic<float>* gravity_ = nullptr;
    std::atomic<float>* timeScale_ = nullptr;
    std::atomic<float>* snap_ = nullptr;
    std::atomic<float>* reverbMix_ = nullptr;
    std::atomic<float>* reverbSize_ = nullptr;
    std::atomic<float>* masterVolume_ = nullptr;
    std::atomic<float>* alignTolerance_ = nullptr;
    std::atomic<float>* seed_ = nullptr;
    std::atomic<float>* forceAlignment_ = nullptr;
    std::atomic<float>* cometRate_ = nullptr;
    std::atomic<float>* cometLevel_ = nullptr;
    std::atomic<float>* beltLevel_ = nullptr;
    std::atomic<float>* beltRadius_ = nullptr;
    std::atomic<float>* beltCount_ = nullptr;
    std::atomic<float>* beltSize_ = nullptr;
    std::atomic<float>* beltWidth_ = nullptr;

    cartographer::Engine engine_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(CartographerAudioProcessor)
};
