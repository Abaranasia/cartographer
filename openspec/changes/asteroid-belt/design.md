# Design: Asteroid Belt

## Technical Approach

The belt is a stateless mapping (`AsteroidBelt.h/.cpp`, JUCE-free) that `Engine::controlChunk` evaluates once per 32-sample chunk. It adds grains to the shared `GrainCloud` and marks the same proportion of spawned grains as belt grains. **Only marked grains are transposed**; the rest keep the drone pitch. At level 0 the frame is the identity and the block is skipped.

## Architecture Decisions

| # | Decision | Rejected | Rationale |
|---|---|---|---|
| 1 | Per-grain selection: `share = added / total density` | Retune every grain; scale the centre by level | Retuning all grains jumps when level leaves 0. Scaling by level parks the belt on out-of-scale pitches at every level below 1 and contradicts "equals `xf_.map`". With a share, onset is continuous and Solar and comet grains keep their pitch |
| 2 | Selection uses its own `Rng`, tag `0xA57E`, one draw per spawn attempt, always | A 4th draw from `rng_`; drawing only when the belt is on | `rng_` keeps exactly 3 draws per spawn, so goldens hold. Always drawing ties selection to the grain index, not to belt history. The tag avoids `77`, `1000..1011`, `0x4E01/02` (noise), `0x6A41`, `0xC0E6`, `0xC0E7..0x1C0E6`, `0x50EA5` |
| 3 | Pure functions, no class | A class with `reset`/`reseed` | There is no state; the RNG lives in `GrainCloud`, already reseeded by `prepare` and `reseed` |
| 4 | Engine maps radius to pitch | The belt knows scales | One pitch path (`xf_`), as for comets |
| 5 | Average several taps for belt grains read faster than 1x | Clamp the radius; a second low-passed buffer | Keeps the full radius range; stateless; baseline grains keep today's code path |
| 6 | Cap belt grain transposition at +2.5 octaves, scatter included | No cap | Bounds taps to 6 and stops long, fast grains overtaking the write head (see Pitch-up safety) |
| 7 | No extra smoothing | Glide level or radius | Pitch is fixed at spawn, `levelSm_` (50 ms) smooths gain, density acts on the next grain |

## Formulas

- `L = sanitize(beltLevel, 0, 1, 0)`, `a = sanitize(beltRadius, kMinOrbitRadius, kMaxOrbitRadius, 0.3)`
- `centre = xf_.map(orbitToLog2Ratio(a), snap)` octaves: +2.38 at 0.1, 0 at 0.3, -1.31 at 0.55 (unsnapped). It follows mode crossfades. Strictly monotonic at Snap 0; stepped when snapped.
- `densityAdd = 40 L` grains/s, `levelAdd = 0.25 L` (level capped at 1, never lowered).
- `share = densityAdd / density` after the Solar, comet and belt terms.
- Effective (mean) centre is `share * centre`: 0 at `L = 0`, continuous and increasing in magnitude. For a 0 to 0.05 ramp over 1 s it moves less than 0.02 semitones per chunk at 48 kHz (worst case: baseline 3 grains/s, radius 0.1).

In `spawn()`, for a belt grain (`beltRng_.nextDouble() < share`):

    inc  = min(exp2(min(semis/12 + centre, 2.5)), (mask_ - 16) / (2 * len))
    taps = ceil(inc), at least 1

With `taps > 1`, `process()` averages the linear-interpolated reads at `pos + ((k + 0.5)/taps - 0.5) * inc`. Other grains keep `inc = exp2(semis/12)` and `taps = 1`. The `beltRng_` draw comes before the full-pool return.

## Flagged Risks

| Risk | Resolution |
|---|---|
| Onset jump | Decision 1. The first belt grains are rare, not a retune |
| Shared stream | Pitch of Solar and comet grains is untouched. Their gain is not: normalisation by overlap makes each grain quieter as density rises, and `levelAdd` lifts all grains, so the belt is audible with Grains at 0 (as comets are) |
| Out-of-scale harmony | Accepted. A scale interval on top of a scale degree can leave the scale; only the belt's share does so. Listening check; fallback is snapping the centre to octaves and fifths |
| Aliasing | Decisions 5 and 6. The average has its first null at `sr/inc` but only -3.9 dB at output Nyquist, so it reduces aliasing rather than removing it. Listening check at radius 0.1 with flares |
| Pool saturation | Peak mean overlap is `(3 + 30 + 40) * 0.22 s = 16` grains (Solar 0, full comet and belt). 48 is about 8 standard deviations away, so rejection is negligible; draw order is kept regardless |

**Pitch-up safety.** A grain needs `2 * len * inc` samples of history under the existing delay clamp. Uncapped, 220 ms at 7.4x needs 3.2 s, but the buffer holds 2.73 s at 48 kHz, so the read head would cross the write head and click. At 2.5 octaves it needs 2.49 s, within the guaranteed 2.5 s. The cost is that upward scatter is compressed at radii below about 0.17.

