#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cartographer/Scales.h>

#include <cmath>
#include <string>

using namespace cartographer;

TEST_CASE("Scale tables are well formed", "[scales]")
{
    REQUIRE(kNumModes >= 6);
    for (int m = 0; m < kNumModes; ++m) {
        const auto& t = scaleTable(m);
        INFO("mode " << m);
        CHECK(std::string(t.name).size() > 2);
        CHECK(std::string(modeName(m)) == std::string(t.name));
        REQUIRE(t.count >= 5);
        REQUIRE(t.count <= kMaxScaleNotes);
        CHECK(t.ratio[0] == Catch::Approx(1.0));
        for (int i = 1; i < t.count; ++i) CHECK(t.ratio[i] > t.ratio[i - 1]);
        CHECK(t.ratio[t.count - 1] < 2.0);
    }
}

TEST_CASE("Mode index is clamped safely", "[scales]")
{
    CHECK(&scaleTable(-5) == &scaleTable(0));
    CHECK(&scaleTable(999) == &scaleTable(kNumModes - 1));
}

TEST_CASE("Modes are mutually distinct", "[scales]")
{
    for (int a = 0; a < kNumModes; ++a)
        for (int b = a + 1; b < kNumModes; ++b) {
            const auto& x = scaleTable(a);
            const auto& y = scaleTable(b);
            bool same = x.count == y.count;
            for (int i = 0; same && i < x.count; ++i) same = std::fabs(x.ratio[i] - y.ratio[i]) < 1e-9;
            INFO(a << " vs " << b);
            CHECK_FALSE(same);
        }
}

TEST_CASE("orbitToLog2Ratio maps orbital distance with the period law", "[scales]")
{
    CHECK(orbitToLog2Ratio(kReferenceOrbitRadius) == Catch::Approx(0.0).margin(1e-12));
    // Orbital frequency ~ a^-1.5: a = a0 * 2^(-2/3) -> one octave up.
    CHECK(orbitToLog2Ratio(kReferenceOrbitRadius * std::pow(2.0, -2.0 / 3.0)) == Catch::Approx(1.0));
    CHECK(orbitToLog2Ratio(kReferenceOrbitRadius * 4.0) == Catch::Approx(-3.0));
    CHECK(orbitToLog2Ratio(0.2) > orbitToLog2Ratio(0.4));
    CHECK(std::isfinite(orbitToLog2Ratio(0.0)));
}

TEST_CASE("snapLog2 snaps to scale degrees and wraps per octave", "[scales]")
{
    const int lydian = 0;
    CHECK(snapLog2(std::log2(1.26), lydian, 1.0) == Catch::Approx(std::log2(1.25)));
    CHECK(snapLog2(std::log2(1.97), lydian, 1.0) == Catch::Approx(1.0));
    CHECK(snapLog2(std::log2(1.02) + 2.0, lydian, 1.0) == Catch::Approx(2.0));
    CHECK(snapLog2(-0.01, lydian, 1.0) == Catch::Approx(0.0));
    for (double x : {-2.3, -0.7, 0.13, 0.5, 1.9}) {
        CHECK(snapLog2(x + 1.0, lydian, 1.0) == Catch::Approx(snapLog2(x, lydian, 1.0) + 1.0).margin(1e-12));
    }
}

TEST_CASE("snapLog2 amount blends between free and snapped", "[scales]")
{
    const double x = std::log2(1.26);
    CHECK(snapLog2(x, 0, 0.0) == Catch::Approx(x));
    const double full = snapLog2(x, 0, 1.0);
    CHECK(snapLog2(x, 0, 0.5) == Catch::Approx(0.5 * (x + full)));
    CHECK(snapLog2(x, 0, 7.0) == Catch::Approx(full));
    CHECK(snapLog2(x, 0, -3.0) == Catch::Approx(x));
}

TEST_CASE("degreeRatio walks the scale across octaves", "[scales]")
{
    for (int m = 0; m < kNumModes; ++m) {
        const auto& t = scaleTable(m);
        CHECK(degreeRatio(m, 0) == Catch::Approx(1.0));
        CHECK(degreeRatio(m, t.count) == Catch::Approx(2.0));
        CHECK(degreeRatio(m, -1) == Catch::Approx(t.ratio[t.count - 1] / 2.0));
        CHECK(degreeRatio(m, t.count + 2) == Catch::Approx(2.0 * t.ratio[2]));
    }
}

TEST_CASE("ModeCrossfader starts settled and crossfades smoothly", "[scales]")
{
    ModeCrossfader xf;
    xf.reset(2);
    CHECK_FALSE(xf.active());
    CHECK(xf.currentMode() == 2);
    const double x = std::log2(1.3);
    CHECK(xf.map(x, 1.0) == Catch::Approx(snapLog2(x, 2, 1.0)));

    xf.setTarget(4, 2.0);
    CHECK(xf.active());
    CHECK(xf.targetMode() == 4);
    CHECK(xf.mix() == Catch::Approx(0.0));
    double prev = -1.0;
    for (int i = 0; i < 100; ++i) {
        xf.advance(0.01);
        CHECK(xf.mix() >= prev);
        prev = xf.mix();
    }
    CHECK(xf.mix() == Catch::Approx(0.5).margin(0.02));
    const double a = snapLog2(x, 2, 1.0), b = snapLog2(x, 4, 1.0);
    CHECK(xf.map(x, 1.0) == Catch::Approx(0.5 * (a + b)).margin(0.01));
    xf.advance(1.5);
    CHECK_FALSE(xf.active());
    CHECK(xf.currentMode() == 4);
    CHECK(xf.map(x, 1.0) == Catch::Approx(b));
}

TEST_CASE("ModeCrossfader ignores a redundant target and survives retargeting", "[scales]")
{
    ModeCrossfader xf;
    xf.reset(1);
    xf.setTarget(1, 2.0);
    CHECK_FALSE(xf.active());
    xf.setTarget(3, 2.0);
    xf.advance(1.0);
    xf.setTarget(5, 2.0);
    CHECK(xf.targetMode() == 5);
    CHECK(xf.mix() == Catch::Approx(0.0));
    xf.advance(10.0);
    CHECK(xf.currentMode() == 5);
    xf.setTarget(0, 0.0); // zero duration: instant
    CHECK(xf.currentMode() == 0);
    CHECK_FALSE(xf.active());
}
