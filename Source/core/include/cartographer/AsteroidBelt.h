#pragma once
// Parametric asteroid belt: a ring on the map. Its radius and width retune a share of the grain stream through the
// planet mapping, its Count and Size set the added grain density, and its level adds a bounded level offset. The belt
// has no sound source of its own; it is a stateless mapping that the engine evaluates once per control chunk. At level 0
// the frame is the exact identity and applyBelt() is a no-op. JUCE-free, allocation-free.
#include <cartographer/GrainCloud.h>
#include <cartographer/Scales.h>

#include <cstdint>

namespace cartographer {

inline constexpr double kBeltMaxDensity = 600.0; // grains per second added at level 1, Count 24, Size 40 ms
inline constexpr double kBeltMaxLevel = 0.25;    // grain output level added at level 1

struct BeltFrame { // all zero = identity
    double densityAdd = 0.0;
    double levelAdd = 0.0;
};

// density = level * count / size, so Count is the mean number of live belt grains at level 1. `level` is sanitised to
// 0..1 (non-finite -> 0), `count` to 1..24 (default 8), `sizeMs` to 40..600 (default 200).
BeltFrame asteroidBelt(double level, double count, double sizeMs) noexcept;

// Adds the belt to the grain parameters: density (total clamped to kMaxGrainDensity) and level offsets, and the share of
// spawned grains that are belt grains (`added / (base + added)`, evaluated after the Solar and comet terms). Never writes
// sizeMs or pitchScatterSemitones or the other belt fields. No-op when the frame adds no density.
void applyBelt(const BeltFrame& frame, GrainParams& params) noexcept;

// Fills the 17-entry table of snapped pitches across the ring edges from belt.radius and belt.width, through the
// current (cross-faded) scale: q[k] = map(hi - (hi - lo) * k / 16, 1).
void fillBeltTable(const ModeCrossfader& xf, BeltGrains& belt) noexcept;

// Telemetry word, one per pool slot: bit 31 live, 30..23 age, 22..11 angle (4096 per turn), 10..0 radius (2048 steps over
// 0.1..0.55). A dead slot packs to 0; out-of-range or non-finite fields are clamped.
std::uint32_t packBeltSlot(const BeltSlot& slot) noexcept;
BeltSlot unpackBeltSlot(std::uint32_t word) noexcept;

} // namespace cartographer
