# Asteroid Belt Specification

## Purpose

Core behaviour of a parametric asteroid belt: a ring on the map whose radius retunes the shared grain stream and whose level adds a bounded grain density/level offset. The belt has no sound source, bodies or noise of its own. Lives in `Source/core` (JUCE-free).

## Requirements

### Requirement: Neutral when off, bit-identical

With `beltLevel` = 0 the engine SHALL render output bit-identical to the pre-change engine at any `beltRadius`. Existing golden hashes MUST pass unchanged. A compiler-independent test SHALL prove that level 0 equals default parameters (the golden hash alone is MSVC-only).

#### Scenario: Level zero equals legacy output
- GIVEN default `EngineParams` (level 0) and a reference render captured before the change
- WHEN 10 s are rendered with the same seed and parameters
- THEN every sample equals the reference

#### Scenario: Radius irrelevant at level zero
- GIVEN `beltLevel` = 0 and `beltRadius` swept over 0.1, 0.3, 0.55
- WHEN each is rendered with the same seed
- THEN all outputs are bit-identical to each other and to the default render

#### Scenario: Compiler-independent guard
- GIVEN a non-MSVC build where golden hashes are skipped
- WHEN the off-equals-default test runs
- THEN it still executes and passes by comparing two renders sample by sample

### Requirement: Determinism and block-size independence

Output MUST be bit-identical for the same Seed and parameters regardless of host block size, including 1, 7, 32, 33 and 4096 samples. All belt work SHALL run on the global 32-sample control grid. Any new randomness MUST come from `cartographer::Rng` with a tag not already in use (`0x50EA5`, `0x6A41`, `0xC0E6`, `0xC0E7+n`, `77`, `1000..1011`, `0x4E01`, `0x4E02`). The belt SHALL use its own stream, tag `0xA57E`, for the per-grain belt selection; the main grain stream MUST still draw exactly 3 values per spawn.

#### Scenario: Block sizes agree
- GIVEN `beltLevel` = 0.8, `beltRadius` = 0.15, fixed seed, gate open
- WHEN rendered with block sizes 1, 7, 32, 33, 4096
- THEN all outputs are bit-identical

#### Scenario: Reset reproduces output
- GIVEN a render with the belt active
- WHEN `reset()` is called and the same render is repeated
- THEN output equals the first render

### Requirement: Radius-to-pitch mapping

`beltRadius` SHALL be clamped to [0.1, 0.55] with default 0.3. It SHALL map to a grain pitch centre through the same Kepler mapping as planets (`orbitToLog2Ratio`), the active scale and Snap (Snap 0 = free pitch). Radius 0.3 MUST yield no transposition. A smaller radius SHALL raise grain pitch and a larger radius SHALL lower it.

#### Scenario: Default radius is neutral
- GIVEN `beltLevel` = 1 and `beltRadius` = 0.3
- WHEN the grain pitch centre is computed
- THEN it is 0 semitones (no transposition)

#### Scenario: Monotonic pitch
- GIVEN Snap 0 (free pitch), `beltLevel` = 1 and radii 0.1, 0.2, 0.3, 0.45, 0.55
- WHEN the belt grain pitch centre is computed for each
- THEN the values strictly decrease as radius increases, positive below 0.3 and negative above (with Snap above 0 the mapping is stepped and only non-increasing)

#### Scenario: Snap quantises
- GIVEN Snap on with a scale
- WHEN the belt grain pitch centre (before the onset share is applied) is computed for any radius
- THEN it equals the planet mapping `xf_.map(log2, snap)` result for that radius; the effective centre is that value times the belt share

#### Scenario: Out-of-range radius clamped
- GIVEN `beltRadius` = 2.0 and -1.0
- WHEN rendered
- THEN output equals that at 0.55 and 0.1 respectively, and is finite

### Requirement: Smooth onset of the pitch centre

Only the belt's own share of spawned grains SHALL be transposed. The share is the belt's added density divided by the total grain density (Solar, comet and belt terms). Each spawned grain is either a belt grain (transposed by the belt pitch centre plus normal scatter) or not (pitch unchanged). The effective pitch centre is `share * centre`: the average pitch offset SHALL be 0 at level 0 and MUST grow continuously from 0 with `beltLevel`, so no audible step occurs when the level leaves 0. Solar and comet grains MUST keep their pitch at every level.

#### Scenario: Continuity at zero
- GIVEN `beltRadius` = 0.1
- WHEN the effective pitch centre (`share * centre`) is computed at levels 0, 0.001, 0.01 and 0.1
- THEN it is 0 at level 0 and grows continuously in magnitude; the value at 0.001 is far smaller than at 1

#### Scenario: No step in rendered output
- GIVEN `beltLevel` automated from 0 to 0.05 over 1 s
- WHEN rendered
- THEN the effective pitch centre changes by no more than 0.02 semitones per 32-sample control chunk at 48 kHz (worst case: baseline 3 grains/s, radius 0.1) and output is finite

#### Scenario: Non-belt grains keep their pitch
- GIVEN share 0.5 and centre +1 octave
- WHEN a 440 Hz sine is granulated
- THEN energy appears at both 440 Hz and 880 Hz; at share 1 only 880 Hz, at share 0 only 440 Hz

### Requirement: Gate-closed silence

