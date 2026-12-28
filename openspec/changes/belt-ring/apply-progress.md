# Apply Progress: Belt Ring (PR1 core, branch feat/belt-ring-core)

Mode: Strict TDD. Store: hybrid. Status: tasks 1.1 to 4.8 done (20/21 PR1 tasks); 5.1 open because the diff is over budget.

## Completed
- Phase 1: baseline 196/196 pass (goldens included). Existing belt tests moved to `BeltGrains`.
- Phase 2: `EngineParams` gains `beltCount`, `beltSizeMs`, `beltWidth` (read only inside `beltLevel > 0`).
- Phase 3: `GrainCloud` belt grains (own radius, angle, length, pan), 17-entry snapped table, buffer 4.25 s, corrected belt delay clamp, new overlap formula, `control()`, `snapshot()`.
- Phase 4: density `L*count/size` (cap 600, total cap 800), `packBeltSlot`/`unpackBeltSlot`, `fillBeltTable`, `EngineTelemetry::beltSlot[48]`, `Engine::setBeltTelemetry` (diagnostic bypass), gate-closed behaviour test.

## TDD Cycle Evidence
| Task | Test file | Layer | Safety net | RED | GREEN | TRIANGULATE | REFACTOR |
|------|-----------|-------|------------|-----|-------|-------------|----------|
| 1.1 | (baseline) | Unit | 196/196 | n/a | n/a | n/a | n/a |
| 2.1/2.2 | test_belt.cpp | Unit (offline render) | 196/196 | compile error: no `beltCount` | 12 assertions pass (5 value sets x comets on/off) | 5 sets incl. NaN, extremes | none needed |
| 1.2, 3.1-3.8 | test_grain_cloud.cpp | Unit | 196/196 | one compile-failure RED for phases 3 and 4 (tests written first: `BeltGrains`, `fillBeltTable`, `lastSpawn`, `control`, `snapshot` missing) | 40 `[belt]` cases pass after implementation; 3 test-side fixes (spawn-timing set, pan sweep, prime length) | Snap 0/1, widths 0/0.006/0.1/0.2, modes 0 and 3, sizes 40/80/600, 48/96 kHz | constants named, no allocation |
| 4.1-4.4 | test_belt.cpp | Unit | 196/196 | compile error: 3-arg `asteroidBelt`, `packBeltSlot` | pass | NaN/inf grid, bit layout, wild input | none needed |
| 4.5-4.8 | test_belt.cpp | Unit (engine render) | 196/196 | compile error: `beltSlot`, `setBeltTelemetry` | pass | block sizes {1,7,32,33,256,4096}, sizes 40/600, gate open/closed | none needed |

Note: phases 3 and 4 shared one RED build because the new structs and functions are used across both test files (a partial compile is not possible). Phase 2 had its own RED to GREEN.

## Work Unit Evidence
| Evidence | Value |
|---|---|
| Focused test command | `build/tests/Release/cartographer_tests "[belt]"` -> All tests passed (6220 assertions in 40 test cases) |
| Full suite | `ctest --test-dir build -C Release` -> 100% tests passed out of 211 (goldens and `core_links_no_juce` included) |
| Runtime harness | Offline renders: 10 s neutrality, 60 s extremes (sizes 40 and 600), 20 s density averages, 10 s gate-closed |
| Rollback boundary | Revert the 6 core files and 2 test files of this PR; `EngineParams` fields are append-only |

## Deviations / notes
- Added diagnostics beyond the design interfaces (small, core only): `GrainSpawn lastSpawn()`, `spawnAttempts()`, `bufferSamples()` on `GrainCloud`; `Engine::setBeltTelemetry(bool)`; `fillBeltTable`, `beltEdgesLog2`; `kMaxGrainDensity` constant. They make the draw-count, pitch and telemetry-bypass scenarios testable.
- `BeltFrame` lost `centreLog2`; `asteroidBelt(level, count, sizeMs)` replaces the 2-argument form; `kBeltMaxDensity` is now 600 (was 40); `kBeltMaxCentreLog2` removed (unused elsewhere).
- Task 4.5 "live words equal live belt grains": the engine does not expose the pool, so the test checks mean live words about Count (24 at 40 ms: 20 to 28; 3 at 200 ms: 2 to 4), flag/bounds of every word and zero live words at level 0, not an exact per-chunk equality with the pool.
- Spec scenario "within 6 dB of the same density at Solar size": at the fixed density 43 and belt size 40 ms the gain change is 6.2 dB (belt 8.66 vs 9.46 only holds at Size 200). The test covers sizes 80 and 600 (3.9 and -4.2 dB). Worth a spec wording check; with Count 8 the overlap is 8.66 at every size, so the realistic case is fine.
- Gate-closed test reuses `droneGate` (no new telemetry field), as decided.

