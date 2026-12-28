# Belt Controls Specification

## Purpose

Plugin-side surface for the asteroid belt: parameters, version hint, state, presets, editor knobs. Lives in `Source/plugin`.

## Requirements

### Requirement: Parameters

The plugin SHALL expose `belt_level` (0..1, default 0) and `belt_radius` (0.1..0.55, default 0.3), appended after `comet_level`. Total parameters SHALL be 58; existing IDs, order and ranges MUST NOT change. No third belt parameter SHALL exist.

#### Scenario: Count and order
- GIVEN the built processor
- WHEN parameters are enumerated
- THEN there are 58, the first 56 match the previous IDs in order, and the last two are `belt_level`, `belt_radius`

#### Scenario: Defaults
- GIVEN a fresh processor
- WHEN the values are read
- THEN `belt_level` = 0 and `belt_radius` = 0.3, and the engine receives them

### Requirement: Version hint

The new parameters SHALL carry a new hint `kParameterVersionBelt` = 3; older parameters keep their hints (`kParameterVersion`, `kParameterVersionComets` = 2). The parameter-version test and `allExpectedIds` MUST be updated.

#### Scenario: Hints
- GIVEN the parameter list
- WHEN version hints are read
- THEN the first 54 equal `kParameterVersion`, the two comet parameters equal 2, and the two belt parameters equal 3

### Requirement: State and automation round trip

Belt parameters SHALL survive state save/load and be automatable. Projects saved without them SHALL load with `belt_level` = 0 and `belt_radius` = 0.3 and render identically to the pre-change output.

#### Scenario: Round trip
- GIVEN `belt_level` = 0.5 and `belt_radius` = 0.2
- WHEN state is saved and restored
- THEN both values are restored

#### Scenario: Legacy state
- GIVEN a state blob without belt parameters (56-parameter project)
- WHEN loaded
- THEN `belt_level` = 0, `belt_radius` = 0.3, and output matches the pre-change render

### Requirement: Presets

Factory presets SHALL remain audibly unchanged (belt off, no new presets). Every preset SHALL carry `belt_level` = 0 and `belt_radius` = 0.3. The Init preset SHALL equal parameter defaults, including the new ones.

#### Scenario: Init equals defaults
- GIVEN the Init preset applied
- WHEN all parameters are compared with defaults
- THEN all match, including `belt_level` = 0 and `belt_radius` = 0.3

#### Scenario: Factory presets neutral
- GIVEN each factory preset applied
- WHEN `belt_level` is read
- THEN it is 0

### Requirement: Editor knobs

The editor SHALL show 19 knobs, including Belt Level and Belt Radius, using the two free grid cells (18 and 19) with the level meter unchanged, and a usable non-overlapping layout at 760x560. The editor MUST NOT draw the belt ring in v1.

#### Scenario: Minimum size
- GIVEN the editor at 760x560
- WHEN laid out
- THEN 19 knobs exist, all inside the bounds and none overlap each other or the level meter

#### Scenario: No ring drawing
- GIVEN the belt active
- WHEN the star chart paints
- THEN no belt elements are drawn and no belt telemetry is read

### Requirement: Documentation

`README.md` SHALL document the two belt controls and `openspec/ROADMAP.md` SHALL mark the item with its current status.

#### Scenario: Docs updated
- GIVEN the plugin PR
- WHEN the docs are reviewed
- THEN the README lists Belt Level and Belt Radius and the roadmap status is updated
