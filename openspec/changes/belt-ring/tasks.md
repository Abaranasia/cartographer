# Tasks: Belt Ring

## Review Workload Forecast

| Field | Value |
|-------|-------|
| Estimated changed lines | PR1 ~660, PR2 ~310, PR3 ~520 (total ~1490; budget 800 per PR; tests included, OpenSpec artifacts excluded) |
| 800-line budget risk | Medium (PR1 has about 140 lines of headroom; PR2 and PR3 are Low) |
| Chained PRs recommended | Yes |
| Suggested split | PR1 core -> PR2 editor tabs -> PR3 plugin and ring |
| Delivery strategy | auto-chain |
| Chain strategy | stacked-to-main (PR1 base = `feat/asteroid-belt` or main once merged; PR2 base = PR1 branch; PR3 base = PR2 branch) |

Decision needed before apply: No
Chained PRs recommended: Yes
Chain strategy: stacked-to-main
800-line budget risk: Medium

Dependency: the `asteroid-belt` change MUST be archived (specs merged into `openspec/specs/`) before these deltas are applied or archived.

Gate flag telemetry field (decided): reuse the existing `EngineTelemetry::droneGate` (`std::atomic<float>`, 0 closed .. 1 open). The chart alpha factor `0.3 + 0.7*droneGate` needs the level, not a boolean, so it fades with the gate. No new field, no new atomic. Task 4.7 locks it with a test.

PR1 trim plan if the forecast exceeds 800: split into PR1a (GrainCloud, buffer, pitch table, `BeltGrains`; about 430) and PR1b (AsteroidBelt density, `packBeltSlot`, Engine publish, telemetry tests; about 230). PR1a leaves Engine feeding the new struct with defaults, so the render stays valid. Cheaper first trims: keep tests table-driven, and do not add new test helpers beyond one render helper.

### Suggested Work Units

| Unit | Goal | Likely PR | Focused test command | Runtime harness | Rollback boundary |
|------|------|-----------|----------------------|-----------------|-------------------|
| 1 | Belt grain state, buffer, pitch table, density, telemetry, Engine publish | PR 1 | `ctest --test-dir build -C Release -R "belt|grain|golden|engine"` | Offline renders (10 s neutrality, 60 s extremes) | Revert PR1 last; it alone changes how an active belt sounds |
| 2 | Tab strip, per-tab `knobBounds`, meter strip, tab follows chart | PR 2 | `ctest --test-dir build-plugin -C Release -R "plugin_editor"` | Editor test at 760x560, 900x640, 1700x1200 | Revert PR2 alone; no parameter change |
| 3 | 3 parameters, ring drawing, drag, wheel, docs | PR 3 | `ctest --test-dir build-plugin -C Release -R "plugin"` | Editor paint and drag tests; by-ear list | Revert PR3 alone; IDs stay once released |

## PR1 Core (branch feat/belt-ring-core)

### Phase 1: Baseline
- [x] 1.1 Run `ctest --test-dir build -C Release`; record the test count and that goldens pass. No code change.
- [x] 1.2 RED `tests/test_belt.cpp`, `tests/test_grain_cloud.cpp`: move existing belt tests to the `BeltGrains` struct (does not compile yet) and keep their assertions.

### Phase 2: Level 0 neutrality (spec: belt-ring Level 0 neutrality)
- [x] 2.1 RED `tests/test_belt.cpp`: level 0 with (count, size, width) in {(1,40,0), (24,600,0.2), (8,200,0.006)}, NaN values and radii 0.1/0.3/0.55/NaN equals the default render sample by sample (10 s), comets on and off.
- [x] 2.2 GREEN `Engine.h`: append `beltCount = 8`, `beltSizeMs = 200`, `beltWidth = 0.006` to `EngineParams`; read them only inside `beltLevel > 0` in `Engine.cpp`.

