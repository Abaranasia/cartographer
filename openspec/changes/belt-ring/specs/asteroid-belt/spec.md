# Delta for Asteroid Belt

Base: `openspec/changes/asteroid-belt/specs/asteroid-belt/spec.md`. New behaviour lives in `../belt-ring/spec.md`.

## MODIFIED Requirements

### Requirement: Neutral when off, bit-identical

With `beltLevel` = 0 the engine SHALL render output bit-identical to the pre-change engine at any `beltRadius`, `beltCount`, `beltSize` and `beltWidth`. Existing golden hashes MUST pass unchanged. A compiler-independent test SHALL prove that level 0 equals default parameters.

(Previously: only `beltRadius` was swept.)

#### Scenario: Radius and new parameters irrelevant at level zero
- GIVEN `beltLevel` = 0, `beltRadius` swept over 0.1, 0.3, 0.55 and extreme `beltCount`/`beltSize`/`beltWidth`
- WHEN each is rendered with the same seed
- THEN all outputs are bit-identical to each other and to the default render

### Requirement: Determinism and block-size independence

Output MUST be bit-identical for the same Seed and parameters regardless of host block size (1, 7, 32, 33, 4096). All belt work, including belt motion and telemetry, SHALL run on the global 32-sample control grid. The main grain stream MUST still draw exactly 3 values per spawn; belt randomness SHALL use the belt's own existing stream (tag `0xA57E`, unchanged) with exactly 2 draws per spawn attempt every time (selection, then ring start angle), made before any full-pool return.

(Previously: one belt selection draw per attempt.)

### Requirement: Ownership split with Solar and comets

Solar Activity (plus mod wheel) SHALL keep ownership of baseline grain density, size, scatter, noise colour and intensity of NON-belt grains, and drone brightness. The belt SHALL own its added grains' size, pitch spread and pan, plus the ring pitch centre and an additive density/level offset. Belt grains MUST NOT follow Solar grain size or scatter. Solar flares SHALL NOT thicken the belt. The belt MUST NOT write the `sizeMs` or scatter baselines of non-belt grains and MUST NOT alter noise parameters. The belt MUST NOT interact with comets, gravity or alignment. The belt MUST still change the loudness of other grains through shared overlap normalisation and level offset and is audible with the Grains level at 0.

(Previously: belt grains used Solar's size and scatter.)

#### Scenario: Belt grains ignore Solar scatter
- GIVEN belt active and Solar scatter changed from minimum to maximum
- WHEN belt grain pitch offsets are inspected
- THEN they are unchanged (set by `beltWidth` only)

#### Scenario: Solar baseline preserved
- GIVEN belt active and a Solar flare in progress
- WHEN grain density is inspected
- THEN it equals Solar baseline plus comet boost plus the belt offset, and the belt offset does not vary with the flare

### Requirement: Bounded density offset and pool saturation

The belt's additive density offset SHALL be `beltLevel * beltCount / beltSizeSeconds`, clamped to at most 600 grains/s, with the total grain density (Solar, comet, belt) clamped to at most 800 grains/s, and its level offset at most 0.25. At the defaults and level 1 the offset is 40 grains/s. The 48-slot pool still bounds cost. `GrainCloud::spawn()` MUST continue to draw exactly 3 values from the main grain RNG per spawn attempt, even when the pool is full. Belt-stream draws are made once per spawn attempt, always, before the full-pool return.

(Previously: density offset at most 40 grains/s.)

#### Scenario: Offset bound
- GIVEN any `beltLevel`, `beltCount`, `beltSize`
- WHEN the offsets are computed
- THEN the belt density never exceeds 600 grains/s, the total density never exceeds 800 grains/s, and level never exceeds 0.25; the belt offsets are 0 at level 0

### Requirement: Belt grain transposition cap and anti-aliasing

Belt grain transposition, including width spread, SHALL be capped at +2.5 octaves, and a belt grain MUST NOT overrun the write head for any `beltSize` up to 600 ms, given the grain buffer of at least 4.25 s and the corrected belt delay clamp (see `belt-ring` Size and buffer limit). Belt grains read faster than 1x SHALL keep the up-to-6-tap averaging; all other grains keep their single-tap read path.

(Previously: the guarantee relied on 220 ms Solar-sized grains.)

### Requirement: Real-time safety and transient state

Process paths MUST NOT allocate, lock, perform file IO or throw; output MUST be finite for all parameter combinations. Belt state SHALL be transient and restarted at `prepare()` and `reset()`. `orbitClock` MUST remain exactly 6 words. The belt SHALL publish telemetry only as specified in `belt-ring` (packed atomic word per slot, write-only from audio).

(Previously: "The belt SHALL publish no telemetry in v1.")

## REMOVED Requirements

### Requirement: Belt publishes no telemetry (clause of Real-time safety)
(Reason: the ring is drawn from telemetry; replaced by the Belt telemetry requirement in `belt-ring`.)

## Unchanged

Radius-to-pitch mapping and Gate-closed silence remain as specified, with the pitch centre now evaluated per grain at its own radius (see `belt-ring` Width to pitch spread); with `beltWidth` = 0 the behaviour is as before.

## MODIFIED (scoped) Requirements

### Requirement: Smooth onset of the pitch centre

The base limit of 0.02 semitones per control chunk on the pitch centre SHALL hold only at the default Count (8) and default Size (200 ms). At other Count or Size values, or with Width above 0, no per-chunk pitch limit is promised beyond the +2.5 octave cap and finite output.

#### Scenario: Smooth onset at defaults only
- GIVEN `beltCount` = 8, `beltSize` = 200 and `beltWidth` = 0
- WHEN `beltRadius` is moved abruptly while the belt sounds
- THEN the pitch centre changes by at most 0.02 semitones per 32-sample chunk

(Previously: the limit applied at any Count and Size.)
