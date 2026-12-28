# Proposal: Asteroid Belt

## Intent

The grain texture is steered only by Solar Activity and cannot be tuned as a map object. A belt adds a grain ring whose radius retunes it. Roadmap item 2. Touches **both** `Source/core` and `Source/plugin`.

## Decisions taken by default / to confirm

Not answered by the user; each can be overruled before specs.

| # | Question | Default |
|---|----------|---------|
| 1 | Pitch | Same Kepler mapping, scale and Snap as planets (Snap 0 = free). Radius 0.1-0.55, default 0.3 = no transposition |
| 2 | Gate closed | Belt is silent; no source of its own |
| 3 | Third parameter | None |
| 4 | Ring drawing | None in v1, so no belt telemetry |
| 5 | Flare coupling | None; flares still drive the shared grain baseline |

`belt_level` defaults to 0 (off).

## Scope

### In Scope
- Core: `beltLevel`, `beltRadius`; neutral `GrainParams` pitch centre; additive density/level offset.
- Plugin: `belt_level`, `belt_radius` (appended, version hint 3), two knobs, preset defaults (off), README, roadmap status.

### Out of Scope
- Individual bodies, own sound source, noise changes, gravity/alignment/comet interaction, mod-wheel mapping, new factory presets.

## Ownership

| Control | Owns |
|---------|------|
| Solar Activity (plus mod wheel) | Baseline density, grain size, scatter, noise, drone brightness |
| Belt | Pitch centre; added density/level only |

## Capabilities

### New Capabilities
- `asteroid-belt`: ring pitch, density/level offset, ownership, neutrality, determinism.
- `belt-controls`: parameters, version hint, knobs, preset defaults.

### Modified Capabilities
- None (`openspec/specs/` is empty).

## Approach

Exploration Approach 1: a parametric ring on `GrainCloud`. All belt work runs on the 32-sample grid behind `beltLevel > 0`; `GrainCloud` RNG draw order is unchanged.

## Affected Areas

| Area | Impact | Description |
|------|--------|-------------|
| `Source/core/.../GrainCloud.*` | Modified | Pitch centre |
| `Source/core/.../AsteroidBelt.*` | New | Radius/level mapping |
| `Source/core/.../Engine.*` | Modified | Params, grain block |
| `Source/plugin/` (layout, processor, presets, editor) | Modified | Parameters, knobs |
| `tests/`, `tests/plugin/`, `README.md`, `openspec/ROADMAP.md` | Modified | Tests, docs |

## Risks

| Risk | Likelihood | Mitigation |
|------|------------|------------|
| Pitch centre retunes the whole shared grain stream, jumping as level leaves 0 | High | Design must define a smooth onset |
| Transposing a chord by a scale interval can leave the scale | Med | Document; listening check |
| Aliasing at small radii (up to +2.4 octaves) | Med | Listening check; narrow range if needed |
| 48-grain pool saturates | Med | Bound the density offset |
| Uses the last free editor cells, which `comet-swarm` also needs | High | That change must rework the grid |
| Golden tests skip outside MSVC | Low | Add a compiler-independent off-equals-default test |

## Rollback Plan

Revert PR2, then PR1. PR1 alone changes no default output. Once released, keep the IDs and disable the belt instead.

## Delivery

Two stacked PRs on `feat/comets-plugin`: core, then plugin.

## Success Criteria

- [ ] Level 0 is bit-identical to current output at any radius; existing goldens pass unchanged.
- [ ] Output is bit-identical across host block sizes.
- [ ] Smaller radius raises grain pitch; larger lowers it.
- [ ] Belt never changes grain size, scatter or noise.
- [ ] 58 parameters; existing IDs, order and hints unchanged.
- [ ] 19 knobs fit at 760x560.
