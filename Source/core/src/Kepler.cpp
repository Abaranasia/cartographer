#include <cartographer/Kepler.h>

#include <algorithm>
#include <cmath>

namespace cartographer {

namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr double kTwoPi = 2.0 * kPi;
constexpr double kMaxEcc = 0.98;

double clampEcc(double e) noexcept
{
    if (!(e > 0.0)) return 0.0; // also maps NaN to 0
    return std::min(e, kMaxEcc);
}
} // namespace

double orbitalPeriodSec(double a) noexcept
{
    const double r = std::max(a, 1e-3);
    return kReferencePeriodSec * std::pow(r / kReferenceRadius, 1.5);
}

double meanMotionTurnsPerSec(double a) noexcept { return 1.0 / orbitalPeriodSec(a); }

double solveKepler(double meanAnomaly, double e) noexcept
{
    e = clampEcc(e);
    if (!std::isfinite(meanAnomaly)) meanAnomaly = 0.0;
    double M = std::fmod(meanAnomaly, kTwoPi);
    if (M > kPi) M -= kTwoPi;
    if (M < -kPi) M += kTwoPi;
    if (e == 0.0) return M;
    double E = e < 0.8 ? M + e * std::sin(M) : (M < 0.0 ? -kPi : kPi);
    for (int i = 0; i < 40; ++i) {
        const double f = E - e * std::sin(E) - M;
        const double fp = 1.0 - e * std::cos(E);
        const double step = f / fp;
        E -= step;
        if (std::fabs(step) < 1e-14) break;
    }
    return E;
}

OrbitState ellipseState(double a, double e, double meanAnomaly, double omega) noexcept
{
    e = clampEcc(e);
    a = std::max(a, 1e-6);
    const double E = solveKepler(meanAnomaly, e);
    const double cE = std::cos(E), sE = std::sin(E);
    const double b = a * std::sqrt(1.0 - e * e);
    const double xp = a * (cE - e);
    const double yp = b * sE;
    const double co = std::cos(omega), so = std::sin(omega);
    OrbitState s;
    s.x = xp * co - yp * so;
    s.y = xp * so + yp * co;
    s.r = a * (1.0 - e * cE);
    s.angle = std::atan2(s.y, s.x);
    s.trueAnomaly = std::atan2(std::sqrt(1.0 - e * e) * sE, cE - e);
    s.eccentricAnomaly = E;
    s.closeness = cE;
    // mu chosen so a circular orbit at the reference radius has the reference period.
    const double n0 = kTwoPi / kReferencePeriodSec;
    const double mu = n0 * n0 * kReferenceRadius * kReferenceRadius * kReferenceRadius;
    s.speed = std::sqrt(std::max(0.0, mu * (2.0 / s.r - 1.0 / a)));
    return s;
}

DropSolution solveDrop(double dropRadius, double dropAngle, double e, double omega) noexcept
{
    e = clampEcc(e);
    const double r = std::max(dropRadius, 1e-6);
    const double nu = dropAngle - omega;
    const double E = std::atan2(std::sqrt(1.0 - e * e) * std::sin(nu), e + std::cos(nu));
    DropSolution d;
    d.a = r / (1.0 - e * std::cos(E));
    d.meanAnomaly = E - e * std::sin(E);
    return d;
}

double wrapTurns(double x) noexcept
{
    if (!std::isfinite(x)) return 0.0;
    double w = x - std::floor(x);
    if (w >= 1.0 || w < 0.0) w = 0.0;
    return w;
}

Modulation modulationFor(double eccentricity, double closeness) noexcept
{
    const double e = std::clamp(eccentricity, 0.0, 0.95);
    const double c = std::clamp(closeness, -1.0, 1.0);
    Modulation m;
    m.driftSemitones = 2.5 * std::min(e / 0.9, 1.0) * c;
    m.cutoffOctaves = 1.5 * e * c;
    m.ampScale = 1.0 + 0.35 * std::min(e / 0.9, 1.0) * c;
    m.fmDepth = 0.8 * e * (c + 1.0) * 0.5;
    return m;
}

} // namespace cartographer
