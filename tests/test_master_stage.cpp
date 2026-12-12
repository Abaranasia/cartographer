#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cartographer/MasterStage.h>

#include "TestUtils.h"

#include <cmath>
#include <limits>

using namespace cartographer;

namespace {
void processAll(MasterStage& m, std::vector<float>& l, std::vector<float>& r, int block = 256)
{
    for (std::size_t done = 0; done < l.size();) {
        const int n = static_cast<int>(std::min<std::size_t>(static_cast<std::size_t>(block), l.size() - done));
        m.process(l.data() + done, r.data() + done, n);
        done += static_cast<std::size_t>(n);
    }
}
MasterParams params(double mix, double size, double gain)
{
    MasterParams p;
    p.reverbMix = static_cast<float>(mix);
    p.reverbSize = static_cast<float>(size);
    p.masterGain = static_cast<float>(gain);
    return p;
}
} // namespace

TEST_CASE("softLimit is transparent below the knee and bounded above", "[master]")
{
    CHECK(softLimit(0.5f) == 0.5f);
    CHECK(softLimit(-0.79f) == -0.79f);
    float prev = softLimit(0.0f);
    for (float x = 0.0f; x < 50.0f; x += 0.01f) {
        const float y = softLimit(x);
        CHECK(y >= prev);
        CHECK(y <= 1.0f);
        prev = y;
    }
    CHECK(softLimit(1e30f) <= 1.0f);
    CHECK(softLimit(-1e30f) >= -1.0f);
    CHECK(softLimit(std::numeric_limits<float>::quiet_NaN()) == 0.0f);
    CHECK(softLimit(std::numeric_limits<float>::infinity()) == 0.0f);
    CHECK(softLimit(-0.9f) == -softLimit(0.9f));
}

TEST_CASE("MasterStage outputs exact silence for silence", "[master]")
{
    MasterStage m;
    m.prepare(48000.0);
    m.setParams(params(0.5, 0.7, 1.0));
    m.snapToParams();
    std::vector<float> l(5000, 0.0f), r(5000, 0.0f);
    processAll(m, l, r);
    CHECK(testutil::peak(l) == 0.0f);
    CHECK(testutil::peak(r) == 0.0f);
}

TEST_CASE("With reverb off the stage is a gain and a limiter", "[master]")
{
    MasterStage m;
    m.prepare(48000.0);
    m.setParams(params(0.0, 0.5, 0.5));
    m.snapToParams();
    std::vector<float> l(48000), r(48000);
    for (std::size_t i = 0; i < l.size(); ++i) l[i] = r[i] = static_cast<float>(0.4 * std::sin(testutil::kTwoPi * 1000.0 * static_cast<double>(i) / 48000.0));
    const auto ref = l;
    processAll(m, l, r);
    for (std::size_t i = 24000; i < l.size(); ++i) REQUIRE(l[i] == Catch::Approx(0.5f * ref[i]).margin(0.004));
}

TEST_CASE("Reverb produces a decaying, widened tail", "[master]")
{
    MasterStage m;
    m.prepare(48000.0);
    m.setParams(params(1.0, 0.8, 1.0));
    m.snapToParams();
    std::vector<float> l(48000 * 8, 0.0f), r(l.size(), 0.0f);
    l[0] = 0.8f; // left-only impulse
    processAll(m, l, r);
    CHECK(testutil::rms(r, 4800, 24000) > 1e-4); // reaches the right channel
    CHECK(testutil::rms(l, 48000, 96000) > testutil::rms(l, 48000 * 6, 48000 * 7));
    CHECK(testutil::rms(l, 48000 * 6, 48000 * 7) < testutil::rms(l, 4800, 9600));
    CHECK(testutil::allFinite(l));
    CHECK(testutil::allFinite(r));
}

TEST_CASE("Larger reverb size gives a longer tail", "[master]")
{
    auto tail = [](double size) {
        MasterStage m;
        m.prepare(48000.0);
        m.setParams(params(1.0, size, 1.0));
        m.snapToParams();
        std::vector<float> l(48000 * 4, 0.0f), r(l.size(), 0.0f);
        l[0] = r[0] = 0.8f;
        processAll(m, l, r);
        return testutil::rms(l, 48000 * 2, 48000 * 3);
    };
    CHECK(tail(0.9) > 2.0 * tail(0.1));
}

TEST_CASE("Output is always bounded and finite, even for hostile input", "[master]")
{
    for (double sr : {44100.0, 48000.0, 96000.0}) {
        MasterStage m;
        m.prepare(sr);
        m.setParams(params(0.6, 0.9, 4.0));
        std::vector<float> l(4096), r(4096);
        for (std::size_t i = 0; i < l.size(); ++i) {
            l[i] = (i % 3 == 0) ? 10.0f : -10.0f;
            r[i] = 5.0f;
        }
        l[100] = std::numeric_limits<float>::quiet_NaN();
        r[200] = std::numeric_limits<float>::infinity();
        processAll(m, l, r, 333);
        REQUIRE(testutil::allFinite(l));
        REQUIRE(testutil::allFinite(r));
        REQUIRE(testutil::peak(l) <= 1.0f);
        REQUIRE(testutil::peak(r) <= 1.0f);
    }
}

TEST_CASE("DC is removed", "[master]")
{
    MasterStage m;
    m.prepare(48000.0);
    m.setParams(params(0.0, 0.5, 1.0));
    m.snapToParams();
    std::vector<float> l(48000 * 3, 0.3f), r(l.size(), 0.3f);
    processAll(m, l, r);
    CHECK(std::fabs(l.back()) < 0.01f);
}

TEST_CASE("MasterStage rendering is independent of block size", "[master]")
{
    MasterStage a, b;
    a.prepare(48000.0);
    b.prepare(48000.0);
    a.setParams(params(0.5, 0.6, 0.8));
    b.setParams(params(0.5, 0.6, 0.8));
    a.snapToParams();
    b.snapToParams();
    std::vector<float> l1(6000), r1(6000);
    for (std::size_t i = 0; i < l1.size(); ++i) {
        l1[i] = static_cast<float>(0.5 * std::sin(0.05 * static_cast<double>(i)));
        r1[i] = static_cast<float>(0.5 * std::sin(0.031 * static_cast<double>(i)));
    }
    auto l2 = l1, r2 = r1;
    processAll(a, l1, r1, 6000);
    processAll(b, l2, r2, 13);
    CHECK(l1 == l2);
    CHECK(r1 == r2);
}
