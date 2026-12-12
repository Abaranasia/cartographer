#pragma once
// Detects rare planetary alignments: 3+ planets within an angular tolerance (conjunction), or on a line
// through the star (opposition). The stateful detector adds hysteresis and a cooldown so events are rare.
namespace cartographer {

enum class AlignmentType { None, Conjunction, Opposition };

struct AlignmentEvent {
    AlignmentType type = AlignmentType::None;
    int count = 0;
    double centerAngle = 0.0; // radians, start of the cluster arc
    bool forced = false;
};

// Pure detector. `tolerance` is the half-width in radians: a cluster qualifies when its angular span is
// <= 2 * tolerance. Disabled planets are ignored. A conjunction wins over an opposition.
AlignmentEvent findAlignment(const double* angles, const bool* enabled, int n, double tolerance,
                             int minPlanets = 3) noexcept;

class AlignmentDetector {
public:
    explicit AlignmentDetector(double cooldownSeconds = 25.0, double hysteresisFactor = 1.6) noexcept
        : cooldownSec_(cooldownSeconds), hysteresis_(hysteresisFactor)
    {
    }

    void reset() noexcept;
    // Requests one forced event on the next update (ignores cooldown); used by the Force Alignment control.
    void force() noexcept { forcePending_ = true; }
    // Returns true and fills `out` exactly when a new event fires.
    bool update(const double* angles, const bool* enabled, int n, double tolerance, double dt,
                AlignmentEvent& out) noexcept;

    bool active() const noexcept { return active_; }
    double cooldownRemaining() const noexcept { return cooldown_; }

private:
    double cooldownSec_;
    double hysteresis_;
    double cooldown_ = 0.0;
    bool active_ = false;
    bool forcePending_ = false;
};

} // namespace cartographer