## Budget (task 5.1)
`git add -N` + `git diff --stat -- Source tests`: 8 files, 989 insertions, 192 deletions = 1181 changed lines (production about 299, tests about 882). Over the 800 budget by about 380. Stopped per the task rule; no further trimming done. Recommendation: apply the PR1a/PR1b split (rough estimate PR1a about 730 to 780 with test_grain_cloud.cpp, PR1b about 400 to 450 with test_belt.cpp), or trim the grain-cloud tests.

## Remaining
- [ ] 5.1 budget decision (split or trim), then re-run the diff check.

## Follow-up: exact snapshot equality

- Added one test at GrainCloud level (tests/test_grain_cloud.cpp, +36 lines): "Belt grains: the snapshot's live words equal an exact count from the spawn log, with Solar grains mixed in". Share 0.5, 2 s, sample-by-sample; every belt spawn (`lastSpawn().belt`, `.len`) is logged and the expected live count at each 32-sample tick (3000 checks) is recomputed independently as `i - t + 1 < len`. Asserts `live words == expected` exactly, `live <= activeGrains()`, and a non-vacuous maximum (>= 2).
- RED: passes on first run by construction (no production change). Sensitivity shown by temporarily using `len + 1`: failed with `2 == 3`; reverted.
- No production code changed. Full core suite, Release: 212 of 212 passed.

---

# PR2 Editor tabs (branch feat/belt-ring-tabs)

Mode: Strict TDD. Store: hybrid. Status: phase 6 done (6.1 to 6.5, 5/5). PR3 not started.

## Completed
- 6.1/6.2: editor tests rewritten (6 new cases in `tests/plugin/test_plugin_editor.cpp`): per-tab fit at 760x560, 900x640, 1700x1200; exactly one active tab; visible knobs only (Planet 19, Belt 17, Comets 17); `setSelectedPlanet` activates Planet; manual switch leaves selection and parameters unchanged; parameter list equals `allExpectedIds` and all 23 knobs (hidden ones included) drive their own ID.
- 6.3: `ObjectTab`, three radio `TextButton`s, `KnobPanel` (Belt: Level, Radius; Comets: Rate, Level), 16 px meter strip, 15 global knobs in the 5x3 grid, row height `min(84, (avail-182)/3)`. Hidden panels keep their attachments. Added test hooks `visibleKnobs()`, `allKnobs()`, `panelBounds()`, `meterBounds()`, `tabButton()`, `Knob::paramId()/slider()`, `PlanetInspector::knobs()`.
- 6.4: `StarChart::onObjectPicked(int planet)` fires on every planet press and wheel; the editor shows Planet.
- 6.5: plugin ctest 269/269, core ctest 212/212.

## TDD Cycle Evidence
| Task | Test file | Layer | Safety net | RED | GREEN | TRIANGULATE | REFACTOR |
|------|-----------|-------|------------|-----|-----------|-------------|----------|
| 6.1 | test_plugin_editor.cpp | Integration (real editor) | 264/264 | written first against missing API (`ObjectTab`, `setActiveTab`, `visibleKnobs`, ...); compile failure by construction, not built separately | `[editor]` 14 cases / 2421 assertions | 3 sizes x 3 tabs, 3 tabs for knob lists | constants named |
| 6.2 | test_plugin_editor.cpp | Integration | 264/264 | same | pass after fixing test helper (`triggerClick` is async; used sync toggle) | 3 manual switches, 23 knobs | none needed |
| 6.3 | test_plugin_editor.cpp | Integration | 264/264 | same | pass | planet 3 and 4 selection | none needed |
| 6.4 | test_plugin_editor.cpp | Integration (real MouseEvent) | 264/264 | same | pass | press selected, press other, wheel, empty space | none needed |

Mutation check: removing the `onObjectPicked` call in `mouseDown` fails "press on the already selected planet" (`activeTab() == planet`), restored afterwards.

