#include <cartographer/AsteroidBelt.h>

#include <cartographer/Dsp.h>

#include <algorithm>

namespace cartographer {

BeltFrame asteroidBelt(double level, double centreLog2) noexcept
{
    const double l = sanitize(level, 0.0, 1.0, 0.0);
    BeltFrame f;
    if (l == 0.0) return f;
    f.densityAdd = kBeltMaxDensity * l;
    f.levelAdd = kBeltMaxLevel * l;
    f.centreLog2 = sanitize(centreLog2, -kBeltMaxCentreLog2, kBeltMaxCentreLog2, 0.0);
    return f;
}

void applyBelt(const BeltFrame& frame, GrainParams& params) noexcept
{
    if (!(frame.densityAdd > 0.0)) return;
    const double total = static_cast<double>(params.density) + frame.densityAdd;
    params.density = static_cast<float>(total);
    // Raised by the offset up to 1, never pulled down when it is already above.
    const double level = static_cast<double>(params.level);
    params.level = static_cast<float>(std::max(level, std::min(level + frame.levelAdd, 1.0)));
    params.pitchCentreLog2 = static_cast<float>(sanitize(frame.centreLog2, -kBeltMaxCentreLog2, kBeltMaxCentreLog2, 0.0));
    params.pitchCentreShare = static_cast<float>(sanitize(frame.densityAdd / total, 0.0, 1.0, 0.0));
}

} // namespace cartographer
