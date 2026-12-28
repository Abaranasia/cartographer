# Tasks: Asteroid Belt

## Review Workload Forecast

| Field | Value |
|-------|-------|
| Estimated changed lines | PR1 ~420, PR2 ~155 (total ~575; budget 800 per PR; OpenSpec artifacts excluded) |
| 800-line budget risk | Low (each PR and the combined change fit) |
| Chained PRs recommended | Yes (follows the proposal: core first, then plugin) |
| Suggested split | PR1 core (current branch `feat/comets-plugin` as base, new branch `feat/asteroid-belt`) -> PR2 plugin (`feat/asteroid-belt-plugin`, cut from PR1 after commit) |
| Delivery strategy | two stacked PRs (alternative: one PR of ~575 lines, still under budget) |
| Chain strategy | stacked-to-main (PR2 targets the PR1 branch) |

Decision needed before apply: Yes (minor). The cached delivery default is `single-pr-default`, the proposal says two stacked PRs. Confirm the split (recommended: PR1 changes no default output, so it is a safe rollback boundary) or accept a single ~575-line PR.
Chained PRs recommended: Yes
Chain strategy: stacked-to-main
800-line budget risk: Low

### Suggested Work Units

| Unit | Goal | Likely PR | Focused test command | Runtime harness | Rollback boundary |
|------|------|-----------|----------------------|-----------------|-------------------|
| 1 | AsteroidBelt frame + GrainCloud share/taps + Engine integration, off by default | PR 1 | `ctest --test-dir build -C Release -R "belt|grain|golden|engine"` | Offline renders in tests (60 s extremes, 10 s neutrality) | Revert PR1 (after PR2) |
| 2 | Parameters, version hint 3, presets, 2 knobs, docs | PR 2 | `ctest --test-dir build-plugin -C Release -R "plugin"` | Editor test at 760x560 | Revert PR2 alone |

Tag list in use (do not reuse): `77`, `1000..1011`, `0x4E01/02`, `0x6A41`, `0xC0E6`, `0xC0E7..0x1C0E6`, `0x50EA5`. New: `0xA57E`.

## PR1 Core (branch feat/asteroid-belt)

### Phase 1: Baseline (spec: Neutral when off)
- [x] 1.1 Confirm baseline green before any edit: `ctest --test-dir build -C Release` (existing golden hashes included). Record test count. No code change.
- [x] 1.2 RED `tests/test_belt.cpp` (new, registered in `tests/CMakeLists.txt`): capture a compiler-independent reference helper (render N s with default `EngineParams`, return sample vector) used by later neutrality tests; initial test asserts it is deterministic across two renders (spec: Compiler-independent guard).

### Phase 2: BeltFrame (design: Formulas, Interfaces; spec: Bounded density offset)
- [x] 2.1 RED `tests/test_belt.cpp` `[belt]`: `asteroidBelt(0, c)` returns identity (`densityAdd=0`, `levelAdd=0`, `centreLog2=0`... frame fields exactly neutral); level 1 gives `densityAdd <= 40`, `levelAdd <= 0.25`; both 0 at level 0; NaN/Inf/negative/over-range level and centre are sanitised and finite (spec: Offset bound, Real-time safety).
- [x] 2.2 GREEN: create `Source/core/include/cartographer/AsteroidBelt.h` (`kBeltMaxDensity=40`, `kBeltMaxLevel=0.25`, `BeltFrame`, `asteroidBelt`, `applyBelt`) and `Source/core/src/AsteroidBelt.cpp` (`densityAdd=40L`, `levelAdd=0.25L`, `L=sanitize(level,0,1,0)`); register in `Source/core/CMakeLists.txt`.
- [x] 2.3 RED `[belt]`: `applyBelt` is a no-op when `densityAdd == 0`; with belt on it adds density and level (level capped at 1, never lowered), leaves `sizeMs` and `pitchScatterSemitones` equal, sets `pitchCentreShare = added/total` clamped 0..1 and `pitchCentreLog2` clamped +-2.5; share is computed after Solar and comet terms; belt offset does not vary with flare (spec: Size, scatter untouched; Solar baseline preserved; Comets coexist).
- [x] 2.4 GREEN: append `float pitchCentreLog2 = 0.0f; float pitchCentreShare = 0.0f;` to `GrainParams` (in `Source/core/include/cartographer/GrainCloud.h`), implement `applyBelt` in `AsteroidBelt.cpp`.
- [x] 2.5 RED `[belt]`: effective centre `share * centre` is 0 at level 0, continuous and growing in magnitude at levels 0, 0.001, 0.01, 0.1 (radius 0.1 centre); 0 -> 0.05 over 1 s at 48 kHz moves it <= 0.02 semitones per 32-sample chunk (worst case baseline 3 grains/s, radius 0.1) (spec: Continuity at zero, No step in rendered output).
- [x] 2.6 GREEN: adjust `applyBelt` if needed to satisfy 2.5. REFACTOR: tidy `AsteroidBelt.cpp`, no allocation, constants named.

