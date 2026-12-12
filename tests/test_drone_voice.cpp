#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cartographer/Dsp.h>
#include <cartographer/DroneVoice.h>

#include "TestUtils.h"

#include <cmath>
#include <limits>

using namespace cartographer;
using testutil::binMagnitude;

namespace {
DroneParams basic(double f = 220.0)
{
    DroneParams p;
    p.freqHz = f;
    p.level = 1.0f;
    p.cutoffHz = 18000.0f;
    p.morph = 0.0f;
    p.fmDepth = 0.0f;
    p.sawBlend = 0.0f;
    return p;
}

std::vector<float> render(DroneVoice& v, int n, int block = 256)
{
    std::vector<float> out(static_cast<std::size_t>(n), 0.0f);
    for (int done = 0; done < n;) {
        const int m = std::min(block, n - done);
        v.process(out.data() + done, m);
        done += m;
    }
    return out;
}
} // namespace

TEST_CASE("OnePole smoother converges and snaps", "[dsp]")
{
    OnePole s;
    s.setup(48000.0, 0.01);
    s.snap(0.0);
    for (int i = 0; i < 48000 / 100 * 5; ++i) s.next(1.0); // 5 time constants
    CHECK(s.value() == Catch::Approx(1.0).margin(0.01));
    s.snap(3.0);
    CHECK(s.value() == 3.0);
    OnePole inst;
    inst.setup(48000.0, 0.0);
    CHECK(inst.next(0.7) == Catch::Approx(0.7));
}

TEST_CASE("Equal-power pan gains", "[dsp]")
{
    double l, r;
    panGains(-1.0, l, r);
    CHECK(l == Catch::Approx(1.0));
    CHECK(r == Catch::Approx(0.0).margin(1e-12));
    panGains(0.0, l, r);
    CHECK(l == Catch::Approx(r));
    CHECK(l * l + r * r == Catch::Approx(1.0));
    panGains(5.0, l, r); // clamped
    CHECK(r == Catch::Approx(1.0));
}

TEST_CASE("flushDenormal zeroes tiny values only", "[dsp]")
{
    CHECK(flushDenormal(1e-30f) == 0.0f);
    CHECK(flushDenormal(-1e-30f) == 0.0f);
    CHECK(flushDenormal(1e-3f) == 1e-3f);
}

TEST_CASE("DroneVoice is silent at level 0 and adds into the buffer", "[drone]")
{
    DroneVoice v;
    v.prepare(48000.0);
    auto p = basic();
    p.level = 0.0f;
    v.setParams(p);
    v.snapToParams();
    auto out = render(v, 2000);
    for (float x : out) REQUIRE(x == 0.0f);

    p.level = 1.0f;
    v.setParams(p);
    v.snapToParams();
    std::vector<float> buf(512, 0.25f);
    v.process(buf.data(), 512);
    CHECK(buf[100] != 0.25f);
    // The offset survives: additive, not overwriting.
    double mean = 0.0;
    for (float x : buf) mean += x;
    CHECK(mean / 512.0 == Catch::Approx(0.25).margin(0.2));
}

TEST_CASE("DroneVoice plays the fundamental with a sub-octave", "[drone]")
{
    for (double sr : {44100.0, 48000.0, 96000.0}) {
        DroneVoice v;
        v.prepare(sr);
        v.setParams(basic(220.0));
        v.snapToParams();
        const auto out = render(v, static_cast<int>(sr));
        const double f0 = binMagnitude(out, sr, 220.0);
        const double sub = binMagnitude(out, sr, 110.0);
        const double off = binMagnitude(out, sr, 330.0);
        INFO("sr " << sr);
        CHECK(f0 > 0.08);
        CHECK(sub > 0.05 * f0);
        CHECK(sub < f0);
        CHECK(off < 0.02 * f0);
    }
}

