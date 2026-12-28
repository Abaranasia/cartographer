# Exploration: belt-ring

## 1. Current state (verified)

- **Belt audio.** `AsteroidBelt` is a stateless frame. `Engine::controlChunk` (Engine.cpp:496-500) applies it only when `beltLevel > 0`. It adds 40*L grains/s and 0.25*L level, and marks a share of spawned grains as belt grains.
- **Belt pitch.** Belt grains get a pitch centre from `xf_.map(orbitToLog2Ratio(R))`, capped at +2.5 octaves.
- **Belt grain length and scatter.** Belt grains use Solar's size and scatter. `GrainCloud::spawn` draws 3 values from `rng_` and 1 from `beltRng_`, always.
- **Only about 9 belt grains are alive at once** (40 grains/s times 0.22 s at idle Solar), so a ring of up to 48 asteroids would never be full. The belt needs its own size and density to be drawable.
- **Telemetry today.** `EngineTelemetry` is relaxed scalar atomics, with a single comet head (`cometX/Y/R/proximity/flash`). Nothing from `GrainCloud` is published.
- **Pool slots.** Slots are first-fit, so a slot's identity flickers as grains end and new ones reuse it. The Hann window gives a natural fade, so alpha = envelope hides the swap.
- **StarChart.** `paint()` runs on a 30 Hz timer and reads telemetry and parameters. `planetAt` and `dragPlanetTo` (via `solveDrop`) show the drag pattern: gesture begin/end plus `setValueNotifyingHost`. The wheel over a planet edits eccentricity.
- **Editor layout.** 5x4 grid: 19 knobs plus the meter in the last cell. At 760x560 the right panel is 330 px wide, so cells are 66x74. The planet inspector has a 150 px minimum height under the grid.
- **Tests that will change** (`tests/plugin/test_plugin_editor.cpp`): the `knobBounds().size() == 19` non-overlap test (line 84); "The star chart draws nothing for the belt" (line 170), which becomes wrong once the ring is always visible; the parameter ID/count/order tests (58 becomes 61).

## 2. Proposed parameters

Existing parameters keep their IDs and hint 3. New ones are appended with hint 4.

- `belt_level` (existing): on/off and loudness of the belt layer; it scales the grain population. 0 means no belt grains and the engine skips the whole block. Picture: asteroid size and brightness. Control: knob.
- `belt_radius` (existing): pitch of the belt grains, as the planet mapping does; also sets the belt's stereo width. Picture: ring radius. Control: knob and drag the ring.
- `belt_count` (new, "Rocks", 1..24, default 8): mean number of live belt grains at Level 1; added density = L*count/sizeSec. Picture: number of asteroids on the ring. Control: knob.
- `belt_size` (new, 40..600 ms, default 200): length of belt grains only (short = dusty crackle, long = pad-like swell). Picture: asteroid dwell and fade time. Control: knob.
- `belt_width` (new, 0..0.2 map units, default 0.04): pitch spread of belt grains. Picture: ring thickness. Control: knob, wheel over the ring, edge grips.

Defaults reproduce the by-ear-approved belt: Count 8 at Size 200 ms gives 40 grains/s, the same as today.

**How width becomes pitch.** Each belt grain reuses the existing `rng_` "semis" draw as u in [-1,1] (no new `rng_` draw; `semis = u*scatter` stays the same double expression). Its own radius is r = clamp(R + u*w), and the ring shows it at exactly that radius. Its pitch is read from a small lookup table the Engine builds once per control tick (e.g. 17 entries across the band) holding `xf_.map(orbitToLog2Ratio(r))`. With Snap on the table is stepped, so the spread stays in scale. Fallback: 3 points (low, mid, high) interpolated linearly; simpler, but pitches can land off-scale with Snap on.

