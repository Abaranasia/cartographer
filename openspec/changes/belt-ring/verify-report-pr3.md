# Verify Report: belt-ring PR3 (plugin parameters and ring, phases 7 to 9)

Change: belt-ring, PR3 (branch feat/belt-ring-plugin, uncommitted working tree). Mode: hybrid, Strict TDD. Verdict: **PASS WITH WARNINGS** (0 CRITICAL, 3 WARNING, 3 SUGGESTION).

## Completeness
Phases 7 and 8 and task 9.1 are checked. Task 9.2 is still `[ ]` only because the apply agent stopped at the diff budget; its content is now verified here (ctest counts below) and the user accepted `size:exception`, so the box can be ticked (WARNING W1). Phase 10 (10.1 to 10.6) is manual, unchecked, PENDING (not a defect).

## Execution evidence (Release, run by the verifier)
| Command | Result |
|---|---|
| `cmake --build build-plugin --config Release --target cartographer_plugin_tests` | exit 0 |
| `cmake --build build-plugin --config Release` (ALL_BUILD) | exit 0, but ALL_BUILD does NOT include the plugin (see W2) |
| `cmake --build build-plugin --config Release --target cartographer_plugin` (VST3 + Standalone) | exit 0 |
| `ctest --test-dir build-plugin -C Release` | 100% passed, 297 of 297 (148 s) |
| `ctest --test-dir build -C Release` | 100% passed, 212 of 212 (goldens and `core_links_no_juce` included) |
| Clean rebuild of CartographerPlugin and CartographerPluginTests at /W4 | 0 warnings |
Note: a `--clean-first` of the tests target deleted the core test exe inside build-plugin; rebuilt and the 297 run was repeated clean (the number above is that run).

## Diff size (git add -N ., git diff --stat, git reset -q; no untracked files)
19 files, 848 insertions, 67 deletions = 915 total. Source 221 + tests 584 = 805; excluding only openspec: 849 (791+58). `git diff Source/core` empty. Budget 800 exceeded; user explicitly accepted `size:exception` (informational).

## Spec compliance matrix (all covering tests passed at runtime)
| Requirement / scenario | Evidence | Status |
|---|---|---|
| belt-controls: Count and order (61, first 58 unchanged, last three) | params "IDs are the frozen contract" (expected[58..60]) | COMPLIANT |
| Defaults (8/200/0.006, engine receives them) | "Defaults and ranges", "reach the engine" | COMPLIANT |
| Ranges clamp low and high | "belt-ring parameters reach the engine, clamp..." | COMPLIANT |
| Version hints 54/2/2/3 and three at 4 | "IDs are lowercase, unique and versioned" (frozen literals) | COMPLIANT |
| State round trip 16/90/0.12 | "State round-trips every parameter" | COMPLIANT |
| Legacy 58-parameter blob: defaults and identical render at level 0 | "A 58-parameter state saved before the belt ring..." (drops 3 IDs, stale values reset, renders compared sample by sample, non-silent) | COMPLIANT |
| Presets: Init equals defaults (61), factory presets level 0 and default trio | "Init preset equals the parameter defaults" (1e-4 margin), "Factory presets keep the belt off... Rocks, Size and Width" (8 presets) | COMPLIANT |
| Editor knobs: Belt tab has Level, Radius, Rocks, Size, Width | tabs tests (20 visible, 26 all, 3 sizes) | COMPLIANT |
| object-tabs: Belt tab 5 knobs, fit and no overlap at 760x560, 900x640, 1700x1200 | `[tabs]` cases | COMPLIANT |
| Ring drawing: guide band at level 0, no ghost asteroids, at least 2 px, spans radius +- width | "guide band is always drawn..." | COMPLIANT |
| Asteroids are exactly the live slots at published angle and radius | "Asteroids are exactly the live belt slots..." and "one asteroid per live slot of a real render" | COMPLIANT |
| Draw order below planets and comet | "ring is drawn below the planets and below the comet" (pixel checks; mutation noted in apply-progress) | COMPLIANT |
| Drag sets radius, one gesture, clamp 0.1..0.55, level 0 | "Dragging the ring sets belt_radius in one gesture..." | COMPLIANT |
| Edge grab does not jump | "Grabbing the ring by its edge does not make it jump" | COMPLIANT |
| Planet wins ties (press and wheel) | "Pressing off the ring grabs nothing, and a planet wins the tie", wheel test | COMPLIANT |
| Wheel edits width within 0..0.2, planet wheel edits planet | "The wheel over the ring edits belt_width..." | COMPLIANT |
| Gate dim 0.3+0.7*droneGate (1/0/0.5/out of range), open = 1.0, real render closed vs open | "A closed gate dims asteroids..." and the real-render case | COMPLIANT |
| Ring press selects the Belt tab, planet selection untouched | "Pressing or wheeling over the ring selects the Belt tab..." | COMPLIANT |
| State restore / preset load never switch tab or selection | "Restoring state or loading a preset never switch..." | COMPLIANT |
| Chart only reads telemetry and APVTS | code: `beltAsteroids` loads relaxed atomics and raw APVTS values; no locks, no engine access | COMPLIANT (static) |
| asteroid-belt plugin-facing parts (belt_level, belt_radius, no regressions) | existing belt param tests still pass | COMPLIANT |
| Docs: README Belt Level/Radius/Rocks/Size/Width, ring, gestures, tabs; ROADMAP | README +44, ROADMAP +1 (diff inspected) | COMPLIANT |
| By-ear and by-eye items | Phase 10 | PENDING (manual) |

