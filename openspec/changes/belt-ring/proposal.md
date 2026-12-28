# Proposal: Belt Ring

> **Superseded by design** (`design.md` and the delta specs win where they differ from the text below):
> - Decision 3 / "Snap stays in scale": Snap keeps a detune of at most +-0.5 semitones around each scale step (kept by the user).
> - Decision 8 and the Width row: default Width is 0.006, not 0.04.
> - Density: belt added density at most 600 grains/s, total clamp 800 grains/s (not 200/s; no 8-live-at-40ms limit).
> - Buffer: at least 4.25 s (not 2.5 s) with a corrected belt delay clamp.
> - Gate closed: asteroids dim to 30% and keep moving.
> - Draw order: ring below the planets; telemetry carries an 11-bit absolute radius, and the chart reads the drone gate from telemetry.
> - Tabs: the comet cannot be clicked on the chart, so selecting it does not open Comets; the meter becomes a side strip.

## Intent

The asteroid belt is audible but invisible, and only level and radius shape it. Draw it as a live ring where each asteroid is a sounding belt grain, so what you see and move is what you hear. Touches **both** `Source/core` and `Source/plugin`.

> **Behaviour change:** belt grains stop following Solar scatter, size and random pan. The belt sound already approved by ear will change.
>
> **Budget:** about 1350 changed lines against an 800-line budget. It does not fit the default single PR.

## Decisions taken by default / to confirm

Not answered by the user; each can be overruled before specs.

| # | Question | Default |
|---|----------|---------|
| 1 | Belt pitch spread | Owned by Width, not Solar scatter |
| 2 | Level and Count | Count = mean live asteroids at Level 1; Level scales it |
| 3 | Pitch lookup | 17-entry table, so Snap stays in scale |
| 4 | Ring angle and pan | New `beltRng_` draws; `rng_` untouched |
| 5 | Speed | Kepler from radius and Time; no knob, no direction |
| 6 | UI room | Tabs Planet, Belt, Comets; window stays 760x560 |
| 7 | Level 0 picture | Faint guide ring, no ghost asteroids |
| 8 | Default Width | 0.04, **wider than the approved sound** (see Risks) |
| 9 | Delivery | 3 stacked PRs |

## Scope

### In Scope
- Three parameters, version hint 4 (58 to 61 total):

| ID | Range, default | Sound | Picture |
|----|----------------|-------|---------|
| `belt_count` | 1-24, 8 | Grain density | Asteroid count |
| `belt_size` | 40-600 ms, 200 | Grain length | Fade time |
| `belt_width` | 0-0.2, 0.04 | Pitch spread | Ring thickness |

- Belt grain pan follows its asteroid.
- Ring drawing; drag for radius, wheel for width; other controls are knobs.
- Per-object tabs that follow chart selection; presets, README, roadmap.

### Out of Scope
- Bigger window, drawing Solar grains, direction control, belt gravity/alignment/comet interaction, `comet-swarm`, new factory presets.

## Capabilities

### New Capabilities
- `belt-ring`: live ring, telemetry, chart manipulation.
- `object-tabs`: tabbed per-object controls.

### Modified Capabilities
Specs still live in `openspec/changes/asteroid-belt/`.
- `asteroid-belt`: size, spread, pan, density and telemetry rules.
- `belt-controls`: parameter count, knobs, "no ring" rule.

## Approach

On the 32-sample grid, the engine moves belt grains and publishes one packed relaxed atomic word per grain slot. The editor only reads. New parameters are read only when `beltLevel > 0`.

## Affected Areas

| Area | Impact | Description |
|------|--------|-------------|
| `Source/core/.../GrainCloud.*` | Modified | Belt size, spread, pan, snapshot |
| `Source/core/.../AsteroidBelt.*`, `Engine.*` | Modified | Density, lookup, telemetry |
| `Source/plugin/StarChart.*` | Modified | Ring, drag, wheel |
| `Source/plugin/PluginEditor.*` | Modified | Tabs |
| `Source/plugin/` layout, processor, presets | Modified | Parameters |
| `tests/`, `tests/plugin/`, docs | Modified | Coverage, docs |

## Risks

| Risk | Likelihood | Mitigation |
|------|------------|------------|
| Defaults match today's density (40 grains/s) but not its pitch spread: at radius 0.3, Width 0.04 is about +3.7/-3.3 semitones unsnapped, versus +/-0.5 with Solar idle | High | Listen; about 0.006 is closest to today |
| Long grains at small radii exceed the 2.5 s buffer, flattening pitch (from about 260 ms at radius 0.1, 48 kHz) | High | Design: enlarge buffer or cap Size |
| The 200 grains/s clamp breaks Count at short sizes (40 ms allows about 8) | High | Design: define the limit; the ring shows real grains only |
| With the drone gate closed, asteroids move but are silent | Med | Specs: decide whether to dim them |
| Tab refactor breaks knob or layout tests | Med | Separate PR |

## Rollback Plan

Revert in reverse order: plugin, tabs, core. Reverting core restores the approved belt sound. Once released, keep the IDs and disable the ring instead.

## Dependencies

- `asteroid-belt` merged, and its specs archived before these deltas.

## Delivery

1. Core (about 600 lines).
2. Tabs refactor, no new parameters (about 300).
3. Plugin and ring (about 450).

Merging 2 and 3 gives two PRs, the second at about 750 lines.

## Success Criteria

- [ ] Belt Level 0 is bit-identical at any count, size, width or radius; goldens pass unchanged.
- [ ] Output is bit-identical across host block sizes with the belt on.
- [ ] Every asteroid drawn is a live belt grain, at the radius that sets its pitch.
- [ ] Guide ring visible at Level 0; dragging it sets radius.
- [ ] 61 parameters; existing IDs, order and hints unchanged.
- [ ] Every tab fits at 760x560 without overlap.
- [ ] By-ear checks pass: new defaults against the approved belt; spread with Snap on and off; radius 0.1 with wide Width; 40 and 600 ms; stereo motion at high Time.
