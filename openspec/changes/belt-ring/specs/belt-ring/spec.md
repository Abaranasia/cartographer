# Belt Ring Specification

## Purpose

A live ring on the star chart where each asteroid is a sounding belt grain: what is drawn and moved is what is heard. Covers the core grain behaviour (belt-owned size, spread, pan, density), telemetry, and chart manipulation. Core parts live in `Source/core` (JUCE-free), drawing and gestures in `Source/plugin`.

Delta against `asteroid-belt` (see `../asteroid-belt/spec.md`): this capability is new; requirements it supersedes there are listed as MODIFIED/REMOVED in that file.

## Requirements

### Requirement: Level 0 neutrality for the new parameters

With `beltLevel` = 0 the engine SHALL render output bit-identical to the default-parameter render for ANY `beltCount`, `beltSize` and `beltWidth` (and any `beltRadius`). The new parameters MUST be read only when `beltLevel` > 0. Existing golden hashes MUST pass unchanged. The proof MUST be compiler-independent (two renders compared sample by sample).

#### Scenario: Extreme values at level zero
- GIVEN `beltLevel` = 0 and (`beltCount`, `beltSize`, `beltWidth`) in {(1, 40, 0), (24, 600, 0.2), (8, 200, 0.006)}
- WHEN 10 s are rendered with the same seed
- THEN every output equals the default-parameter render sample by sample

#### Scenario: Goldens unchanged
- GIVEN an MSVC build
- WHEN the golden-hash tests run
- THEN they pass without hash updates

### Requirement: Determinism and block-size independence

Output MUST be bit-identical for the same Seed and parameters regardless of host block size, including 1, 7, 32, 33 and 4096 samples. All belt motion, telemetry publishing and gain updates SHALL run on the global 32-sample control grid. All randomness MUST come from `cartographer::Rng`. The main grain stream MUST still draw exactly 3 values per spawn attempt (also when the pool is full); the belt's own stream (`beltRng_`, existing tag `0xA57E`, reused) MUST draw exactly 2 values per spawn attempt, always (belt selection, then start angle), regardless of whether the grain is a belt grain and before any full-pool return. Belt grains discard the main-stream pan draw and use the ring-derived pan.

#### Scenario: Block sizes agree
- GIVEN `beltLevel` = 0.8, `beltCount` = 12, `beltSize` = 120, `beltWidth` = 0.1, fixed seed, gate open
- WHEN rendered with block sizes 1, 7, 32, 33, 4096
- THEN all outputs are bit-identical

#### Scenario: Reset reproduces output
- GIVEN a render with the belt active
- WHEN `reset()` is called and the render repeated
- THEN output equals the first render and equals a fresh engine's

#### Scenario: Main stream draw count
- GIVEN the same seed with different `beltCount`, `beltSize`, `beltWidth` values
- WHEN the number of main-stream draws per spawn attempt is counted, including on a full pool
- THEN it is exactly 3 in every case

### Requirement: Belt-owned grain size, pitch spread and pan

Belt grains SHALL own their length, pitch spread and pan. Belt grain length SHALL equal `beltSize`. Belt grains MUST NOT follow Solar's grain size or pitch scatter. Solar Activity SHALL keep ownership of the baseline density, size, scatter and flare of non-belt grains, unchanged. Loudness normalisation SHALL remain shared across all grains: with belt share 0 the legacy overlap formula MUST be used exactly; with share above 0 the overlap estimate SHALL be `density*(1-share)*solarSize + density*share*beltSize`, so belt grains count at their own length. At the defaults with Solar idle the estimate is 8.66 against 9.46 before, about +0.4 dB per grain.

#### Scenario: Belt grain length
- GIVEN `beltLevel` = 1 and `beltSize` = 80 ms, with Solar size and scatter at any value
- WHEN a belt grain is spawned
- THEN its length is 80 ms and its pitch offset does not depend on Solar scatter

