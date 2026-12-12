#include <cartographer/AlignmentDetector.h>

#include <algorithm>
#include <cmath>

namespace cartographer {

namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr double kTwoPi = 2.0 * kPi;
constexpr int kMaxN = 16;

double normalise(double a, double period) noexcept
{
    double r = std::fmod(a, period);
    if (r < 0.0) r += period;
    return r >= period ? 0.0 : r;
}

struct Cluster {
    int count = 0;
    double start = 0.0;
};

Cluster largestCluster(const double* angles, const bool* enabled, int n, double period, double width) noexcept
{
    double a[kMaxN];
    int m = 0;
    for (int i = 0; i < n && m < kMaxN; ++i)
        if (enabled[i] && std::isfinite(angles[i])) a[m++] = normalise(angles[i], period);
    Cluster best;
    for (int i = 0; i < m; ++i) {
        int c = 0;
        for (int j = 0; j < m; ++j)
            if (normalise(a[j] - a[i], period) <= width + 1e-12) ++c;
        if (c > best.count) {
            best.count = c;
            best.start = a[i];
        }
    }
    return best;
}
} // namespace

AlignmentEvent findAlignment(const double* angles, const bool* enabled, int n, double tolerance,
                             int minPlanets) noexcept
{
    AlignmentEvent e;
    const double width = 2.0 * std::max(tolerance, 0.0);
    const auto conj = largestCluster(angles, enabled, n, kTwoPi, width);
    if (conj.count >= minPlanets) {
        e.type = AlignmentType::Conjunction;
        e.count = conj.count;
        e.centerAngle = conj.start;
        return e;
    }
    const auto opp = largestCluster(angles, enabled, n, kPi, width);
    if (opp.count >= minPlanets) {
        e.type = AlignmentType::Opposition;
        e.count = opp.count;
        e.centerAngle = opp.start;
    }
    return e;
}

void AlignmentDetector::reset() noexcept
{
    cooldown_ = 0.0;
    active_ = false;
    forcePending_ = false;
}

bool AlignmentDetector::update(const double* angles, const bool* enabled, int n, double tolerance, double dt,
                               AlignmentEvent& out) noexcept
{
    cooldown_ = std::max(0.0, cooldown_ - std::max(dt, 0.0));
    if (forcePending_) {
        forcePending_ = false;
        int enabledCount = 0;
        for (int i = 0; i < n; ++i) enabledCount += enabled[i] ? 1 : 0;
        out = AlignmentEvent{};
        out.type = AlignmentType::Conjunction;
        out.count = enabledCount;
        out.forced = true;
        cooldown_ = cooldownSec_;
        return true;
    }
    if (!active_) {
        const auto e = findAlignment(angles, enabled, n, tolerance);
        if (e.type != AlignmentType::None) {
            active_ = true;
            if (cooldown_ <= 0.0) {
                out = e;
                cooldown_ = cooldownSec_;
                return true;
            }
        }
    } else {
        const auto wide = findAlignment(angles, enabled, n, tolerance * hysteresis_);
        if (wide.type == AlignmentType::None) active_ = false;
    }
    return false;
}

} // namespace cartographer
