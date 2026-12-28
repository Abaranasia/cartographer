# Exploration: asteroid-belt

## Current State

**GrainCloud**
- No source of its own: it writes the gated drone mix into a 2.5 s circular buffer (`grIn_` in `Engine::renderSpan`) and reads Hann-windowed grains back.
- Poisson scheduling: `untilNext_ = -ln(u)/density * sr`. Pool is `kMaxGrains = 48`.
- `spawn()` always draws exactly 3 values from `rng_` (scatter, pan, back-delay), even when the pool is full, so determinism does not depend on pool state.
- `GrainParams`: `density` (0..200/s), `sizeMs` (5..500), `pitchScatterSemitones` (0..24), `level`. No pitch bias; scatter is symmetric around the drone pitch.
- If the drone gate is closed, the grain input is silent, so the cloud is silent too.

**Solar Activity**
- `intensity = clamp(base + 0.8*flare)`; `base` is a mean-reverting walk (tau about 20 s); flares are Poisson at `0.02*act^2` per second, decay tau 4 s.
- `Engine::controlChunk` maps intensity to drone brightness/cutoff, noise `color`/`intensity`, and grain `density = 3+40*inten`, `sizeMs = 220-150*inten`, `scatter = 0.5+9*inten`. The mod wheel adds to Solar (`kModSolarDepth = 0.6`).
- The overlap with a belt is exactly that grain and noise block (`Engine.cpp` about lines 479-496). The `Grains` and `Noise` knobs only set levels.

**Comets (pattern to copy)**
- `CometSystem` returns a POD frame per 32-sample chunk, identity when idle. The Engine applies it as additive offsets in the same `GrainParams` block behind `if (cf.grainBoost > 0.0)`.
- Seeded with `Rng::mixSeed(seed, tag)`. Hooks: `reset()`, `applySeed()`, `controlChunk()`, relaxed-atomic telemetry, golden hash test proving default output unchanged.
- Delivered as PR1 core, PR2 plugin.

**Kepler and pitch**
- `orbitToLog2Ratio(a) = 1.5*log2(kReferenceOrbitRadius/a)`; radius clamped to `[0.1, 0.55]`. Pitch goes through `xf_.map(log2, snap)`, then `rootHz * 2^mapped`.

**Determinism and real-time safety**
- Control work on the global 32-sample grid (`kControlBlock`); no allocation, locks, file IO or exceptions in process paths; all randomness through `Rng`; bit-identical across block sizes (comets tested {1, 7, 32, 33, 4096}).
- RNG tags in use: `0x50EA5` (solar), `0x6A41` (grains), `0xC0E6` and `0xC0E7+n` (comets), `77` (chord), `1000..1011` (moons).

**Plugin**
- 56 parameter IDs today. Comets appended with `kParameterVersionComets = 2`, so a belt would use hint 3.
- Editor grid is 5x4 with 17 knobs; the level meter takes cell 20, so cells 18 and 19 are free. Two knobs fit with no layout change; a third needs one.

## Affected Areas
- `Source/core/include/cartographer/GrainCloud.h`, `src/GrainCloud.cpp`: new neutral-default pitch-centre field.
- New `AsteroidBelt.h` / `AsteroidBelt.cpp`, `Source/core/CMakeLists.txt`.
- `Engine.h` / `Engine.cpp`: params, telemetry, `belt_` member, hooks, grain block.
- Tests: new `tests/test_belt.cpp`; `tests/test_engine_golden.cpp` must stay green; `tests/CMakeLists.txt`.
- PR2 plugin: `ParameterLayout.*`, `PluginProcessor.*`, `PresetManager.cpp`, `PluginEditor.*`, `StarChart.*`, `CartographerLookAndFeel.h`, `tests/plugin/PluginTestUtils.h`, `README.md`.

## Approaches
| Approach | Pros | Cons | Effort |
|---|---|---|---|
| 1. Parametric ring biasing the existing grain stream. Two params (level, radius). Radius maps to pitch via `orbitToLog2Ratio`; additive density/level offset like comets plus a neutral `pitchCentre` field on `GrainParams`. | Smallest change. Identity when off. Matches comets pattern. Fits the 800-line budget. | "Many bodies" is implied, not modelled. Only retunes drone content. | Low-Med |
| 2. N lightweight bodies (16-32) with Kepler angles triggering grains at angular gates. | Musically and visually coherent. | Needs a new `GrainCloud` trigger API; risks RNG draw order and the golden; 48-grain pool limit; more state/telemetry; pushes the budget. | High |
| 3. Band-passed noise ring using `NoiseTexture`. | Simple. Works with gate closed. | Violates "reuses GrainCloud"; overlaps Solar's noise even more. | Low |

## Recommendation
Approach 1 with a clear ownership split.
- **Solar keeps** baseline density, size and scatter, noise colour and intensity, drone brightness and flares. Unchanged.
- **Belt controls only** ring pitch and an additive grain density/level offset. It must not write the `sizeMs` or scatter baselines, and must not touch noise.
- The offset sits behind `if (belt.amount > 0)` so default output stays bit-identical (guarded by the golden test).
- Optionally let a Solar flare thicken the belt via a bounded multiplier (decide in the proposal).

Deliver as two stacked PRs (core, then plugin), as for comets.

## Risks
- `GrainCloud` has no pitch bias; a retune needs a new `GrainParams` field with a neutral default that does not change RNG draw order.
- Grains read the gated drone mix, so the belt is silent when the gate is closed (comets avoided this because bells bypass the gate).
- Without a written ownership split, Belt, Solar and the mod wheel interact confusingly on the same grain fields.
- A new RNG stream needs a tag that does not collide with the ones listed above.
- High belt density saturates the 48-grain pool; the "advance RNG even when full" rule must stay.
- The editor has room for only two new knobs.
- IDs must be appended (`belt_level`, `belt_radius`) with hint 3; count goes 56 to 58; presets and `allExpectedIds` need updating.
- The golden hash only runs on MSVC and is skipped elsewhere (same open question as comets).

## Open Questions
1. Should Belt Radius use the planet scale (via `orbitToLog2Ratio` and snap), or be free in pitch?
2. Should the belt sound with the gate closed? That would need its own source.
3. Is a third parameter (width or density) wanted?
4. Should the editor draw the ring from telemetry?
5. Should Solar flares thicken the belt?
