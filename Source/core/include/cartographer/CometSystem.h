#pragma once
// Seeded comet model: one comet at a time makes a Kepler pass of the star at long intervals. The model runs once per
// engine control chunk and returns a small POD frame; the engine turns it into a drone sweep, bell triggers, a grain
// boost and telemetry. When no comet is running every frame value is an exact identity, so a disabled comet changes
// nothing. Deterministic for a given seed; allocation-free.
#include <cartographer/Rng.h>
#include <cartographer/Kepler.h>

#include <array>
#include <cstdint>

namespace cartographer {

inline constexpr int kMaxCometBells = 4;

// A bell requested by the comet. `degree` is a scale degree (the engine maps it to Hz); times are in seconds.
struct CometBell {
    int degree = 0;
    double velocity = 0.0;
    double pan = 0.0;
    double t60 = 0.0;
    double attack = 0.0;
};

struct CometFrame {
    bool active = false;
    bool periapsis = false; // true only in the chunk where the comet crosses periapsis
    double x = 0.0;         // map units, star at the origin
    double y = 0.0;
    double r = 0.0;
    double proximity = 0.0; // 0 at the chart edge .. 1 at periapsis
    double freqMul = 1.0;   // drone frequency multiplier (Doppler sweep), exactly 1 when idle
    double cutoffOctaves = 0.0; // drone filter opening toward periapsis
    double grainBoost = 0.0;    // 0..1, rises while the comet is near and decays slowly afterwards
    double flash = 0.0;         // 1 at periapsis, decays over ~1.5 s
    int bellCount = 0;
    std::array<CometBell, kMaxCometBells> bells{};
};

// The fixed orbit and pass of the current (or latest) comet, exposed read-only so the model can be inspected.
struct CometOrbit {
    double periapsis = 0.0;    // q, map units
    double apoapsis = 0.0;     // Q, map units
    double eccentricity = 0.0; // (Q - q) / (Q + q)
    double semiMajor = 0.0;    // a
    double omega = 0.0;        // direction of periapsis, radians
    bool retrograde = false;
    double passSec = 0.0;      // duration of the pass at Time Scale 1
    int headDegree = 0;        // scale degree of the head bell
    int tailCount = 0;         // number of tail bells (2 or 3)
};

class CometSystem {
public:
    explicit CometSystem(std::uint64_t seed = 1) noexcept { reseed(seed); }

    // Restarts the stream with a new seed and clears all state (also what reset() does with the current seed).
    void reseed(std::uint64_t seed) noexcept;
    void reset() noexcept { reseed(seed_); }

    // Advances by one control chunk of `dt` real seconds. Inputs are sanitised (non-finite -> 0 / defaults). The
    // returned frame stays valid until the next call.
    const CometFrame& update(double dt, double timeScale, double rate, double level) noexcept;

    // Test hook (like SolarActivity::triggerFlare): starts the next comet now unless one is running.
    void forceSpawn() noexcept;

    int cometCount() const noexcept { return cometCount_; } // comets started since the seed was set
    int bellCount() const noexcept { return bellCount_; }   // bells handed out since the seed was set
    const CometOrbit& orbit() const noexcept { return orbit_; }

private:
    void spawn() noexcept;
    void placeFrame(double level) noexcept;
    void crossPeriapsis(double level) noexcept;
    void addBell(int degree, double velocity, double pan, double t60, double attack) noexcept;

    std::uint64_t seed_ = 1;
    Rng spawnRng_;
    int cometCount_ = 0;
    int bellCount_ = 0;
    bool active_ = false;
    double gapSec_ = 0.0;   // real seconds left before the next comet may start
    double edgeAnomaly_ = 0.0; // mean anomaly at which the comet crosses the chart edge (a pass runs -edge .. +edge)
    double meanAnomaly_ = 0.0;
    double pan_ = 0.0; // stereo position of the head bell, fixed per comet

    // Tail bells waiting for their time (real seconds after periapsis).
    struct PendingBell {
        bool pending = false;
        double timeLeftSec = 0.0;
        int degree = 0;
        double velocityScale = 0.0; // multiplied by the level when the bell fires
        double pan = 0.0;
    };
    std::array<PendingBell, kMaxCometBells - 1> tail_{};
    CometOrbit orbit_;
    CometFrame frame_;
};

} // namespace cartographer
