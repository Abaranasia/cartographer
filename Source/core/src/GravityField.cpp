#include <cartographer/GravityField.h>

#include <algorithm>
#include <cmath>

namespace cartographer {

double pairPull(double distance) noexcept
{
    const double d = std::isfinite(distance) ? std::max(distance, 0.0) : 1e6;
    const double e2 = kGravitySoftening * kGravitySoftening;
    return e2 / (d * d + e2);
}

void computeGravity(const GravityBody* bodies, int n, double gravity, GravityEffect* out) noexcept
{
    n = std::clamp(n, 0, kMaxGravityBodies);
    const double g = std::clamp(std::isfinite(gravity) ? gravity : 0.0, 0.0, 2.0);
    for (int i = 0; i < n; ++i) {
        out[i] = GravityEffect{};
        if (g <= 0.0 || !bodies[i].enabled) continue;
        double sumPull = 0.0, pitchPull = 0.0, beat = 0.0, amp = 0.0;
        const double mi = std::clamp(bodies[i].mass, 0.05, 100.0);
        for (int j = 0; j < n; ++j) {
            if (j == i || !bodies[j].enabled) continue;
            const double dx = bodies[j].x - bodies[i].x;
            const double dy = bodies[j].y - bodies[i].y;
            const double p = pairPull(std::sqrt(dx * dx + dy * dy));
            const double mj = std::clamp(bodies[j].mass, 0.05, 100.0);
            const double diffCents = 1200.0 * (bodies[j].log2Freq - bodies[i].log2Freq);
            sumPull += p;
            pitchPull += p * std::tanh(std::isfinite(diffCents) ? diffCents / 300.0 : 0.0);
            beat += p * (j > i ? 1.0 : -1.0) * 0.12;
            amp += p * (mi - mj) / (mi + mj);
        }
        auto& f = out[i];
        f.detuneCents = std::clamp(kMaxGravityDetuneCents * std::tanh(g * (pitchPull + beat)),
                                   -kMaxGravityDetuneCents, kMaxGravityDetuneCents);
        f.ampScale = std::clamp(1.0 + 0.5 * std::tanh(g * amp), 0.5, 1.5);
        f.brightness = std::clamp(std::tanh(g * sumPull), 0.0, 1.0);
        f.pull = std::clamp(sumPull, 0.0, 1.0);
    }
}

} // namespace cartographer
