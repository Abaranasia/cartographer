# Apply Progress: asteroid-belt

Mode: Strict TDD. Delivery: ONE single PR (core + plugin together). The PR1/PR2 boundary tasks 5.2 (by-ear, deferred to
Phase 9) and 5.3 (commit PR1, cut the plugin branch) were skipped; 8.2 commit also skipped (no commits per instruction).
Phases 1-8 complete (33 tasks). Phase 9 (by-ear checks) left unchecked.

## TDD Cycle Evidence

| Task | Test file | Layer | Safety net | RED | GREEN | TRIANGULATE | REFACTOR |
|---|---|---|---|---|---|---|---|
| 1.1 | (baseline) | - | 171/171 | - | - | - | - |
| 1.2 | tests/test_belt.cpp | Unit | N/A (new) | Written (header missing, compile error) | 10/10 [belt] | 2 cases (same seed equal, other seed differs) | None needed |
| 2.1-2.6 | tests/test_belt.cpp | Unit | N/A (new) | Compile error (AsteroidBelt.h missing) | 10/10 after fixing one wrong expectation (Inf centre sanitises to 0) | Several inputs per behaviour (levels, centres, Solar states) | Constants named, no allocation |
| 3.1 | tests/test_grain_cloud.cpp | Unit | 7/7 | Written; guard tests pass vacuously until the belt branch exists (documented) | Passed | share 0/0.3/1, centres, full pool | - |
| 3.2-3.4 | tests/test_grain_cloud.cpp | Unit | 7/7 | up/down/half-share tests FAILED before spawn() change | Passed after band-energy measure (single FFT bin was too noisy) | 4 cases | - |
| 3.5-3.6 | tests/test_grain_cloud.cpp | Unit | 7/7 | taps == 4 and cap tests FAILED (2 test cases failed, 6 assertions) | Passed | 9 kHz alias, scatter 24 at cap, 220/500 ms | readLinear() helper shared by both paths |
| 4.1-4.6 | tests/test_belt.cpp | Integration (engine) | 171/171 + grain | Compile error (EngineParams lacked belt fields) | Passed after replacing the centroid check with a peak-frequency check | radii, snap 0/1, comets, gate open/closed | Engine hook is 4 lines |
| 6.1-6.5 | tests/plugin/test_plugin_params/state/presets.cpp | Integration | 40 passed before | 13 test cases failed (38 assertions) | 53/53 selected | round trip, legacy blob, factory presets | - |
| 7.1-7.2 | tests/plugin/test_plugin_editor.cpp | Integration | included above | Failed (17 knobs, parameters missing) | Passed | 3 editor sizes; belt vs no belt chart pixel equality | - |
| 8.1 | docs | - | - | N/A | - | - | - |

## Work Unit Evidence

| Evidence | Value |
|---|---|
| Focused test command | `build/tests/Release/cartographer_tests "[belt],[grain],[golden],[engine]"` all pass; `build-plugin/tests/plugin/Release/CartographerPluginTests "[belt],[params],[presets],[state],[editor]"` 53 test cases pass |
| Full suites | `ctest --test-dir build -C Release`: 196/196 passed (171 baseline + 25 new). `ctest --test-dir build-plugin -C Release`: 264/264 passed (includes core and `core_links_no_juce`) |
| Runtime harness | Offline engine renders in tests (60 s extremes, 10 s neutrality, block sizes 1/7/32/33) |
| Rollback boundary | Plugin: ParameterLayout, PluginProcessor, PresetManager, PluginEditor, tests/plugin, README; core: AsteroidBelt, GrainCloud, Engine, tests |

## Deviations from design

1. `GrainCloud` gained two spawn-time diagnostics, `maxTapsSpawned()` and `readMarginSamples()`, so the "taps never exceed 6" and
   "never crosses the write head" scenarios can be tested directly. No process-path cost.
2. Engine-level pitch is verified by the spectral peak of a grains-only render (belt telemetry does not exist in v1); the
   mapping properties (0 at 0.3, strictly decreasing at Snap 0, non-increasing when snapped) are asserted on
   `ModeCrossfader::map(orbitToLog2Ratio(r), snap)`, the exact expression the engine uses.
3. Pitch-up checks use band energy (+-24 Hz) instead of a single bin: grains start at random phases so one bin is noisy.
4. Non-finite centre sanitises to 0 (not to the cap), consistent with `sanitize()`.

## Issues

- Changed lines are over the 800 budget: see the return summary.
- Phase 9 (by-ear) is not done.
