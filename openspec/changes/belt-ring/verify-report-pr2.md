# Verify Report: belt-ring PR2 (editor tabs, phase 6)

Branch feat/belt-ring-tabs (uncommitted, base 4e3a42a). Mode: Strict TDD, hybrid. Verdict: PASS WITH WARNINGS.
Scope: object-tabs spec, design section 7, tasks phase 6. Ring, belt_count/size/width and core belong to PR1/PR3.

## Completeness
Tasks 6.1 to 6.5: 5/5 checked. No unchecked task.

## Runtime evidence (Release, run by verifier)
| Command | Result |
|---|---|
| `cmake --build build-plugin --config Release --target cartographer_plugin_tests` | exit 0, CartographerPluginTests.exe rebuilt |
| `ctest --test-dir build-plugin -C Release` | 100% passed, 269/269 |
| `ctest --test-dir build -C Release` | 100% passed, 212/212 (core_links_no_juce included) |
| `CartographerPluginTests.exe "[editor]"` | All passed, 2421 assertions in 14 test cases |

## Diff size
`git add -N .` + `git diff --stat` + `git reset -q`: 7 files, 458 insertions, 45 deletions = 503 lines total.
Source 213 (PluginEditor.cpp 163, .h 45, StarChart.cpp 2, .h 3) + test 238 = 451 code/test lines; openspec docs 52. No untracked files. Under the 800 budget. `git diff Source/core` empty.

## Spec compliance (object-tabs)
| Requirement / scenario | Test | Result |
|---|---|---|
| Tabs present, exactly one active | "Exactly one tab is active and knobBounds lists only the visible knobs" | COMPLIANT |
| Belt tab contents (five knobs) | test asserts Level+Radius only | DEFERRED to PR3 (spec says 5; PR2 holds 2 by plan, flagged in tasks/apply-progress) |
| Hidden tab excluded | same case; ids of other tabs absent | COMPLIANT |
| Planet inspector via setPlanet | "setPlanet through the chart activates the Planet tab" | COMPLIANT |
| Minimum size per tab / larger size | "Every tab fits at 760x560, 900x640 and 1700x1200" (panel >= 150, meter 16 px, bounds, no overlap) | COMPLIANT |
| Ring selects Belt | n/a | PR3 |
| Planet selects Planet (incl. already selected, wheel, empty space) | "Pressing or wheeling over a planet..." 4 sections | COMPLIANT |
| Manual switch leaves chart and params | "Switching tabs by hand..." | COMPLIANT |
| Parameter set/attachments unchanged | "The tabs add no parameters..." (ids == allExpectedIds; all 23 knobs drive own ID) | COMPLIANT |

## Correctness checks
- Symbols exist: ObjectTab, KnobPanel, StarChart::onObjectPicked, setActiveTab, visibleKnobs, allKnobs, knobBounds (visible only, editor coords), meter strip 16 px (kMeterStripWidth, asserted).
- AGENTS.md: JUCE only in Source/plugin; no core change; no ParameterLayout change; IDs equal allExpectedIds (no add/rename/reorder). Knob IDs reused unchanged (belt_*/comet_*).
- Hidden panels: addChildComponent keeps Knob attachments alive (setVisible only); test sets sliders on hidden knobs and parameters follow.
- Thread safety: setActiveTab/onObjectPicked/onSelectionChanged only called from mouse handlers and the editor constructor on the message thread; setSelectedPlanet has no other callers; no audio-thread access; callbacks cleared in destructor.
- Design: 15 global knobs 5x3, row height min(84,(avail-182)/3), tab strip then panel: matches section 7. Active tab not persisted: matches.

## TDD compliance
Evidence table present; test file exists; GREEN confirmed by execution; triangulation 3 sizes x 3 tabs, 3 planet/tab cases, 4 gesture sections; safety net 264/264 stated. Mutation check on onObjectPicked recorded.
Assertion audit: no tautologies; loops over `own` and `boxes` are guarded by REQUIRE on the size; no ghost loops. Mock use none.

## Issues
CRITICAL: none.

WARNING
1. RED for 6.1-6.3 is compile failure by construction only (new API absent), no failing runtime run. Acceptable as RED for new-API tests, but behavior was never seen failing for the layout and visibility assertions. 6.4 is compensated by the recorded mutation check. Judgment: accept, no rework needed.
2. `chart.onSelectionChanged` now also calls setActiveTab(planet). Design only says onObjectPicked drives tab following. Needed for the spec scenario "setPlanet activates Planet" and harmless today (only mouse handlers call setSelectedPlanet), but any future programmatic selection (state restore, automation) will steal the tab. Judgment: accept; update design section 7 to record it, and revisit in PR3 when the ring has no planet index.
3. Spec scenario "Belt tab contents" requires five knobs; PR2 shows two. Planned and documented, must be closed in PR3 (17->20, 23->26 in tests).

SUGGESTION
1. Tab buttons' bounds are not asserted inside the editor/non-overlapping with the panel in the fit test (spec lists knobs, meter, panel only).
2. `panelBounds()` returns inspector_ bounds (all panels share it); fine, but panelBounds on a hidden panel is a latent trap if panels ever diverge.
3. The 8% extra: onObjectPicked(int) has no ring signature; PR3 decides (already noted).

Verdict: PASS WITH WARNINGS (0 CRITICAL, 3 WARNING, 3 SUGGESTION).