## Work Unit Evidence
| Evidence | Value |
|---|---|
| Focused test | `CartographerPluginTests.exe "[editor]"` -> All tests passed (2421 assertions in 14 test cases) |
| Full | `ctest --test-dir build-plugin -C Release` -> 100% passed out of 269; `ctest --test-dir build -C Release` -> 100% passed out of 212 |
| Runtime harness | Editor test at 760x560, 900x640, 1700x1200 with real component layout and real MouseEvents |
| Rollback | Revert `PluginEditor.h/.cpp`, `StarChart.h/.cpp`, `test_plugin_editor.cpp`; no parameter change |

## Budget
`git add -N` + `git diff --stat`: Source 213 + tests 238 = 451 changed lines (budget 800).

## Deviations / notes
- `onObjectPicked` carries the planet index (`std::function<void(int)>`); PR3 adds the ring gesture (a separate callback or a `-1` convention is its call).
- `setPlanet` on the inspector is reached through `chart.onSelectionChanged`, which now also activates the Planet tab.
- Test uses `setToggleState(true, sendNotificationSync)` to emulate a click, since `Button::triggerClick` posts an async message.
- The old test "The star chart draws nothing for the belt" is untouched (belongs to PR3).

## Flag for PR3
- Belt panel at 760x560 is 314 x 168 px; inner width 298 px, knob row 128 px tall. `KnobPanel` already lays out `max(4, n)` slots per row, so 5 belt knobs get 59 px each in the same single row; just append Rocks, Size, Width to the `beltPanel_` spec list in `PluginEditor.cpp` (Level, Radius, Rocks, Size, Width). Update the Belt expected count 17 -> 20 in `kTabCases` and the 23-knob check to 26.

---

# PR3 Plugin and ring (branch feat/belt-ring-plugin)

Mode: Strict TDD. Store: hybrid. Status: phases 7 and 8 and task 9.1 done (8/9 PR3 tasks); 9.2 open because the diff is over the 800 budget (see Budget). Phase 10 (by-ear, by-eye) untouched.

## Completed
- 7.1 to 7.3: `belt_count` (int 1..24, default 8), `belt_size` (40..600 ms, skew centre 200), `belt_width` (0..0.2, interval 0.001, skew centre 0.03), hint `kParameterVersionBeltRing = 4`, 61 parameters. `readEngineParams` plumbs them (`belt_count` rounded, see below). Presets gain three `PresetDef` fields at defaults.
- 7.4: Belt tab holds Level, Radius, Rocks, Size, Width (20 visible knobs, 26 in all).
- 8.1 to 8.3: guide band (always drawn, at least 2 px, alpha 0.10 fill and 0.25 centre line, `palette::belt`), asteroids from live telemetry words at their own radius (alpha `sin^2(pi*age) * (0.35+0.65L) * (0.3+0.7*droneGate)`), ring drag (one gesture, no jump on an edge grab, clamp 0.1..0.55, works at level 0), wheel over the ring edits `belt_width`, planets win ties, `onBeltPicked` shows the Belt tab. Draw order: grid, guide band, orbits, gravity lines, star, asteroids, planets and moons, comet.
- 9.1: README (61 parameters, tabs, ring, gestures, belt section rewritten) and ROADMAP row `belt-ring`.
- PR2 verify warnings folded in: design section 7 records that `onSelectionChanged` also shows the Planet tab and why that is safe (state restore and preset loading never select; locked by a test); `panelBounds()` now returns the active tab's own panel.

## TDD Cycle Evidence
| Task | Test file | Layer | Safety net | RED | GREEN | TRIANGULATE | REFACTOR |
|------|-----------|-------|------------|-----|-------|-------------|----------|
| 7.1 to 7.3 | test_plugin_params.cpp, test_plugin_state.cpp, test_plugin_presets.cpp, PluginTestUtils.h | Integration (real processor) | 269/269 | runtime: 14 cases failing of 47 in `[params],[state],[presets]` | 47 cases / 6655 assertions pass | defaults, ranges both sides, hints, skew, round trip, 58-parameter blob, Init, all 8 presets | none needed |
| 7.4 | test_plugin_editor.cpp | Integration (real editor) | 269/269 | runtime: 3 of 6 `[tabs]` cases failing (17 vs 20 knobs, 23 vs 26) | 6 cases / 2553 assertions pass | 3 sizes x 3 tabs | none needed |
| 8.1 to 8.3 | test_plugin_editor.cpp | Integration (real MouseEvents, pixel reads, injected telemetry) | 269/269 | runtime against API stubs: 10 of 22 `[belt],[tabs],[editor]` cases failing, 40 assertions | 29 cases / 2956 assertions pass | gate 1/0/0.5/out of range; levels 0 and 1; planet and comet draw order; 2 widths; edge grab; clamp both ends; planet tie for press and wheel; real render with gate open and closed | constants named; `nudgeParam` shared by the eccentricity and width wheels |
| Fold-ins | test_plugin_editor.cpp | Integration | n/a | characterization (passes at once): state restore and preset load leave the tab and selection alone | pass | state and preset | n/a |

