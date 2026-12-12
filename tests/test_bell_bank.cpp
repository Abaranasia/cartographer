#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cartographer/BellBank.h>

#include "TestUtils.h"

#include <cmath>

using namespace cartographer;
using testutil::binMagnitude;

namespace {
struct Stereo {
    std::vector<float> l, r;
};
Stereo render(BellBank& b, int n, int block = 256)
{
    Stereo s;
    s.l.assign(static_cast<std::size_t>(n), 0.0f);
    s.r.assign(static_cast<std::size_t>(n), 0.0f);
    for (int done = 0; done < n;) {
        const int m = std::min(block, n - done);
        b.process(s.l.data() + done, s.r.data() + done, m);
        done += m;
    }
    return s;
}
} // namespace

TEST_CASE("BellBank is silent until triggered", "[bell]")
{
    BellBank b;
    b.prepare(48000.0);
    const auto s = render(b, 1000);
    for (float x : s.l) REQUIRE(x == 0.0f);
    CHECK(b.activeVoices() == 0);
}

TEST_CASE("Bell partials are inharmonic (2.76x, not 2x)", "[bell]")
{
    BellBank b;
    b.prepare(48000.0);
    b.trigger(300.0, 1.0, 0.0, 4.0);
    const auto s = render(b, 24000);
    const double fund = binMagnitude(s.l, 48000.0, 300.0);
    const double p2 = binMagnitude(s.l, 48000.0, 300.0 * 2.76);
    const double harm2 = binMagnitude(s.l, 48000.0, 600.0);
    CHECK(fund > 0.0);
    CHECK(p2 > 4.0 * harm2);
    CHECK(binMagnitude(s.l, 48000.0, 300.0 * 5.40) > 4.0 * binMagnitude(s.l, 48000.0, 900.0));
}

TEST_CASE("Bell decays exponentially and the voice frees itself", "[bell]")
{
    BellBank b;
    b.prepare(48000.0);
    b.trigger(400.0, 1.0, 0.0, 2.0);
    const auto s = render(b, 48000 * 6);
    const double early = testutil::rms(s.l, 24000, 28800);
    const double late = testutil::rms(s.l, 72000, 76800);
    CHECK(late < 0.2 * early);
    CHECK(early > 0.001);
    CHECK(b.activeVoices() == 0);
}

TEST_CASE("Bell velocity and pan", "[bell]")
{
    BellBank a, b;
    a.prepare(48000.0);
    b.prepare(48000.0);
    a.trigger(400.0, 1.0, -1.0, 3.0);
    b.trigger(400.0, 0.5, -1.0, 3.0);
    const auto sa = render(a, 9600), sb = render(b, 9600);
    CHECK(testutil::rms(sb.l) == Catch::Approx(0.5 * testutil::rms(sa.l)).epsilon(0.02));
    CHECK(testutil::rms(sa.r) < 1e-6);
    CHECK(testutil::rms(sa.l) > 0.001);
}

TEST_CASE("Bell attack time makes a swell", "[bell]")
{
    BellBank b;
    b.prepare(48000.0);
    b.trigger(300.0, 1.0, 0.0, 8.0, 1.0);
    const auto s = render(b, 48000);
    CHECK(testutil::rms(s.l, 0, 4800) < 0.3 * testutil::rms(s.l, 43200, 48000));
}

TEST_CASE("Bell onset does not click", "[bell]")
{
    BellBank b;
    b.prepare(48000.0);
    b.trigger(1000.0, 1.0, 0.0, 3.0);
    const auto s = render(b, 2000);
    CHECK(std::fabs(s.l[0]) < 0.01f);
    CHECK(testutil::maxStep(s.l) < 0.6f);
}

TEST_CASE("Bell voice stealing keeps the pool bounded and finite", "[bell]")
{
    BellBank b;
    b.prepare(44100.0);
    for (int i = 0; i < 100; ++i) {
        b.trigger(80.0 + 37.0 * i, 1.0, -1.0 + 0.02 * i, 5.0);
        const auto s = render(b, 200, 50);
        REQUIRE(testutil::allFinite(s.l));
        REQUIRE(testutil::allFinite(s.r));
        REQUIRE(testutil::peak(s.l) < 6.0f);
    }
    CHECK(b.activeVoices() <= kMaxBellVoices);
}

TEST_CASE("Bell handles extreme and invalid triggers", "[bell]")
{
    BellBank b;
    b.prepare(44100.0);
    for (double f : {0.0, -10.0, 1.0, 20000.0, 1e9, std::nan(""), HUGE_VAL}) {
        b.trigger(f, 9.0, 7.0, -1.0, -1.0);
        const auto s = render(b, 500, 64);
        REQUIRE(testutil::allFinite(s.l));
        REQUIRE(testutil::allFinite(s.r));
        REQUIRE(testutil::peak(s.l) < 4.0f);
    }
}

TEST_CASE("BellBank rendering is independent of block size", "[bell]")
{
    BellBank a, b;
    a.prepare(48000.0);
    b.prepare(48000.0);
    a.trigger(220.0, 0.8, 0.3, 3.0, 0.2);
    b.trigger(220.0, 0.8, 0.3, 3.0, 0.2);
    const auto sa = render(a, 6000, 6000);
    const auto sb = render(b, 6000, 11);
    CHECK(sa.l == sb.l);
    CHECK(sa.r == sb.r);
}
