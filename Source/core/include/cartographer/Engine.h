#pragma once
// Top-level Cartographer engine. JUCE-free: renders stereo blocks from a plain-struct parameter snapshot.
//
// Signal flow per 32-sample control chunk:
//   orbits (Kepler) -> pitch mapping (period law + scale snap + mode crossfade) -> gravity -> drone voices
//   -> alignment detector (mode change + bell chord) ; moons (bell notes) ; solar activity -> noise + grains
//   -> bus mix -> master stage (reverb, gain, limiter)
#include <cartographer/AlignmentDetector.h>
#include <cartographer/AsteroidBelt.h>
#include <cartographer/BellBank.h>
#include <cartographer/CometSystem.h>
#include <cartographer/Dsp.h>
#include <cartographer/DroneVoice.h>
#include <cartographer/GrainCloud.h>
#include <cartographer/GravityField.h>
#include <cartographer/Kepler.h>
#include <cartographer/MasterStage.h>
#include <cartographer/NoiseTexture.h>
#include <cartographer/Rng.h>
#include <cartographer/Scales.h>
#include <cartographer/SolarActivity.h>

#include <array>
#include <atomic>
#include <cstdint>

namespace cartographer {

inline constexpr int kMaxPlanets = 6;
inline constexpr int kMaxMoons = 2;
inline constexpr int kControlBlock = 32;

// Map limits for the mean orbit radius (semi-major axis).
inline constexpr double kMinOrbitRadius = 0.1;
inline constexpr double kMaxOrbitRadius = 0.55;
inline constexpr double kMaxEccentricity = 0.9;

// The orbit clock: per-planet orbital advance in turns, each in [0,1). This is the engine's whole persistent
// orbital state (the position of a planet is its phase parameter plus this advance). It is accumulated from the
// radius and time-scale history, so it is stored exactly as doubles rather than rebuilt from an elapsed time.
using OrbitClock = std::array<double, kMaxPlanets>;

// Performance MIDI controls (all transient, never written to parameters or saved state).
// Pitch bend: standard +-2 semitones over the 14-bit wheel; it adds to the note transposition before the pitch
// mapping, so the whole system (drones, moon notes, alignment chords) moves together and snapped intervals are kept.
inline constexpr double kPitchBendRangeSemitones = 2.0;
// Mod wheel (CC1, 0..1): additive offsets on top of the Solar Activity and Gravity parameters, at full wheel.
inline constexpr double kModSolarDepth = 0.6;
inline constexpr double kModGravityDepth = 0.5;
// Velocity -> drone gate level of a held-note session: floor + (1 - floor) * velocity, so a note is never silent and
// never louder than the drone level itself. Only used when Drone Always On is off.
inline constexpr double kVelocityFloor = 0.3;
inline double velocityToGate(double velocity) noexcept
{
    return kVelocityFloor + (1.0 - kVelocityFloor) * sanitize(velocity, 0.0, 1.0, 1.0);
}

// Periapsis direction of planet i (radians): planets are fanned out by the golden angle so that circular
// and elliptical orbits do not all point the same way. The editor uses the same value for drag inversion.
inline constexpr double kPeriapsisStep = 2.399963229728653;
inline constexpr double planetPeriapsisAngle(int planetIndex) noexcept { return kPeriapsisStep * planetIndex; }

struct PlanetParams {
    bool enabled = false;
    float radius = 0.3f;        // mean orbit radius (semi-major axis), map units
    float phaseTurns = 0.0f;    // orbital phase offset in turns (mean anomaly / 2 pi)
    float eccentricity = 0.0f;  // 0..0.9
    float level = 0.7f;         // 0..1
    int moons = 0;              // 0..2
};

struct EngineParams {
    float rootHz = 110.0f;
    int scaleMode = 0;
    bool droneAlwaysOn = true;
    float droneLevel = 0.7f;
    float bellsLevel = 0.6f;
    float moonsMix = 0.6f;
    float grainLevel = 0.3f;
    float noiseLevel = 0.2f;
    float solarActivity = 0.3f;
    float gravity = 0.5f;
    float timeScale = 1.0f;
    float snap = 1.0f;          // 0 = continuous pitches, 1 = snapped to the scale
    float reverbMix = 0.3f;
    float reverbSize = 0.7f;
    float masterGain = 0.8f;    // linear
    float alignmentToleranceDeg = 12.0f;
    int seed = 1;
    bool forceAlignment = false; // rising edge forces one alignment event
    float cometRate = 0.0f;      // 0 = no comets (the engine is then bit-identical to one without the feature), 1 = frequent
    float cometLevel = 0.6f;     // sweep depth, bell velocity and grain boost of a comet; 0 = silent and neutral
    float beltLevel = 0.0f;      // 0 = no belt (the engine is then bit-identical to one without the feature), 1 = dense and bright
    float beltRadius = 0.3f;     // belt ring radius, map units: the belt grain pitch follows the planet mapping (0.3 = no transposition)
    float beltCount = 8.0f;      // mean number of live belt grains at level 1 (1..24); read only while beltLevel > 0
    float beltSizeMs = 200.0f;   // belt grain length, 40..600 ms; read only while beltLevel > 0
    float beltWidth = 0.006f;    // ring half-width in map units (0..0.2): the pitch spread; read only while beltLevel > 0
    std::array<PlanetParams, kMaxPlanets> planets{};
};

// Lock-free snapshot published by the audio thread for the editor (relaxed atomics, no shared locks).
struct EngineTelemetry {
    std::atomic<float> planetX[kMaxPlanets] = {};
    std::atomic<float> planetY[kMaxPlanets] = {};
    std::atomic<float> planetR[kMaxPlanets] = {};
    std::atomic<float> planetAngle[kMaxPlanets] = {};
    std::atomic<float> planetCloseness[kMaxPlanets] = {};  // cos(E): +1 periapsis
    std::atomic<float> planetAdvanceTurns[kMaxPlanets] = {}; // orbital advance in [0,1): lets the UI invert a drag
    std::atomic<float> planetFreqHz[kMaxPlanets] = {};
    std::atomic<float> planetPull[kMaxPlanets] = {};
    std::atomic<float> moonX[kMaxPlanets][kMaxMoons] = {};  // relative to the planet, map units
    std::atomic<float> moonY[kMaxPlanets][kMaxMoons] = {};
    std::atomic<int> currentMode{0};
    std::atomic<int> targetMode{0};
    std::atomic<float> modeMix{0.0f};
    std::atomic<std::uint32_t> alignmentCount{0};
    std::atomic<int> lastAlignmentType{0}; // AlignmentType
    std::atomic<int> lastAlignmentPlanets{0};
    std::atomic<float> alignmentFlash{0.0f}; // 1 at an event, decays over ~2 s
    std::atomic<float> solarIntensity{0.0f};
    std::atomic<float> solarFlare{0.0f};
    std::atomic<std::uint32_t> flareCount{0};
    std::atomic<std::uint32_t> moonNoteCount{0};
    std::atomic<float> lastMoonNoteHz{0.0f};
    std::atomic<float> peakL{0.0f}; // decaying output peak meters
    std::atomic<float> peakR{0.0f};
    std::atomic<double> timeSec{0.0};
    std::atomic<float> droneGate{0.0f};                // current drone gate level (0 closed .. 1 open)
    std::atomic<float> performanceBendSemitones{0.0f}; // smoothed pitch bend
    std::atomic<float> performanceModWheel{0.0f};      // smoothed mod wheel, 0..1
    std::atomic<float> performanceSolarActivity{0.0f}; // Solar Activity as used by the engine (parameter + mod wheel)
    std::atomic<float> performanceGravity{0.0f};       // Gravity as used by the engine (parameter + mod wheel)
    // The comet (all zero / false while none runs).
    std::atomic<bool> cometActive{false};
    std::atomic<float> cometX{0.0f};
    std::atomic<float> cometY{0.0f};
    std::atomic<float> cometR{0.0f};
    std::atomic<float> cometProximity{0.0f}; // 0 at the chart edge .. 1 at periapsis
    std::atomic<float> cometFlash{0.0f};     // 1 at periapsis, decays over ~1.5 s
    std::atomic<std::uint32_t> cometCount{0};     // comets started since the last reset / reseed
    std::atomic<std::uint32_t> cometBellCount{0}; // comet bells that actually sounded (a full voice pool skips them)
    std::atomic<float> lastCometBellHz{0.0f};
    // The belt ring: one packed word per grain pool slot (see packBeltSlot), 0 = empty. Written once per chunk.
    std::atomic<std::uint32_t> beltSlot[kMaxGrains] = {};
    // Orbit clock published for state saving. Guarded by a sequence counter (odd while the audio thread writes).
    std::atomic<std::uint32_t> orbitClockSeq{0};
    std::atomic<double> orbitClock[kMaxPlanets] = {};
};

class Engine {
public:
    Engine() = default;
    Engine(const Engine&) = delete;
    Engine& operator=(const Engine&) = delete;