**Speed is not a knob.** Angular speed is `meanMotionTurnsPerSec(R) * Time`, the same Kepler rule planets use. It is audible as stereo motion: belt grain pan follows ring x = R*cos(theta)/0.7 (the planets' `pan = x/0.7` rule), so a bigger ring is a wider stereo field and each grain sweeps as its asteroid moves. A new `GrainCloud::control(dt)` tick advances each belt grain's angle and recomputes its gains once per 32-sample chunk, driven by the Engine so it does not depend on host block size.

**Direction** was considered and rejected for now (a control and space for little musical value).

**Overlap with Solar.** Solar keeps baseline density, size, scatter and flare. The belt owns its added grains' size, pitch spread and pan, plus ring pitch. Belt grains no longer follow Solar's scatter. This changes asteroid-belt behaviour (acceptable, it is unmerged) and is listed under open questions. Loudness normalisation stays shared. With belt share 0 the legacy formula is used exactly; with share above 0, `overlap = (density - beltAdd)*size + beltAdd*beltSize`.

## 3. Telemetry design

- Add `GrainCloud::snapshot(BeltSlot[kMaxGrains]) const noexcept`.
- `Engine::controlChunk` publishes it once per chunk (about 1.5 kHz) into `std::atomic<uint32_t> beltSlot[kMaxGrains]`.
- One packed word per slot is tear-free: belt flag, age 0..255 (8 bits), ring angle (12 bits), radial offset u (8 bits).
- The editor reads at 30 Hz and draws asteroid i at its published angle, with alpha from the envelope.
- Only belt grains are shown (Solar grains are not), so the ring "is" the belt.
- Read-only for the editor, write-only for audio: no locks, no allocation. comet-swarm can reuse the array pattern.

## 4. Determinism and Level 0 neutrality

- `rng_` keeps exactly 3 draws per spawn. `beltRng_` gets 2 extra draws per spawn, always (the ring angle). The goldens depend only on `rng_`.
- At L = 0 there are no belt grains. New params are read only inside the existing `beltLevel > 0` block, and the overlap-normalisation branch only runs when the share is above 0.
- The `control()` tick and `snapshot()` do not touch audio state.
- Tests needed: L = 0 with extreme count/size/width equals default output sample by sample; block sizes {1, 7, 32, 33, 4096} identical with the belt on; `reset()` equals a fresh engine; snapshot values finite and bounded; pan-vs-angle; radius-vs-pitch (a grain's table pitch equals the planet mapping at its radius).
- The neutrality test compares two renders of the same build; the MSVC goldens remain the check against drift from the pre-change build.

## 5. Direct manipulation on the chart

- **Radius: drag the ring.** Hit-test an annulus around R. Planets win ties (the ring crosses planet orbits at 0.1..0.55). Same gesture and `setParam` pattern as `dragPlanetTo`.
- **Width: wheel over the ring**, mirroring the planet eccentricity wheel. Optionally edge grips when the ring is wider than about 12 px on screen; grips only win near an edge.
- **Level, Count and Size stay knobs** (no good geometric handle).
- **Always visible.** At L = 0 only a faint guide ring is drawn, with no fake asteroids. Live asteroids come from telemetry. Drawing sits after the planets and before the comet.
- The ring is still draggable at L = 0; radius changes nothing audible there, but lets the user pre-set it.

## 6. UI space options

- **A. Bigger window (a new row or two).** Pros: everything visible at once, small code change. Cons: about 74 px per extra row, so the 760x560 minimum rises to about 640 for one row; repeats with every feature; the 19-knob layout test changes anyway.
- **B. Tabs per object (recommended).** Pros: scales with future objects (comet-swarm, gravity-well), keeps 760x560, room for 5 belt knobs in one 330 px row. Cons: a moderate editor refactor; some knobs hidden.

**Recommended layout.** Keep the 15 global knobs always visible in a 5x3 grid with the meter. The old inspector region becomes a tab strip: Planet (the existing inspector), Belt (5 knobs) and Comets (Rate and Level now, comet-swarm's Crowd later). The active tab follows chart selection: clicking the ring selects Belt, clicking a planet selects Planet. The tab panel is at least 150 px tall. `knobBounds()` must return only visible knobs per tab; the 760x560 and 900x640 fits must still hold; planet inspector tests keep working with `setPlanet`.

## 7. Delivery and budget

Estimated total about 1300 lines. Recommended 3 PRs:
1. Core: `GrainCloud` snapshot, `control()`, belt-owned size/width/pan, Engine telemetry, tests (about 600).
2. Editor tabs layout refactor. No new parameters, rewrites the knob tests, unblocks comet-swarm (about 300).
3. Plugin: 3 parameters (hint 4), processor and presets, ring drawing, drag and wheel, tests (about 450).

Alternative 2 PRs: merge PRs 2 and 3 (about 750, close to the 800 budget).

## 8. Risks

- Behaviour change: belt grains drop Solar scatter; pan and size move to belt-owned values. Retune defaults by ear.
- No new aliasing risk expected (the +2.5 octave cap and tap averaging are unchanged), but width can push grains to the cap at small radii, compressing upward spread. Check by ear at radius 0.1 with a large width.
- Pool saturation is negligible: peak belt overlap is count <= 24 against 48 slots; the density clamp (200/s) bounds short sizes at high counts.
- The lookup table adds about 17 values per control tick (cheap).
- Packed telemetry word caps angle and u precision; 12-bit angle is about 0.09 degrees, fine.
- The tab refactor touches knob-ownership code and the 760x560 layout tests.

## 9. Open questions

- Should belt grains keep following Solar scatter, or fully own their spread? Recommendation: own it, via Width.
- Is Count's "mean at Level 1, scaled by L" acceptable, or should Level only be a gain? The alternative makes density jump at 0+ and shifts every other grain's loudness.
- Lookup table (17 entries) or 3-point interpolation for the pitch spread?
- Derive ring angle and pan from `rng_` or a new `beltRng_` draw? Recommendation: `beltRng_`.
- Tab names, and whether Planet keeps a tab or stays always visible.
- Should the ring draw faint ghost asteroids at L = 0? Recommendation: no, so the picture stays honest.
