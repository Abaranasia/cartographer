#pragma once
// Helpers for the plugin-layer tests. Test code only: allocation is fine here.
#include <catch2/catch_test_macros.hpp>

#include "PluginProcessor.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace plugintest {

inline constexpr double kRates[] = {44100.0, 48000.0, 96000.0};
inline constexpr int kBlocks[] = {1, 7, 512, 2048};

// Every parameter ID the plugin must expose, written out literally on purpose: this is the frozen
// public contract, so it must not be derived from the code under test. Order is append-only.
inline std::vector<std::string> expectedGlobalIds()
{
    return {"root", "scale_mode", "drone_always_on", "drone_level", "bells_level", "moons_mix", "grain_level", "noise_level",
            "solar_activity", "gravity", "time_scale", "snap", "reverb_mix", "reverb_size", "master_volume", "align_tolerance",
            "seed", "force_alignment"};
}

inline std::vector<std::string> expectedPlanetIds(int numPlanets)
{
    std::vector<std::string> ids;
    for (int p = 1; p <= numPlanets; ++p)
        for (const char* suffix : {"enable", "radius", "phase", "ecc", "level", "moons"})
            ids.push_back("p" + std::to_string(p) + "_" + suffix);
    return ids;
}

// Appended after the planet parameters (version hint 2).
inline std::vector<std::string> expectedCometIds() { return {"comet_rate", "comet_level"}; }

// Appended after the comet parameters: belt_level and belt_radius (version hint 3), then the belt-ring trio (hint 4).
inline std::vector<std::string> expectedBeltIds() { return {"belt_level", "belt_radius", "belt_count", "belt_size", "belt_width"}; }

inline std::vector<std::string> allExpectedIds(int numPlanets)
{
    auto ids = expectedGlobalIds();
    const auto p = expectedPlanetIds(numPlanets);
    ids.insert(ids.end(), p.begin(), p.end());
    const auto c = expectedCometIds();
    ids.insert(ids.end(), c.begin(), c.end());
    const auto b = expectedBeltIds();
    ids.insert(ids.end(), b.begin(), b.end());
    return ids;
}

inline juce::RangedAudioParameter& param(CartographerAudioProcessor& p, const std::string& id)
{
    auto* rp = dynamic_cast<juce::RangedAudioParameter*>(p.getValueTreeState().getParameter(id));
    INFO("parameter '" << id << "'");
    REQUIRE(rp != nullptr);
    return *rp;
}

// Sets a parameter from its plain (denormalised) value, as a host or the UI would.
inline void setPlain(CartographerAudioProcessor& p, const std::string& id, float plain)
{
    auto& rp = param(p, id);
    rp.setValueNotifyingHost(rp.convertTo0to1(plain));
}

inline float raw(CartographerAudioProcessor& p, const std::string& id)
{
    auto* value = p.getValueTreeState().getRawParameterValue(id);
    INFO("parameter '" << id << "'");
    REQUIRE(value != nullptr);
    return value->load();
}

inline std::string planetId(int planetIndex, const char* suffix)
{
    return "p" + std::to_string(planetIndex + 1) + "_" + suffix;
}

inline void prepare(CartographerAudioProcessor& p, double sampleRate, int block)
{
    p.setRateAndBufferSizeDetails(sampleRate, block);
    p.prepareToPlay(sampleRate, block);
}

struct Rendered {
    std::vector<float> left;
    std::vector<float> right;
};

// Renders `total` samples in blocks of `block`; `firstMidi` is delivered with the first block only.
inline Rendered render(CartographerAudioProcessor& p, int total, int block, const juce::MidiBuffer& firstMidi = {})
{
    Rendered r;
    juce::AudioBuffer<float> buffer(2, block);
    bool first = true;
    for (int done = 0; done < total;) {
        const int n = std::min(block, total - done);
        buffer.setSize(2, n, false, false, true);
        // Garbage in: the processor must overwrite, not accumulate onto, the host's buffer.
        for (int ch = 0; ch < 2; ++ch) juce::FloatVectorOperations::fill(buffer.getWritePointer(ch), 0.7f, n);
        juce::MidiBuffer midi;
        if (first) midi = firstMidi;
        first = false;
        p.processBlock(buffer, midi);
        r.left.insert(r.left.end(), buffer.getReadPointer(0), buffer.getReadPointer(0) + n);
        r.right.insert(r.right.end(), buffer.getReadPointer(1), buffer.getReadPointer(1) + n);
        done += n;
    }
    return r;
}

inline float peak(const std::vector<float>& v, std::size_t from = 0)
{
    float m = 0.0f;
    for (std::size_t i = from; i < v.size(); ++i) m = std::max(m, std::fabs(v[i]));
    return m;
}

inline double rms(const std::vector<float>& v, std::size_t from = 0)
{
    double acc = 0.0;
    for (std::size_t i = from; i < v.size(); ++i) acc += static_cast<double>(v[i]) * v[i];
    return v.size() > from ? std::sqrt(acc / static_cast<double>(v.size() - from)) : 0.0;
}

inline bool allFinite(const std::vector<float>& v)
{
    return std::all_of(v.begin(), v.end(), [](float x) { return std::isfinite(x); });
}

// Single-bin DFT magnitude.
inline double binMagnitude(const std::vector<float>& v, double sampleRate, double hz, std::size_t from = 0)
{
    double re = 0.0, im = 0.0;
    for (std::size_t i = from; i < v.size(); ++i) {
        const double ph = 2.0 * juce::MathConstants<double>::pi * hz * static_cast<double>(i) / sampleRate;
        re += v[i] * std::cos(ph);
        im += v[i] * std::sin(ph);
    }
    return std::sqrt(re * re + im * im) / static_cast<double>(v.size() - from);
}

// Configures the processor for a clean, single-drone signal path (planet 1 only, no texture, no reverb).
inline void configureDroneOnly(CartographerAudioProcessor& p)
{
    for (int i = 0; i < 6; ++i) setPlain(p, planetId(i, "enable"), i == 0 ? 1.0f : 0.0f);
    setPlain(p, planetId(0, "radius"), 0.3f);
    setPlain(p, planetId(0, "ecc"), 0.0f);
    setPlain(p, planetId(0, "level"), 1.0f);
    setPlain(p, planetId(0, "moons"), 0.0f);
    setPlain(p, "drone_level", 1.0f);
    setPlain(p, "bells_level", 0.0f);
    setPlain(p, "grain_level", 0.0f);
    setPlain(p, "noise_level", 0.0f);
    setPlain(p, "reverb_mix", 0.0f);
    setPlain(p, "master_volume", 0.0f);
    setPlain(p, "gravity", 0.0f);
}

} // namespace plugintest
