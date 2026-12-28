#include <cartographer/AsteroidBelt.h>

#include <cartographer/Dsp.h>

#include <algorithm>
#include <cmath>

namespace cartographer {

namespace {
constexpr double kRingMin = 0.1, kRingMax = 0.55; // map limits of the ring radius
constexpr double kAgeSteps = 255.0, kAngleSteps = 4096.0, kRadiusSteps = 2047.0;
} // namespace

BeltFrame asteroidBelt(double level, double count, double sizeMs) noexcept
{
    const double l = sanitize(level, 0.0, 1.0, 0.0);
    BeltFrame f;
    if (l == 0.0) return f;
    const double n = sanitize(count, 1.0, 24.0, 8.0);
    const double ms = sanitize(sizeMs, 40.0, 600.0, 200.0);
    f.densityAdd = std::min(l * n / (ms * 0.001), kBeltMaxDensity);
    f.levelAdd = kBeltMaxLevel * l;
    return f;
}

void applyBelt(const BeltFrame& frame, GrainParams& params) noexcept
{
    if (!(frame.densityAdd > 0.0)) return;
    const double total = static_cast<double>(params.density) + frame.densityAdd;
    params.density = static_cast<float>(std::min(total, kMaxGrainDensity));
    // Raised by the offset up to 1, never pulled down when it is already above.
    const double level = static_cast<double>(params.level);
    params.level = static_cast<float>(std::max(level, std::min(level + frame.levelAdd, 1.0)));
    params.belt.share = static_cast<float>(sanitize(frame.densityAdd / total, 0.0, 1.0, 0.0));
}

void fillBeltTable(const ModeCrossfader& xf, BeltGrains& belt) noexcept
{
    double hi, lo;
    beltEdgesLog2(static_cast<double>(belt.radius), static_cast<double>(belt.width), hi, lo);
    for (std::size_t k = 0; k < belt.snappedLog2.size(); ++k)
        belt.snappedLog2[k] = static_cast<float>(xf.map(hi - (hi - lo) * static_cast<double>(k) / (kBeltTableSize - 1), 1.0));
}

std::uint32_t packBeltSlot(const BeltSlot& s) noexcept
{
    if (!s.live) return 0u;
    const auto age = static_cast<std::uint32_t>(std::lround(sanitize(static_cast<double>(s.age01), 0.0, 1.0, 0.0) * kAgeSteps));
    const double turns = sanitize(static_cast<double>(s.angleTurns), -1e6, 1e6, 0.0);
    const auto angle = static_cast<std::uint32_t>(std::lround((turns - std::floor(turns)) * kAngleSteps)) & 0xFFFu;
    const double r = (sanitize(static_cast<double>(s.radius), kRingMin, kRingMax, kRingMin) - kRingMin) / (kRingMax - kRingMin);
    const auto radius = static_cast<std::uint32_t>(std::lround(r * kRadiusSteps));
    return (1u << 31) | (age << 23) | (angle << 11) | radius;
}

BeltSlot unpackBeltSlot(std::uint32_t w) noexcept
{
    BeltSlot s;
    if ((w >> 31) == 0u) return s;
    s.live = true;
    s.age01 = static_cast<float>(static_cast<double>((w >> 23) & 0xFFu) / kAgeSteps);
    s.angleTurns = static_cast<float>(static_cast<double>((w >> 11) & 0xFFFu) / kAngleSteps);
    s.radius = static_cast<float>(kRingMin + static_cast<double>(w & 0x7FFu) / kRadiusSteps * (kRingMax - kRingMin));
    return s;
}

} // namespace cartographer
