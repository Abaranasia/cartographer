# Delta for Belt Controls

Base: `openspec/changes/asteroid-belt/specs/belt-controls/spec.md`.

## MODIFIED Requirements

### Requirement: Parameters

The plugin SHALL expose, appended after `belt_radius`, in this order:

| ID | Range | Default |
|----|-------|---------|
| `belt_count` ("Rocks") | 1..24 | 8 |
| `belt_size` | 40..600 ms | 200 |
| `belt_width` | 0..0.2 | 0.006 |

Total parameters SHALL be 61; existing IDs, order and ranges MUST NOT change. `belt_level` (0..1, default 0) and `belt_radius` (0.1..0.55, default 0.3) remain.

(Previously: 58 parameters, "No third belt parameter SHALL exist".)

#### Scenario: Count and order
- GIVEN the built processor
- WHEN parameters are enumerated
- THEN there are 61, the first 58 match the previous IDs in order, and the last three are `belt_count`, `belt_size`, `belt_width`

#### Scenario: Defaults
- GIVEN a fresh processor
- WHEN the values are read
- THEN `belt_count` = 8, `belt_size` = 200, `belt_width` = 0.006, and the engine receives them

#### Scenario: Ranges
- GIVEN each new parameter
- WHEN set below minimum and above maximum
- THEN it clamps to its range

### Requirement: Version hint

The three new parameters SHALL carry a new hint `kParameterVersionBeltRing` = 4. Older parameters keep their hints (54 at `kParameterVersion`, comets 2, `belt_level` and `belt_radius` 3). The parameter-version test and `allExpectedIds` MUST be updated.

#### Scenario: Hints
- GIVEN the parameter list
- WHEN version hints are read
- THEN the first 54 equal `kParameterVersion`, comet parameters equal 2, belt level/radius equal 3, and the three new ones equal 4

### Requirement: State and automation round trip

All belt parameters SHALL survive state save/load and be automatable. Projects saved without the new parameters SHALL load with `belt_count` = 8, `belt_size` = 200, `belt_width` = 0.006, and (when `belt_level` = 0) render identically to the pre-change output.

#### Scenario: Round trip
- GIVEN `belt_count` = 16, `belt_size` = 90, `belt_width` = 0.12
- WHEN state is saved and restored
- THEN all three are restored

#### Scenario: Legacy state
- GIVEN a state blob from a 58-parameter project
- WHEN loaded
- THEN the new parameters hold their defaults and output matches the pre-change render for `belt_level` = 0

### Requirement: Presets

Factory presets SHALL remain audibly unchanged (no new presets). Every preset SHALL carry `belt_level` = 0 and the default `belt_count`, `belt_size`, `belt_width`. The Init preset SHALL equal parameter defaults.

#### Scenario: Init equals defaults
- GIVEN the Init preset applied
- WHEN all parameters are compared with defaults
- THEN all 61 match

#### Scenario: Factory presets neutral
- GIVEN each factory preset applied
- WHEN `belt_level` is read
- THEN it is 0

### Requirement: Editor knobs

The editor SHALL expose the belt knobs Level, Radius, Rocks, Size and Width inside the Belt tab (see `object-tabs`). The 19-knob single-grid requirement is replaced by the per-tab layout. The star chart SHALL draw the belt ring (see `belt-ring`).

(Previously: 19 knobs in cells 18 and 19, and "The editor MUST NOT draw the belt ring in v1".)

#### Scenario: Belt knobs reachable
- GIVEN the Belt tab active at 760x560
- WHEN `knobBounds()` is read
- THEN it includes Belt Level, Radius, Rocks, Size and Width

### Requirement: Documentation

`README.md` SHALL document Belt Level, Radius, Rocks, Size and Width, the ring, the drag/wheel gestures and the tabs. `openspec/ROADMAP.md` SHALL mark the item with its current status.

## REMOVED Requirements

### Requirement: No ring drawing in v1 (scenario "No ring drawing")
(Reason: the ring is drawn from belt telemetry; superseded by `belt-ring` Ring drawing.)

### Requirement: No third belt parameter (clause of Parameters)
(Reason: `belt_count`, `belt_size` and `belt_width` are added.)