### Phase 3: GrainCloud share, taps, cap (design: Decisions 1, 2, 5, 6, Pitch-up safety)
- [x] 3.1 RED `tests/test_grain_cloud.cpp`: share 0 with any centre equals default params bit for bit; with centre 0 and scatter 0, share 1 equals share 0 bit for bit (draw order); `activeGrains()` sequence identical for any centre including a full pool; main RNG still draws exactly 3 per spawn attempt, counts equal for centre 0 vs non-zero (spec: Non-belt grains unchanged, Pool full keeps draw order, Pitch centre leaves draws unchanged). Existing grain tests stay green.
- [x] 3.2 GREEN `GrainCloud.h/.cpp`: add `Rng beltRng_` seeded with tag `0xA57E` via `mixSeed` in `prepare`/`reseed` (reset behaviour like `rng_`), one `beltRng_.nextDouble()` draw per spawn attempt, always, before the full-pool return; add `Grain::taps` (default 1).
- [x] 3.3 RED `tests/test_grain_cloud.cpp`: share 1 + centre +1 moves a 440 Hz sine to 880 Hz; centre -1 to 220 Hz; share 0.5 keeps energy at both 440 and 880 Hz; share 0 only 440 Hz (spec: Non-belt grains keep their pitch).
- [x] 3.4 GREEN `GrainCloud.cpp spawn()`: belt grain when `beltRng_.nextDouble() < share`; `inc = min(exp2(min(semis/12 + centre, 2.5)), (mask_ - 16) / (2 * len))`, `taps = max(1, ceil(inc))` capped at 6; other grains keep `inc = exp2(semis/12)`, `taps = 1`.
- [x] 3.5 RED `tests/test_grain_cloud.cpp`: 9 kHz sine at +2 octaves (alias at 12 kHz) is attenuated against the single-tap level; `taps` never exceeds 6; 220 ms grains at the cap with share 1, max centre and upward scatter never cross the write head and output is finite (spec: Anti-alias attenuation, Cap prevents read-head overrun).
- [x] 3.6 GREEN `GrainCloud.cpp process()`: with `taps > 1` average linear-interpolated reads at `pos + ((k + 0.5)/taps - 0.5) * inc`; single-tap path untouched. REFACTOR: tidy spawn/process, no allocation.
- [x] 3.7 Confirm 1.1 baseline (goldens) still green.

### Phase 4: Engine integration (design: Data Flow, File Changes)
- [x] 4.1 RED `tests/test_belt.cpp` `[belt]` engine: level 0 at radii 0.1, 0.3, 0.55 and NaN equals default params sample by sample (10 s, same seed), also with comets on; no SKIP on any compiler (spec: Level zero equals legacy output, Radius irrelevant at level zero, Compiler-independent guard).
- [x] 4.2 RED: block sizes {1, 7, 32, 33, 4096} bit-identical at level 0.8, radius 0.15; `reset()` equals a fresh engine and `decodeOrbitClock` still accepts 6 words; radius 2.0 equals 0.55 and -1.0 equals 0.1, finite (spec: Determinism, Out-of-range radius clamped, Reset leaves clock intact).
- [x] 4.3 RED: radius 0.3 gives centre 0; centre strictly decreasing over radii 0.1, 0.2, 0.3, 0.45, 0.55 at Snap 0, positive below 0.3 and negative above; at Snap > 0 centre non-increasing and equals `xf_.map(orbitToLog2Ratio(r), snap)`; Grains level 0 with belt 1 differs from belt 0; gate closed (Drone Always On off, no key) after tails decay is silent and equals belt 0 render, with noise and bells at 0; belt with comet active, belt 0 equals comets-only render; 60 s at level 1, radius 0.1, max Solar and max Time Scale is finite (spec: Default radius neutral, Monotonic pitch, Snap quantises, Audible with Grains at zero, Gate closed, Comets coexist, Finite at extremes).
- [x] 4.4 GREEN `Source/core/include/cartographer/Engine.h`: include `AsteroidBelt.h`, add `float beltLevel = 0.0f; float beltRadius = 0.3f;` to `EngineParams` after `cometLevel`.
- [x] 4.5 GREEN `Source/core/src/Engine.cpp controlChunk`: sanitise `a = sanitize(beltRadius, kMinOrbitRadius, kMaxOrbitRadius, 0.3)`, `centre = xf_.map(orbitToLog2Ratio(a), snap)`, `asteroidBelt(L, centre)`, `applyBelt(frame, gp)` between the comet block and `grains_.setParams`; skip the block entirely at level 0. No change to `OrbitClock`, no telemetry.
- [x] 4.6 Confirm all of Phase 4 tests plus 1.1 goldens green. REFACTOR Engine hook.

