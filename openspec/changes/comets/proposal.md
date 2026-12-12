# Proposal: Comets

## Intent

The star chart is static between alignments and solar flares; long sessions lack rare, legible "events". A seeded comet that sweeps past the star adds a slow, audible gesture (Doppler-style glide, bell, shimmering tail) without breaking determinism or old projects. Roadmap item 1. Touches **both** `Source/core` and `Source/plugin`.

## Decisions (settled by user)

1. Off by default (`comet_rate` = 0); old presets/projects stay bit-identical. Factory presets unchanged here.
2. Comet bells sound even with Drone Always On off and no key held; the sweep only affects gated drones.
3. One comet at a time.
4. Two-way sweep (~+/-3 semitones, up on approach, down on recession) plus filter opening toward periapsis.
5. No periapsis-triggered flare or alignment event in v1.
6. Comet state is transient (re-seeded at `prepare()`/`reset()`); `orbitClock` untouched.
7. Two knobs only: `comet_rate`, `comet_level`.

## Scope

### In Scope
- Core `CometSystem` (seeded spawn hazard, min gap ~10 s, Kepler pass 20-45 s scaled by Time Scale), driven from `Engine::controlChunk`.
- Sweep as a drone-frequency/cutoff multiplier; head bell + 2-3 tail bells; grain density/scatter boost.
- ~6 telemetry atomics; plugin parameters (appended, new version hint), knobs, `StarChart` head/tail/flash; README.

### Out of Scope
- Overlapping comets, gravity/alignment interaction, mod-wheel mapping, saved comet state, sweep-depth knob, preset updates.

## Capabilities

### New Capabilities
- `comets`: spawn schedule, orbit, sweep, bells/tail, determinism, telemetry.
- `comet-controls`: parameters, version hint, editor knobs, star-chart rendering.

### Modified Capabilities
- None (no existing specs in `openspec/specs/`).

## Approach

Follow the exploration design: self-contained JUCE-free class, RNG via `mixSeed(seed, 0xC0E7 + n)`, fixed-size state, all work on the 32-sample grid. Sweep applied outside `baseFreq_` so moon notes are unaffected; bell pitch via `rootWithTransposeHz`.

## Affected Areas

| Area | Impact | Description |
|------|--------|-------------|
| `Source/core/CometSystem.*` | New | Comet logic |
| `Source/core/Engine.*`, `EngineParams`, `EngineTelemetry` | Modified | Integration, params, telemetry |
| `tests/` | New | Core comet tests |
| `Source/plugin/` (params, processor, editor, `StarChart`) | Modified | Parameters, UI |
| `tests/plugin/`, `README.md` | Modified | ID list, version-hint test, docs |

## Risks

| Risk | Likelihood | Mitigation |
|------|------------|------------|
| Tail bells steal alignment/moon voices | Med | Cap at 3 tail bells, one comet; test voice headroom |
| Version-hint test asserts single version | High | Add `kParameterVersionComets`; update test and `allExpectedIds` |
| Editor cramped at 760x560 | Med | Verify layout at minimum size in editor test |
| Determinism/block-size drift | Low | Control-grid only; bit-identical tests across block sizes and with rate 0 |

## Rollback Plan

Revert PR2 then PR1 (stacked). Rate 0 default means PR1 alone changes no output; params are appended, so no released IDs move.

## Delivery

Stacked to main: PR1 core (~450 lines), PR2 plugin (~300 lines, targets PR1 branch).

## Success Criteria

- [ ] `comet_rate` = 0 renders bit-identical to pre-change output.
- [ ] Same seed/params yield bit-identical output for different host block sizes.
- [ ] Never more than one active comet; sweep bounded to +/-3 semitones.
- [ ] Bells fire with gate closed; sweep affects only gated drones.
- [ ] Plugin exposes 56 parameters; existing IDs/order unchanged; tests pass.
- [ ] Editor shows 17 knobs at minimum size; chart draws head and anti-sunward tail.
