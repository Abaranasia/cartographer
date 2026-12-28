#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cartographer/GrainCloud.h>

#include "TestUtils.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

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

// ---------------------------------------------------------------------------------------------------------------------
// Asteroid belt: pitch centre, share, taps
// ---------------------------------------------------------------------------------------------------------------------
namespace {
GrainParams beltParams(double centre, double share, double density = 30.0, double sizeMs = 80.0, double scatter = 0.0)
{
    auto p = params(density, sizeMs, scatter);
    p.pitchCentreLog2 = static_cast<float>(centre);
    p.pitchCentreShare = static_cast<float>(share);
    return p;
}

// Energy around `hz`: grains start at random phases, so a single bin is noisy; sum +-24 Hz in 4 Hz steps.
double bandEnergy(const std::vector<float>& v, double hz)
{
    double e = 0.0;
    for (int k = -6; k <= 6; ++k) {
        const double m = binMagnitude(v, 48000.0, hz + 4.0 * k, 24000);
        e += m * m;
    }
    return std::sqrt(e);
}

Stereo runBelt(const GrainParams& p, const std::vector<float>& in, std::uint64_t seed = 5, std::vector<int>* active = nullptr)
{
    GrainCloud g;
    g.prepare(48000.0, seed);
    g.setParams(p);
    Stereo s;
    s.l.assign(in.size(), 0.0f);
    s.r.assign(in.size(), 0.0f);
    for (std::size_t done = 0; done < in.size(); done += 64) {
        const int m = static_cast<int>(std::min<std::size_t>(64, in.size() - done));
        g.process(in.data() + done, s.l.data() + done, s.r.data() + done, m);
        if (active != nullptr) active->push_back(g.activeGrains());
    }
    return s;
}
} // namespace

TEST_CASE("Belt grains: share 0 equals the default parameters bit for bit, whatever the centre", "[grain][belt]")
{
    const auto in = sine(330.0, 48000.0, 48000);
    const auto ref = runBelt(params(40, 80, 5.0), in);
    REQUIRE(testutil::rms(ref.l) > 0.001);
    for (const double centre : {2.5, -1.3, 0.7}) {
        INFO("centre " << centre);
        const auto s = runBelt(beltParams(centre, 0.0, 40, 80, 5.0), in);
        CHECK(s.l == ref.l);
        CHECK(s.r == ref.r);
    }
}

TEST_CASE("Belt grains: with centre 0 and no scatter, share 1 equals share 0 (the belt draw never disturbs the main stream)", "[grain][belt]")
{
    const auto in = sine(330.0, 48000.0, 48000);
    const auto off = runBelt(beltParams(0.0, 0.0, 40, 80, 0.0), in);
    REQUIRE(testutil::rms(off.l) > 0.001);
    for (const double share : {0.3, 1.0}) {
        const auto on = runBelt(beltParams(0.0, share, 40, 80, 0.0), in);
        CHECK(on.l == off.l);
        CHECK(on.r == off.r);
    }
}

TEST_CASE("Belt grains: the active-grain sequence ignores the pitch centre, also with a full pool", "[grain][belt]")
{
    const auto in = sine(330.0, 48000.0, 48000);
    // Normal load, then a density and size that force the 48-grain pool full and spawns to be rejected.
    for (const auto& load : {std::pair<double, double>{40.0, 80.0}, std::pair<double, double>{200.0, 500.0}}) {
        std::vector<int> a, b, c;
        runBelt(beltParams(0.0, 1.0, load.first, load.second, 3.0), in, 5, &a);
        runBelt(beltParams(1.7, 1.0, load.first, load.second, 3.0), in, 5, &b);
        runBelt(beltParams(-2.0, 0.5, load.first, load.second, 3.0), in, 5, &c);
        INFO("density " << load.first);
        CHECK(a == b);
        CHECK(a == c);
        CHECK(*std::max_element(a.begin(), a.end()) > 0);
    }
    std::vector<int> full;
    runBelt(beltParams(1.0, 1.0, 200.0, 500.0, 3.0), in, 5, &full);
    CHECK(*std::max_element(full.begin(), full.end()) == kMaxGrains);
}

TEST_CASE("Belt grains: the share and centre move a sine by octaves", "[grain][belt]")
{
    const auto in = sine(440.0, 48000.0, 96000);
    auto mags = [&](double centre, double share) {
        const auto s = runBelt(beltParams(centre, share, 40, 100, 0.0), in, 3);
        return std::array<double, 3>{bandEnergy(s.l, 220.0), bandEnergy(s.l, 440.0), bandEnergy(s.l, 880.0)};
    };
    const auto up = mags(1.0, 1.0);
    CHECK(up[2] > 8.0 * up[1]);
    CHECK(up[2] > 8.0 * up[0]);
    const auto down = mags(-1.0, 1.0);
    CHECK(down[0] > 8.0 * down[1]);
    CHECK(down[0] > 8.0 * down[2]);
    const auto off = mags(1.0, 0.0);
    CHECK(off[1] > 8.0 * off[2]);
    const auto half = mags(1.0, 0.5);
    CHECK(half[1] > 0.25 * off[1]); // the non-belt grains keep 440 Hz
    CHECK(half[2] > 0.25 * up[2]);  // the belt grains reach 880 Hz
}

TEST_CASE("Belt grains average taps to reduce aliasing and never use more than 6", "[grain][belt]")
{
    // A 9 kHz sine read at 4x (+2 octaves) aliases to 12 kHz when read with a single tap.
    const auto in = sine(9000.0, 48000.0, 96000);
    GrainCloud ref, belt;
    ref.prepare(48000.0, 3);
    belt.prepare(48000.0, 3);
    ref.setParams(beltParams(0.0, 0.0, 40, 100, 0.0));
    belt.setParams(beltParams(2.0, 1.0, 40, 100, 0.0));
    const auto sr = run(ref, in), sb = run(belt, in);
    const double level = binMagnitude(sr.l, 48000.0, 9000.0, 24000); // unfiltered single-tap level of the source
    const double alias = binMagnitude(sb.l, 48000.0, 12000.0, 24000);
    REQUIRE(level > 1e-4);
    CHECK(alias < 0.6 * level);
    CHECK(belt.maxTapsSpawned() == 4);
    CHECK(ref.maxTapsSpawned() == 1);

    GrainCloud fast;
    fast.prepare(48000.0, 4);
    fast.setParams(beltParams(2.5, 1.0, 40, 100, 24.0)); // the transposition cap holds scatter included
    run(fast, in);
    CHECK(fast.maxTapsSpawned() <= 6);
    CHECK(fast.maxTapsSpawned() >= 5);
}

TEST_CASE("Belt grains: long fast grains at the cap never cross the write head", "[grain][belt]")
{
    GrainCloud g;
    g.prepare(48000.0, 11);
    std::vector<float> in(48000 * 6);
    for (std::size_t i = 0; i < in.size(); ++i) in[i] = static_cast<float>(0.5 * std::sin(0.05 * static_cast<double>(i)));
    for (const double size : {220.0, 500.0}) {
        g.setParams(beltParams(2.5, 1.0, 30, size, 24.0));
        const auto s = run(g, in);
        INFO("size " << size);
        CHECK(testutil::allFinite(s.l));
        CHECK(testutil::allFinite(s.r));
        CHECK(testutil::rms(s.l) > 0.001);
        CHECK(g.readMarginSamples() >= 0.0);
    }
}