    // Allocates (not real-time safe). Call before render().
    void prepare(double sampleRate);
    void reset();

    // MIDI-style control; call between render() calls (audio thread).
    void noteOn(int note, float velocity) noexcept;
    void noteOff(int note) noexcept;
    void allNotesOff() noexcept;
    // Performance controls (omni-channel; the caller passes raw data). pitchBend takes the 14-bit wheel value
    // (0..16383, 8192 = centre). controlChange handles CC1 (mod wheel), CC64 (sustain, >= 64 = down), CC120/CC123
    // (all sound/notes off) and CC121 (reset all controllers); other controllers are ignored. Out-of-range data is
    // clamped. Like note events these only store targets: the engine reads them on the 32-sample control grid, so
    // the output does not depend on where inside a chunk (or a host block) an event arrives.
    void pitchBend(int value14) noexcept;
    void controlChange(int controller, int value) noexcept;

    // Overwrites left/right with n samples. Output is finite and within [-1, 1]. Real-time safe.
    void render(const EngineParams& p, float* left, float* right, int n) noexcept;

    const EngineTelemetry& telemetry() const noexcept { return telemetry_; }
    // Diagnostic: switches the belt word publisher off (the audio is the same either way). On by default.
    void setBeltTelemetry(bool on) noexcept { publishBelt_ = on; }

