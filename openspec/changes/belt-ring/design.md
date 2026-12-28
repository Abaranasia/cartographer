# Design: Belt Ring

## Technical Approach

`GrainCloud` gives each belt grain its own radius, angle, length and pan. `Engine` ticks them once per 32-sample chunk and publishes one packed word per pool slot. The editor decodes the words and draws them. Everything new sits behind `beltLevel > 0` or belt share above 0, so Level 0 runs today's code path.

`semis` below means semitones. Radii are in map units.

## Architecture Decisions

| # | Decision | Rejected | Rationale |
|---|---|---|---|
| 1 | Defaults Count 8, Size 200 ms, Width 0.006 | Width 0.04 | `8 / 0.2 s` is today's 40 grains/s. Width 0.006 at radius 0.3 is +-0.5 semis, equal to today with Solar idle |
| 2 | Snap keeps a detune of at most +-0.5 semis around each scale step | Pure scale steps | Snap defaults to 1, where Width 0.006 falls inside one step. Every grain would play the same pitch and the approved shimmer would vanish |
| 3 | 17-entry table of the *snapped* pitch, nearest entry; the free pitch is computed exactly per spawn | 3-point interpolation; interpolating the 17 entries | Interpolating across a scale step gives off-scale pitches. The split is valid because `snapLog2` and `ModeCrossfader::map` are linear in the Snap amount |
| 4 | Enlarge the buffer to at least 4.25 s and correct the belt delay clamp | Cap Size; enlarge only | With today's clamp and 2.5 s, Size at the cap is limited to 221 ms. Keeping that clamp needs 6.8 s |
| 5 | Raise the density clamp from 200 to 800 grains/s | Keep 200, shared with Solar | At 200, 40 ms gives at most 8 rocks, fewer with Solar. Cost follows live grains, which the 48-slot pool already bounds |
| 6 | Publish the absolute radius, not the offset `u` | `u`, with the editor computing `R + u*w` | Pitch is fixed at spawn. While the ring is dragged, `R + u*w` would draw a radius the grain is not sounding |
| 7 | Gate closed: keep moving, dim to 30% | Freeze or hide; no dimming | Motion shows the belt is set up, dimming shows it is silent. Stopping spawns would change the random sequence |
| 8 | Draw the ring below the planets | Above them | Planets win hit-test ties, so what is on top is what gets picked |
| 9 | Meter becomes a 16 px strip beside the global grid | Meter in a grid cell | 15 global knobs fill the 5x3 grid; there is no spare cell |

## 1. GrainCloud

**Random draws per spawn attempt**, all before the full-pool return:
- `rng_`: exactly 3, unchanged (`u`, pan, back). `u` is the existing `nextRange(-1, 1)`; `semis = u * scatter` is unchanged for other grains. Belt grains discard the pan draw.
- `beltRng_`: exactly 2, always (selection, then start angle).

**At spawn (belt grain):** `r = clamp(R + u*w, 0.1, 0.55)`, length = Size, `turnsPerSec = meanMotionTurnsPerSec(r)`, `pan = clamp(cos(angle) * reach, -1, 1)`, `reach = r0 + (1 - r0) * sqrt(width / 0.2)`, `r0 = r / 0.7` (see section 8).

**`control(dt * timeScale)`**, once per chunk after `setParams`: advances the angle and recomputes the gains of active belt grains. No ramp is needed: at 48 kHz the largest pan step (radius 0.1, Time 16) is about 0.0004 per chunk.

**Loudness:** with share 0, the legacy expression verbatim. Otherwise:

    overlap = density*(1-share)*solarSize + density*share*beltSize

At the defaults with Solar idle this is 8.66 against 9.46 today, about +0.4 dB per grain. The level offset stays `0.25 * L`.

## 2. Pitch

Built once per chunk, only when `beltLevel > 0`. `hi` and `lo` are the free pitches (`orbitToLog2Ratio`, octaves) of the inner and outer ring edges, after clamping.

    q[k] = xf_.map(hi - (hi-lo)*k/16, 1.0)              k = 0..16
    f    = orbitToLog2Ratio(r)
    k    = round(16*(hi-f)/(hi-lo))                     0 when hi == lo
    d    = min(0.5/12, (hi-lo)/2)
    log2 = min((1-snap)*f + snap*(q[k] - u*d), 2.5)

