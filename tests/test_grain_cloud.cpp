#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cartographer/AsteroidBelt.h>
#include <cartographer/GrainCloud.h>
#include <cartographer/Kepler.h>
#include <cartographer/Scales.h>

#include "TestUtils.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <set>
#include <tuple>
#include <utility>
#include <vector>

using namespace cartographer;
using Catch::Approx;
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
// Belt grains: own size, radius, pitch from the planet mapping, Kepler motion and pan
// ---------------------------------------------------------------------------------------------------------------------
namespace {
constexpr double kSr = 48000.0;

struct BeltSetup {
    double share = 1.0, radius = 0.3, width = 0.0, sizeMs = 200.0, snap = 0.0;
    double density = 30.0, solarMs = 80.0, scatter = 0.0;
    int mode = 0;
};

GrainParams beltParams(const BeltSetup& b)
{
    auto p = params(b.density, b.solarMs, b.scatter);
    p.belt.share = static_cast<float>(b.share);
    p.belt.radius = static_cast<float>(b.radius);
    p.belt.width = static_cast<float>(b.width);
    p.belt.sizeMs = static_cast<float>(b.sizeMs);
    p.belt.snap = static_cast<float>(b.snap);
    ModeCrossfader xf;
    xf.reset(b.mode);
    fillBeltTable(xf, p.belt);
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

// Runs one sample at a time and records every successful spawn.
std::vector<GrainSpawn> spawnsOf(const GrainParams& p, double seconds, std::uint64_t seed = 5, std::vector<int>* active = nullptr,
                                 std::int64_t* attempts = nullptr, double sr = kSr)
{
    GrainCloud g;
    g.prepare(sr, seed);
    g.setParams(p);
    std::vector<GrainSpawn> out;
    const float x = 0.0f;
    float l = 0.0f, r = 0.0f;
    std::int64_t last = -1;
    for (int i = 0; i < static_cast<int>(seconds * sr); ++i) {
        g.process(&x, &l, &r, 1);
        if (g.lastSpawn().attempt != last) {
            last = g.lastSpawn().attempt;
            out.push_back(g.lastSpawn());
        }
        if (active != nullptr) active->push_back(g.activeGrains());
    }
    if (attempts != nullptr) *attempts = g.spawnAttempts();
    return out;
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

// A cloud primed with 5 s of constant input and exactly one live belt grain (low density, so it stays alone).
struct OneRock {
    GrainCloud g;
    explicit OneRock(const BeltSetup& b, std::uint64_t seed = 7)
    {
        g.prepare(kSr, seed);
        auto p = beltParams(b);
        p.density = 0.0f;
        g.setParams(p);
        const std::vector<float> dc(240000, 0.5f); // 5 s: a 600 ms grain at the cap reads up to 4.2 s back
        std::vector<float> l(dc.size()), r(dc.size());
        g.process(dc.data(), l.data(), r.data(), static_cast<int>(dc.size()));
        p.density = 1.0f;
        g.setParams(p);
        for (int guard = 0; g.activeGrains() == 0 && guard < 10 * 48000; ++guard) step();
    }
    // One sample of constant input; returns the pan implied by the gain ratio of the single live grain.
    double step()
    {
        const float x = 0.5f;
        float l = 0.0f, r = 0.0f;
        g.process(&x, &l, &r, 1);
        return (l > 0.0f && r > 0.0f) ? std::atan2(static_cast<double>(r), static_cast<double>(l)) * 4.0 / kPi - 1.0 : 99.0;
    }
    BeltSlot slot() const
    {
        BeltSlot all[kMaxGrains];
        g.snapshot(all);
        for (const auto& s : all)
            if (s.live) return s;
        return BeltSlot{};
    }
};
} // namespace

TEST_CASE("Belt grains: share 0 equals the default parameters bit for bit, whatever the belt fields", "[grain][belt]")
{
    const auto in = sine(330.0, 48000.0, 48000);
    const auto ref = runBelt(params(40, 80, 5.0), in);
    REQUIRE(testutil::rms(ref.l) > 0.001);
    for (const double radius : {0.1, 0.3, 0.55}) {
        auto p = beltParams({0.0, radius, 0.2, 600.0, 1.0, 40, 80, 5.0});
        INFO("radius " << radius);
        const auto s = runBelt(p, in);
        CHECK(s.l == ref.l);
        CHECK(s.r == ref.r);
    }
}

TEST_CASE("Belt grains: random draws per spawn attempt are 3 on the main stream and 2 on the belt stream, also on a full pool", "[grain][belt]")
{
    // Reference streams, drawn the way the cloud is documented to draw them.
    for (const auto& load : {std::pair<double, double>{30.0, 80.0}, std::pair<double, double>{200.0, 500.0}}) {
        BeltSetup b;
        b.density = load.first;
        b.solarMs = load.second;
        b.sizeMs = 600.0;
        b.width = 0.1;
        std::int64_t attempts = 0;
        const auto sp = spawnsOf(beltParams(b), 4.0, 5, nullptr, &attempts);
        Rng main(Rng::mixSeed(5, 0x6A41ULL)), belt(Rng::mixSeed(5, 0xA57EULL));
        std::vector<double> u, angle;
        for (std::int64_t a = 0; a < attempts; ++a) {
            main.nextDouble(); // the inter-arrival draw of scheduleNext()
            u.push_back(main.nextRange(-1.0, 1.0));
            main.nextRange(-0.8, 0.8);
            main.nextRange(0.0, 0.8);
            belt.nextDouble(); // selection
            angle.push_back(belt.nextDouble());
        }
        REQUIRE(sp.size() > 20);
        INFO("density " << load.first);
        for (const auto& s : sp) {
            CHECK(s.u == u[static_cast<std::size_t>(s.attempt)]);
            CHECK(s.angleTurns == angle[static_cast<std::size_t>(s.attempt)]);
        }
        if (load.first > 100.0) CHECK(static_cast<std::int64_t>(sp.size()) < attempts); // the pool really filled
    }
}

TEST_CASE("Belt grains: the spawn timing ignores radius, width and snap, also with a full pool", "[grain][belt]")
{
    for (const auto& load : {std::pair<double, double>{40.0, 80.0}, std::pair<double, double>{200.0, 500.0}}) {
        std::vector<int> a, b, c;
        BeltSetup base;
        base.density = load.first;
        base.solarMs = load.second;
        base.scatter = 3.0;
        auto other = base;
        other.radius = 0.12;
        other.width = 0.2;
        other.snap = 1.0;
        auto third = base;
        third.radius = 0.5;
        third.width = 0.05;
        third.snap = 0.5;
        spawnsOf(beltParams(base), 1.0, 5, &a);
        spawnsOf(beltParams(other), 1.0, 5, &b);
        spawnsOf(beltParams(third), 1.0, 5, &c);
        INFO("density " << load.first);
        CHECK((a == b));
        CHECK((a == c));
        CHECK(*std::max_element(a.begin(), a.end()) > 0);
    }
    std::vector<int> full;
    BeltSetup b;
    b.density = 200.0;
    b.solarMs = 500.0;
    spawnsOf(beltParams(b), 1.0, 5, &full);
    CHECK(*std::max_element(full.begin(), full.end()) == kMaxGrains);
}

TEST_CASE("Belt grains: the length is the belt size and ignores Solar; Solar grains ignore the belt size", "[grain][belt]")
{
    for (const double size : {40.0, 80.0, 600.0}) {
        BeltSetup b;
        b.sizeMs = size;
        b.density = 8.0;
        const auto calm = spawnsOf(beltParams(b), 6.0);
        b.scatter = 24.0;
        b.solarMs = 400.0;
        const auto wild = spawnsOf(beltParams(b), 6.0);
        REQUIRE(calm.size() > 10);
        REQUIRE(calm.size() == wild.size());
        for (std::size_t i = 0; i < calm.size(); ++i) {
            INFO("size " << size << " spawn " << i);
            CHECK(calm[i].len == static_cast<int>(size * 0.001 * kSr));
            CHECK(wild[i].len == calm[i].len);
            CHECK(wild[i].log2 == calm[i].log2); // the belt pitch is set by the ring only
        }
    }
    // Half the grains are Solar grains: their length and pitch do not move when only the belt size changes.
    auto solarOnly = [](double beltMs) {
        BeltSetup b;
        b.share = 0.5;
        b.sizeMs = beltMs;
        b.density = 8.0;
        b.scatter = 6.0;
        std::vector<std::tuple<std::int64_t, int, double>> v;
        for (const auto& s : spawnsOf(beltParams(b), 6.0))
            if (!s.belt) v.emplace_back(s.attempt, s.len, s.log2);
        return v;
    };
    const auto s40 = solarOnly(40.0), s600 = solarOnly(600.0);
    REQUIRE(s40.size() > 5);
    CHECK(s40 == s600);
    CHECK(std::get<1>(s40.front()) == static_cast<int>(80.0 * 0.001 * kSr));
}

TEST_CASE("Belt grains: reset() equals a fresh cloud", "[grain][belt]")
{
    const auto in = sine(330.0, 48000.0, 24000);
    const auto p = beltParams({1.0, 0.2, 0.1, 100.0, 1.0, 40, 80, 3.0});
    GrainCloud a, b;
    a.prepare(48000.0, 5);
    b.prepare(48000.0, 5);
    a.setParams(p);
    b.setParams(p);
    const auto first = run(a, in);
    a.reset();
    a.reseed(5);
    const auto again = run(a, in);
    CHECK(testutil::rms(first.l) > 0.001);
    CHECK(again.l == first.l);
    CHECK(again.r == first.r);
    CHECK(run(b, in).l == first.l);
}

TEST_CASE("Belt grains: Snap 0 plays the planet mapping at the grain's own radius", "[grain][belt]")
{
    BeltSetup b;
    b.width = 0.1; // radii in [0.2, 0.4]
    const auto sp = spawnsOf(beltParams(b), 10.0);
    REQUIRE(sp.size() > 100);
    double lo = 1.0, hi = 0.0;
    for (const auto& s : sp) {
        CHECK(s.radius >= 0.2 - 1e-6);
        CHECK(s.radius <= 0.4 + 1e-6);
        CHECK(s.radius == Approx(0.3 + 0.1 * s.u)); // radius = R + u*w
        CHECK(s.log2 == Approx(orbitToLog2Ratio(s.radius)).margin(1e-12));
        CHECK(s.inc == Approx(std::exp2(s.log2)));
        lo = std::min(lo, s.radius);
        hi = std::max(hi, s.radius);
    }
    CHECK(hi - lo > 0.15); // the spread is really used
}

TEST_CASE("Belt grains: Snap 1 is a scale step plus a detune of at most 0.5 semitones", "[grain][belt]")
{
    for (const int mode : {0, 3}) {
        ModeCrossfader xf;
        xf.reset(mode);
        std::vector<double> steps; // every pitch the scale can produce
        for (double x = -4.0; x <= 4.0; x += 0.0005) steps.push_back(xf.map(x, 1.0));
        auto toStep = [&](double log2) {
            double best = 1e9;
            for (const double st : steps) best = std::min(best, std::fabs(log2 - st));
            return best * 12.0;
        };
        BeltSetup w;
        w.width = 0.2;
        w.snap = 1.0;
        w.mode = mode;
        const auto wide = spawnsOf(beltParams(w), 8.0);
        REQUIRE(wide.size() > 100);
        double worst = 0.0;
        for (const auto& s : wide) worst = std::max(worst, toStep(s.log2));
        CHECK(worst <= 0.5 + 1e-6);
        CHECK(worst > 0.05); // the detune is applied
    }
    // The default Width at Snap 1 still shimmers: distinct pitches, all within 0.5 semitones of one step.
    BeltSetup d;
    d.width = 0.006;
    d.snap = 1.0;
    std::set<double> distinct;
    for (const auto& s : spawnsOf(beltParams(d), 10.0)) {
        CHECK(std::fabs(s.log2) <= 0.5 / 12.0 + 1e-9); // radius 0.3 plays the root
        distinct.insert(s.log2);
    }
    CHECK(distinct.size() > 50);
}

TEST_CASE("Belt grains: Width 0 is the exact planet mapping at the ring radius with no detune", "[grain][belt]")
{
    for (const double snap : {0.0, 1.0}) {
        for (const double radius : {0.2, 0.45}) {
            BeltSetup b;
            b.radius = radius;
            b.snap = snap;
            ModeCrossfader xf;
            xf.reset(0);
            const auto sp = spawnsOf(beltParams(b), 3.0);
            REQUIRE(sp.size() > 20);
            for (const auto& s : sp) {
                INFO("snap " << snap << " radius " << radius);
                CHECK(s.radius == Approx(radius).margin(1e-6));
                CHECK(s.log2 == Approx(xf.map(orbitToLog2Ratio(static_cast<double>(static_cast<float>(radius))), snap)).margin(1e-12));
            }
        }
    }
}

TEST_CASE("Belt grains: the +2.5 octave cap holds at the narrowest radius and widest Width, in every mode", "[grain][belt]")
{
    for (int mode = 0; mode < kNumModes; ++mode) {
        for (const double snap : {0.0, 1.0}) {
            BeltSetup b;
            b.radius = 0.1;
            b.width = 0.2;
            b.snap = snap;
            b.mode = mode;
            b.scatter = 24.0;
            double top = -9.0;
            for (const auto& s : spawnsOf(beltParams(b), 4.0)) {
                CHECK(s.log2 <= 2.5);
                top = std::max(top, s.log2);
            }
            INFO("mode " << mode << " snap " << snap);
            CHECK(top > 2.0); // the grains really sit near the cap
        }
    }
}

TEST_CASE("Belt grains: the buffer holds at least 4.25 s at any sample rate", "[grain][belt]")
{
    for (const auto& c : {std::pair<double, std::size_t>{44100.0, 262144}, std::pair<double, std::size_t>{48000.0, 262144},
                          std::pair<double, std::size_t>{96000.0, 524288}}) {
        GrainCloud g;
        g.prepare(c.first, 1);
        CHECK(g.bufferSamples() == c.second);
        CHECK(static_cast<double>(g.bufferSamples()) >= 4.25 * c.first);
    }
}

TEST_CASE("Belt grains: 600 ms at the cap fits the buffer without flattening the pitch; 40 ms reaches the full pitch", "[grain][belt]")
{
    for (const double sr : {48000.0, 96000.0}) {
        for (const double size : {600.0, 40.0}) {
            BeltSetup b;
            b.radius = 0.1;
            b.width = 0.2;
            b.sizeMs = size;
            GrainCloud g;
            g.prepare(sr, 11);
            g.setParams(beltParams(b));
            std::vector<float> in(static_cast<std::size_t>(sr * 6.0));
            for (std::size_t i = 0; i < in.size(); ++i) in[i] = static_cast<float>(0.5 * std::sin(0.05 * static_cast<double>(i)));
            const auto s = run(g, in);
            INFO("sr " << sr << " size " << size);
            CHECK(testutil::allFinite(s.l));
            CHECK(testutil::allFinite(s.r));
            CHECK(testutil::rms(s.l) > 0.001);
            CHECK(g.readMarginSamples() >= 0.0);
            const auto sp = spawnsOf(beltParams(b), 4.0, 11, nullptr, nullptr, sr);
            double top = 0.0;
            for (const auto& sp1 : sp) {
                CHECK(sp1.inc == Approx(std::exp2(sp1.log2)).epsilon(1e-12)); // nothing was clamped
                top = std::max(top, sp1.log2);
            }
            CHECK(top > 2.3);
        }
    }
}

TEST_CASE("Belt grains: the share and the ring radius move a sine by octaves", "[grain][belt]")
{
    const auto in = sine(440.0, 48000.0, 96000);
    auto mags = [&](double radius, double share, double hz) {
        BeltSetup b;
        b.share = share;
        b.radius = radius;
        b.density = 40;
        b.sizeMs = 100.0;
        const auto s = runBelt(beltParams(b), in, 3);
        return std::array<double, 2>{bandEnergy(s.l, 440.0), bandEnergy(s.l, hz)};
    };
    const double up = 440.0 * std::exp2(orbitToLog2Ratio(0.2));   // about 810 Hz
    const double down = 440.0 * std::exp2(orbitToLog2Ratio(0.45)); // about 240 Hz
    const auto a = mags(0.2, 1.0, up);
    CHECK(a[1] > 8.0 * a[0]);
    const auto d = mags(0.45, 1.0, down);
    CHECK(d[1] > 8.0 * d[0]);
    const auto off = mags(0.2, 0.0, up);
    CHECK(off[0] > 8.0 * off[1]);
    const auto half = mags(0.2, 0.5, up);
    CHECK(half[0] > 0.25 * off[0]); // the non-belt grains keep 440 Hz
    CHECK(half[1] > 0.25 * a[1]);   // the belt grains reach the ring pitch
}

TEST_CASE("Belt grains average taps to reduce aliasing and never use more than 6", "[grain][belt]")
{
    // A 9 kHz sine read at about 4x (radius 0.12, +1.98 octaves) aliases to 12 kHz when read with a single tap.
    const auto in = sine(9000.0, 48000.0, 96000);
    GrainCloud ref, belt;
    ref.prepare(48000.0, 3);
    belt.prepare(48000.0, 3);
    BeltSetup b;
    b.radius = 0.12;
    b.density = 40;
    b.sizeMs = 100.0;
    ref.setParams(beltParams({0.0, 0.3, 0.0, 100.0, 0.0, 40, 100, 0.0}));
    belt.setParams(beltParams(b));
    const auto sr = run(ref, in), sb = run(belt, in);
    const double level = binMagnitude(sr.l, 48000.0, 9000.0, 24000);
    const double alias = binMagnitude(sb.l, 48000.0, 12000.0, 24000);
    REQUIRE(level > 1e-4);
    CHECK(alias < 0.6 * level);
    CHECK(belt.maxTapsSpawned() == 4);
    CHECK(ref.maxTapsSpawned() == 1);

    GrainCloud fast;
    fast.prepare(48000.0, 4);
    b.radius = 0.1;
    b.width = 0.2;
    b.scatter = 24.0;
    fast.setParams(beltParams(b));
    run(fast, in);
    CHECK(fast.maxTapsSpawned() <= 6);
    CHECK(fast.maxTapsSpawned() >= 5);
}

TEST_CASE("Belt grains: the angle advances at the Kepler rate times Time, once per control chunk", "[grain][belt]")
{
    constexpr double kDt = 32.0 / kSr;
    for (const double radius : {0.1, 0.3}) {
        BeltSetup b;
        b.radius = radius;
        OneRock a(b), c(b);
        REQUIRE(a.slot().live);
        const double start = a.slot().angleTurns;
        REQUIRE(c.slot().angleTurns == Approx(start)); // same seed, same start
        a.g.control(kDt);
        c.g.control(2.0 * kDt); // Time doubled
        const auto sa = a.slot(), sc = c.slot();
        INFO("radius " << radius);
        auto turned = [&](float angle) {
            double d = static_cast<double>(angle) - start;
            return d < 0.0 ? d + 1.0 : d;
        };
        const double rate = meanMotionTurnsPerSec(sa.radius);
        CHECK(turned(sa.angleTurns) == Approx(rate * kDt).margin(1e-6));
        CHECK(turned(sc.angleTurns) == Approx(2.0 * turned(sa.angleTurns)).margin(1e-6));
        CHECK(turned(sa.angleTurns) > 0.0);
    }
    BeltSetup in, out;
    in.radius = 0.1;
    out.radius = 0.55;
    OneRock fast(in), slow(out);
    fast.g.control(kDt);
    slow.g.control(kDt);
    CHECK(fast.slot().radius == Approx(0.1f)); // a larger ring turns slower (Kepler)
    CHECK(slow.slot().radius == Approx(0.55f));
    CHECK(meanMotionTurnsPerSec(0.1) > meanMotionTurnsPerSec(0.55));
}

namespace {
// The documented pan of a belt grain: cos(theta) * reach, reach = r0 + (1 - r0) * sqrt(width / 0.2), r0 = r / 0.7.
double expectedBeltPan(double radius, double width, double angleTurns)
{
    const double r0 = radius / 0.7;
    const double s = std::sqrt(std::clamp(width / 0.2, 0.0, 1.0));
    return std::clamp(std::cos(2.0 * kPi * angleTurns) * (r0 + (1.0 - r0) * s), -1.0, 1.0);
}
} // namespace

TEST_CASE("Belt grains: at Width 0 the pan follows the ring x position, r*cos(theta)/0.7, recomputed every chunk", "[grain][belt]")
{
    constexpr double kDt = 32.0 / kSr;
    BeltSetup b;
    b.radius = 0.5;
    b.sizeMs = 600.0;
    OneRock rock(b);
    REQUIRE(rock.slot().live);
    std::set<double> pans;
    for (int chunk = 0; chunk < 40; ++chunk) {
        rock.g.control(40.0 * kDt); // big steps so the angle sweeps
        const auto s = rock.slot();
        REQUIRE(s.live);
        const double expected = std::clamp(static_cast<double>(s.radius) * std::cos(2.0 * kPi * static_cast<double>(s.angleTurns)) / 0.7, -1.0, 1.0);
        INFO("chunk " << chunk);
        CHECK(expectedBeltPan(s.radius, 0.0, s.angleTurns) == Approx(expected).margin(1e-12)); // Width 0 is the old rule
        CHECK(rock.step() == Approx(expected).margin(2e-3));
        pans.insert(std::round(expected * 1000.0));
    }
    CHECK(pans.size() > 10); // the pan moves from chunk to chunk
}

TEST_CASE("Belt grains: the 0.55 ring pans wider than the 0.1 ring", "[grain][belt]")
{
    auto range = [](double radius) {
        BeltSetup b;
        b.radius = radius;
        b.sizeMs = 600.0;
        OneRock rock(b);
        double lo = 9.0, hi = -9.0;
        for (int i = 0; i < 400; ++i) {
            rock.g.control(3.0); // big steps: the ring sweeps whole turns
            const double p = rock.step();
            lo = std::min(lo, p);
            hi = std::max(hi, p);
        }
        return hi - lo;
    };
    const double inner = range(0.1), outer = range(0.55);
    CHECK(inner < 0.35); // +-0.14
    CHECK(outer > 1.0); // up to +-0.79
    CHECK(outer > 3.0 * inner);
}

TEST_CASE("Belt grains: Width widens the stereo reach, reach = r0 + (1 - r0) * sqrt(width / 0.2)", "[grain][belt]")
{
    // Sample values at radius 0.3 (r0 = 0.4286): 0 -> 0.43, 0.006 -> 0.53, 0.04 -> 0.69, 0.2 -> 1.0.
    auto reach = [](double r, double w) { return expectedBeltPan(r, w, 0.0); }; // cos(0) = 1
    CHECK(reach(0.3, 0.0) == Approx(0.4286).margin(1e-3));
    CHECK(reach(0.3, 0.006) == Approx(0.53).margin(0.01));
    CHECK(reach(0.3, 0.04) == Approx(0.69).margin(0.01));
    CHECK(reach(0.3, 0.2) == Approx(1.0).margin(1e-12));

    double prevMean = -1.0;
    for (const double width : {0.0, 0.006, 0.02, 0.04, 0.1, 0.2}) {
        BeltSetup b;
        b.radius = 0.3;
        b.width = width;
        b.sizeMs = 600.0;
        OneRock rock(b);
        REQUIRE(rock.slot().live);
        double sum = 0.0, peak = 0.0;
        int n = 0;
        for (int i = 0; i < 2000; ++i) {
            rock.g.control(3.0); // big steps: the ring sweeps whole turns
            const auto s = rock.slot();
            REQUIRE(s.live);
            const double expected = expectedBeltPan(s.radius, static_cast<double>(static_cast<float>(width)), s.angleTurns);
            const double got = rock.step();
            INFO("width " << width << " step " << i);
            REQUIRE(got == Approx(expected).margin(2e-3));
            sum += std::fabs(got);
            peak = std::max(peak, std::fabs(got));
            ++n;
        }
        const double mean = sum / n;
        INFO("width " << width << " mean |pan| " << mean << " previous " << prevMean);
        CHECK(mean > prevMean); // a wider belt is a wider image (mean |pan| grows with Width)
        prevMean = mean;
        if (width == 0.0) CHECK(peak < 0.5);   // about +-0.43
        if (width == 0.2) CHECK(peak > 0.98);  // full sweep
    }
}

TEST_CASE("Belt grains: at Width 0.2 the pan is cos(theta) whatever the radius", "[grain][belt]")
{
    for (const double radius : {0.1, 0.3, 0.55}) {
        BeltSetup b;
        b.radius = radius;
        b.width = 0.2;
        b.sizeMs = 600.0;
        OneRock rock(b);
        REQUIRE(rock.slot().live);
        for (int i = 0; i < 100; ++i) {
            rock.g.control(3.0);
            const auto s = rock.slot();
            REQUIRE(s.live);
            INFO("radius " << radius << " step " << i);
            CHECK(rock.step() == Approx(std::cos(2.0 * kPi * static_cast<double>(s.angleTurns))).margin(2e-3));
        }
    }
}

TEST_CASE("Belt grains: a NaN or out-of-range Width is sanitised, finite and equal to the clamped value", "[grain][belt]")
{
    constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();
    const auto in = sine(330.0, 48000.0, 48000);
    auto render = [&](double width) {
        BeltSetup b;
        b.width = width;
        return runBelt(beltParams(b), in);
    };
    const auto zero = render(0.0), full = render(0.2);
    REQUIRE(testutil::rms(zero.l) > 0.001);
    CHECK(zero.l != full.l); // Width does change the render
    for (const double w : {kNaN, std::numeric_limits<double>::infinity(), -1.0, -0.0001}) { // non-finite falls back to 0
        const auto s = render(w);
        INFO("width " << w);
        CHECK(testutil::allFinite(s.l));
        CHECK(testutil::allFinite(s.r));
        CHECK(s.l == zero.l);
        CHECK(s.r == zero.r);
    }
    for (const double w : {0.5, 9.0, 1e30}) {
        const auto s = render(w);
        INFO("width " << w);
        CHECK(testutil::allFinite(s.l));
        CHECK(s.l == full.l);
        CHECK(s.r == full.r);
    }
}

TEST_CASE("Belt grains: the overlap estimate counts belt grains at their own length", "[grain][belt]")
{
    // Defaults with Solar idle: density 43 (3 Solar + 40 belt), Solar 220 ms, belt 200 ms -> 8.66 against 9.46.
    BeltSetup b;
    b.density = 43.0;
    b.share = 40.0 / 43.0;
    b.solarMs = 220.0;
    const auto d = spawnsOf(beltParams(b), 4.0);
    REQUIRE(d.size() > 20);
    CHECK(d.front().overlap == Approx(8.66).epsilon(1e-4));
    // A belt size far from Solar's moves the per-grain gain by no more than 6 dB against the all-Solar estimate.
    for (const double size : {80.0, 600.0}) {
        b.sizeMs = size;
        const auto sp = spawnsOf(beltParams(b), 2.0);
        REQUIRE(sp.size() > 5);
        const double db = 10.0 * std::log10(std::max(1.0, 43.0 * 0.22) / std::max(1.0, sp.front().overlap));
        INFO("size " << size << " overlap " << sp.front().overlap);
        CHECK(std::fabs(db) <= 6.0);
    }
    // Share 0 keeps the legacy formula verbatim: density * Solar size.
    b.share = 0.0;
    CHECK(spawnsOf(beltParams(b), 2.0).front().overlap == Approx(43.0 * 0.22).epsilon(1e-6));
}

TEST_CASE("Belt grains: the snapshot's live words equal an exact count from the spawn log, with Solar grains mixed in", "[grain][belt]")
{
    BeltSetup b;
    b.share = 0.5;
    b.density = 40.0;
    b.sizeMs = 120.0;
    b.solarMs = 60.0;
    GrainCloud g;
    g.prepare(kSr, 11);
    g.setParams(beltParams(b));
    const float x = 0.0f;
    float l = 0.0f, r = 0.0f;
    std::vector<std::pair<int, int>> beltSpawns; // (sample index of the spawn, grain length)
    std::int64_t last = -1;
    int checks = 0, maxLive = 0;
    for (int i = 0; i < 2 * 48000; ++i) {
        g.process(&x, &l, &r, 1);
        if (g.lastSpawn().attempt != last) {
            last = g.lastSpawn().attempt;
            if (g.lastSpawn().belt) beltSpawns.emplace_back(i, g.lastSpawn().len);
        }
        if (i % 32 != 31) continue; // the control grid
        int expected = 0;
        for (const auto& [t, len] : beltSpawns)
            if (i - t + 1 < len) ++expected; // a grain spawned at sample t has aged i - t + 1 samples
        BeltSlot all[kMaxGrains];
        g.snapshot(all);
        int live = 0;
        for (const auto& s : all) live += s.live ? 1 : 0;
        REQUIRE(live == expected);
        CHECK(live <= g.activeGrains()); // Solar grains are active but never live words
        maxLive = std::max(maxLive, live);
        ++checks;
    }
    CHECK(checks == 3000);
    CHECK(maxLive >= 2); // the comparison is not vacuous
}
