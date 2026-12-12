#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cartographer/GrainCloud.h>

#include "TestUtils.h"

#include <cmath>

using namespace cartographer;
using testutil::binMagnitude;

namespace {
struct Stereo {
    std::vector<float> l, r;
};

Stereo run(GrainCloud& g, const std::vector<float>& in, int block = 128)
{
    Stereo s;
    s.l.assign(in.size(), 0.0f);
    s.r.assign(in.size(), 0.0f);
    for (std::size_t done = 0; done < in.size();) {
        const int m = static_cast<int>(std::min<std::size_t>(static_cast<std::size_t>(block), in.size() - done));
        g.process(in.data() + done, s.l.data() + done, s.r.data() + done, m);
        done += static_cast<std::size_t>(m);
    }
    return s;
}

std::vector<float> sine(double hz, double sr, int n)
{
    std::vector<float> v(static_cast<std::size_t>(n));
    for (int i = 0; i < n; ++i) v[static_cast<std::size_t>(i)] = static_cast<float>(0.5 * std::sin(testutil::kTwoPi * hz * i / sr));
    return v;
}

GrainParams params(double density = 30.0, double sizeMs = 80.0, double scatter = 0.0, double level = 1.0)
{
    GrainParams p;
    p.density = static_cast<float>(density);
    p.sizeMs = static_cast<float>(sizeMs);
    p.pitchScatterSemitones = static_cast<float>(scatter);
    p.level = static_cast<float>(level);
    return p;
}
} // namespace

TEST_CASE("GrainCloud is silent for level 0, density 0 or silent input", "[grain]")
{
    GrainCloud g;
    g.prepare(48000.0, 1);
    const auto in = sine(440.0, 48000.0, 48000);
    g.setParams(params(30, 80, 0, 0.0));
    CHECK(testutil::peak(run(g, in).l) == 0.0f);
    GrainCloud z;
    z.prepare(48000.0, 1);
    z.setParams(params(0.0));
    CHECK(testutil::peak(run(z, in).l) == 0.0f);
    GrainCloud h;
    h.prepare(48000.0, 1);
    h.setParams(params());
    CHECK(testutil::peak(run(h, std::vector<float>(48000, 0.0f)).l) == 0.0f);
}

TEST_CASE("GrainCloud resamples its input (unscattered grains keep the pitch)", "[grain]")
{
    GrainCloud g;
    g.prepare(48000.0, 3);
    g.setParams(params(40, 100, 0.0));
    const auto in = sine(440.0, 48000.0, 96000);
    const auto s = run(g, in);
    CHECK(testutil::rms(s.l, 24000) > 0.01);
    const double at440 = binMagnitude(s.l, 48000.0, 440.0, 24000);
    const double at1500 = binMagnitude(s.l, 48000.0, 1500.0, 24000);
    CHECK(at440 > 8.0 * at1500);
}

TEST_CASE("Pitch scatter spreads energy around the source pitch", "[grain]")
{
    GrainCloud a, b;
    a.prepare(48000.0, 3);
    b.prepare(48000.0, 3);
    a.setParams(params(40, 100, 0.0));
    b.setParams(params(40, 100, 7.0));
    const auto in = sine(440.0, 48000.0, 96000);
    const auto sa = run(a, in), sb = run(b, in);
    CHECK(binMagnitude(sb.l, 48000.0, 440.0, 24000) < binMagnitude(sa.l, 48000.0, 440.0, 24000));
}

TEST_CASE("GrainCloud is deterministic per seed and differs across seeds", "[grain]")
{
    const auto in = sine(330.0, 48000.0, 24000);
    GrainCloud a, b, c;
    a.prepare(48000.0, 5);
    b.prepare(48000.0, 5);
    c.prepare(48000.0, 6);
    a.setParams(params());
    b.setParams(params());
    c.setParams(params());
    const auto sa = run(a, in), sb = run(b, in), sc = run(c, in);
    CHECK(sa.l == sb.l);
    CHECK(sa.r == sb.r);
    CHECK(sa.l != sc.l);
}

TEST_CASE("GrainCloud rendering is independent of block size", "[grain]")
{
    const auto in = sine(330.0, 48000.0, 20000);
    GrainCloud a, b;
    a.prepare(48000.0, 5);
    b.prepare(48000.0, 5);
    a.setParams(params(50, 60, 3.0));
    b.setParams(params(50, 60, 3.0));
    const auto sa = run(a, in, 20000), sb = run(b, in, 1);
    CHECK(sa.l == sb.l);
    CHECK(sa.r == sb.r);
}

TEST_CASE("GrainCloud stays bounded and finite for extreme parameters", "[grain]")
{
    GrainCloud g;
    g.prepare(44100.0, 9);
    std::vector<float> in(44100);
    for (std::size_t i = 0; i < in.size(); ++i) in[i] = (i % 2 == 0) ? 1.0f : -1.0f;
    for (double dens : {-5.0, 1.0, 100.0, 1e6}) {
        for (double size : {-1.0, 1.0, 50.0, 5000.0, 1e6}) {
            g.setParams(params(dens, size, 60.0, 4.0));
            const auto s = run(g, in, 500);
            REQUIRE(testutil::allFinite(s.l));
            REQUIRE(testutil::allFinite(s.r));
            REQUIRE(testutil::peak(s.l) < 8.0f);
        }
    }
}

TEST_CASE("GrainCloud makes a stereo field", "[grain]")
{
    GrainCloud g;
    g.prepare(48000.0, 2);
    g.setParams(params(60, 60, 0.0));
    const auto s = run(g, sine(220.0, 48000.0, 48000));
    double diff = 0.0;
    for (std::size_t i = 0; i < s.l.size(); ++i) diff += std::fabs(s.l[i] - s.r[i]);
    CHECK(diff > 1.0);
}
