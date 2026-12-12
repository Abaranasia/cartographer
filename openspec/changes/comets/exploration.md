# Exploration: comets

Engram topic key: `sdd/comets/explore`. Roadmap item 1.

## Summary

Add a JUCE-free core class `CometSystem`, owned by `Engine`, that runs one seeded comet at a time on the
32-sample control grid. At periapsis it triggers a pitch and filter sweep and a bell, followed by a grain-density
tail. The editor draws the head and an anti-sunward tail.

## Extension points (current code)

- `Engine::controlChunk` advances each planet's orbit clock and runs once per 32 samples; `renderSpan` does no control
  work. All comet logic goes in `controlChunk`, which keeps output block-size independent.
- RNG streams are derived with `Rng::mixSeed(seed, tag)` in `applySeed`; moons use `1000 + i*2 + k`. A comet uses its own
  tag range (`0xC0E7 + n`).
- Bells: `bells_.trigger(freq, vel, pan, t60, attack)`; 16 voices, oldest stolen, not gated by the drone gate.
- Grains: density, size and scatter are set once per chunk from `solar_.intensity()`; a comet can raise them.
- Telemetry: relaxed atomics written per chunk, read by `StarChart` at 30 Hz.
- Hooks: `EngineParams` and `Engine.h`, `applySeed` and `reset()`, `controlChunk` (after orbit and alignment blocks), the
  drone frequency and cutoff computation, the grain-parameter block, the telemetry store.

## Recommended design

| Question | Choice |
|---|---|
| Spawn | Seeded hazard rate, one draw per chunk (like `SolarActivity`), with a minimum gap of about 10 s |
| Count | One comet at a time |
| Orbit | Kepler ellipse, periapsis 0.06 to 0.18, apoapsis beyond the chart edge (1.1); pass lasts about 20 to 45 s (seeded, scaled by Time Scale); optional retrograde |
| Identity | Comet n seeded by `mixSeed(seed, 0xC0E7 + n)` |
| Sweep | Doppler-like glide, up on approach and down on recession, bounded at about +/-3 semitones, filter opens toward periapsis; applied as a multiplier on the drone frequency (not in `baseFreq_`, so moon notes are unaffected) |
| Tail | One bright head bell at periapsis, 2 to 3 short descending tail bells (T60 about 3 s), grain density and scatter raised then decaying |
| Gravity, alignments | The comet is not a `GravityBody` and is not part of `AlignmentDetector` in v1 |
| MIDI | Bell pitch uses `rootWithTransposeHz`, so transposition and bend carry through; mod wheel not connected |

## Determinism and real-time safety

- Fixed-size arrays only, no allocation. `solveKepler` is bounded (40 iterations); comet eccentricity at most about 0.97.
- Tail bells must stay few: the alignment chord already uses 4 of the 16 bell voices for 10 s.
- Comet state is transient like moons, solar activity and the alignment cooldown; the schedule restarts from the seed at
  `prepare()` and `reset()`.
- Do not extend `orbitClock`: `decodeOrbitClock` requires exactly 6 words.
- `comet_rate` defaults to 0 (off), so existing core tests and old presets stay bit-identical.

## Parameters and UI

- Appended after `p6_moons` (54 to 56 parameters): `comet_rate` (0 to 1, default 0) and `comet_level` (0 to 1, default 0.6).
- A new parameter version hint is needed (for example `kParameterVersionComets = 2`); `test_plugin_params` currently
  asserts every hint equals `kParameterVersion`, and `allExpectedIds` in `PluginTestUtils.h` needs the two new IDs.
- `PluginProcessor::readEngineParams` reads them; the editor goes from 15 to 17 knobs (check the 760x560 minimum size).
- `StarChart` draws the head and a tail pointing away from the star, with length scaled by proximity; a periapsis flash.
- About 6 telemetry atomics (active, x, y, r, proximity, periapsis flash).

## Size forecast

About 650 to 850 changed lines in total: core about 300, core tests about 180, plugin about 110, plugin test updates
about 25, README and OpenSpec artifacts about 150 to 200. That is at or over the 800-line budget, so the exploration
recommends two PRs: core (`CometSystem`, Engine, telemetry, tests, about 450 lines) and plugin (parameters, editor,
`StarChart`, presets, README, about 300 lines).

## Risks

- The 800-line budget is likely exceeded if not split.
- Bell-voice stealing could cut off alignment chords or moon bells during a comet tail.
- Hosts that automate by parameter index depend on the appended order being preserved.
- Version-hint handling may affect the parameter-version tests.
- The editor layout is tight at minimum size with two more knobs.
- `Engine.cpp` is already 546 lines; keep comet logic in its own class.

## Open product questions

1. Default off for old presets and projects (recommended), and should new factory presets enable comets?
2. Should the comet bell sound when Drone Always On is off and no key is held, as moon bells do?
3. One comet at a time (recommended), or may two overlap?
4. Doppler-style two-way sweep (recommended) or a one-way sweep?
5. May a comet periapsis trigger a solar flare or an alignment-style event? Recommended: not in v1.
6. Save comet state so a restored project resumes mid-pass? Recommended: transient.
7. Are two knobs (rate, level) enough, or is a separate sweep-depth control wanted?
