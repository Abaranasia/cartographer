# Object Tabs Specification

## Purpose

Per-object control tabs (Planet, Belt, Comets) in the plugin editor, so object controls fit at 760x560 and the layout scales to future objects. Lives in `Source/plugin`.

## Requirements

### Requirement: Always-visible global knobs and tab strip

The editor SHALL keep the 15 global knobs (filling the 5x3 grid) and the level meter always visible, the meter being a narrow side strip beside the grid rather than a grid cell, and SHALL provide a tab strip with the tabs Planet, Belt and Comets. Exactly one tab is active. Planet shows the existing planet inspector, Belt shows Level, Radius, Rocks, Size and Width, and Comets shows Rate and Level.

#### Scenario: Tabs present
- GIVEN the editor
- WHEN laid out
- THEN the three tabs exist and exactly one is active

#### Scenario: Belt tab contents
- GIVEN the Belt tab active
- WHEN visible knobs are listed
- THEN they are the five belt knobs

### Requirement: knobBounds returns only visible knobs

`knobBounds()` SHALL return the bounds of the knobs that are visible in the current tab plus the always-visible global knobs, never knobs of hidden tabs. The planet inspector tests MUST keep working through `setPlanet`.

#### Scenario: Hidden tab excluded
- GIVEN the Belt tab active
- WHEN `knobBounds()` is read
- THEN it contains no Comets or Planet-inspector knobs

#### Scenario: Planet inspector via setPlanet
- GIVEN `setPlanet(i)` is called
- WHEN the editor updates
- THEN the Planet tab is active and its inspector knobs are visible

### Requirement: Layout fits

At 760x560 (minimum) and at 900x640, for every tab, all visible knobs, the meter and the tab panel SHALL lie inside the editor bounds and none SHALL overlap each other. The tab panel SHALL be at least 150 px tall at 760x560. The minimum window size MUST stay 760x560.

#### Scenario: Minimum size per tab
- GIVEN the editor at 760x560
- WHEN each tab is activated and laid out
- THEN all visible knobs and the meter are inside bounds and non-overlapping, and the panel is at least 150 px tall

#### Scenario: Larger size
- GIVEN the editor at 900x640
- WHEN each tab is activated
- THEN the same fit rules hold

### Requirement: Tab follows chart selection

Selecting an object on the star chart SHALL activate its tab: clicking a planet (including the already selected one) selects Planet, and pressing or wheeling over the ring selects Belt. The comet cannot be clicked on the chart, so no chart gesture selects Comets; it is reached by the tab only. The user MUST still be able to switch tabs manually, and a manual switch SHALL NOT change chart state.

#### Scenario: Ring selects Belt
- GIVEN the Planet tab active
- WHEN the ring is pressed
- THEN the Belt tab becomes active

#### Scenario: Planet selects Planet
- GIVEN the Belt tab active
- WHEN a planet is clicked
- THEN the Planet tab becomes active with that planet in the inspector

#### Scenario: Manual switch
- GIVEN any tab
- WHEN another tab is clicked
- THEN it becomes active and chart selection and parameters are unchanged

### Requirement: No new parameters in the tab change

The tab layout change SHALL NOT add, remove or rename parameters, nor alter any parameter's attachments (each knob keeps controlling the same parameter ID).

#### Scenario: Parameter set unchanged by tabs
- GIVEN the tabs-only build
- WHEN parameters are enumerated
- THEN IDs, order and attachments equal those before the refactor