- Snap 0: exactly the planet mapping at the drawn radius.
- Snap 1: a scale step, plus the detune.
- Width 0: exactly the planet mapping at `R`, with no detune.
- Entries are at most 2.6 semis apart (radius 0.3, Width 0.2), so a step boundary can be misplaced by at most 1.3 semis. At Width 0.04 and radius 0.3 this is about 0.2.

## 3. Size, Buffer and Count

**Buffer.** The +2.5 octave cap is a read speed of 5.66x.

| Case at 600 ms and the cap | History needed |
|---|---|
| Today's clamp (`2 * len * inc`) | 6.79 s |
| Corrected (`len * inc` + 0.8 s random offset) | 4.19 s |

For `inc >= 1` the read head only closes in on the write head, so the oldest sample needed is the start delay. The belt branch therefore uses:

    maxDelay = mask_ - 8 - len*max(0, 1 - inc)
    inc      = min(capped, (mask_ - 16)/len)            safety only; never binds

- Memory doubles: 131072 to 262144 samples at 44.1/48 kHz (1 MB), 524288 at 96 kHz (2 MB).
- Solar and comet grains keep their expression. Their longest need is about 1.4 s, so the larger buffer cannot change them.
- The shared `sizeMs` clamp (5..500) stays. Belt size is a separate field, clamped 40..600.
- Side effect: at radius 0.1 and 600 ms, grains replay audio 3.4 to 4.2 s old. They start late after a reset and outlast the gate by that long.

**Count.** `densityAdd = L * count / (sizeMs * 0.001)`, at most 600 grains/s. With Solar and a comet the total is at most 673, below the 800 clamp. Mean live grains peak near 32 of 48 slots, so about 0.2% of spawns are rejected. Today's engine never exceeds 73 grains/s, so raising the clamp is neutral.

## 4. Level 0 Neutrality

`beltCount`, `beltSizeMs`, `beltWidth` and `beltRadius` are read only inside the existing `beltLevel > 0` block. With share 0 no belt grain spawns, `control()` finds nothing to move, and `snapshot()` is const.

## 5. Telemetry

`std::atomic<std::uint32_t> beltSlot[kMaxGrains]`, relaxed, all 48 written every chunk (1.5 kHz at 48 kHz). `reset()` zeroes them.

| Bits | Field | Encoding |
|---|---|---|
| 31 | live belt grain | an all-zero word is an empty slot |
| 30..23 | age | 0..255 over the grain's length |
| 22..11 | angle | 4096 steps per turn |
| 10..0 | radius | 2048 steps over 0.1..0.55 (0.05 px at minimum size) |

## 6. StarChart

- **Order:** grid, guide band, orbits, gravity lines, star, asteroids, planets and moons, comet.
- **Guide band:** spans `R +- w`, at least 2 px thick, always drawn; fill alpha 0.10, centre line 0.25. New colour `palette::belt`.
- **Asteroid:** drawn only from live words. Radius `1.5 + 1.5*L` px, alpha `sin^2(pi*age) * (0.35 + 0.65*L) * (0.3 + 0.7*droneGate)`.
- **`beltAt(point)`:** distance to `R` within `clamp(w*scale, 6, 14)` px, tested only after `planetAt` returns -1. The 14 px limit stops a wide belt from capturing the whole chart.
- **Drag:** follows `dragPlanetTo`. `mouseDown` opens one gesture and stores `R - cursorRadius`, so grabbing an edge does not jump. `dragBeltTo` clamps and calls `setParam`. The 30 Hz re-pinning stays planet-only.
- **Wheel:** `belt_width` moves by `deltaY * 0.2` of its range (plain units, not the skewed knob position, which would stall near 0), inside a gesture. The same wheel over the ring also shows the Belt tab.
- **Testable seams (PR 3):** `StarChart::beltAsteroids()` returns the asteroids to draw (position, radius, alpha) from telemetry and parameters, `beltBandThickness()` and `beltHitReach()` are pure, and `beltAt()` is the hit test; `paint()` only draws what they return.

## 7. Editor Tabs

