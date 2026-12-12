#pragma once
// Keplerian orbit maths. Planet position follows an ellipse with the star at one focus.
// Map units: the star is at the origin, a (semi-major axis) is in map units, angles in radians.
#include <cstdint>

namespace cartographer {

inline constexpr double kReferenceRadius = 0.3;      // map radius whose orbital period is kReferencePeriodSec
inline constexpr double kReferencePeriodSec = 120.0; // at Time Scale 1

// Orbital period in seconds at Time Scale 1: T = Tref * (a / a0)^1.5 (Kepler's third law).
double orbitalPeriodSec(double a) noexcept;
// Orbital frequency in turns per second at Time Scale 1 (1 / period).
double meanMotionTurnsPerSec(double a) noexcept;

// Solves E - e*sin(E) = M for the eccentric anomaly. M may be any real number (wrapped to [-pi, pi]);
// e is clamped to [0, 0.98]. Newton iteration with a bounded iteration count.
double solveKepler(double meanAnomaly, double e) noexcept;

struct OrbitState {
    double x = 0.0;
    double y = 0.0;
    double r = 0.0;            // instantaneous distance from the star
    double angle = 0.0;        // polar angle of the planet, atan2(y, x)
    double trueAnomaly = 0.0;
    double eccentricAnomaly = 0.0;
    double closeness = 0.0;    // cos(E): +1 at periapsis, -1 at apoapsis
    double speed = 0.0;        // vis-viva speed, map units per second at Time Scale 1
};

// Position on an orbit with semi-major axis a, eccentricity e, mean anomaly M and periapsis direction omega.
OrbitState ellipseState(double a, double e, double meanAnomaly, double omega) noexcept;

struct DropSolution {
    double a = 0.0;            // semi-major axis whose orbit passes through the drop point
    double meanAnomaly = 0.0;  // mean anomaly (radians, in [-pi, pi]) of that point
};

// Inverse of ellipseState: the orbit (a, M) that places the planet at polar (dropRadius, dropAngle).
DropSolution solveDrop(double dropRadius, double dropAngle, double e, double omega) noexcept;

// x - floor(x), guaranteed in [0, 1).
double wrapTurns(double x) noexcept;

// How the instantaneous point on an elliptical orbit modulates the sound. `closeness` is cos(E).
struct Modulation {
    double driftSemitones = 0.0; // pitch drift (sharper near the star)
    double cutoffOctaves = 0.0;  // filter cutoff offset in octaves (brighter near the star)
    double ampScale = 1.0;       // amplitude factor
    double fmDepth = 0.0;        // FM / self-modulation depth 0..1
};
Modulation modulationFor(double eccentricity, double closeness) noexcept;

} // namespace cartographer
