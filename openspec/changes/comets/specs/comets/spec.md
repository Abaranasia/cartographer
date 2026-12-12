# Comets Specification

## Purpose

Core behaviour of one seeded comet that periodically passes the star: orbit, sweep, bells, grain tail, determinism, real-time safety. Lives in `Source/core` (JUCE-free).

## Requirements

### Requirement: Off by default, bit-identical when disabled

With `cometRate` = 0 the engine SHALL render output bit-identical to the pre-change engine and SHALL report no active comet.

#### Scenario: Rate zero equals legacy output
- GIVEN default `EngineParams` (rate 0) and a reference render captured before the change
- WHEN 10 s are rendered with the same seed and parameters
- THEN every sample equals the reference and telemetry `cometActive` is false throughout

#### Scenario: Level irrelevant at rate zero
- GIVEN `cometRate` = 0 and `cometLevel` = 1
- WHEN rendered
- THEN output equals the `cometLevel` = 0 render

### Requirement: Determinism and block-size independence

Output MUST be bit-identical for the same Seed and parameters regardless of host block size, including 1, 7, 32, 33 and 4096 samples. All randomness MUST come from `cartographer::Rng`.

#### Scenario: Block sizes agree
- GIVEN `cometRate` = 1, fixed seed, and a render long enough to contain a comet
- WHEN rendered with block sizes 1, 7, 32, 33, 4096
- THEN all outputs and comet telemetry traces are bit-identical

#### Scenario: Seed changes the comet
- GIVEN two different seeds
- WHEN rendered
- THEN the first comet's spawn time or orbit differs

### Requirement: Single comet, minimum gap, seeded identity

At most one comet SHALL be active at any time. The start of a comet SHALL be at least ~10 s (media time scaled by nothing else) after the previous comet ended. Comet n for a given Seed SHALL always have the same orbit parameters.

#### Scenario: Never two at once
- GIVEN `cometRate` = 1 and a 300 s render
- WHEN telemetry is sampled each control chunk
- THEN active count never exceeds 1 and every gap between passes is >= 10 s

#### Scenario: Same identity
- GIVEN the same Seed rendered twice, including after `reset()`
- WHEN the first comet is observed
- THEN its orbit parameters and pass duration are equal

### Requirement: Kepler orbit and pass duration

Each comet SHALL follow a Kepler ellipse with periapsis in [0.06, 0.18] and apoapsis beyond the chart edge (> 1.0). A pass SHALL last 20 to 45 s, divided by Time Scale. The Kepler solver MUST be bounded and finite for eccentricity up to 0.97.

#### Scenario: Orbit bounds
- GIVEN 50 seeds
- WHEN each first comet is inspected
- THEN periapsis is within [0.06, 0.18] and the path exits the chart radius

#### Scenario: Time Scale
- GIVEN the same seed at Time Scale 1 and 2
- WHEN the pass duration is measured
- THEN it is within 20-45 s at 1 and half that at 2 (+/- one control chunk)

### Requirement: Doppler sweep and filter

While a comet is active, drone frequency SHALL be multiplied by a factor bounded to +/-3 semitones (times `cometLevel`): above 1 on approach, below 1 on recession. The drone filter cutoff SHALL open toward periapsis. Moon notes MUST NOT be affected.

#### Scenario: Direction and bound
- GIVEN an active comet and a gated drone
- WHEN the sweep factor is sampled over the pass
- THEN it is > 1 approaching, < 1 receding, and always within +/-3 semitones

#### Scenario: Moons unaffected
- GIVEN an active comet
- WHEN a moon note is triggered
- THEN its pitch equals the pitch with comets disabled

### Requirement: Comet bells

At periapsis the engine SHALL trigger one head bell and at most 3 tail bells. Bells SHALL sound with Drone Always On off and no key held. Pitch SHALL follow MIDI transposition and pitch bend.

#### Scenario: Gate closed
- GIVEN Drone Always On off and no note held
- WHEN a comet reaches periapsis
- THEN bell output is non-silent while the drone is silent

#### Scenario: Transpose and bend
- GIVEN transposition +7 semitones
- WHEN the head bell fires
- THEN its frequency equals the untransposed one times 2^(7/12)

#### Scenario: Bell count
- GIVEN any seed
- WHEN a pass completes
- THEN 1 head plus 0 to 3 tail bells were triggered

### Requirement: Grain tail

Grain density and scatter SHALL be raised by the comet and SHALL decay back to the no-comet values after the pass.

#### Scenario: Boost and decay
- GIVEN an active comet
- WHEN the grain density is compared before, at periapsis, and 60 s after the pass
- THEN it is higher at periapsis and equal to the baseline afterwards

### Requirement: Voice headroom

Comet bells MUST NOT occupy more than 4 bell voices at once and MUST NOT steal a voice sounding an alignment chord note.

#### Scenario: Alignment during tail
- GIVEN a comet tail sounding and an alignment chord triggered
- WHEN the chord's 4 notes start
- THEN all 4 are active and at least 8 of 16 bell voices sit free of comet bells

### Requirement: Level scaling

`cometLevel` SHALL scale sweep depth, bell velocity and grain boost; at 0 the comet SHALL be silent and neutral (output equals rate 0).

#### Scenario: Level zero
- GIVEN `cometRate` = 1, `cometLevel` = 0
- WHEN rendered
- THEN output is bit-identical to the rate 0 render

### Requirement: Real-time safety and transient state

Process paths MUST NOT allocate, lock, or throw; output MUST be finite. Comet state SHALL be transient: restarted from Seed at `prepare()` and `reset()`. `orbitClock` MUST remain exactly 6 words and unchanged.

#### Scenario: Finite output
- GIVEN extreme parameters (Time Scale max, rate 1, level 1)
- WHEN 60 s are rendered
- THEN every sample is finite

#### Scenario: Reset restarts schedule
- GIVEN a render in mid-pass
- WHEN `reset()` is called and rendering restarts
- THEN output equals a fresh engine's, and `decodeOrbitClock` still accepts 6 words

### Requirement: Telemetry

The engine SHALL publish via relaxed atomics: active, x, y, radius, proximity, periapsis flash. Values are zero/inactive when no comet runs.

#### Scenario: Inactive telemetry
- GIVEN rate 0
- WHEN telemetry is read
- THEN active is false and proximity and flash are 0
