// Golden render hashes: pin the engine output bit for bit so that features that must be neutral when disabled
// (comets at rate 0) are proven to leave the pre-existing output untouched. The hashes were recorded on the engine
// before the comets change, with MSVC Release (/fp:precise). Float results are toolchain-specific, so other
// compilers SKIP instead of comparing.
#include <catch2/catch_test_macros.hpp>

#include <cartographer/Engine.h>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <vector>

using namespace cartographer;

namespace {
constexpr double kSr = 48000.0;
constexpr int kBlock = 256;

// FNV-1a over the raw bits of every float, left then right per sample.
class Fnv1a {
public:
    void add(float f)
    {
        std::uint32_t bits = 0;
        static_assert(sizeof(bits) == sizeof(f), "float must be 32 bit");
        std::memcpy(&bits, &f, sizeof(bits));
        for (int i = 0; i < 4; ++i) {
            h_ ^= (bits >> (8 * i)) & 0xFFu;
            h_ *= 0x100000001B3ULL;
        }
    }
    std::uint64_t value() const { return h_; }

private:
    std::uint64_t h_ = 0xCBF29CE484222325ULL;
};

EngineParams richParams()
{
    EngineParams p;
    const float radii[4] = {0.14f, 0.22f, 0.32f, 0.46f};
    for (int i = 0; i < 4; ++i) {
        auto& pl = p.planets[static_cast<std::size_t>(i)];
        pl.enabled = true;
        pl.radius = radii[i];
        pl.phaseTurns = 0.17f * static_cast<float>(i);
        pl.eccentricity = 0.15f + 0.2f * static_cast<float>(i);
        pl.level = 0.8f;
        pl.moons = i % 3;
    }
    p.solarActivity = 0.6f;
    p.timeScale = 3.0f;
    return p;
}

void renderInto(Engine& e, const EngineParams& p, int n, Fnv1a& h)
{
    std::vector<float> l(kBlock), r(kBlock);
    for (int done = 0; done < n;) {
        const int m = std::min(kBlock, n - done);
        e.render(p, l.data(), r.data(), m);
        for (int i = 0; i < m; ++i) {
            h.add(l[static_cast<std::size_t>(i)]);
            h.add(r[static_cast<std::size_t>(i)]);
        }
        done += m;
    }
}

std::uint64_t hashRichRender()
{
    Engine e;
    e.prepare(kSr);
    Fnv1a h;
    renderInto(e, richParams(), static_cast<int>(10.0 * kSr), h);
    return h.value();
}

// Drone Always On off: silent drone gate, then a key press, a pitch bend and a release, with bells and grains alive.
std::uint64_t hashGateClosedMidiRender()
{
    Engine e;
    e.prepare(kSr);
    auto p = richParams();
    p.droneAlwaysOn = false;
    Fnv1a h;
    renderInto(e, p, static_cast<int>(2.0 * kSr), h);
    e.noteOn(64, 0.8f);
    renderInto(e, p, static_cast<int>(2.0 * kSr), h);
    e.pitchBend(12000);
    renderInto(e, p, static_cast<int>(1.0 * kSr), h);
    e.noteOff(64);
    renderInto(e, p, static_cast<int>(3.0 * kSr), h);
    return h.value();
}

#if defined(_MSC_VER)
constexpr std::uint64_t kRichHash = 0xd0c197ef48d0eb97ULL;
constexpr std::uint64_t kGateClosedHash = 0xebc94e0ca57117fcULL;
#endif
} // namespace

TEST_CASE("Engine golden: rich render is bit-identical to the pre-comets engine", "[engine][golden]")
{
#if defined(_MSC_VER)
    CHECK(hashRichRender() == kRichHash);
#else
    SKIP("golden hashes are recorded for MSVC /fp:precise only");
#endif
}

TEST_CASE("Engine golden: gate-closed MIDI render is bit-identical to the pre-comets engine", "[engine][golden]")
{
#if defined(_MSC_VER)
    CHECK(hashGateClosedMidiRender() == kGateClosedHash);
#else
    SKIP("golden hashes are recorded for MSVC /fp:precise only");
#endif
}
