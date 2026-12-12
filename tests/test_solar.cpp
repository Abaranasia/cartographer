#include <catch2/catch_approx.hpp>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cartographer/SolarActivity.h>

#include <vector>

using namespace cartographer;

namespace {
struct Run {
    std::vector<double> intensity;
    int flares = 0;
    double mean = 0.0;
};
Run simulate(std::uint64_t seed, double activity, double seconds, double dt = 0.05)
{
    SolarActivity s(seed);
    Run r;
    for (double t = 0.0; t < seconds; t += dt) {
        s.update(dt, activity);
        r.intensity.push_back(s.intensity());
        r.mean += s.intensity();
    }
    r.flares = s.flareCount();
    r.mean /= static_cast<double>(r.intensity.size());
    return r;
}
} // namespace

TEST_CASE("Solar activity is deterministic per seed", "[solar]")
{
    const auto a = simulate(5, 0.7, 600.0);
    const auto b = simulate(5, 0.7, 600.0);
    const auto c = simulate(6, 0.7, 600.0);
    CHECK(a.intensity == b.intensity);
    CHECK(a.intensity != c.intensity);
}

TEST_CASE("Solar intensity stays in [0,1]", "[solar]")
{
    for (double act : {0.0, 0.3, 1.0, 5.0, -2.0}) {
        const auto r = simulate(11, act, 3600.0);
        for (double v : r.intensity) {
            REQUIRE(v >= 0.0);
            REQUIRE(v <= 1.0);
        }
    }
}

TEST_CASE("Higher activity gives a higher mean level", "[solar]")
{
    const auto lo = simulate(3, 0.1, 1800.0);
    const auto hi = simulate(3, 0.9, 1800.0);
    CHECK(hi.mean > lo.mean + 0.3);
    CHECK(lo.mean < 0.3);
}

TEST_CASE("Flares: none when quiet, occasional when active", "[solar]")
{
    CHECK(simulate(3, 0.0, 3600.0).flares == 0);
    const auto busy = simulate(3, 1.0, 3600.0);
    CHECK(busy.flares >= 10);
    CHECK(busy.flares <= 300);
}

TEST_CASE("A triggered flare decays smoothly", "[solar]")
{
    SolarActivity s(1);
    s.update(0.05, 0.0);
    const double before = s.intensity();
    s.triggerFlare(1.0);
    s.update(0.001, 0.0);
    CHECK(s.flare() > 0.9);
    CHECK(s.intensity() > before + 0.5);
    double prev = s.flare();
    for (int i = 0; i < 400; ++i) {
        s.update(0.05, 0.0);
        CHECK(s.flare() <= prev + 1e-12);
        prev = s.flare();
    }
    CHECK(s.flare() < 0.05);
    CHECK(s.flareCount() == 1);
}

TEST_CASE("reseed restarts the stream", "[solar]")
{
    SolarActivity a(9), b(9);
    for (int i = 0; i < 1000; ++i) a.update(0.05, 0.8);
    a.reseed(9);
    for (int i = 0; i < 400; ++i) {
        a.update(0.05, 0.8);
        b.update(0.05, 0.8);
        REQUIRE(a.intensity() == Catch::Approx(b.intensity()));
    }
}
