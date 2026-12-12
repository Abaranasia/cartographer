#pragma once
// Bounded, deterministic planet-to-planet influence model. NOT an N-body integrator: positions come from
// the Keplerian orbits, and this only derives musical side effects from their instantaneous distances.
namespace cartographer {

inline constexpr int kMaxGravityBodies = 6;
inline constexpr double kMaxGravityDetuneCents = 40.0;
inline constexpr double kGravitySoftening = 0.08; // map units

struct GravityBody {
    bool enabled = false;
    double x = 0.0;
    double y = 0.0;
    double mass = 1.0;      // louder planets weigh more
    double log2Freq = 0.0;  // current pitch (log2 of frequency), sets the direction of the detune pull
};

struct GravityEffect {
    double detuneCents = 0.0; // pull toward neighbours' pitch plus a slow beating offset, |x| <= kMaxGravityDetuneCents
    double ampScale = 1.0;    // ducking by heavier neighbours, swelling by lighter ones, in [0.5, 1.5]
    double brightness = 0.0;  // 0..1, opens the filter and harmonic content
    double pull = 0.0;        // 0..1 summed pairwise pull (for the UI)
};

// Softened inverse-square pull of two bodies `distance` apart, normalised to [0, 1] (1 when coincident).
double pairPull(double distance) noexcept;

// Fills out[0..n) (n <= kMaxGravityBodies). gravity is clamped to [0, 2]; 0 gives exactly neutral output.
void computeGravity(const GravityBody* bodies, int n, double gravity, GravityEffect* out) noexcept;

} // namespace cartographer