- Three radio `TextButton`s and `enum class ObjectTab { planet, belt, comets }`. Belt and Comets share a small `KnobPanel`. Hidden panels keep their attachments.
- `knobBounds()` returns the 15 global knobs plus the visible tab's knobs, in editor coordinates: Planet 19, Belt 20 (17 in PR 2), Comets 17.
- **Tab follows chart.** `setSelectedPlanet` returns early when the index is unchanged, so clicking the already selected planet would not leave the Belt tab. A new `onObjectPicked` callback fires on every press or wheel over a planet or the ring.
- **Ring callback (PR 3):** the ring has no planet index, so `StarChart` gets a second callback, `onBeltPicked()`, fired on every press or wheel over the ring (after the planet test fails). The editor shows the Belt tab. A `-1` convention on `onObjectPicked(int)` was rejected: it would overload a planet index with "no planet".
- **`onSelectionChanged` also shows the Planet tab** (found in the PR 2 verify). It stays, because the spec requires that selecting a planet through the chart (`setSelectedPlanet`) brings the Planet tab forward. Today only mouse handlers call `setSelectedPlanet`, and state restore and preset loading never do (the selection is not saved), so nothing can steal the tab. A test locks this: restoring a state or loading a preset leaves the active tab and the selection alone. Any future programmatic selection (for example a host-driven selection) MUST use a path that does not fire the tab switch.
- `panelBounds()` returns the bounds of the active tab's own panel (it used to return the inspector's, which only matched because all panels share one rectangle).
- Changing tabs by hand does not touch the chart. The active tab is not saved.

| Window | Global grid | Tab strip | Panel |
|---|---|---|---|
| 760x560 | 3 rows x 84 px, 5 x 58 px | 26 px | 314 x 168 px |
| 900x640 | same | 26 px | 314 x 248 px |

Row height is `min(84, (available - 182) / 3)`, which keeps the panel at 150 px or more. Belt knobs are about 59 px wide.

## 8. Parameters

Appended after `belt_radius`, `kParameterVersionBeltRing = 4`, 61 in total:

| ID | Type and range | Default |
|---|---|---|
| `belt_count` ("Rocks") | int 1..24 | 8 |
| `belt_size` | float 40..600 ms, skew centre 200 | 200 |
| `belt_width` | float 0..0.2, skew centre 0.03, 3 decimals | 0.006 |

Without the skew, 0.006 sits at 3% of the knob's travel; with it, at about 28%.

Presets gain three `PresetDef` fields at their defaults. There is no schema change: 58-parameter states load the new defaults.

## Interfaces

```cpp
// GrainCloud.h
struct BeltGrains {                       // replaces pitchCentreLog2 / pitchCentreShare in GrainParams
    float share = 0.0f, radius = 0.3f, width = 0.0f, sizeMs = 200.0f, snap = 0.0f;
    std::array<float, 17> snappedLog2{};  // q[k]
};
struct BeltSlot { bool live; float age01, angleTurns, radius; };
void control(double scaledDt) noexcept;
void snapshot(BeltSlot (&out)[kMaxGrains]) const noexcept;
// AsteroidBelt.h
std::uint32_t packBeltSlot(const BeltSlot&) noexcept;
BeltSlot unpackBeltSlot(std::uint32_t) noexcept;
// EngineParams, appended
float beltCount = 8.0f, beltSizeMs = 200.0f, beltWidth = 0.006f;
```

## Data Flow

    params -> Engine::controlChunk -> BeltGrains -> GrainCloud (spawn, control) -> audio
                                                         | snapshot
                                                    beltSlot[48] -> StarChart (30 Hz)
    StarChart drag / wheel -> APVTS -> params

## File Changes and PR Split

Line estimates include tests; the budget is 800 per PR.

| PR | Files (all modified) | Lines |
|---|---|---|
| 1 Core | `GrainCloud.h/.cpp`, `AsteroidBelt.h/.cpp`, `Engine.h/.cpp`; `tests/test_belt.cpp`, `tests/test_grain_cloud.cpp` | 660 |
| 2 Tabs | `PluginEditor.h/.cpp`, `StarChart.h/.cpp` (callback only); `tests/plugin/test_plugin_editor.cpp` | 310 |
| 3 Plugin | `ParameterLayout.*`, `PluginProcessor.*`, `PresetManager.cpp`, `StarChart.*`, `PluginEditor.cpp`, `CartographerLookAndFeel.h`; `tests/plugin/*`; `README.md`, `openspec/ROADMAP.md` | 520 |