TEST_CASE("Harmonic morph adds upper partials", "[drone]")
{
    DroneVoice a, b;
    a.prepare(48000.0);
    b.prepare(48000.0);
    auto p = basic(200.0);
    a.setParams(p);
    p.morph = 1.0f;
    b.setParams(p);
    a.snapToParams();
    b.snapToParams();
    const auto oa = render(a, 48000), ob = render(b, 48000);
    CHECK(binMagnitude(ob, 48000.0, 600.0) > 5.0 * binMagnitude(oa, 48000.0, 600.0) + 0.01);
}

TEST_CASE("The lowpass cutoff darkens a saw", "[drone]")
{
    DroneVoice a, b;
    a.prepare(48000.0);
    b.prepare(48000.0);
    auto p = basic(220.0);
    p.sawBlend = 1.0f;
    a.setParams(p);
    p.cutoffHz = 300.0f;
    b.setParams(p);
    a.snapToParams();
    b.snapToParams();
    const auto oa = render(a, 48000), ob = render(b, 48000);
    CHECK(binMagnitude(ob, 48000.0, 2200.0) < 0.2 * binMagnitude(oa, 48000.0, 2200.0));
}

TEST_CASE("Level is linear", "[drone]")
{
    DroneVoice a, b;
    a.prepare(48000.0);
    b.prepare(48000.0);
    auto p = basic();
    a.setParams(p);
    p.level = 0.5f;
    b.setParams(p);
    a.snapToParams();
    b.snapToParams();
    const auto oa = render(a, 24000), ob = render(b, 24000);
    CHECK(testutil::rms(ob) == Catch::Approx(0.5 * testutil::rms(oa)).epsilon(0.02));
}

TEST_CASE("Abrupt parameter jumps do not click", "[drone]")
{
    DroneVoice v;
    v.prepare(48000.0);
    v.setParams(basic(110.0));
    v.snapToParams();
    auto out = render(v, 24000);
    const float steady = testutil::maxStep(out, 1000);
    auto p = basic(440.0);
    p.cutoffHz = 400.0f;
    p.level = 0.2f;
    p.morph = 1.0f;
    p.sawBlend = 1.0f;
    v.setParams(p);
    auto after = render(v, 24000);
    // A phase-continuous glide: no step beyond what a 440 Hz full-level saw/harmonic mix could make.
    CHECK(testutil::maxStep(after) < 0.5f);
    CHECK(testutil::maxStep(after) < 4.0f * steady + 0.05f);
}

TEST_CASE("DroneVoice stays finite and bounded under extreme and invalid parameters", "[drone]")
{
    const double nan = std::numeric_limits<double>::quiet_NaN();
    const double inf = std::numeric_limits<double>::infinity();
    DroneVoice v;
    v.prepare(44100.0);
    for (double f : {0.0, 1.0, 20.0, 5000.0, 22050.0, 1e6, -50.0, nan, inf}) {
        for (float cut : {-5.0f, 1.0f, 20.0f, 25000.0f, 1e9f}) {
            DroneParams p;
            p.freqHz = f;
            p.level = 5.0f;
            p.cutoffHz = cut;
            p.morph = 3.0f;
            p.fmDepth = 9.0f;
            p.sawBlend = 2.0f;
            v.setParams(p);
            const auto out = render(v, 700, 64);
            REQUIRE(testutil::allFinite(out));
            REQUIRE(testutil::peak(out) < 4.0f);
        }
    }
}

TEST_CASE("DroneVoice rendering is independent of block size", "[drone]")
{
    DroneVoice a, b;
    a.prepare(48000.0);
    b.prepare(48000.0);
    auto p = basic(150.0);
    p.morph = 0.6f;
    p.fmDepth = 0.4f;
    p.sawBlend = 0.5f;
    p.cutoffHz = 2000.0f;
    a.setParams(p);
    b.setParams(p);
    a.snapToParams();
    b.snapToParams();
    const auto oa = render(a, 5000, 5000);
    const auto ob = render(b, 5000, 7);
    CHECK(oa == ob);
}
