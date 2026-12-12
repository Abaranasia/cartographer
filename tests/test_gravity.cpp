#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cartographer/GravityField.h>

#include <array>
#include <cmath>

using namespace cartographer;

namespace {
GravityBody body(double x, double y, double mass = 1.0, double log2Freq = 0.0, bool enabled = true)
{
    GravityBody b;
    b.enabled = enabled;
    b.x = x;
    b.y = y;
    b.mass = mass;
    b.log2Freq = log2Freq;
    return b;
}
} // namespace

TEST_CASE("pairPull is softened, monotonic and bounded", "[gravity]")
{
    CHECK(pairPull(0.0) <= 1.0);
    CHECK(pairPull(0.0) > 0.99);
    double prev = 2.0;
    for (double d = 0.0; d < 2.0; d += 0.05) {
        const double p = pairPull(d);
        CHECK(p <= prev);
        CHECK(p >= 0.0);
        prev = p;
    }
    CHECK(pairPull(1.0) < 0.1);
}

TEST_CASE("Gravity 0 and lone planets are neutral", "[gravity]")
{
    std::array<GravityBody, 3> b{body(0.1, 0), body(0.12, 0.01), body(-0.3, 0.2)};
    std::array<GravityEffect, 3> fx{};
    computeGravity(b.data(), 3, 0.0, fx.data());
    for (const auto& f : fx) {
        CHECK(f.detuneCents == 0.0);
        CHECK(f.ampScale == Catch::Approx(1.0));
        CHECK(f.brightness == 0.0);
    }
    computeGravity(b.data(), 1, 1.0, fx.data());
    CHECK(fx[0].detuneCents == 0.0);
    CHECK(fx[0].ampScale == Catch::Approx(1.0));
}

TEST_CASE("Closer planets are influenced more", "[gravity]")
{
    std::array<GravityEffect, 2> near{}, far{};
    std::array<GravityBody, 2> bn{body(0.2, 0, 1, 0.0), body(0.25, 0, 1, 0.5)};
    std::array<GravityBody, 2> bf{body(0.2, 0, 1, 0.0), body(0.6, 0, 1, 0.5)};
    computeGravity(bn.data(), 2, 1.0, near.data());
    computeGravity(bf.data(), 2, 1.0, far.data());
    CHECK(near[0].brightness > far[0].brightness);
    CHECK(std::fabs(near[0].detuneCents) > std::fabs(far[0].detuneCents));
}

TEST_CASE("Detune pulls toward the neighbour's pitch", "[gravity]")
{
    std::array<GravityBody, 2> b{body(0.2, 0, 1, 0.0), body(0.25, 0, 1, 1.0)};
    std::array<GravityEffect, 2> fx{};
    computeGravity(b.data(), 2, 1.0, fx.data());
    CHECK(fx[0].detuneCents > 0.0); // lower planet pulled up
    CHECK(fx[1].detuneCents < 0.0); // higher planet pulled down
}

TEST_CASE("Heavier neighbours duck, lighter ones swell", "[gravity]")
{
    std::array<GravityBody, 2> b{body(0.2, 0, 0.5), body(0.25, 0, 2.0)};
    std::array<GravityEffect, 2> fx{};
    computeGravity(b.data(), 2, 1.0, fx.data());
    CHECK(fx[0].ampScale < 1.0);
    CHECK(fx[1].ampScale > 1.0);
}

TEST_CASE("More gravity means more effect", "[gravity]")
{
    std::array<GravityBody, 2> b{body(0.2, 0, 1, 0.0), body(0.26, 0, 1, 0.8)};
    std::array<GravityEffect, 2> lo{}, hi{};
    computeGravity(b.data(), 2, 0.3, lo.data());
    computeGravity(b.data(), 2, 1.0, hi.data());
    CHECK(std::fabs(hi[0].detuneCents) > std::fabs(lo[0].detuneCents));
    CHECK(hi[0].brightness > lo[0].brightness);
}

TEST_CASE("Disabled planets neither pull nor are pulled", "[gravity]")
{
    std::array<GravityBody, 3> b{body(0.2, 0), body(0.21, 0, 1, 1.0, false), body(0.9, 0.9)};
    std::array<GravityEffect, 3> fx{};
    computeGravity(b.data(), 3, 1.0, fx.data());
    CHECK(fx[1].detuneCents == 0.0);
    CHECK(fx[1].brightness == 0.0);
    CHECK(fx[0].brightness < 0.05);
}

TEST_CASE("Gravity stays bounded for coincident, extreme and many planets", "[gravity]")
{
    std::array<GravityBody, kMaxGravityBodies> b;
    for (int i = 0; i < kMaxGravityBodies; ++i) b[static_cast<std::size_t>(i)] = body(0.0, 0.0, 50.0 * (i + 1), i * 2.0);
    std::array<GravityEffect, kMaxGravityBodies> fx{};
    for (double g : {0.0, 0.5, 1.0, 5.0, 1000.0}) {
        computeGravity(b.data(), kMaxGravityBodies, g, fx.data());
        for (const auto& f : fx) {
            REQUIRE(std::isfinite(f.detuneCents));
            CHECK(std::fabs(f.detuneCents) <= kMaxGravityDetuneCents + 1e-9);
            CHECK(f.ampScale >= 0.5);
            CHECK(f.ampScale <= 1.5);
            CHECK(f.brightness >= 0.0);
            CHECK(f.brightness <= 1.0);
        }
    }
}
