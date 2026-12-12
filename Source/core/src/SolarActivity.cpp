#include <cartographer/SolarActivity.h>

#include <algorithm>
#include <cmath>

namespace cartographer {

void SolarActivity::reseed(std::uint64_t seed) noexcept
{
    seed_ = seed;
    rng_.seed(Rng::mixSeed(seed, 0x50EA5ULL));
    base_ = 0.0;
    flare_ = 0.0;
    flareCount_ = 0;
}

void SolarActivity::update(double dt, double activity) noexcept
{
    dt = std::clamp(std::isfinite(dt) ? dt : 0.0, 0.0, 1.0);
    const double act = std::clamp(std::isfinite(activity) ? activity : 0.0, 0.0, 1.0);

    // Ornstein-Uhlenbeck style walk toward the parameter, time constant ~20 s.
    base_ += (act - base_) * (1.0 - std::exp(-dt / 20.0));
    base_ += std::sqrt(dt) * 0.04 * rng_.nextBell();
    base_ = std::clamp(base_, 0.0, 1.0);

    flare_ *= std::exp(-dt / 4.0);
    if (flare_ < 1e-6) flare_ = 0.0;

    const double rate = 0.02 * act * act; // events per second (about one per 50 s at full activity)
    if (rate > 0.0 && rng_.nextDouble() < 1.0 - std::exp(-rate * dt)) triggerFlare(rng_.nextRange(0.5, 1.0));
}

void SolarActivity::triggerFlare(double strength) noexcept
{
    flare_ = std::max(flare_, std::clamp(std::isfinite(strength) ? strength : 0.0, 0.0, 1.0));
    ++flareCount_;
}

double SolarActivity::intensity() const noexcept { return std::clamp(base_ + 0.8 * flare_, 0.0, 1.0); }

} // namespace cartographer
