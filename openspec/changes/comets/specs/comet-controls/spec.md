# Comet Controls Specification

## Purpose

Plugin-side surface for comets: parameters, version hint, state, editor knobs, star-chart rendering. Lives in `Source/plugin`.

## Requirements

### Requirement: Parameters

The plugin SHALL expose `comet_rate` (0..1, default 0) and `comet_level` (0..1, default 0.6), appended after `p6_moons`. Total parameters SHALL be 56; existing IDs and order MUST NOT change.

#### Scenario: Count and order
- GIVEN the built processor
- WHEN parameters are enumerated
- THEN there are 56, the first 54 match the previous IDs in order, and the last two are `comet_rate`, `comet_level`

#### Scenario: Defaults
- GIVEN a fresh processor
- WHEN the values are read
- THEN `comet_rate` = 0 and `comet_level` = 0.6, and the engine receives them

### Requirement: Version hint

The new parameters SHALL carry a new hint `kParameterVersionComets`; older parameters keep `kParameterVersion`. The parameter-version test and `allExpectedIds` MUST be updated accordingly.

#### Scenario: Hints
- GIVEN the parameter list
- WHEN version hints are read
- THEN the first 54 equal `kParameterVersion` and the two comet parameters equal `kParameterVersionComets`

### Requirement: State and automation round trip

Comet parameters SHALL survive state save/load and be automatable. Projects saved without them SHALL load with rate 0.

#### Scenario: Round trip
- GIVEN `comet_rate` = 0.5 and `comet_level` = 0.2
- WHEN state is saved and restored
- THEN both values are restored

#### Scenario: Legacy state
- GIVEN a state blob without comet parameters
- WHEN loaded
- THEN `comet_rate` = 0 and output matches the pre-change render

### Requirement: Presets

Factory presets SHALL remain unchanged (comets off). The Init preset SHALL equal parameter defaults, including the new ones.

#### Scenario: Init equals defaults
- GIVEN the Init preset applied
- WHEN all parameters are compared with defaults
- THEN all match, including `comet_rate` = 0 and `comet_level` = 0.6

### Requirement: Editor knobs

The editor SHALL show 17 knobs, including Comet Rate and Comet Level, with a usable non-overlapping layout at 760x560.

#### Scenario: Minimum size
- GIVEN the editor at 760x560
- WHEN laid out
- THEN 17 knobs exist, all inside the bounds and none overlap

### Requirement: Star-chart comet drawing

`StarChart` SHALL draw the comet head and an anti-sunward tail whose length grows with proximity, plus a periapsis flash, using telemetry only (no history buffer). It SHALL draw nothing when no comet is active.

#### Scenario: Tail geometry
- GIVEN telemetry with active comet, position and proximity
- WHEN the chart computes its comet geometry
- THEN the tail points away from the star and is longer at higher proximity

#### Scenario: Inactive
- GIVEN telemetry with active false
- WHEN painted
- THEN no comet elements are drawn
