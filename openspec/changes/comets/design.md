# Design: Comets

## Technical Approach

A new JUCE-free class, `cartographer::CometSystem` (`CometSystem.h` and `src/CometSystem.cpp`, following the same .h/.cpp pattern as `SolarActivity`), is owned by `Engine`. It runs once per 32-sample control chunk and returns a small POD `CometFrame`. `Engine::controlChunk` turns the frame into a drone frequency and cutoff multiplier, a grain boost, polite bell triggers and telemetry. When the comet is idle, every frame value is an exact identity (`freqMul == 1.0`, offsets `== 0.0`, no bells), so rate 0 and level 0 reproduce today's output bit for bit. The plugin appends two parameters with version hint 2, adds two knobs and draws the comet from telemetry. Delivery is two stacked PRs.

## Architecture Decisions

| # | Decision | Alternatives rejected | Rationale |
|---|---|---|---|
| 1 | `CometSystem` returns `const CometFrame&`; Engine maps scale degrees to Hz | Comet calls `bells_` or knows the root | Keeps the class testable alone; pitch goes through `rootWithTransposeHz` and `xf_.targetMode()` in one place |
| 2 | RNG: spawn stream `mixSeed(s, 0xC0E6)`; comet n (0-based) `mixSeed(s, 0xC0E7 + (n & 0xFFFF))` | One shared stream | Comet n keeps the same identity however long the hazard draws took. Tags stay below `0x50EA5` (solar) and above moons (1000..1011) |
| 3 | Hazard `lambda = rate^2 / 30 s` on time-scaled dt; one draw per idle chunk, only once the gap has elapsed and rate > 0. The gap is 10 s of real time, also at start | A timer-based schedule | Same pattern as `SolarActivity`; with the real-time gap, density stays bounded at Time Scale 8 |
| 4 | A pass is mean anomaly running linearly from `-M_edge` to `+M_edge` over `passSec / max(ts, 0.05)` | Full orbits | It is Kepler-true (fast at periapsis) and enters and leaves exactly at the chart edge (r = 1.1) |
| 5 | The sweep multiplies `freq` at Engine.cpp:388, after `baseFreq_` | Changing `baseFreq_` | Moon notes and gravity are unaffected; cutoff (line 394) follows `freq` |
| 6 | Bells are polite: triggered only if `bells_.activeVoices() < kMaxBellVoices` | A BellBank priority API | Never steals an alignment or moon voice, using the existing API with no BellBank change |
| 7 | Grain tail uses additive offsets in the existing `GrainParams` block | A GrainCloud trigger API | GrainCloud already smooths its level, so no new DSP is needed |
| 8 | An active comet finishes when rate drops to 0. `applySeed` and `reset` clear it | Cancelling at rate 0 | No abrupt cut-off; the drone `sLogF_` (80 ms) smooths a reseed jump |

## Orbit, sweep, tail (per comet, from its RNG)

- `q ~ U[0.06, 0.18]`, `Q ~ U[1.4, 2.4]`, `e = (Q-q)/(Q+q)` (at most 0.951), `a = (q+Q)/2`, `omega ~ U[0, 2pi)`, retrograde 50% (uses `-M`), `passSec ~ U[20, 45]`, `headDegree in {0, 2, 4, 7}`, tail count in {2, 3}.
- `cosE_edge = (1 - 1.1/a)/e`, `M_edge = E_edge - e sinE_edge`. The position comes from `ellipseState(a, e, ±M, omega)`.
- `v = sinE*sqrt(1-e^2)/(1-e cosE)` lies in [-1, 1] (normalised dr/dM). `p = clamp((1.1-r)/(1.1-q), 0, 1)`, `w = smoothstep(p)`.
- `semis = -3*level*v*w`, so it is bounded by ±3 semitones and is 0 at the edges and at periapsis. `freqMul = exp2(semis/12)` and `cutoffOctaves = 1.5*level*p^2`.
- Periapsis is detected when `prevM < 0 && M >= 0` on the grid, once per pass. At that point the flash is set to 1, the head bell fires and tail bells are scheduled 0.45, 0.95 and 1.6 s later (real time, one degree lower each, T60 3 s against 7 s for the head, velocity `level*{0.7, 0.45, 0.32, 0.22}`).
- `grainBoost = max(boost*exp(-dt/5), level*p^4)`, snapped to 0 below 1e-4. Engine adds `+30*b` to density, `+5*b` to scatter, and `addOffset(grainLevel, 0.2*b, 1)` to level when `b > 0`.

## Data Flow

    controlChunk: orbits -> gravity -> alignment -> comets_.update(dt, ts, rate, level) = frame
       frame.freqMul / cutoffOctaves -> DroneParams (lines 388/394) -> gate (renderSpan) -> grains
       moons loop -> frame.bells -> polite bells_.trigger(rootWithTransposeHz*4*degreeRatio, ...)
       frame.grainBoost -> GrainParams ; frame -> telemetry (relaxed) -> StarChart @30 Hz

## File Changes