### Phase 3: GrainCloud (spec: Belt-owned size, Width pitch, Kepler, Size and buffer)
- [x] 3.1 RED `tests/test_grain_cloud.cpp`: `rng_` draws 3 and `beltRng_` draws 2 per attempt including a full pool; spawn timing is independent of radius, width and snap.
- [x] 3.2 RED: belt length equals Size and ignores Solar scatter; Solar grains unchanged by belt size; `reset()` equals a fresh engine.
- [x] 3.3 RED: pitch exact at Snap 0 (radius equals pitch source); within 0.5 semis of a scale step at Snap 1; exact with no detune at Width 0; default Width at Snap 1 still gives distinct pitches; +2.5 octave cap at radius 0.1, Width 0.2.
- [x] 3.4 RED: buffer at least 4.25 s (262144 at 48 kHz, 524288 at 96 kHz); 600 ms at the cap has read margin >= 0 and pitch not flattened; 40 ms at radius 0.1 reaches the full pitch.
- [x] 3.5 RED: angle rate doubles with Time; pan equals `r*cos(theta)/0.7` clamped and changes per chunk; the 0.55 ring pans wider than the 0.1 ring.
- [x] 3.6 RED: share 0 equals the legacy loudness bit for bit; overlap is 8.66 at defaults with Solar idle; belt size far from Solar size stays within 6 dB.
- [x] 3.7 GREEN `Source/core/include/cartographer/GrainCloud.h` and `Source/core/src/GrainCloud.cpp`: `BeltGrains` (replaces `pitchCentreLog2/Share`), `BeltSlot`, per-grain radius/angle/length/pan, `control()`, `snapshot()`, 17-entry `snappedLog2` use with detune `d = min(0.5/12, (hi-lo)/2)`, buffer to 262144/524288, belt delay clamp `mask_ - 8 - len*max(0, 1-inc)`.
- [x] 3.8 REFACTOR: tidy spawn and process, no allocation, named constants.

### Phase 4: Belt density, telemetry, Engine (spec: Density, Telemetry, Real-time safety)
- [x] 4.1 RED `tests/test_belt.cpp`: density `L*count/size`, 40 at defaults, half at level 0.5, 600 cap, total 800 cap, level offset <= 0.25, NaN sanitised.
- [x] 4.2 GREEN `Source/core/src/AsteroidBelt.cpp`, `Source/core/include/cartographer/AsteroidBelt.h`: new density and clamps; density clamp 200 -> 800 in `GrainCloud`/`Engine`.
- [x] 4.3 RED: `packBeltSlot`/`unpackBeltSlot` round trip (bit 31 live, 8 age, 12 angle, 11 radius); zero word is empty.
- [x] 4.4 GREEN: implement pack and unpack in `AsteroidBelt.h/.cpp`.
- [x] 4.5 RED `tests/test_belt.cpp` engine: block sizes {1,7,32,33,4096} bit-identical; reset equals fresh; 60 s extremes finite; telemetry bounded (age 0..255, radius 0.1..0.55); no live word at level 0; live words equal live belt grains; 24 rocks at 40 ms average about 24 live; telemetry bypass leaves audio identical; `orbitClock` stays 6 words.
- [x] 4.6 GREEN `Engine.h/.cpp`: `beltSlot[kMaxGrains]` atomics, publish per chunk, zero in `reset()`, `control()` after `setParams`, 17-entry table once per chunk when `beltLevel > 0`.
- [x] 4.7 RED/GREEN: gate closed (Drone Always On off, no key) is silent, grains keep moving, and `droneGate` reaches 0; open gate reads 1.
- [x] 4.8 Amend the smooth-onset test: 0.02 semis per chunk only at Count 8, Size 200, Width 0.

### Phase 5: PR1 close
- [x] 5.1 (ctest 211/211 pass; diff 1181 lines, over budget; user accepted size:exception for PR1 on 2026-12-28, so no split) Full Release ctest, MSVC goldens unchanged, `core_links_no_juce`, warnings as errors; `git diff --stat` stays under 800 lines (else apply the trim plan).

## PR2 Editor tabs (branch feat/belt-ring-tabs, base PR1)

### Phase 6: Tabs (spec: object-tabs)
- [x] 6.1 RED `tests/plugin/test_plugin_editor.cpp`: rewrite knob tests. Per tab at 760x560, 900x640, 1700x1200: knobs, meter and panel inside bounds, no overlap, panel >= 150 px at 760x560; `knobBounds()` has Planet 19, Comets 17, no hidden-tab knobs; exactly one tab active; `setPlanet(i)` activates Planet.
- [x] 6.2 RED: manual tab switch leaves chart selection and parameters unchanged; the parameter set and attachments equal the baseline.
- [x] 6.3 GREEN `Source/plugin/PluginEditor.h/.cpp`: `ObjectTab` enum, 3 radio `TextButton`s, Belt and Comets `KnobPanel`, 16 px meter strip, row height `min(84, (available-182)/3)`; hidden panels keep attachments. Belt panel holds Level and Radius only until PR3.
- [x] 6.4 RED/GREEN: `StarChart.h/.cpp` `onObjectPicked` callback on every planet press or wheel (including the selected planet); editor switches to Planet. Test: clicking the selected planet leaves the Belt tab.
- [x] 6.5 (plugin ctest 269/269, core 212/212; PR2 diff 451 changed lines) Full plugin ctest; diff under 800 lines.