#### Scenario: Solar grains unchanged by belt size
- GIVEN belt active, then `beltSize` changed
- WHEN non-belt grains are inspected
- THEN their length, scatter and pitch are unchanged

#### Scenario: Shared normalisation
- GIVEN belt share 0
- WHEN rendered
- THEN output equals the pre-belt-ring render for that state bit for bit (legacy formula)

#### Scenario: Normalisation with belt grains
- GIVEN belt share above 0 and `beltSize` far from Solar size
- WHEN the overlap normalisation is computed
- THEN it follows the formula above with the belt grains' own length, equals 8.66 at the defaults with Solar idle, and total loudness stays within a bounded range (within about 6 dB versus the same density at Solar size for belt sizes 80 to 600 ms at the default Solar size; 6.2 dB at 40 ms at the fixed density 43)

### Requirement: Density from Count and Size

Belt added density SHALL be `beltLevel * beltCount / beltSizeSeconds` grains per second, so `beltCount` is the mean number of live belt grains at Level 1 and Level scales it. The belt added density MUST be at most 600 grains/s. The existing level offset (at most 0.25) and the 48-slot pool bound MUST be preserved. At `beltLevel` = 1, `beltCount` = 8, `beltSize` = 200 ms the density SHALL equal 40 grains/s, the same as the asteroid-belt default.

#### Scenario: Default density
- GIVEN `beltLevel` = 1, `beltCount` = 8, `beltSize` = 200
- WHEN the added density is computed
- THEN it is 40 grains/s

#### Scenario: Level scales count
- GIVEN `beltCount` = 16 and `beltSize` = 200
- WHEN `beltLevel` is 0.5
- THEN the added density is half that at level 1, and 0 at level 0

### Requirement: Density clamp and pool bound

The belt added density MUST be at most 600 grains/s and the total grain density (Solar, comet and belt) MUST be clamped to at most 800 grains/s. With Solar and a comet the total is at most 673 grains/s, below the clamp. The 48-slot pool still bounds cost: mean live grains peak near 32 of 48 slots and a small fraction of spawns (about 0.2%) may be rejected on a full pool. The ring MUST show only real live belt grains, never more than exist, and the engine MUST remain finite.

#### Scenario: Short size with many rocks
- GIVEN `beltLevel` = 1, `beltCount` = 24, `beltSize` = 40
- WHEN the added density is computed
- THEN it is 600 grains/s (not reduced to 200) and the mean live belt grains is about 24

#### Scenario: Total clamp
- GIVEN belt density 600 grains/s plus maximum Solar and a comet
- WHEN the total density is computed
- THEN it is at most 800 grains/s

#### Scenario: Ring shows real grains only
- GIVEN the clamp binding
- WHEN telemetry is read
- THEN the number of belt slots flagged live equals the live belt grains in the pool, never `beltCount`

### Requirement: Width to pitch spread via per-grain radius

Each belt grain SHALL draw a spread value u in [-1, 1] and have its own radius `r = clamp(beltRadius + u * beltWidth, 0.1, 0.55)`. Its pitch SHALL be derived from the same mapping as planets (`orbitToLog2Ratio`, active scale and Snap) evaluated at `r`, and the ring SHALL show that grain at exactly radius `r`. With `beltWidth` = 0 every belt grain has radius `beltRadius`. With Snap above 0 the pitch SHALL be the nearest scale step of a 17-entry table of snapped pitches across the ring edges, plus a detune of up to +-0.5 semitones around that step (the detune weight follows Snap and is 0 at `beltWidth` = 0); the free pitch is computed exactly per spawn. Because the table is coarse, a step boundary MAY be misplaced by up to 1.3 semitones at extreme Width (about 0.2 at radius 0.3, Width 0.04). The +2.5 octave transposition cap MUST still hold, including at the narrowest radius and widest Width.

#### Scenario: Zero width
- GIVEN `beltWidth` = 0
- WHEN belt grains are spawned
- THEN each has radius `beltRadius` and the pitch equals the planet mapping at `beltRadius`

