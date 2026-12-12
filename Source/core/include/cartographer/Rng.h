#pragma once
// Small deterministic RNG (SplitMix64). Allocation-free, trivially copyable, identical on every platform.
#include <cstdint>

namespace cartographer {

class Rng {
public:
    Rng() noexcept : state_(1) {}
    explicit Rng(std::uint64_t seed) noexcept : state_(seed) {}

    void seed(std::uint64_t s) noexcept { state_ = s; }

    std::uint64_t nextU64() noexcept
    {
        state_ += 0x9E3779B97F4A7C15ULL;
        std::uint64_t z = state_;
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
        return z ^ (z >> 31);
    }

    std::uint32_t nextU32() noexcept { return static_cast<std::uint32_t>(nextU64() >> 32); }

    // Uniform in [0, 1).
    double nextDouble() noexcept { return static_cast<double>(nextU64() >> 11) * (1.0 / 9007199254740992.0); }
    float nextFloat() noexcept
    {
        const float f = static_cast<float>(nextU32() >> 8) * (1.0f / 16777216.0f);
        return f;
    }

    // Uniform in [lo, hi).
    double nextRange(double lo, double hi) noexcept { return lo + (hi - lo) * nextDouble(); }

    // Uniform integer in [0, n). Returns 0 for n <= 1.
    int nextInt(int n) noexcept
    {
        if (n <= 1) return 0;
        return static_cast<int>(nextU64() % static_cast<std::uint64_t>(n));
    }

    // Roughly Gaussian (sum of four uniforms), zero mean, standard deviation ~0.577.
    double nextBell() noexcept { return nextDouble() + nextDouble() + nextDouble() + nextDouble() - 2.0; }

    // Combines two values into a well-mixed seed.
    static std::uint64_t mixSeed(std::uint64_t a, std::uint64_t b) noexcept
    {
        Rng r(a * 0x9E3779B97F4A7C15ULL + 0x632BE59BD9B4E019ULL);
        const std::uint64_t x = r.nextU64();
        Rng r2(x ^ (b + 0xD6E8FEB86659FD93ULL));
        return r2.nextU64();
    }

private:
    std::uint64_t state_;
};

} // namespace cartographer
