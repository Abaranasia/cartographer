#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cartographer/Kepler.h>

#include "TestUtils.h"

#include <cmath>

using namespace cartographer;
using testutil::kPi;
using testutil::kTwoPi;

TEST_CASE("solveKepler satisfies Kepler's equation", "[kepler]")
{
    for (double e : {0.0, 0.1, 0.5, 0.8, 0.9, 0.95}) {
        for (int i = -40; i <= 40; ++i) {
            const double M = 0.37 * i;
            const double E = solveKepler(M, e);
            double Mw = std::fmod(M, kTwoPi);
            if (Mw > kPi) Mw -= kTwoPi;
            if (Mw < -kPi) Mw += kTwoPi;
            INFO("e=" << e << " M=" << M);
            REQUIRE(std::isfinite(E));
            REQUIRE(E - e * std::sin(E) == Catch::Approx(Mw).margin(1e-10));
        }
    }
}

TEST_CASE("solveKepler is the identity for a circle", "[kepler]")
{
    CHECK(solveKepler(1.234, 0.0) == Catch::Approx(1.234).margin(1e-12));
}

TEST_CASE("solveKepler clamps eccentricity into a safe range", "[kepler]")
{
    const double E = solveKepler(1.0, 5.0);
    CHECK(std::isfinite(E));
    CHECK(std::isfinite(solveKepler(1.0, -1.0)));
}

TEST_CASE("ellipseState at periapsis and apoapsis", "[kepler]")
{
    const double a = 0.4, e = 0.5;
    const auto peri = ellipseState(a, e, 0.0, 0.0);
    CHECK(peri.r == Catch::Approx(a * (1 - e)));
    CHECK(peri.x == Catch::Approx(a * (1 - e)));
    CHECK(peri.y == Catch::Approx(0.0).margin(1e-12));
    CHECK(peri.closeness == Catch::Approx(1.0));
    const auto apo = ellipseState(a, e, kPi, 0.0);
    CHECK(apo.r == Catch::Approx(a * (1 + e)));
    CHECK(apo.x == Catch::Approx(-a * (1 + e)));
    CHECK(apo.closeness == Catch::Approx(-1.0));
    CHECK(peri.speed > apo.speed);
}

TEST_CASE("ellipseState rotates with the periapsis angle", "[kepler]")
{
    const auto s = ellipseState(0.3, 0.4, 0.0, kPi / 2.0);
    CHECK(s.x == Catch::Approx(0.0).margin(1e-12));
    CHECK(s.y == Catch::Approx(0.3 * 0.6));
    CHECK(s.angle == Catch::Approx(kPi / 2.0));
}

TEST_CASE("A circular orbit has constant radius and speed", "[kepler]")
{
    const double a = 0.3;
    const double v0 = ellipseState(a, 0.0, 0.0, 0.0).speed;
    for (int i = 0; i < 20; ++i) {
        const auto s = ellipseState(a, 0.0, 0.31 * i, 0.7);
        CHECK(s.r == Catch::Approx(a));
        CHECK(s.speed == Catch::Approx(v0));
    }
}

TEST_CASE("Orbital period follows T proportional to a^1.5", "[kepler]")
{
    const double t1 = orbitalPeriodSec(kReferenceRadius);
    CHECK(t1 == Catch::Approx(kReferencePeriodSec));
    CHECK(orbitalPeriodSec(kReferenceRadius * 4.0) == Catch::Approx(8.0 * kReferencePeriodSec));
    CHECK(meanMotionTurnsPerSec(kReferenceRadius) == Catch::Approx(1.0 / kReferencePeriodSec));
    CHECK(meanMotionTurnsPerSec(0.1) > meanMotionTurnsPerSec(0.5));
}

TEST_CASE("solveDrop inverts ellipseState", "[kepler]")
{
    for (double e : {0.0, 0.3, 0.7, 0.9}) {
        for (int i = 0; i < 24; ++i) {
            const double a = 0.15 + 0.02 * i;
            const double M = -3.0 + 0.27 * i;
            const double omega = 0.4 * i;
            const auto s = ellipseState(a, e, M, omega);
            const auto d = solveDrop(s.r, std::atan2(s.y, s.x), e, omega);
            INFO("e=" << e << " i=" << i);
            CHECK(d.a == Catch::Approx(a).margin(1e-9));
            double dm = std::fmod(d.meanAnomaly - M, kTwoPi);
            if (dm > kPi) dm -= kTwoPi;
            if (dm < -kPi) dm += kTwoPi;
            CHECK(dm == Catch::Approx(0.0).margin(1e-9));
        }
    }
}

TEST_CASE("wrapTurns keeps values in [0,1)", "[kepler]")
{
    CHECK(wrapTurns(1.25) == Catch::Approx(0.25));
    CHECK(wrapTurns(-0.25) == Catch::Approx(0.75));
    CHECK(wrapTurns(0.0) == 0.0);
    CHECK(wrapTurns(-1e-18) < 1.0);
}

TEST_CASE("modulationFor is bounded and neutral for circular orbits", "[kepler]")
{
    const auto circ = modulationFor(0.0, 0.7);
    CHECK(circ.driftSemitones == Catch::Approx(0.0));
    CHECK(circ.ampScale == Catch::Approx(1.0));
    CHECK(circ.cutoffOctaves == Catch::Approx(0.0));
    CHECK(circ.fmDepth == Catch::Approx(0.0));
    for (double e : {0.1, 0.5, 0.9}) {
        for (double c : {-1.0, -0.3, 0.0, 0.6, 1.0}) {
            const auto m = modulationFor(e, c);
            CHECK(std::fabs(m.driftSemitones) <= 2.5 + 1e-9);
            CHECK(m.ampScale >= 0.6);
            CHECK(m.ampScale <= 1.4);
            CHECK(m.fmDepth >= 0.0);
            CHECK(m.fmDepth <= 1.0);
        }
    }
    // Closer to the star (periapsis) -> sharper pitch, brighter filter, more FM.
    const auto peri = modulationFor(0.6, 1.0);
    const auto apo = modulationFor(0.6, -1.0);
    CHECK(peri.driftSemitones > apo.driftSemitones);
    CHECK(peri.cutoffOctaves > apo.cutoffOctaves);
    CHECK(peri.fmDepth > apo.fmDepth);
}
