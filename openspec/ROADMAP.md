# Cartographer roadmap

Each item below becomes an OpenSpec change (`openspec/changes/<change-name>/`) started with
`/sdd-new <change-name>`. The order is a priority proposal, not a commitment. Update this file when an item
starts (link the change folder), ships (move it to Done) or is dropped.

## Done (before OpenSpec was adopted)

| Feature | Notes |
|---|---|
| Core engine and plugin (VST3 + Standalone) | Kepler orbits, gravity, moons and bells, solar activity, alignments, master stage, star chart editor. |
| Preset browser | 8 factory presets, user presets as `.cartographerpreset` files, preset bar. |
| Orbit time persistence | Planet orbital advance saved in the plugin state (`orbitClock`). |
| MIDI performance controls | Pitch bend, mod wheel (CC1), velocity, sustain pedal (CC64), CC121/CC120/CC123. |

## Planned

| Priority | Change name | Summary | Main constraints |
|---|---|---|---|
| 1 | `comets` (in review: PR1 core on `feat/comets`, PR2 plugin on `feat/comets-plugin`; spec in `openspec/changes/comets/`) | Rare, seeded, highly eccentric bodies that fly in from the edge and swing past the star. Near periapsis they sweep pitch and filter and trigger a bright bell or grain tail. Tail drawn in the editor. | Deterministic for a given Seed. Reuses Kepler, `Rng`, `BellBank` and `GrainCloud`. New parameters are appended with a version hint. |
| 2 | `asteroid-belt` (implemented on `feat/asteroid-belt`, in review; spec in `openspec/changes/asteroid-belt/`, one PR with core and plugin) | A ring of many small bodies at one radius that produces a granular or noisy texture. The ring radius retunes it. | Reuses `GrainCloud`. Overlaps with Solar Activity, so define clearly what each controls. |
| 2b | `belt-ring` (implemented as three stacked PRs: core `feat/belt-ring-core`, tabs `feat/belt-ring-tabs`, plugin `feat/belt-ring-plugin`; spec in `openspec/changes/belt-ring/`; by-ear and by-eye checks pending) | Follow-up to `asteroid-belt`: the belt becomes a drawn ring of real grains with Rocks, Size and Width, Kepler motion and a ring-driven pan; drag the ring for its radius, wheel for its width; Planet, Belt and Comets tabs in the editor. | New parameters appended with version hint 4 (61 in total). Level 0 stays bit-identical. |
| 3 | `gravity-well` | A black-hole-like body placed on the map that bends nearby orbits, detune and pitch toward itself. | Built on `GravityField`. The influence must stay bounded, as the current gravity model is. |
| 4 | `sampled-sounds` | User samples that replace or feed the grain cloud and the bell bank. | Loading happens off the audio thread and is handed over lock-free; the core stays free of file IO and allocation in process paths. Samples must be stored in the project state or the sound is not reproducible. Do after 1 to 3. |
| 5 | `planet-timbre` | Per-planet waveform or timbre choice. | New per-planet parameters, appended with a version hint. |
| 6 | `eclipse-event` | A distinct event when planets line up with the star, alongside conjunction and opposition. | Extends `AlignmentDetector`; keep the cooldown and hysteresis behavior. |
| 7 | `tempo-sync` | Optional tempo-synced mode for orbital speed. | Must keep the default tempo-independent behavior and block-size determinism. |
| 8 | `comet-swarm` | Allow 1 to 3 comets at once, set by a new Comet Crowd parameter. At 1 the sound is identical to today. Follow-up to `comets`, after PR #7 merges. | `CometSystem` becomes an array with per-comet RNG streams. Define how sweeps combine (cap or strongest wins), share the bell voice cap, and expose several heads in telemetry. A third knob needs room in the 5x4 grid at 760x560.

## Ideas not yet scoped

- Baseline specs for existing behavior in `openspec/specs/` (Kepler mapping, gravity, alignments, presets, MIDI, state).
- A mutation check pass over the preset and orbit-clock tests.
- Tighten the short window after an orbit-clock restore in which a state save can read the previous clock.