| PR | File | Action |
|---|---|---|
| 1 | `Source/core/include/cartographer/CometSystem.h`, `src/CometSystem.cpp`, `Source/core/CMakeLists.txt` | Create, register |
| 1 | `Engine.h`: include; `EngineParams` `cometRate=0`, `cometLevel=0.6` (after `forceAlignment`); telemetry `cometActive`(bool), `cometX/Y/R/Proximity/Flash`(float), `cometCount/BellCount`(u32); member `CometSystem comets_` after `solar_` | Modify |
| 1 | `Engine.cpp`: `reset()` `comets_.reset()` after line 63; `applySeed` `comets_.reseed(s)` after 243; `update` after line 376; `*freqMul` at 388, `+cutoffOctaves` at 394; bells after the moons loop (452); grain offsets at 461-464; telemetry stores at 472-485 | Modify |
| 1 | `tests/test_comet.cpp`, `tests/test_engine_golden.cpp`, `tests/CMakeLists.txt` | Create, register |
| 2 | `ParameterLayout.h/.cpp`: `kParameterVersionComets = 2`, `kCometRateId`, `kCometLevelId`; `pid(id, versionHint)` overload; `addFloat(..., int versionHint = kParameterVersion)`; append after the planet loop | Modify |
| 2 | `PluginProcessor.h/.cpp`: `cometRate_`, `cometLevel_` pointers; `readEngineParams` | Modify |
| 2 | `PresetManager.cpp`: `PresetDef::cometRate = 0`, `cometLevel = 0.6`; `toValues` adds both (the preset count test requires it) | Modify |
| 2 | `PluginEditor.h/.cpp`, `StarChart.h/.cpp`, `CartographerLookAndFeel.h` (`palette::comet`) | Modify |
| 2 | `tests/plugin/PluginTestUtils.h` (`expectedCometIds()` appended in `allExpectedIds`), `test_plugin_params/state/editor.cpp`, `README.md` | Modify |

## Interfaces / Contracts

```cpp
inline constexpr int kMaxCometBells = 4;
struct CometBell { int degree; double velocity, pan, t60, attack; };
struct CometFrame { bool active, periapsis; double x, y, r, proximity, freqMul, cutoffOctaves, grainBoost, flash;
                    int bellCount; std::array<CometBell, kMaxCometBells> bells; };
class CometSystem { public:
  explicit CometSystem(std::uint64_t seed = 1) noexcept; void reseed(std::uint64_t) noexcept; void reset() noexcept;
  const CometFrame& update(double dt, double timeScale, double rate, double level) noexcept; // inputs sanitised
  void forceSpawn() noexcept; // test hook, like SolarActivity::triggerFlare
  int cometCount() const noexcept; int bellCount() const noexcept; };
```

The editor gets 17 knobs (Comet Rate and Comet Level after Seed) in a 5x4 grid with the meter in cell 20. The panel width becomes `clamp(w*0.36, 330, 400)` and is shared by `paint` and `resized` through a helper. The knob text box shrinks to 56 px. At 760x560 each cell is about 62x74 px, close to today's 68x74. `CartographerEditor::knobBounds()` is added for tests. `StarChart` uses a static `cometTailEnd(head, x, y, proximity)` that extends `(0.08 + 0.35p)` map units along `(x, y)/r`. Head, tail and flash ring are drawn after the moons and only while `cometActive`.

## Testing Strategy (Strict TDD order)

| PR | Step | Test (written first) |
|---|---|---|
| 1 | 0 | Golden: FNV-1a over the float bits of a 10 s render with `richParams` and a gate-closed MIDI case, recorded on the current code (MSVC Release). Other platforms SKIP. Must stay green through the whole PR |
| 1 | 1 | Rate 0 never spawns; the frame is exactly neutral |
| 1 | 2 | Spawn: 10 s initial gap and gap between passes, one at a time, seed determinism, reset gives the same schedule |
| 1 | 3 | Orbit bounds over 50 seeds; pass duration 20-45 s and halved at Time Scale 2 (±1 chunk) |
| 1 | 4 | Sweep: at most `3*level` semitones; sign before and after periapsis; 1.0 at the edges |
| 1 | 5 | Bells: 1 head plus up to 3 tail per pass; at most 4 in any 10 s window at Time Scale 8; none at level 0 |
| 1 | 6 | Grain boost rises, then returns to exactly 0; NaN, Inf and dt = 0 inputs stay finite |
| 1 | 7 | Engine `[comet]`: block sizes {1, 7, 32, 33, 4096} bit-identical (Time Scale 8, rate 1, 40 s); level 0 equals rate 0; bells sound with the gate closed; moon pitch unchanged; transpose +7 scales the head bell; polite voices keep a forced alignment chord's 4 notes |
| 2 | 8 | Params: 56 IDs, hints, defaults, `readEngineParams`; legacy state loads with rate 0; round trip; Init equals defaults |
| 2 | 9 | Editor at 760x560: 17 knobs inside the bounds with no overlap; `cometTailEnd` points anti-sunward and grows with proximity |

## Threat Matrix

N/A: there is no routing, shell, subprocess, VCS automation or process-integration boundary.

## Migration / Rollout

No migration. Parameters are appended and default to off. PR1 changes no output (the plugin keeps rate 0). Rollback: revert PR2, then PR1.

## Open Questions

- [ ] The golden hash is tied to the platform and toolchain (MSVC /fp:precise). Is SKIP acceptable on other compilers?