#### Scenario: Width spreads pitch
- GIVEN Snap 0, `beltRadius` = 0.3, `beltWidth` = 0.1
- WHEN many belt grains are spawned
- THEN their radii lie within [0.2, 0.4] and their pitches within the planet-mapping pitches at those radii

#### Scenario: Snap pitch is a step plus bounded detune
- GIVEN Snap 1 with a scale and `beltWidth` = 0.2
- WHEN belt grain pitches are inspected
- THEN each pitch lies within 0.5 semitones of a scale step

#### Scenario: Narrow width at Snap 1 still shimmers
- GIVEN Snap 1, `beltRadius` = 0.3 and `beltWidth` = 0.006 (the default)
- WHEN many belt grains are spawned
- THEN their pitches are not all equal (distinct grain pitches, within 0.5 semitones of one scale step)

#### Scenario: Snap 0 is exact
- GIVEN Snap 0
- WHEN belt grain pitches are inspected
- THEN each equals the planet mapping at the grain's own radius exactly

#### Scenario: Width zero has no detune
- GIVEN Snap 1 and `beltWidth` = 0
- WHEN belt grains are spawned
- THEN every pitch equals the planet mapping at `beltRadius` exactly

#### Scenario: Radius equals pitch source
- GIVEN Snap 0 and any belt grain
- WHEN its published radius is mapped through the planet mapping
- THEN the result equals the pitch it is rendered at

#### Scenario: Cap at the edge
- GIVEN `beltRadius` = 0.1 and `beltWidth` = 0.2
- WHEN rendered
- THEN no belt grain exceeds +2.5 octaves and output is finite

### Requirement: Kepler angular speed and pan following ring x, widened by Width