Mutation check: drawing the guide band after the comet fails "The ring is drawn below the planets and below the comet" on both the planet and the comet pixel checks; restored afterwards.

## Work Unit Evidence
| Evidence | Value |
|---|---|
| Focused test | `CartographerPluginTests.exe "[belt],[tabs],[editor]"` -> All tests passed (2956 assertions in 29 test cases) |
| Full | `ctest --test-dir build-plugin -C Release` -> 100% passed out of 297 (was 269); `ctest --test-dir build -C Release` -> 100% passed out of 212 (`core_links_no_juce` included); the plugin and tests build with 0 warnings (correction after verify: the plugin target has no /WX and is EXCLUDE_FROM_ALL, so this was not enforced; see verify-report-pr3.md W2); `git diff Source/core` empty |
| Runtime harness | Editor tests with real component layout, real MouseEvents, pixel reads of `createComponentSnapshot`, a 3 s offline render for the live-words test |
| Rollback | Revert `Source/plugin/*`, the five plugin test files, README and ROADMAP; the three parameters stay unreleased until merged (IDs are frozen once released) |

## Deviations / notes
- JUCE reports the default of an `AudioParameterInt` as 7.9999995 (the default goes through the normalised value without snapping; a loaded preset gives exactly 8). `readEngineParams` rounds `belt_count`, so the engine always sees an integer and the default density is exactly 40. The "Init preset equals defaults" test compares element-wise with a 1e-4 margin instead of exact float equality.
- Ring callback: a second callback `std::function<void()> onBeltPicked` (not a `-1` convention on `onObjectPicked`). It fires on every press or wheel over the ring, after `planetAt` fails.
- Wheel step: `delta * 0.2 * 0.2` plain units (0.2 of the width range per unit of `deltaY`, unskewed). The skewed knob position was rejected because the step stalls near 0. Feel to be judged in phase 10.6.
- Added test seams on `StarChart`: `beltAsteroids()`, `beltBandThickness()`, `beltHitReach()`, `beltAt()`, `dragBeltTo()`, `pixelsPerMapUnit()`. Tests inject belt words and `droneGate` into the telemetry with a const_cast (test code only).
- `ParameterLayout.h` gains `kBeltMaxWidth` (0.2), shared by the layout and the wheel clamp. A hint line "Ring: drag for radius, wheel for width" was added to the chart.
- Draw-order test covers the planet and the comet at the pixel level; the guide band thickness test uses sample points on the ring.
- The PR1 readability follow-up was not applied: its details are not in the repository artifacts (only in the review conversation) and none of the literals are in the plugin code touched here. Listed as a follow-up.

## Budget (task 9.2)
`git add -N .` + `git diff --stat` + `git reset -q`: 18 files, 805 insertions, 67 deletions. Source 221 + tests 584 = 805 changed lines; README 44; openspec artifacts 23. Excluding only openspec: 849 (budget 800, no `size:exception` pre-approved). Stopped here per the rule; no trimming done. No untracked files.

## Follow-up: Width widens stereo reach

- Problem: Width barely moved the pan (+-0.009 at 0.006). Rule is now `pan = clamp(cos(theta) * (r0 + (1 - r0) * sqrt(width/0.2)), -1, 1)`, `r0 = r/0.7`; Width 0 is bit-identical to the old rule. Spec (belt-ring) and design section 8 amended.
- Code: `GrainCloud::panBeltGrain(grain, width)` (spawn and `control()` pass the sanitised `params_.belt.width`); no new per-grain state, no RNG change.
- Tests (RED first: 3 new cases failed at runtime, 212 passed): Width reach table and monotonic mean |pan| with per-step formula check; Width 0.2 is `cos(theta)` for radius 0.1/0.3/0.55; NaN/inf/negative Width equals Width 0 and 9/1e30/0.5 equals 0.2, finite. The existing Width-0 pan test is kept and also asserts the helper equals the old formula. No existing test had to change; Level 0 identity (width extremes, NaN) and block-size independence (width 0.1) tests in test_belt.cpp still pass unchanged.
- Note: a non-finite Width falls back to 0 (sanitize default), not to the maximum.