## PR3 Plugin and ring (branch feat/belt-ring-plugin, base PR2)

### Phase 7: Parameters (spec: belt-controls)
- [x] 7.1 RED `tests/plugin/PluginTestUtils.h`, `test_plugin_params.cpp`: 61 IDs, first 58 unchanged, last `belt_count`, `belt_size`, `belt_width`; hints 54/2/2/3 and three at 4; defaults 8/200/0.006; ranges clamp; engine receives them.
- [x] 7.2 RED `test_plugin_state.cpp`: round trip 16/90/0.12; 58-parameter blob loads defaults and renders as before at level 0; Init equals defaults; every factory preset at level 0 and default new fields.
- [x] 7.3 GREEN `Source/plugin/ParameterLayout.h/.cpp` (`kParameterVersionBeltRing = 4`; `belt_size` skew centre 200, `belt_width` skew 0.03, 3 decimals), `PluginProcessor.h/.cpp`, `PresetManager.cpp`.
- [x] 7.4 GREEN `PluginEditor.cpp`: Belt tab gains Rocks, Size, Width (20 knobs); test at all three sizes.

### Phase 8: Ring (spec: belt-ring Ring drawing, drag, wheel, gate)
- [x] 8.1 RED `tests/plugin/*`: replace "draws nothing for the belt": guide band at level 0 without asteroids; N live slots draw N asteroids at their published angle and radius; draw order below planets and comet; alpha factor 0.3 closed and 1.0 open from `droneGate`.
- [x] 8.2 RED: ring drag sets radius, one gesture, clamps 0.1..0.55, no jump on an edge grab, works at level 0; planet wins ties; wheel edits width within 0..0.2; wheel on a planet edits the planet; ring press selects the Belt tab.
- [x] 8.3 GREEN `StarChart.h/.cpp`, `CartographerLookAndFeel.h` (`palette::belt`): guide band, asteroids, `beltAt` (`clamp(w*scale, 6, 14)` px, after `planetAt`), `dragBeltTo`, wheel; `PluginEditor.cpp` hooks `onObjectPicked`.

### Phase 9: Docs and close
- [x] 9.1 `README.md`: Belt Level, Radius, Rocks, Size, Width, ring, drag and wheel, tabs. `openspec/ROADMAP.md`: mark belt-ring shipped.
- [x] 9.2 Full plugin and core ctest (297/297 and 212/212, verified independently), diff 849 lines excluding openspec: over the 800 budget, size:exception accepted by the user on 2026-12-28. Note: warnings are enforced as errors only on cartographer_core; the plugin builds at /W4 without /WX (see verify-report-pr3.md W2).

## Phase 10: Manual by-ear and by-eye checks (before archive)

- [x] 10.1 (user, 2026-12-28: sounds fine; after the Width pan-widening follow-up d7bbaa0 "it sounds better now"; not itemised for Solar 0 vs 0.3) New defaults against the approved belt, Solar at 0 and 0.3: narrower stereo image (pan +-0.43 at radius 0.3, +-0.14 at 0.1, against +-0.8), Width 0.006 shimmer, Snap 1 shimmer.
- [x] 10.2 (user, 2026-12-28: ok) Long grains: Size 600 at radius 0.1, Width 0.2 (3.4 to 4.2 s lag); no pitch flattening or clicks.
- [x] 10.3 (user, 2026-12-28: ok) Rocks 24 at Size 40: density and loudness acceptable, no clipping.
- [x] 10.4 (user, 2026-12-28: ok, detune limit kept at +-0.5 semitones) Snap 1 with wide Width: the +-0.5 semis detune is pleasant (fallback: set the limit to 0).
- [x] 10.5 (user, 2026-12-28: ring and dimming work as expected) Gate closed: asteroids dim to 30%, keep moving, belt silent.
- [x] 10.6 (user, 2026-12-28: gestures work as expected and the layout is excellent; the Time 1 twinkle was not specifically checked) Ring drag feel: edge grab, tie with a planet, wheel width, tab switching; at Time 1 the ring twinkles rather than orbits.