PR 1 has the least headroom, because the existing belt tests must move to the new struct.

## Testing Strategy (Strict TDD)

| PR | Tests |
|---|---|
| 1 | **Compiler-independent neutrality:** Level 0 with extreme and NaN count, size, width and radius equals the default render sample by sample, comets on and off. MSVC goldens unchanged |
| 1 | Block sizes {1, 7, 32, 33, 4096}; `reset()` equals a fresh engine; 60 s at extremes is finite |
| 1 | Spawn timing is independent of belt radius, width and snap, including with a full pool |
| 1 | Pitch: exact at Snap 0; within 0.5 semis of a scale step at Snap 1; exact at Width 0 |
| 1 | 600 ms at the cap: read margin >= 0 and pitch not flattened; 24 rocks at 40 ms average about 24 live |
| 1 | Overlap formula; pan and angle follow Time; pack/unpack round trip; no live word at Level 0 |
| 2 | Every tab at 760x560, 900x640 and 1700x1200: no overlap, inside bounds; clicking the already selected planet leaves the Belt tab |
| 3 | 61 IDs, hints, ranges; state round trip; 58-parameter state; Init equals defaults |
| 3 | Replaces "draws nothing for the belt": guide ring at Level 0 without asteroids; asteroid at its published position; dimmed when the gate is closed |
| 3 | Drag, clamp, no jump on an edge grab, planet wins ties, wheel |

The neutrality test compares two renders of one build, so it cannot see drift that affects both. Only the MSVC goldens catch that.

## Threat Matrix

N/A: no routing, shell, subprocess, VCS/PR automation, executable-file classification or process-integration boundary.

## Migration / Rollout

No migration. Roll back in reverse order (3, 2, 1). PR 1 alone already changes how an active belt sounds.

## By-Ear Checks

- [ ] New defaults against the approved belt, with Solar at 0 **and** at its default 0.3. Solar 0.3 drifts toward +-3.2 semis of scatter, which Width 0.006 does not reproduce.
- [ ] Stereo image: pan reaches +-0.43 at radius 0.3 and +-0.14 at 0.1, against +-0.8 today.
- [ ] Snap 1 with wide Width: is the +-0.5 semis detune pleasant?
- [ ] Radius 0.1 with Width 0.2; Size 40 with 24 rocks; Size 600 with its 3.4 to 4.2 s lag.
- [ ] By eye: at Time 1 a rock turns about 0.6 degrees in its 200 ms life, so the ring twinkles rather than orbits.

## Open Questions

- [ ] Confirm decision 2. It relaxes "Snap stays in scale"; the fallback is to set the 0.5 semis limit to 0.
- [ ] Align the specs with decisions 2 to 8 before `sdd-tasks`.

## 8. Follow-up: Width widens the stereo reach

By ear, Width barely changed the pan: it only moved a grain's radius by +-Width, so at Width 0.006 the pan moved about +-0.009. Decision (user, final): Width widens the image.

- `pan = clamp(cos(2*pi*angle) * reach, -1, 1)`, `reach = r0 + (1 - r0) * s`, `r0 = r / kPanReach (0.7)`, `s = sqrt(clamp(width / 0.2, 0, 1))`. Radius 0.3: reach 0.43 / 0.53 / 0.69 / 1.0 at Width 0 / 0.006 / 0.04 / 0.2.
- `r0` uses the grain's own radius `r = R + u*w`, which keeps the per-grain variation and makes Width 0 identical to the old rule. The width term uses the ring's Width, not the grain's offset, so the spread is not counted twice (the radius offset only shifts `r0` by up to `w/0.7 * (1 - s)`).
- The square root makes small widths audible (Width 0.006 is 3% of the range but 17% of the reach gain).
- Evaluated as `r*c/0.7 + (1 - r0)*s*c` so that `s = 0` adds exactly 0.0 and Width 0 is bit-identical to the former expression.
- No per-grain state: `panBeltGrain(grain, width)` receives the sanitised belt width from `params_` (spawn and `control()`), read only for live belt grains, so Level 0 is untouched. A live Width change re-pans active grains at the next chunk. No RNG draw changes.
