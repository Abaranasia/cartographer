# Verification Report: belt-ring PR1 (core, phases 1-5)

Mode: Strict TDD, hybrid. Branch feat/belt-ring-core, working tree uncommitted. Scope: belt-ring and asteroid-belt delta specs only (belt-controls and object-tabs belong to PR2/PR3).

## Evidence
- Build: `cmake --build build --config Release` OK, warnings-as-errors clean (exit 0).
- Tests: `ctest --test-dir build -C Release` -> 100% tests passed out of 211 (141.6 s), goldens and `core_links_no_juce` included.
- Focused: `build/tests/Release/cartographer_tests "[belt]"` -> All tests passed (6220 assertions in 40 test cases).
- Diff (git add -N, Source+tests): 8 files, 989 insertions, 192 deletions = 1181 changed lines (production ~299, tests ~882). Index restored with git reset -q. Over the 800 budget; user accepted size:exception.

## Completeness
Tasks 1.1-4.8 checked (20/21). 5.1 unchecked by design (budget stop); the user's size:exception resolves it, the box/annotation should be updated.

## Spec compliance (PR1, belt-ring + asteroid-belt delta)
All scenarios have a passing covering test except where noted:
- Level 0 neutrality, goldens, asteroid-belt radius/new-param irrelevance: COMPLIANT (test_belt.cpp 328, 344; goldens in ctest).
- Block sizes {1,7,32,33,4096}, reset: COMPLIANT (382). Main stream 3 draws / belt stream 2 draws incl. full pool: COMPLIANT (grain 283; code: draws precede `if (slot == nullptr) return`).
- Belt length/Solar independence, shared normalisation (share 0 legacy, 8.66): COMPLIANT (346, 269, 672).
- Density 40 default, level scaling, 600 cap, total 800, level<=0.25, NaN: COMPLIANT (118, 203).
- Width/pitch (zero width, spread, Snap step+detune, narrow-width shimmer, Snap 0 exact, radius=pitch source, +2.5 cap): COMPLIANT (402-476).
- Kepler speed, pan x, inner ring narrower: COMPLIANT (595-650).
- Buffer 4.25 s, 600 ms at cap, 40 ms full pitch, deterministic cap: COMPLIANT (497, 508, 382).
- Telemetry: pack/unpack, bounded/finite 60 s, bypass bit-identical, level 0 none live: COMPLIANT (247, 605, 652, 630). Tear-free: by type (single relaxed atomic<uint32_t> store/load); no dedicated concurrent test (acceptable, structural).
- Gate closed (silent, grains move, droneGate 0 / 1): COMPLIANT (663).
- Smooth onset scoped to defaults: COMPLIANT (222). Real-time safety, orbitClock 6 words, JUCE-free: COMPLIANT.
- "Ring shows real grains only" exact equality: PARTIAL, statistical only (see below).
- "within 6 dB vs same density at Solar size" at size 40: spec/measurement mismatch (see below).

## Symbols and constraints
Present: GrainCloud::lastSpawn/spawnAttempts/bufferSamples, Engine::setBeltTelemetry, fillBeltTable, beltEdgesLog2, kMaxGrainDensity=800, kBeltMaxDensity=600, packBeltSlot/unpackBeltSlot (bit 31/30..23/22..11/10..0), EngineTelemetry::beltSlot[kMaxGrains], droneGate reused (no new field). rng_ still 3 draws, beltRng_ (0xA57E) 2 draws before full-pool return. No parameter IDs touched (Source/plugin unmodified). New EngineParams fields read only inside beltLevel>0. No allocation/locks/IO in the new paths (BeltSlot slots[48] on stack, std::array table). Randomness only through Rng.

## TDD compliance
Evidence table present; RED test files exist; GREEN confirmed by the run above; triangulation present for all rows. Note: phases 3 and 4 shared one RED build (documented, justified by cross-file compile dependency).

## Flagged points
(a) 6 dB scenario: with overlap = d*(1-s)*solar + d*s*belt at d=43, s=40/43, solar 220 ms, belt 40 ms: overlap 2.26 vs 9.46 -> 10*log10(4.19) = 6.2 dB. The bound is arithmetically unattainable in general (belt size / Solar size ratio is unbounded: 600 vs 5 ms is far beyond 6 dB). Recommendation: change the SPEC wording, not the implementation (the formula is itself mandated by the spec and gives the +0.4 dB / 8.66 anchor). Suggested wording: "the change versus the all-Solar estimate is 10*log10(all-Solar overlap / overlap) and stays within about 6 dB for belt sizes 80..600 ms at the default Solar size (6.2 dB at 40 ms at the fixed density 43; at Count 8 the overlap is 8.66 at every size)". The test keeps 80 and 600.
(b) Task 4.5 live words: the engine does not expose the pool, so equality is not asserted exactly. snapshot() builds each word from `active && belt` of the very pool slot, so equality holds by construction, and the engine test proves bounds, mean ~Count (20-28 at 24 rocks, 2-4 at 3) and 0 at level 0. This reasonably satisfies the intent ("never beltCount") but not the literal "equals". Close the gap cheaply with a GrainCloud-level test: after process(), count `snapshot()` live entries and compare with the number of active belt grains (e.g. via a per-grain count from lastSpawn or an exact reference), or an Engine test comparing popcount(words) to an exposed diagnostic.

## Issues
CRITICAL: none.
WARNING:
1. Budget: 1181 changed lines vs 800 (accepted size:exception). Update tasks.md 5.1 (check with note) so archive does not see an open core task.
2. 6 dB scenario wording is not satisfiable as written at size 40 (6.2 dB); spec needs amending before archive (point a).
3. "Live words equal live belt grains" verified only statistically (point b); no exact-equality test.
SUGGESTION:
1. Out-of-scope edit in openspec/changes/asteroid-belt/tasks.md (ear-check boxes ticked) is in the working tree; keep it in a separate commit from the PR1 code.
2. Add a tear-free concurrency note or test in PR3 where the editor reads (optional).
3. Strict-TDD safety net / RED evidence is self-reported; commit history will not show the RED state (single uncommitted tree).

## Verdict: PASS WITH WARNINGS (0 CRITICAL, 3 WARNING, 3 SUGGESTION)