### Phase 5: PR1 close
- [x] 5.1 Verify: full `ctest --test-dir build -C Release` (baseline plus new) including `core_links_no_juce`; build with warnings as errors; build-plugin tree still builds and passes (plugin leaves belt at level 0).
- [x] 5.2 (skipped, see Phase 9; no standalone harness) Manual (by ear), deferred to the PR2 plugin build if no standalone harness exists: see Phase 9.
- [x] 5.3 (skipped: single PR; no commit made per instructions) Commit PR1 (conventional, e.g. `feat(core): add asteroid belt to the grain stream`), cut `feat/asteroid-belt-plugin`.

## PR2 Plugin (branch feat/asteroid-belt-plugin, base feat/asteroid-belt)

### Phase 6: Parameters and presets (spec: belt-controls Parameters, Version hint, State, Presets)
- [x] 6.1 RED `tests/plugin/PluginTestUtils.h` (`expectedBeltIds()` appended to `allExpectedIds`), `tests/plugin/test_plugin_params.cpp`: 58 IDs, first 56 unchanged in order, last two `belt_level`, `belt_radius`; hints (54 `kParameterVersion`, 2 `kParameterVersionComets`, 2 `kParameterVersionBelt = 3`); defaults 0 and 0.3; ranges 0..1 and 0.1..0.55; `readEngineParams` passes both to the engine.
- [x] 6.2 RED `tests/plugin/test_plugin_state.cpp`: round trip 0.5 / 0.2; legacy 56-parameter blob loads `belt_level = 0`, `belt_radius = 0.3` and renders as before; Init preset equals defaults including belt; every factory preset has `belt_level = 0`.
- [x] 6.3 GREEN `Source/plugin/ParameterLayout.h/.cpp`: `kParameterVersionBelt = 3`, IDs, `pid` overload, `addFloat` with hint, append after `comet_level`.
- [x] 6.4 GREEN `Source/plugin/PluginProcessor.h/.cpp`: parameter pointers, `readEngineParams` fills `beltLevel`, `beltRadius`.
- [x] 6.5 GREEN `Source/plugin/PresetManager.cpp`: `PresetDef` fields at defaults, `toValues` emits them.

### Phase 7: Editor (spec: Editor knobs)
- [x] 7.1 RED `tests/plugin/test_plugin_editor.cpp`: 19 knobs at 760x560, all inside bounds, none overlapping each other or the level meter via `knobBounds()`; star chart paints no belt elements and reads no belt telemetry.
- [x] 7.2 GREEN `Source/plugin/PluginEditor.cpp`: specs "Belt Lvl" and "Belt Rad" fill cells 18 and 19; grid and meter unchanged; no `StarChart` change.

### Phase 8: Docs and close
- [x] 8.1 `README.md`: document Belt Level and Belt Radius (pitch via radius, density/level via level, audible with Grains at 0, off by default). `openspec/ROADMAP.md`: update the asteroid belt item status.
- [x] 8.2 Verify: full Release ctest for build-plugin (baseline plus new) and build; warnings as errors; commit PR2 (commit skipped: single PR, changes left in the working tree).

## Phase 9: Manual verification (by ear, before archive)

User reported on 2026-12-28 that the ear check passed (a summary confirmation, not itemized per task). 9.8 was not exercised by hand.

- [x] 9.1 Level 0 sounds identical to the previous release at several radii (A/B against the pre-change build).
- [x] 9.2 Slowly raise Belt Level from 0 with Belt Radius 0.1: no audible step or retune; belt grains appear gradually.
- [x] 9.3 Sweep Belt Radius at level 1: smaller radius is higher, larger lower, 0.3 neutral; with Snap on the sweep is stepped.
- [x] 9.4 Level 1 (40 grains/s, 0.25 level): density feels bounded, no constant pool saturation, no clipping.
- [x] 9.5 Harmony: belt grains over a scale chord with Snap on and off. If off-scale pitches are unacceptable, fallback is snapping the centre to octaves and fifths (record as follow-up).
- [x] 9.6 Aliasing: radius 0.1 with Solar flares; residual aliasing acceptable. If not, narrow the radius range as a follow-up.
- [x] 9.7 Gate closed (Drone Always On off, no key): belt is silent at level 1; Grains level 0 with belt on is still audible.
- [x] 9.8 Reload a DAW project saved before this change: belt off, sound unchanged. (User, 2026-12-28: a preset saved before the belt existed loaded correctly in the standalone. This exercised the preset path, not a DAW project state; the state-restore path is covered by the automated legacy-state test.)
