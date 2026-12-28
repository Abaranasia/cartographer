#pragma once
// Granular texture engine: grains sampled from a short circular buffer that is fed with the planet drone
// mix. Preallocated grain pool, seeded RNG, no allocation after prepare().
#include <cartographer/Dsp.h>
#include <cartographer/Rng.h>

#include <array>
#include <cstdint>
#include <vector>

namespace cartographer {

inline constexpr int kMaxGrains = 48;
inline constexpr double kMaxGrainDensity = 800.0; // grains per second, Solar + comet + belt together
inline constexpr int kBeltTableSize = 17;         // entries of BeltGrains::snappedLog2 across the ring edges

// Belt grains: a ring on the map. Each grain draws its own radius r = radius + u * width, plays the planet-mapping pitch
// of r, owns its length, turns around the ring at the Kepler rate and is panned by its ring x position; Width widens the stereo reach.
struct BeltGrains {
    float share = 0.0f;                          // share of spawned grains that are belt grains (0..1); 0 = the legacy engine
    float radius = 0.3f;                         // ring radius, map units (clamped 0.1..0.55)
    float width = 0.0f;                          // ring half-width, map units (clamped 0..0.2)
    float sizeMs = 200.0f;                       // belt grain length (clamped 40..600)
    float snap = 0.0f;                           // 0 = free pitch, 1 = scale steps (clamped 0..1)
    std::array<float, kBeltTableSize> snappedLog2{}; // q[k]: snapped pitch (octaves) from the inner to the outer ring edge
};

// Free pitch (octaves, planet mapping) of the inner (hi) and outer (lo) ring edge after clamping to the map.
void beltEdgesLog2(double radius, double width, double& hi, double& lo) noexcept;

struct GrainParams {
    float density = 10.0f;               // grains per second (clamped 0..kMaxGrainDensity)
    float sizeMs = 80.0f;                // Solar grain length (clamped 5..500)
    float pitchScatterSemitones = 0.0f;  // +- random transposition of non-belt grains (clamped 0..24)
    float level = 0.0f;                  // 0..1
    BeltGrains belt;
};

// One belt grain as the chart sees it.
struct BeltSlot {
    bool live = false;
    float age01 = 0.0f;      // 0..1 over the grain length
    float angleTurns = 0.0f; // [0,1)
    float radius = 0.0f;     // the radius the grain sounds at, map units
};

// Diagnostics: what the most recent successful spawn drew.
struct GrainSpawn {
    std::int64_t attempt = -1; // index of the spawn attempt (every attempt draws, also on a full pool)
    bool belt = false;
    double u = 0.0, radius = 0.0, log2 = 0.0, inc = 1.0, angleTurns = 0.0, overlap = 0.0;
    int len = 0;
};

class GrainCloud {
public:
    void prepare(double sampleRate, std::uint64_t seed);
    void reseed(std::uint64_t seed) noexcept;
    void reset() noexcept;
    void setParams(const GrainParams& p) noexcept;
    // Once per 32-sample control chunk, after setParams: turns the belt grains by `scaledDt` seconds (real time times
    // Time Scale) and recomputes their pan.
    void control(double scaledDt) noexcept;
    // Belt grain state per pool slot (free and non-belt slots are not live). Const, allocation-free.
    void snapshot(BeltSlot (&out)[kMaxGrains]) const noexcept;
    // Feeds `in` into the buffer and ADDS the grain cloud into left/right.
    void process(const float* in, float* left, float* right, int n) noexcept;
    int activeGrains() const noexcept;
    // Diagnostics of the spawn path (since the last reset): the most interpolation taps any grain was given, and the
    // smallest distance in samples between the end of a grain's read span and the write head (negative = overrun).
    int maxTapsSpawned() const noexcept { return maxTaps_; }
    double readMarginSamples() const noexcept { return minMargin_; }
    const GrainSpawn& lastSpawn() const noexcept { return lastSpawn_; }
    std::int64_t spawnAttempts() const noexcept { return attempts_; }
    std::size_t bufferSamples() const noexcept { return buf_.size(); }

private:
    struct Grain {
        bool active = false;
        bool belt = false;
        double pos = 0.0;
        double inc = 1.0;
        int age = 0;
        int len = 1;
        int taps = 1; // linear-interpolated reads averaged per output sample (belt grains read faster than 1x)
        double gainL = 0.0, gainR = 0.0;
        double norm = 1.0;         // loudness normalisation (belt grains re-pan every chunk)
        double radius = 0.0;       // belt grains: the ring radius they sound at
        double angle = 0.0;        // belt grains: position on the ring, turns
        double turnsPerSec = 0.0;  // belt grains: Kepler rate at `radius`
    };
    void spawn() noexcept;
    void scheduleNext() noexcept;
    double readLinear(double pos) const noexcept;
    static void panBeltGrain(Grain& g, double width) noexcept;

    double sr_ = 48000.0;
    std::vector<float> buf_;
    std::int64_t mask_ = 0;
    std::int64_t writeIdx_ = 0;
    Grain grains_[kMaxGrains];
    Rng rng_;
    Rng beltRng_; // its own stream: two draws per spawn attempt (belt selection, ring start angle)
    GrainParams params_;
    OnePole levelSm_;
    double untilNext_ = 0.0; // samples until the next grain
    bool scheduled_ = false;
    int maxTaps_ = 1;
    double minMargin_ = 1e18;
    std::int64_t attempts_ = 0;
    GrainSpawn lastSpawn_;
};

} // namespace cartographer
