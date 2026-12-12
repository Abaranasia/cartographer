# Tasks: Comets

## Review Workload Forecast

| Field | Value |
|-------|-------|
| Estimated changed lines | PR1 ~450, PR2 ~300 (budget 800 per PR) |
| 400-line budget risk | Medium |
| Chained PRs recommended | Yes |
| Suggested split | PR1 core (feat/comets) -> PR2 plugin (feat/comets-plugin, cut from PR1 after commit) |
| Delivery strategy | two stacked PRs |
| Chain strategy | stacked-to-main (PR2 targets PR1 branch) |

Decision needed before apply: No
Chained PRs recommended: Yes
Chain strategy: stacked-to-main
400-line budget risk: Medium

### Suggested Work Units

| Unit | Goal | Likely PR | Focused test command | Runtime harness | Rollback boundary |
|------|------|-----------|----------------------|-----------------|-------------------|
| 1 | CometSystem + Engine integration, off by default | PR 1 | `ctest --test-dir build -C Release -R "comet|golden"` | Offline render in tests (Time Scale 8, rate 1, 40 s) | Revert PR1 (after PR2) |
| 2 | Params, presets, editor, StarChart | PR 2 | `ctest --test-dir build-plugin -C Release -R "plugin"` | Editor test at 760x560 | Revert PR2 alone |

## PR1 Core (branch feat/comets)

### Phase 1: Golden baseline (design step 0; spec: Off by default)
- [x] 1.1 RED/baseline: `tests/test_engine_golden.cpp`, FNV-1a over float bits of 10 s `richParams` render plus gate-closed MIDI case; record hash on CURRENT engine (MSVC Release; SKIP on other compilers). Register in `tests/CMakeLists.txt`. Must be green before any engine edit.

### Phase 2: CometSystem (design steps 1-6)
- [x] 2.1 RED `tests/test_comet.cpp`: rate 0 never spawns, frame exactly neutral (spec: Off by default, Telemetry inactive).
- [x] 2.2 GREEN: create `Source/core/include/cartographer/CometSystem.h` (contracts), `src/CometSystem.cpp` skeleton, register in `Source/core/CMakeLists.txt`.
- [x] 2.3 RED: spawn tests; 10 s initial gap and between passes, one at a time, seed determinism, `reset()` same schedule, comet n identity (spec: Single comet).
- [x] 2.4 GREEN: hazard `rate^2/30`, `mixSeed` streams 0xC0E6/0xC0E7+n, `forceSpawn`, `reseed`, `reset` (design 2, 3, 8).
- [x] 2.5 RED: orbit bounds over 50 seeds, e <= 0.951, pass 20-45 s, halved at Time Scale 2 (+/-1 chunk) (spec: Kepler orbit).
- [x] 2.6 GREEN: orbit, edge anomaly, `ellipseState` position (design 4).
- [x] 2.7 RED: sweep <= 3*level semitones, sign by direction, 1.0 at edges, cutoffOctaves (spec: Doppler).
- [x] 2.8 GREEN: `v`, `w`, `freqMul`, `cutoffOctaves`.
- [x] 2.9 RED: 1 head + <=3 tail bells, <=4 in 10 s at Time Scale 8, none at level 0 (spec: Comet bells).
- [x] 2.10 GREEN: periapsis detection, flash, bell schedule.
- [x] 2.11 RED: grain boost rises then returns to exactly 0; NaN/Inf/dt=0 stay finite (spec: Grain tail, Real-time safety).
- [x] 2.12 GREEN: `grainBoost` decay, input sanitising. REFACTOR: tidy CometSystem, no allocation.

### Phase 3: Engine integration (design step 7)
- [x] 3.1 RED `[comet]` in `tests/test_comet.cpp`: block sizes {1,7,32,33,4096} bit-identical; level 0 == rate 0; rate 0 level 1 == level 0 (spec: Determinism, Level scaling).
- [x] 3.2 RED: bells sound gate-closed; moon pitch unchanged; transpose +7 scales head bell; forced alignment keeps 4 notes; reset equals fresh engine and `decodeOrbitClock` accepts 6 words; finite at extremes 60 s.
- [x] 3.3 GREEN `Engine.h`: include, `cometRate=0`, `cometLevel=0.6`, telemetry fields, `comets_` after `solar_`.
- [x] 3.4 GREEN `Engine.cpp`: `reset()` and `applySeed` hooks; `update` after line 376; `*freqMul` at 388, cutoff at 394; polite bells after moons loop (452); grain offsets 461-464; telemetry stores 472-485.
- [x] 3.5 Confirm 1.1 golden still green. REFACTOR Engine hooks.

### Phase 4: PR1 close
- [x] 4.1 Verify: full `ctest --test-dir build -C Release` (baseline 143/143 plus new) and golden green; build-plugin tree still builds and passes (plugin keeps rate 0).
- [x] 4.2 Commit PR1 (conventional), cut `feat/comets-plugin`.

## PR2 Plugin (branch feat/comets-plugin, base feat/comets)

### Phase 5: Parameters and presets (design step 8)
- [x] 5.1 RED `tests/plugin/PluginTestUtils.h` (`expectedCometIds()` in `allExpectedIds`), `test_plugin_params.cpp`: 56 IDs, order, hints (54 `kParameterVersion`, 2 `kParameterVersionComets`), defaults, engine receives them.
- [x] 5.2 RED `test_plugin_state.cpp`: round trip 0.5/0.2; legacy blob loads rate 0; Init preset equals defaults; factory presets keep comets off.
- [x] 5.3 GREEN `ParameterLayout.h/.cpp`: `kParameterVersionComets=2`, IDs, `pid` overload, `addFloat` hint, append after planet loop.
- [x] 5.4 GREEN `PluginProcessor.h/.cpp`: pointers, `readEngineParams`.
- [x] 5.5 GREEN `PresetManager.cpp`: `PresetDef` fields at defaults, `toValues`.

### Phase 6: Editor and StarChart (design step 9)
- [x] 6.1 RED `test_plugin_editor.cpp`: 17 knobs at 760x560 inside bounds, no overlap via `knobBounds()`; `cometTailEnd` anti-sunward, grows with proximity.
- [x] 6.2 GREEN `PluginEditor.h/.cpp`: two knobs after Seed, 5x4 grid, shared panel-width helper, 56 px text box, `knobBounds()`.
- [x] 6.3 GREEN `StarChart.h/.cpp`, `CartographerLookAndFeel.h`: `palette::comet`, `cometTailEnd`, head/tail/flash after moons only when `cometActive`.

### Phase 7: Docs and close
- [x] 7.1 `README.md` comets section; update `openspec/ROADMAP.md` status.
- [ ] 7.2 Verify: full Release ctest for build-plugin (baseline 200/200 plus new) and build (143/143 plus new); build with warnings as errors.
