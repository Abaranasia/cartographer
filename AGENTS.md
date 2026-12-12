# Cartographer - conventions for agents

Cartographer is a JUCE/C++ generative ambient synth (VST3 + Standalone). Conventions mirror the sibling
project Ethernauta (do not modify sibling projects).

- `Source/core` (`cartographer_core`, namespace `cartographer`) is JUCE-free C++17 and real-time safe: no
  allocation, locks, file IO or exceptions in process paths. Allocation happens only in `prepare()`.
  Guarded by a configure-time check and the `core_links_no_juce` ctest.
- `Source/plugin` is the only place that may use JUCE. Parameter IDs are stable lowercase strings
  (`root`, `scale_mode`, ..., `p1_radius`, `p1_phase`, ...). Never rename or reorder them once released;
  append new ones with a new version hint. Plugin identity (manufacturer `Cart`, plugin `Crtg`, bundle id) is frozen too.
- Strict TDD for the core: write the failing test in `tests/` first, then implement.
- Determinism: all randomness goes through `cartographer::Rng` seeded from the Seed parameter. Output must be
  bit-identical for the same parameters regardless of host block size (control work runs on a global
  32-sample grid, see `Engine`).
- The audio thread publishes `EngineTelemetry` (relaxed atomics); the editor only reads those and the APVTS.
- Warnings are errors for first-party code (`cartographer_set_warnings`). English only in code, comments and UI.
- Core tests run fast in Release; Debug builds of the engine tests are slow (many seconds of audio rendered).

## OpenSpec workflow

- New features and non-trivial changes are spec-driven: start them with `/sdd-new <change-name>`. Artifacts live in
  `openspec/changes/<change-name>/` (proposal, specs, design, tasks) and are archived into `openspec/specs/` when done.
- Project context, test commands and rules for the SDD phases are in `openspec/config.yaml`. Strict TDD stays on.
- Planned work is tracked in `openspec/ROADMAP.md`; update it when an item starts, ships or is dropped.
