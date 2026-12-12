#pragma once
// Pitch mapping: orbital distance -> pitch ratio, scale tables (just-intonation modes) and the smooth
// crossfade used when an alignment event (or the Scale Mode parameter) changes the mode.
#include <cartographer/Kepler.h>

namespace cartographer {

inline constexpr int kNumModes = 7;
inline constexpr int kMaxScaleNotes = 8;

struct ScaleTable {
    const char* name;
    int count;
    double ratio[kMaxScaleNotes]; // ascending, ratio[0] == 1, all < 2
};

// Mode order (stable): 0 Lydian, 1 Dorian, 2 Phrygian, 3 Whole Tone, 4 Spectral, 5 Mixolydian, 6 Aeolian.
// Out-of-range indices are clamped.
const ScaleTable& scaleTable(int mode) noexcept;
const char* modeName(int mode) noexcept;

// The planet at the reference radius plays the root. Orbital frequency scales as a^-1.5 (period law),
// so log2(pitch ratio) = 1.5 * log2(a0 / a): moving a planet outward lowers it, 4x the distance is 3 octaves down.
inline constexpr double kReferenceOrbitRadius = kReferenceRadius;
double orbitToLog2Ratio(double a) noexcept;

// Snaps log2(ratio) to the nearest scale degree of `mode` (octave-periodic). amount 0 = free, 1 = fully snapped.
double snapLog2(double log2Ratio, int mode, double amount) noexcept;

// Ratio of scale degree `index` (any integer, negative or past the octave) relative to the root.
double degreeRatio(int mode, int index) noexcept;

// Crossfades the snapping behaviour between two modes (smoothstep over the given duration).
class ModeCrossfader {
public:
    void reset(int mode) noexcept;
    // Starts a fade to `mode`; duration <= 0 switches instantly. A redundant target is ignored.
    void setTarget(int mode, double seconds) noexcept;
    void advance(double dt) noexcept;

    bool active() const noexcept { return active_; }
    int currentMode() const noexcept { return from_; }
    int targetMode() const noexcept { return to_; }
    double mix() const noexcept { return mix_; }
    // Maps log2(ratio) through the (cross-faded) scale.
    double map(double log2Ratio, double snapAmount) const noexcept;

private:
    int from_ = 0;
    int to_ = 0;
    double mix_ = 0.0;
    double duration_ = 1.0;
    bool active_ = false;
};

} // namespace cartographer
