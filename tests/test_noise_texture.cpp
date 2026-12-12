#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cartographer/NoiseTexture.h>

#include "TestUtils.h"

#include <cmath>

using namespace cartographer;

namespace {
struct Stereo {
    std::vector<float> l, r;
};
Stereo run(NoiseTexture& n, int total, int block = 256)
{
    Stereo s;
    s.l.assign(static_cast<std::size_t>(total), 0.0f);
    s.r.assign(static_cast<std::size_t>(total), 0.0f);
    for (int done = 0; done < total;) {
        const int m = std::min(block, total - done);
        n.process(s.l.data() + done, s.r.data() + done, m);
        done += m;
    }
    return s;
}
NoiseParams params(double level, double color, double intensity)
{
    NoiseParams p;
    p.level = static_cast<float>(level);
    p.color = static_cast<float>(color);
    p.intensity = static_cast<float>(intensity);
    return p;
}
double brightness(const std::vector<float>& v)
{
    double d = 0.0, e = 0.0;
    for (std::size_t i = 1; i < v.size(); ++i) {
        d += std::pow(static_cast<double>(v[i]) - v[i - 1], 2.0);
        e += static_cast<double>(v[i]) * v[i];
    }
    return d / (e + 1e-30);
}
} // namespace

TEST_CASE("NoiseTexture is silent at level 0", "[noise]")
{
    NoiseTexture n;
    n.prepare(48000.0, 1);
    n.setParams(params(0.0, 0.5, 1.0));
    n.snapToParams();
    CHECK(testutil::peak(run(n, 4800).l) == 0.0f);
}

TEST_CASE("NoiseTexture is deterministic per seed", "[noise]")
{
    NoiseTexture a, b, c;
    a.prepare(48000.0, 4);
    b.prepare(48000.0, 4);
    c.prepare(48000.0, 5);
    for (auto* n : {&a, &b, &c}) {
        n->setParams(params(0.5, 0.5, 0.5));
        n->snapToParams();
    }
    const auto sa = run(a, 4800), sb = run(b, 4800, 33), sc = run(c, 4800);
    CHECK(sa.l == sb.l);
    CHECK(sa.l != sc.l);
}

TEST_CASE("NoiseTexture channels are decorrelated and DC free", "[noise]")
{
    NoiseTexture n;
    n.prepare(48000.0, 4);
    n.setParams(params(1.0, 0.6, 0.8));
    n.snapToParams();
    const auto s = run(n, 48000);
    double lr = 0.0, ll = 0.0, rr = 0.0, mean = 0.0;
    for (std::size_t i = 0; i < s.l.size(); ++i) {
        lr += static_cast<double>(s.l[i]) * s.r[i];
        ll += static_cast<double>(s.l[i]) * s.l[i];
        rr += static_cast<double>(s.r[i]) * s.r[i];
        mean += s.l[i];
    }
    CHECK(std::fabs(lr / std::sqrt(ll * rr)) < 0.2);
    CHECK(std::fabs(mean / static_cast<double>(s.l.size())) < 0.02);
    CHECK(testutil::rms(s.l) > 0.001);
}

TEST_CASE("Colour controls brightness and intensity controls loudness", "[noise]")
{
    NoiseTexture dark, bright, quiet, loud;
    for (auto* n : {&dark, &bright, &quiet, &loud}) n->prepare(48000.0, 4);
    dark.setParams(params(1.0, 0.0, 0.5));
    bright.setParams(params(1.0, 1.0, 0.5));
    quiet.setParams(params(1.0, 0.5, 0.0));
    loud.setParams(params(1.0, 0.5, 1.0));
    for (auto* n : {&dark, &bright, &quiet, &loud}) n->snapToParams();
    CHECK(brightness(run(bright, 24000).l) > 3.0 * brightness(run(dark, 24000).l));
    CHECK(testutil::rms(run(loud, 24000).l) > 1.5 * testutil::rms(run(quiet, 24000).l));
}

TEST_CASE("NoiseTexture stays bounded and finite for extreme parameters", "[noise]")
{
    NoiseTexture n;
    n.prepare(96000.0, 2);
    for (double level : {-1.0, 0.0, 1.0, 50.0}) {
        for (double color : {-3.0, 0.0, 1.0, 9.0}) {
            n.setParams(params(level, color, 7.0));
            const auto s = run(n, 2000, 97);
            REQUIRE(testutil::allFinite(s.l));
            REQUIRE(testutil::allFinite(s.r));
            REQUIRE(testutil::peak(s.l) < 8.0f);
        }
    }
}
