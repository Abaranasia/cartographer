#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cartographer/Rng.h>

#include <set>

using cartographer::Rng;

TEST_CASE("Rng is deterministic for a seed", "[rng]")
{
    Rng a(42), b(42);
    for (int i = 0; i < 1000; ++i) REQUIRE(a.nextU32() == b.nextU32());
}

TEST_CASE("Rng streams differ across seeds", "[rng]")
{
    Rng a(1), b(2);
    int same = 0;
    for (int i = 0; i < 100; ++i) same += a.nextU32() == b.nextU32() ? 1 : 0;
    CHECK(same < 3);
}

TEST_CASE("Rng seed 0 still produces a varied stream", "[rng]")
{
    Rng r(0);
    std::set<std::uint32_t> seen;
    for (int i = 0; i < 100; ++i) seen.insert(r.nextU32());
    CHECK(seen.size() > 95);
}

TEST_CASE("Rng doubles stay in [0,1) with a sane mean", "[rng]")
{
    Rng r(7);
    double sum = 0.0;
    const int n = 20000;
    for (int i = 0; i < n; ++i) {
        const double x = r.nextDouble();
        REQUIRE(x >= 0.0);
        REQUIRE(x < 1.0);
        sum += x;
    }
    CHECK(sum / n == Catch::Approx(0.5).margin(0.02));
}

TEST_CASE("Rng range and int helpers respect their bounds", "[rng]")
{
    Rng r(9);
    for (int i = 0; i < 5000; ++i) {
        const double x = r.nextRange(-2.0, 3.0);
        REQUIRE(x >= -2.0);
        REQUIRE(x < 3.0);
        const int k = r.nextInt(5);
        REQUIRE(k >= 0);
        REQUIRE(k < 5);
    }
    CHECK(r.nextInt(1) == 0);
    CHECK(r.nextInt(0) == 0);
}

TEST_CASE("mixSeed is deterministic and sensitive to both inputs", "[rng]")
{
    CHECK(Rng::mixSeed(1, 2) == Rng::mixSeed(1, 2));
    CHECK(Rng::mixSeed(1, 2) != Rng::mixSeed(2, 1));
    CHECK(Rng::mixSeed(1, 2) != Rng::mixSeed(1, 3));
}