The belt SHALL have no sound source of its own. With the drone gate closed (Drone Always On off, no key held) the belt MUST NOT add audible output, at any level or radius.

#### Scenario: Gate closed
- GIVEN Drone Always On off, no note held, `beltLevel` = 1
- WHEN rendered after the drone and grain tails have decayed
- THEN the output is silent and equals the `beltLevel` = 0 render

### Requirement: Ownership split with Solar and comets

Solar Activity (plus mod wheel) SHALL keep ownership of baseline grain density, grain size, scatter, noise colour and intensity, and drone brightness. The belt SHALL own only the grain pitch centre and an additive grain density/level offset. The belt MUST NOT write the `sizeMs` or scatter baselines and MUST NOT alter noise parameters. Solar flares SHALL NOT thicken the belt; the belt has no flare coupling. The belt MUST NOT interact with comets, gravity or alignment, and the comet grain boost SHALL remain additive on its own channel.

The belt MUST change the loudness of Solar and comet grains: overlap normalisation makes each grain quieter as density rises and the belt level offset lifts all grains. The belt is therefore audible even with the Grains level at 0, as comets are.

#### Scenario: Audible with Grains at zero
- GIVEN Grains level 0, gate open, `beltLevel` = 1
- WHEN rendered
- THEN the output differs from the `beltLevel` = 0 render

#### Scenario: Size, scatter and noise untouched
- GIVEN identical Solar state and `beltLevel` 0 versus 1 at any radius
- WHEN the per-chunk `GrainParams` and noise parameters are inspected
- THEN `sizeMs`, `pitchScatterSemitones` and all noise values are equal; only pitch centre, density and level offset differ

#### Scenario: Solar baseline preserved
- GIVEN belt active and a Solar flare in progress
- WHEN grain density is inspected
- THEN it equals Solar baseline plus comet boost plus the belt offset, and the belt offset does not vary with the flare

#### Scenario: Comets coexist
- GIVEN a comet active and the belt active
- WHEN grain density is inspected
- THEN comet boost and belt offset add independently, and with the belt off the output equals the comets-only render

### Requirement: Bounded density offset and pool saturation

The belt's additive density offset SHALL be at most 40 grains/s (`40 * level`) and its level offset at most 0.25, so the 48-grain pool (`kMaxGrains`) is not driven to constant saturation. `GrainCloud::spawn()` MUST continue to draw exactly 3 values from the main grain RNG per spawn attempt, even when the pool is full, so determinism does not depend on pool state. The belt selection draw comes from the separate `0xA57E` stream, once per spawn attempt, always, and before the full-pool return. The new pitch-centre fields MUST NOT change the main RNG draw order.

#### Scenario: Offset bound
- GIVEN `beltLevel` = 1 at any radius
- WHEN the density and level offsets are computed
- THEN density never exceeds 40 grains/s and level never exceeds 0.25; both are 0 at level 0

#### Scenario: Pool full keeps draw order
- GIVEN a full pool and a density that forces spawn attempts
- WHEN spawns are rejected
- THEN each attempt still consumes exactly 3 RNG draws, and subsequent output equals a run where the same attempts occurred on a free pool for the shared draws

#### Scenario: Pitch centre leaves draws unchanged
- GIVEN the same seed and parameters with pitch centre 0 versus a non-zero value
- WHEN the number of RNG draws is counted
- THEN the counts are equal

### Requirement: Belt grain transposition cap and anti-aliasing

Belt grain transposition, including scatter, SHALL be capped at +2.5 octaves so that long grains never overrun the write head (a grain needs `2 * len * inc` samples of history within the guaranteed 2.5 s buffer). Belt grains read faster than 1x SHALL average up to 6 linear-interpolated taps across the read step to reduce aliasing; all other grains keep a single tap and their existing read path.

#### Scenario: Cap prevents read-head overrun
- GIVEN belt share 1, the maximum centre, upward scatter and 220 ms grains
- WHEN rendered
- THEN no grain read position crosses the write head and output is finite

#### Scenario: Anti-alias attenuation
- GIVEN a 9 kHz sine transposed +2 octaves (alias at 12 kHz)
- WHEN rendered with multi-tap averaging
- THEN the alias is attenuated against the single-tap level, and taps never exceed 6

#### Scenario: Non-belt grains unchanged
- GIVEN belt share 0
- WHEN rendered
- THEN output equals default parameters bit for bit

### Requirement: Real-time safety and transient state

Process paths MUST NOT allocate, lock, perform file IO or throw; output MUST be finite for all parameter combinations. Belt state SHALL be transient and restarted at `prepare()` and `reset()`. `orbitClock` MUST remain exactly 6 words and unchanged. The belt SHALL publish no telemetry in v1.

#### Scenario: Finite output at extremes
- GIVEN `beltLevel` = 1, `beltRadius` = 0.1, maximum Solar Activity and maximum Time Scale
- WHEN 60 s are rendered
- THEN every sample is finite

#### Scenario: Core stays JUCE-free
- GIVEN the core target
- WHEN the `core_links_no_juce` check runs
- THEN it passes with the belt sources included

#### Scenario: Reset leaves clock intact
- GIVEN a render with the belt active
- WHEN `reset()` is called
- THEN output equals a fresh engine's and `decodeOrbitClock` still accepts 6 words