## Data Flow

    beltRadius -> orbitToLog2Ratio -> xf_.map -> centre -+
    beltLevel -------------------------> asteroidBelt() -> BeltFrame
    Solar -> GrainParams -> comet block -> applyBelt() -> grains_.setParams
    gated drone mix -> GrainCloud (3 main draws + 1 belt draw per spawn) -> bus

Gate closed: the grain input is silent, so the belt is silent.

## Interfaces

```cpp
// AsteroidBelt.h
inline constexpr double kBeltMaxDensity = 40.0, kBeltMaxLevel = 0.25;
struct BeltFrame { double densityAdd = 0.0, levelAdd = 0.0, centreLog2 = 0.0; }; // identity
BeltFrame asteroidBelt(double level, double centreLog2) noexcept; // inputs sanitised
void applyBelt(const BeltFrame&, GrainParams&) noexcept; // no-op when densityAdd == 0; never writes size or scatter
// GrainParams, appended
float pitchCentreLog2 = 0.0f;  // clamped +-2.5
float pitchCentreShare = 0.0f; // clamped 0..1
// EngineParams, after cometLevel
float beltLevel = 0.0f; float beltRadius = 0.3f;
```

No telemetry; `OrbitClock` is unchanged.

## File Changes

| PR | File | Change | Lines |
|---|---|---|---|
| 1 | `Source/core/include/cartographer/AsteroidBelt.h`, `Source/core/src/AsteroidBelt.cpp`, `Source/core/CMakeLists.txt` | Create, register | 60 |
| 1 | `GrainCloud.h/.cpp` | Two params, `beltRng_`, `Grain::taps`, spawn, read | 45 |
| 1 | `Engine.h/.cpp` | Params; `applyBelt` between the comet block and `grains_.setParams` | 15 |
| 1 | `tests/test_belt.cpp`, `tests/test_grain_cloud.cpp`, `tests/CMakeLists.txt` | Tests | 300 |
| 2 | `ParameterLayout.h/.cpp` | `kParameterVersionBelt = 3`; `belt_level` (0-1, 0), `belt_radius` (0.1-0.55, 0.3) after `comet_level` | 8 |
| 2 | `PluginProcessor.h/.cpp`, `PresetManager.cpp` | Pointers, `readEngineParams`; `PresetDef` fields, `toValues` | 12 |
| 2 | `PluginEditor.cpp` | Specs "Belt Lvl" and "Belt Rad" fill cells 18 and 19; grid and meter unchanged | 3 |
| 2 | `tests/plugin/*`, `README.md`, `openspec/ROADMAP.md` | Tests, docs | 130 |

Estimates: PR1 about 420, PR2 about 155, each under 800 (OpenSpec artifacts excluded). Combined they would also fit one PR; the split follows the proposal.

## Testing Strategy (Strict TDD order)

| PR | Test |
|---|---|
| 1 | Existing goldens stay green after every step |
| 1 | Frame: identity at level 0, bounds, NaN/Inf; `applyBelt` leaves size and scatter equal, share is `added/total`, effective centre is continuous from 0 |
| 1 | Cloud: share 0 with any centre equals defaults. With centre 0 and scatter 0, share 1 equals share 0 bit for bit (draw order). `activeGrains()` sequence is the same for any centre, including with a full pool |
| 1 | Cloud: share 1, centre +1 moves a 440 Hz sine to 880 Hz; centre -1 to 220 Hz; share 0.5 keeps both pitches |
| 1 | Cloud: a 9 kHz sine at +2 octaves (alias at 12 kHz) is attenuated against its unfiltered level; 220 ms grains at the cap never cross the write head |
| 1 | Engine, **compiler-independent neutrality**: level 0 at radii 0.1, 0.3, 0.55 and NaN equals default params sample by sample, also with comets on. No SKIP |
| 1 | Engine: block sizes {1, 7, 32, 33, 4096}; `reset()` equals a fresh engine; radius clamping; gate closed with noise and bells at 0 is silent; 60 s at extremes is finite |
| 2 | 58 IDs in order, hints 1/2/3, defaults, ranges, `readEngineParams` |
| 2 | Round trip; 56-parameter state and older presets load with the belt off; Init equals defaults; factory presets have level 0 |
| 2 | 19 knobs at 760x560, no overlap with each other or the meter |

The neutrality test compares two renders of the same build, so it cannot detect a change that shifts both. The MSVC goldens cover that case.

## Threat Matrix

N/A: no routing, shell, subprocess, VCS automation, executable-file classification or process-integration boundary.

## Migration / Rollout

No migration or schema bump: missing parameters fall back to defaults (off). PR1 changes no default output. Roll back PR2, then PR1.

## Open Questions

- [ ] Spec alignment, before tasks: "Smooth onset" forbids per-grain discontinuity beyond scatter. Decision 1 makes the *mean* centre continuous while individual grains sit at one of two pitches. The spec should define the effective centre as `share * centre`.
- [ ] Spec alignment: "Monotonic pitch" should state Snap 0, and the list of used tags should add `0x4E01/02`.
- [ ] By ear: 40 grains/s, 0.25 level, harmony and residual aliasing.