## Claimed symbols (all present)
IDs `belt_count` (AudioParameterInt 1..24, 8), `belt_size` (40..600, skew centre 200), `belt_width` (0..0.2 step 0.001, skew centre 0.03); `kParameterVersionBeltRing = 4`; `kBeltMaxWidth`; `onBeltPicked`; `beltAsteroids`, `beltBandThickness`, `beltHitReach` (clamp(w*scale,6,14)), `beltAt`, `dragBeltTo`; `palette::belt`. Existing 58 IDs untouched and in order (tests plus diff: only appended).

## AGENTS.md constraints
JUCE only in Source/plugin (core diff empty); IDs appended with a new hint; English only; plugin and core tests green. Warnings as errors: see W2.

## Judgments
(a) Int rounding workaround is correct and complete. `readEngineParams` is the only consumer of `belt_count` (rg confirmed) and rounds with `std::lround`, the same pattern as `scale_mode`, `seed` and `moons`, so the engine always sees an integer and the default density is exactly 40 (tested: `defaults.beltCount == 8.0f`). Host automation and preset loads go through `setValueNotifyingHost` and snap to integers (the Init preset test and legacy-load test observe exactly 8.0 after load); only the construction-time default is 7.9999995, and it never reaches the engine. NaN cannot arise from an int parameter. Residual (cosmetic): the raw APVTS value stays 7.9999995 until first set, so the Init test needs a 1e-4 margin; acceptable.
(b) Warnings as errors do NOT apply to the plugin targets. `Source/plugin/CMakeLists.txt` uses only `juce_recommended_warning_flags` (the vcxproj has WarningLevel 4 and no TreatWarningAsError; the core project has TreatWarningAsError true); tests/plugin the same. A clean rebuild of both shows 0 warnings today, so the code is clean but not enforced. The apply claim "ALL_BUILD ... builds with warnings as errors" is wrong twice: the plugin is `EXCLUDE_FROM_ALL`, so ALL_BUILD does not build it (target is `cartographer_plugin`), and there is no /WX anyway.

## Issues
### CRITICAL
None.
### WARNING
- W1: Task 9.2 is unchecked. Its checks pass now (297/212, size exception accepted); tick it and record the exception in tasks.md. Phase 10 stays open.
- W2: AGENTS.md says first-party warnings are errors, but the plugin and plugin test targets have no /WX (pre-existing design, documented in CMake). The apply-progress statement about ALL_BUILD and warnings as errors is inaccurate and should be corrected. Option: apply /WX to the first-party plugin source files only via `set_source_files_properties`, or update AGENTS.md to say core only.
- W3: Size 849 (excluding openspec) vs 800 budget; accepted by the user as `size:exception`. Informational, listed so archive records it.
### SUGGESTION
- S1: A ring press that never gets a mouseUp (editor destroyed mid-drag) leaves a change gesture open (`beltDragParam_`); consider ending it in the destructor or `mouseExit`/focus loss.
- S2: The new hint line "Ring: drag for radius, wheel for width" sits at height-42, above the existing hint at height-24; judge overlap on small windows in the 10.6 by-eye pass. `beltAsteroids()` allocates a vector per paint (message thread only, reserved; fine).
- S3: Tests inject telemetry with a `const_cast`; acceptable for test code, but a small test-only setter on the processor would be cleaner.

## Strict TDD compliance
| Check | Result | Details |
|---|---|---|
| TDD evidence table present | OK | PR3 table in apply-progress |
| Test files exist | OK | 5/5 plugin test files |
| RED | OK, with caveat | RED recorded as runtime failures against stubs (14 of 47, 3 of 6, 10 of 22 cases) |
| GREEN | OK | all rerun here: 297/297 |
| Triangulation | OK | gate 4 values, both ends of clamps, 3 sizes x 3 tabs, 8 presets |
| Safety net | OK | 269/269 before edits |
Assertion quality: no tautologies or ghost loops found in the diffed tests; assertions are value-based (pixels, parameter values, gesture counts). Mutation check recorded for draw order. Layer: all integration (real processor/editor), none mock-heavy. Coverage tool: not available.

## Regression
Core 212/212 including goldens and `core_links_no_juce`; PR1 core untouched (`git diff Source/core` empty); PR2 tab tests pass within the 297.