    // Orbit clock hand-over. setOrbitClock may be called from one non-audio thread at a time (lock-free); the
    // audio thread applies it at the next 32-sample control boundary (non-finite values become 0, others are
    // wrapped into [0,1)). A request survives prepare()/reset(). getOrbitClock (any thread) returns the pending
    // request if it has not been applied yet, otherwise the live clock; it returns false only if the audio thread
    // kept rewriting the clock during every retry, in which case `out` is unchanged.
    void setOrbitClock(const OrbitClock& clock) noexcept;
    bool getOrbitClock(OrbitClock& out) const noexcept;

    static const char* alignmentName(int type) noexcept;

private:
    struct Moon {
        Rng rng;
        double phase = 0.0;
        double ecc = 0.4;
        int degree = 0;
    };

    void applySeed(int seed) noexcept;
    void controlChunk(const EngineParams& p) noexcept;
    void applyPendingOrbitClock() noexcept;
    void publishOrbitClock() noexcept;
    void renderSpan(const EngineParams& p, float* left, float* right, int pos, int m) noexcept;
    void triggerAlignmentChord(const EngineParams& p, int newMode) noexcept;
    double rootWithTransposeHz(const EngineParams& p) const noexcept;
    double gateTarget(const EngineParams& p) const noexcept;
    void removeHeldAt(int index) noexcept;

    double sr_ = 48000.0;
    bool prepared_ = false;
    bool seeded_ = false;
    int lastSeed_ = 0;
    int lastParamMode_ = -1;
    bool prevForce_ = false;
    bool publishBelt_ = true;
    int chunkPos_ = 0; // position inside the global 32-sample control grid
    double time_ = 0.0;

    // Orbits
    std::array<double, kMaxPlanets> advance_{};
    std::array<OrbitState, kMaxPlanets> orbit_{};
    std::array<double, kMaxPlanets> meanAnomaly_{};
    std::array<double, kMaxPlanets> mappedLog2_{};
    std::array<double, kMaxPlanets> baseFreq_{}; // mean-orbit pitch (no drift, no gravity) for moon notes
    std::array<double, kMaxPlanets> pan_{};
    std::array<double, kMaxPlanets> gainStartL_{}, gainStartR_{}, gainEndL_{}, gainEndR_{};
    std::array<DroneVoice, kMaxPlanets> voices_;
    std::array<std::array<Moon, kMaxMoons>, kMaxPlanets> moons_{};

    ModeCrossfader xf_;
    AlignmentDetector detector_{25.0, 1.6};
    SolarActivity solar_;
    CometSystem comets_;
    std::uint32_t cometBellsSounded_ = 0; // comet bells that found a free voice since the last reset / reseed
    BellBank bells_;
    GrainCloud grains_;
    NoiseTexture noise_;
    MasterStage master_;
    Rng chordRng_;

    // MIDI
    std::array<int, 16> held_{};
    std::array<float, 16> heldVelocity_{}; // parallel to held_
    int heldCount_ = 0;
    double sessionVelocity_ = 1.0;  // velocity of the newest held key (kept while the gate is sustained)
    bool sustainDown_ = false;      // CC64 state
    bool sustainLatched_ = false;   // a key was played or released under the pedal: keep the gate open
    double bendTarget_ = 0.0, bendSemis_ = 0.0;
    double modTarget_ = 0.0, modSmooth_ = 0.0;
    double transposeSemis_ = 0.0;
    double transposeTarget_ = 0.0;
    double gate_ = 1.0;
    double gatePrev_ = 1.0;

    OnePole sDrone_, sBells_;
    float alignFlash_ = 0.0f;
    float peakL_ = 0.0f, peakR_ = 0.0f;

    // Chunk scratch (fixed size, no allocation)
    std::array<float, kControlBlock> voiceBuf_{}, dL_{}, dR_{}, grIn_{}, grL_{}, grR_{}, nzL_{}, nzR_{}, bL_{}, bR_{};

    EngineTelemetry telemetry_;

    // Orbit clock request channel (a seqlock: odd version = being written).
    std::atomic<std::uint32_t> requestVersion_{0};
    std::atomic<std::uint32_t> appliedVersion_{0};
    std::atomic<double> requested_[kMaxPlanets] = {};
};

} // namespace cartographer
