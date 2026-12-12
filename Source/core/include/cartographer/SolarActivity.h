#pragma once
// Seeded solar model: a slow mean-reverting random walk toward the Solar Activity parameter plus
// occasional flares (Poisson events with exponential decay). Deterministic for a given seed.
#include <cartographer/Rng.h>

#include <cstdint>

namespace cartographer {

class SolarActivity {
public:
    explicit SolarActivity(std::uint64_t seed = 1) noexcept { reseed(seed); }

    // Restarts the stream with a new seed and clears all state.
    void reseed(std::uint64_t seed) noexcept;
    void reset() noexcept { reseed(seed_); }

    void update(double dt, double activity) noexcept;
    void triggerFlare(double strength = 1.0) noexcept;

    double baseLevel() const noexcept { return base_; }
    double flare() const noexcept { return flare_; }
    // Overall solar intensity in [0, 1] (base level plus flare brightening).
    double intensity() const noexcept;
    int flareCount() const noexcept { return flareCount_; }

private:
    std::uint64_t seed_ = 1;
    Rng rng_;
    double base_ = 0.0;
    double flare_ = 0.0;
    int flareCount_ = 0;
};

} // namespace cartographer