Each belt grain SHALL move around the ring at an angular speed of `meanMotionTurnsPerSec(r) * Time`, the same Kepler rule as planets, with no separate speed or direction control. Its angle SHALL advance once per 32-sample control chunk and its pan SHALL follow its ring x position, `pan = clamp(cos(theta) * reach, -1, 1)` with `reach = r0 + (1 - r0) * s`, `r0 = r / 0.7` (the grain's own radius) and `s = sqrt(clamp(width / 0.2, 0, 1))`, recomputed every chunk. Width therefore widens the stereo image: at radius 0.3 the reach is about 0.43 at Width 0, 0.53 at 0.006, 0.69 at 0.04 and 1.0 (full sweep) at 0.2. Width 0 MUST equal the former rule `r * cos(theta) / 0.7` exactly. A larger ring yields a wider stereo field. The width is the sanitised belt width (non-finite becomes 0, clamped to 0..0.2) and is read only for live belt grains, so Belt Level 0 output is unchanged.

#### Scenario: Speed follows Time
- GIVEN a belt grain at radius `r`
- WHEN Time scale is doubled
- THEN its angle advances twice as fast per second

#### Scenario: Pan follows x
- GIVEN a belt grain at angle theta and radius `r`
- WHEN its gains are computed
- THEN the pan equals `cos(theta) * (r0 + (1 - r0) * sqrt(width / 0.2))` with `r0 = r / 0.7` (within clamp) and changes from chunk to chunk as the angle advances; at Width 0 this is `r * cos(theta) / 0.7`

#### Scenario: Width widens the stereo reach
- GIVEN a ring at radius 0.3
- WHEN Width goes 0, 0.006, 0.04, 0.2
- THEN the pan reach (peak |pan|) is about 0.43, 0.53, 0.69 and 1.0, mean |pan| grows with Width, and at Width 0.2 the pan is `cos(theta)` whatever the radius

#### Scenario: Width is sanitised
- GIVEN a NaN, infinite or negative Width, or one above 0.2
- WHEN belt grains are panned
- THEN the render equals Width 0 (non-finite, negative) or Width 0.2 (above range) and is finite

#### Scenario: Inner ring is narrower
- GIVEN two rings with `beltRadius` 0.1 and 0.55
- WHEN the pan range over time is measured
- THEN the 0.55 ring covers a wider range than the 0.1 ring

### Requirement: Size and buffer limit

The grain history buffer SHALL hold at least 4.25 s (replacing the 2.5 s guarantee), and the belt delay clamp SHALL be corrected so that `beltSize` 40..600 ms works at the +2.5 octave cap (read speed 5.66x; about 4.19 s of history needed at 600 ms). The read head SHALL never overrun the write head for any combination of `beltSize`, `beltRadius`, `beltWidth` and Snap, and pitch MUST NOT be flattened by clamping where the grain fits. Solar and comet grains keep their existing delay behaviour. The shared Solar `sizeMs` clamp (5..500) is unchanged; belt size is a separate field clamped to 40..600. Any limit MUST be deterministic and independent of host block size.

#### Scenario: Long grain at small radius
- GIVEN `beltLevel` = 1, `beltSize` = 600, `beltRadius` = 0.1, `beltWidth` = 0.2, 48 kHz
- WHEN rendered
- THEN no grain read position crosses the write head and output is finite

#### Scenario: Cap is deterministic
- GIVEN the same state rendered with different block sizes
- WHEN the limit applies
- THEN output is bit-identical

#### Scenario: Cap only where needed
- GIVEN `beltSize` = 40 and `beltRadius` = 0.1
- WHEN rendered
- THEN the grain reaches the full planet-mapping pitch (up to the +2.5 octave cap)

### Requirement: Belt telemetry

The engine SHALL publish belt grain state once per 32-sample control chunk as one packed `std::atomic<uint32_t>` word per pool slot (`kMaxGrains` words), written with relaxed ordering. A word SHALL encode a live-belt flag (bit 31; an all-zero word is an empty slot), grain age 0..255 (8 bits), ring angle (12 bits, 4096 steps per turn) and the grain's absolute radius (11 bits, 2048 steps over 0.1..0.55), not an offset u. The radius published is the one the grain sounds at, so it stays correct while the ring is dragged. Gate state is published through engine telemetry for the chart (see Gate-closed behaviour). A single word MUST be tear-free (one atomic load or store). The audio thread MUST be the only writer; the editor MUST only read. Published values MUST be finite and bounded for all parameter combinations. Publishing MUST NOT change audio state or output.

#### Scenario: Tear-free word
- GIVEN a reader polling while the engine renders
- WHEN a slot word is read
- THEN it decodes to one consistent grain (flag, age, angle, radius) from a single publish

#### Scenario: Bounded and finite
- GIVEN extreme parameters and 60 s of rendering
- WHEN every published word is decoded
- THEN age is in 0..255, angle in [0, 2*pi), radius in [0.1, 0.55], and non-belt or free slots have the flag clear

#### Scenario: Telemetry does not affect audio
- GIVEN two renders, one with the snapshot publisher active and one with it bypassed in a test build
- WHEN compared
- THEN the outputs are bit-identical

#### Scenario: Level zero publishes nothing live
- GIVEN `beltLevel` = 0
- WHEN telemetry is read after rendering
- THEN no slot has the live-belt flag set

### Requirement: Ring drawing

The star chart SHALL draw in this order: grid, guide band, orbits, gravity lines, star, asteroids, planets and moons, comet; the ring is therefore drawn BELOW the planets and above the orbits. It SHALL always draw a faint guide band spanning `beltRadius +- beltWidth` (at least 2 px thick); at level 0 it MUST NOT draw any ghost asteroids. With `beltLevel` > 0 it SHALL draw one asteroid per live belt slot from telemetry at its published angle and its own published radius (correct while the ring is dragged), with alpha following the grain envelope (fade) and size/brightness following `beltLevel`. The ring thickness shown SHALL reflect `beltWidth`. The chart MUST only read telemetry and parameters.

#### Scenario: Guide ring at level zero
- GIVEN `beltLevel` = 0
- WHEN the star chart paints
- THEN a faint ring at `beltRadius` is drawn and no asteroid is drawn

#### Scenario: Asteroids are live grains
- GIVEN `beltLevel` > 0 and telemetry with N live belt slots
- WHEN the chart paints
- THEN exactly N asteroids are drawn, each at its published angle and radius

#### Scenario: Draw order
- GIVEN a planet and comet overlapping the ring
- WHEN the chart paints
- THEN the ring is drawn below the planets and below the comet

### Requirement: Drag the ring for radius

The user SHALL be able to drag the ring on the chart to set `beltRadius`, using a hit-test annulus around the ring, a gesture begin/end and `setValueNotifyingHost`, the same pattern as planet drag. The ring SHALL be draggable at level 0. Planets MUST win hit-test ties where the ring crosses a planet's hit area. The value MUST clamp to [0.1, 0.55].

#### Scenario: Drag sets radius
- GIVEN the editor and `beltRadius` = 0.3
- WHEN the ring is dragged to a point at radius 0.45
- THEN `beltRadius` becomes 0.45 and a gesture begin and end are issued

#### Scenario: Drag at level zero
- GIVEN `beltLevel` = 0
- WHEN the guide ring is dragged
- THEN `beltRadius` changes

#### Scenario: Planet wins ties
- GIVEN a planet whose hit area overlaps the ring
- WHEN the overlapping point is pressed
- THEN the planet is picked and `beltRadius` is unchanged

#### Scenario: Clamped
- GIVEN a drag outside [0.1, 0.55]
- WHEN released
- THEN `beltRadius` is clamped to the range

### Requirement: Wheel for width

The mouse wheel over the ring SHALL edit `beltWidth` (gesture begin/end, `setValueNotifyingHost`), clamped to [0, 0.2], mirroring the planet eccentricity wheel. The wheel over a planet MUST still edit that planet.

#### Scenario: Wheel widens
- GIVEN the pointer over the ring and `beltWidth` = 0.05
- WHEN the wheel scrolls up
- THEN `beltWidth` increases and stays within [0, 0.2]

#### Scenario: Wheel on planet
- GIVEN the pointer over a planet that overlaps the ring
- WHEN the wheel scrolls
- THEN the planet is edited, not the belt

### Requirement: Gate-closed behaviour

With the drone gate closed the belt remains silent (see `asteroid-belt`). Asteroids SHALL keep moving (spawning and motion are not stopped, so the random sequence is unchanged) and SHALL be drawn dimmed to 30% of their normal alpha: alpha is scaled by `0.3 + 0.7*droneGate`. The chart MUST read the drone gate from engine telemetry (a gate flag is published for this purpose). No audible output may result.

#### Scenario: Gate closed dims asteroids
- GIVEN Drone Always On off, no note, `beltLevel` = 1
- WHEN rendered and the chart paints
- THEN the output is silent, asteroids still move between paints, and they are drawn at 30% of their open-gate alpha

#### Scenario: Gate open is undimmed
- GIVEN the gate fully open
- WHEN the chart paints
- THEN asteroid alpha is at its full value (factor 1.0)

### Requirement: Real-time safety

Process paths (grain spawn, control tick, snapshot, publish) MUST NOT allocate, lock, perform file IO or throw. Output MUST be finite for all parameter combinations. Belt state SHALL be transient and restarted at `prepare()` and `reset()`. `orbitClock` MUST remain exactly 6 words. The core MUST remain JUCE-free.

#### Scenario: Finite at extremes
- GIVEN `beltLevel` = 1, `beltCount` = 24, `beltSize` = 40 and 600, `beltWidth` = 0.2, `beltRadius` = 0.1, maximum Solar Activity and Time Scale
- WHEN 60 s are rendered
- THEN every sample is finite

#### Scenario: JUCE-free core
- GIVEN the core target
- WHEN `core_links_no_juce` runs
- THEN it passes
