#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cartographer/AlignmentDetector.h>

#include "TestUtils.h"

#include <array>

using namespace cartographer;
using testutil::kPi;
using testutil::kTwoPi;

namespace {
constexpr int N = 6;
using Angles = std::array<double, N>;
using Flags = std::array<bool, N>;
Flags all(bool v = true)
{
    Flags f;
    f.fill(v);
    return f;
}
// Spread-out angles with no alignment at all.
Angles spread()
{
    return {0.0, 1.0, 2.1, 3.1, 4.2, 5.2};
}
Angles conj()
{
    return {0.0, 0.05, 0.1, 1.7, 4.4, 5.2};
}
} // namespace

TEST_CASE("findAlignment detects a conjunction of three", "[alignment]")
{
    const auto a = conj();
    const auto f = all();
    const auto e = findAlignment(a.data(), f.data(), N, 0.1);
    CHECK(e.type == AlignmentType::Conjunction);
    CHECK(e.count == 3);
}

TEST_CASE("findAlignment needs three planets", "[alignment]")
{
    Angles a = {0.0, 0.05, 1.2, 2.5, 4.4, 5.6};
    const auto f = all();
    CHECK(findAlignment(a.data(), f.data(), N, 0.1).type == AlignmentType::None);
    const auto s = spread();
    CHECK(findAlignment(s.data(), f.data(), N, 0.1).type == AlignmentType::None);
}

TEST_CASE("findAlignment tolerance edge: span <= 2 * tolerance", "[alignment]")
{
    Angles a = {0.0, 0.1, 0.2, 1.7, 4.4, 5.2};
    const auto f = all();
    CHECK(findAlignment(a.data(), f.data(), N, 0.11).type == AlignmentType::Conjunction);
    CHECK(findAlignment(a.data(), f.data(), N, 0.09).type == AlignmentType::None);
}

TEST_CASE("findAlignment handles wraparound at 2 pi", "[alignment]")
{
    Angles a = {kTwoPi - 0.08, 0.02, 0.07, 1.7, 4.4, 5.2};
    const auto f = all();
    const auto e = findAlignment(a.data(), f.data(), N, 0.1);
    CHECK(e.type == AlignmentType::Conjunction);
    CHECK(e.count == 3);
    // Negative and >2pi inputs are normalised.
    Angles b = {-0.08, kTwoPi + 0.02, 0.07 - 4 * kTwoPi, 1.7, 4.4, 5.2};
    CHECK(findAlignment(b.data(), f.data(), N, 0.1).type == AlignmentType::Conjunction);
}

TEST_CASE("findAlignment detects an opposition (line through the star)", "[alignment]")
{
    Angles a = {0.0, 0.03, kPi + 0.02, 1.5, 4.9, 5.7};
    const auto f = all();
    const auto e = findAlignment(a.data(), f.data(), N, 0.1);
    CHECK(e.type == AlignmentType::Opposition);
    CHECK(e.count == 3);
}

TEST_CASE("findAlignment ignores disabled planets", "[alignment]")
{
    const auto a = conj();
    auto f = all();
    f[2] = false;
    CHECK(findAlignment(a.data(), f.data(), N, 0.1).type == AlignmentType::None);
}

TEST_CASE("Detector fires once per alignment (hysteresis)", "[alignment]")
{
    AlignmentDetector d;
    const auto f = all();
    const auto s = spread();
    const auto c = conj();
    AlignmentEvent e;
    CHECK_FALSE(d.update(s.data(), f.data(), N, 0.1, 0.1, e));
    CHECK(d.update(c.data(), f.data(), N, 0.1, 0.1, e));
    CHECK(e.type == AlignmentType::Conjunction);
    CHECK(d.active());
    int more = 0;
    for (int i = 0; i < 500; ++i) more += d.update(c.data(), f.data(), N, 0.1, 0.1, e) ? 1 : 0;
    CHECK(more == 0);
}

TEST_CASE("Detector hysteresis keeps the state through slightly looser spread", "[alignment]")
{
    AlignmentDetector d(5.0);
    const auto f = all();
    const auto c = conj();
    AlignmentEvent e;
    REQUIRE(d.update(c.data(), f.data(), N, 0.1, 0.1, e));
    // Span 0.28 > 2*0.1 but <= 2*0.1*1.6: still active, no new event.
    Angles loose = {0.0, 0.14, 0.28, 1.7, 4.4, 5.2};
    CHECK_FALSE(d.update(loose.data(), f.data(), N, 0.1, 0.1, e));
    CHECK(d.active());
    // Back inside: still no new event because it never released.
    for (int i = 0; i < 100; ++i) CHECK_FALSE(d.update(c.data(), f.data(), N, 0.1, 100.0, e));
    // A clear break releases it.
    const auto s = spread();
    d.update(s.data(), f.data(), N, 0.1, 0.1, e);
    CHECK_FALSE(d.active());
}

TEST_CASE("Detector cooldown suppresses rapid repeats", "[alignment]")
{
    AlignmentDetector d(20.0);
    const auto f = all();
    const auto c = conj();
    const auto s = spread();
    AlignmentEvent e;
    REQUIRE(d.update(c.data(), f.data(), N, 0.1, 0.1, e));
    CHECK(d.cooldownRemaining() > 19.0);
    d.update(s.data(), f.data(), N, 0.1, 1.0, e);
    CHECK_FALSE(d.update(c.data(), f.data(), N, 0.1, 1.0, e)); // 2 s after the event
    d.update(s.data(), f.data(), N, 0.1, 30.0, e);
    CHECK(d.cooldownRemaining() == 0.0);
    CHECK(d.update(c.data(), f.data(), N, 0.1, 0.1, e));
}

TEST_CASE("force() emits one forced event regardless of cooldown", "[alignment]")
{
    AlignmentDetector d(20.0);
    const auto f = all();
    const auto s = spread();
    AlignmentEvent e;
    d.force();
    REQUIRE(d.update(s.data(), f.data(), N, 0.1, 0.01, e));
    CHECK(e.forced);
    CHECK(e.type == AlignmentType::Conjunction);
    CHECK_FALSE(d.update(s.data(), f.data(), N, 0.1, 0.01, e));
    d.force();
    CHECK(d.update(s.data(), f.data(), N, 0.1, 0.01, e)); // even inside the cooldown
}

TEST_CASE("Random wandering planets align rarely", "[alignment]")
{
    // Planets at 6 different mean motions over one hour: events must be rare (cooldown + hysteresis).
    AlignmentDetector d(20.0);
    const auto f = all();
    int events = 0;
    AlignmentEvent e;
    const double rates[N] = {1.0 / 20, 1.0 / 31, 1.0 / 47, 1.0 / 71, 1.0 / 103, 1.0 / 151};
    for (double t = 0.0; t < 3600.0; t += 0.1) {
        Angles a;
        for (int i = 0; i < N; ++i) a[static_cast<std::size_t>(i)] = kTwoPi * rates[i] * t + i;
        events += d.update(a.data(), f.data(), N, 0.2, 0.1, e) ? 1 : 0;
    }
    CHECK(events <= 3600 / 20); // never faster than the cooldown allows
}
