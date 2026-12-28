#pragma once
// Parametric asteroid belt: a ring on the map whose radius retunes a share of the grain stream and whose level adds
// a bounded grain density / level offset. The belt has no sound source of its own; it is a stateless mapping that the
// engine evaluates once per control chunk. At level 0 the frame is the exact identity and applyBelt() is a no-op.
// JUCE-free, allocation-free.
#include <cartographer/GrainCloud.h>

namespace cartographer {

inline constexpr double kBeltMaxDensity = 40.0; // grains per second added at level 1
inline constexpr double kBeltMaxLevel = 0.25;   // grain output level added at level 1
inline constexpr double kBeltMaxCentreLog2 = 2.5; // transposition cap of a belt grain, scatter included (octaves)

struct BeltFrame { // all zero = identity
    double densityAdd = 0.0;
    double levelAdd = 0.0;
    double centreLog2 = 0.0; // pitch centre of the belt grains, octaves
};

// `level` is sanitised to 0..1 (non-finite -> 0), `centreLog2` to +-2.5 (non-finite -> 0).
BeltFrame asteroidBelt(double level, double centreLog2) noexcept;

// Adds the belt to the grain parameters: density and level offsets, plus the pitch centre and the share of spawned
// grains that carry it (`added / total density`, evaluated after the Solar and comet terms). Never writes sizeMs or
// pitchScatterSemitones. No-op when the frame adds no density.
void applyBelt(const BeltFrame& frame, GrainParams& params) noexcept;

} // namespace cartographer
