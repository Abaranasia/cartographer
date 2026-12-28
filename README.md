# Cartographer

A generative ambient synthesizer (VST3 + Standalone, JUCE/C++17). You do not compose notes: you explore an
imaginary astronomical system on a celestial map (the "Star Chart"). A star sits at the centre; up to six planets
orbit it, each planet is a drone voice, and the geometry of the system is the music.

## Concept and musical mapping

| Idea | How it sounds | Where |
|---|---|---|
| **Orbital distance -> pitch** | Orbital frequency follows Kepler's third law, `T ~ a^1.5`, so `f ~ a^-1.5`. `log2(ratio) = 1.5 * log2(a0 / a)` with `a0 = 0.3` (the reference radius plays the Root). Moving a planet outward lowers it; 4x the distance is 3 octaves down. The result can be snapped (param **Snap**) to the nearest degree of the current just-intonation mode. | `Scales.h` |
| **Root** | `rootHz` from the **Root** parameter times the MIDI transposition: a note-on transposes the whole system relative to C4 (note 60 = neutral), gliding over ~0.25 s. With **Drone Always On** the drone plays continuously; without it the drone gate follows the held keys. Pitch bend, mod wheel, velocity and sustain add performance control (see [MIDI](#midi)). | `Engine.cpp` |
| **Eccentricity** | Each orbit is an ellipse with the star at a focus (Kepler's equation is solved numerically). The instantaneous point drives sound: pitch drift (up to +-2.5 semitones, sharper near the star), filter cutoff, amplitude and FM depth. Orbital speed follows `n ~ a^-1.5` times **Time Scale** (tempo independent). | `Kepler.h` |
| **Dragging** | Dropping a planet at polar `(r, theta)` is inverted exactly (`solveDrop`) into the mean orbit `(a, phase)`, taking the orbit's current advance into account, and written to `pN_radius` / `pN_phase` (host gestures + automation). | `StarChart.cpp` |
| **Gravity** | A bounded, deterministic influence model (not an N-body integrator): softened inverse-square pull between planet pairs drives detune toward the neighbour's pitch (|x| <= 40 cents) plus a slow beating offset, ducking/swelling by relative mass (louder planets weigh more), and brightness. **Gravity** scales it; 0 is exactly neutral. | `GravityField.h` |
| **Moons** | 0-2 per planet. Each moon orbits on a fixed ellipse; every periapsis and apoapsis crossing plays a "spectral bell" note (inharmonic partials 1, 2.76, 5.40, 8.93, 13.34, 18.64 with exponential decays). Notes come from a seeded random walk over the degrees of the current mode, rooted on the planet's pitch; velocity follows the moon's orbital speed at the crossing. Reproducible for a given **Seed**. Level: **Moons** and **Bells**. | `Engine.cpp`, `BellBank.h` |
| **Solar Activity** | A seeded mean-reverting random walk toward the parameter plus rare Poisson flares (none at 0). It opens a coloured noise bed and shapes a granular cloud (density, size and pitch scatter) that samples a 2.5 s buffer fed by the planet drone mix. Flares briefly brighten everything. | `SolarActivity.h`, `NoiseTexture.h`, `GrainCloud.h` |
| **Alignments** | A detector finds 3+ planets within **Align Tolerance** (conjunction) or on a line through the star (opposition), with hysteresis (releases only at 1.6x the tolerance) and a 25 s cooldown, so events are rare. An event advances the mode (Lydian -> Dorian -> Phrygian -> Whole Tone -> Spectral -> Mixolydian -> Aeolian -> ...) with a 6 s smoothstep crossfade of the ratio tables and triggers a slow bell chord swell. **Force Alignment** fires one event for testing. | `AlignmentDetector.h` |
| **Master** | Preallocated Freeverb-style stereo reverb, DC blocker, master gain and a bounded soft limiter (never exceeds +-1; non-finite samples become 0). | `MasterStage.h` |

Planets are panned by the map x position. Everything is smoothed or glided; mode changes crossfade; the engine
renders identical audio for any host block size.

## Layout

| Path | Contents |
|---|---|
| `Source/core` | `cartographer_core`: JUCE-free static library: `Rng`, `Kepler`, `Scales` (+ `ModeCrossfader`), `GravityField`, `AlignmentDetector`, `SolarActivity`, `DroneVoice`, `BellBank`, `GrainCloud`, `NoiseTexture`, `MasterStage`, `Engine` (+ `EngineParams`, lock-free `EngineTelemetry`) |
| `Source/plugin` | `CartographerPlugin` (VST3 + Standalone): processor, APVTS layout, `PresetManager`, `StarChart` map component, editor, look and feel |
| `tests` | Catch2 v3 tests of the core (incl. a 10 s offline render) and a guard that the core links no JUCE |
| `tests/plugin` | Opt-in Catch2 tests of the real processor, parameter contract, state, audio, drag round trip and editor |
| `cmake` | Warning policy, pinned JUCE fetch, JUCE-link guard script |

## Build and test

Requirements: CMake 3.25+, a C++17 compiler (developed with Visual Studio 18 2026, MSVC), git. Catch2 v3.8.1 is
fetched at a pinned commit (offline: `-DFETCHCONTENT_SOURCE_DIR_CATCH2=<checkout>` or `-DCARTOGRAPHER_USE_SYSTEM_CATCH2=ON`).

Core library and tests (no JUCE needed):

```
cmake -S . -B build -G "Visual Studio 18 2026"
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

Plugin (VST3 + Standalone) and plugin-layer tests, in a separate build directory. JUCE comes from
`CARTOGRAPHER_JUCE_DIR` (default `../../JUCE`), falling back to the pinned download (JUCE 9.0.0) when that path has no JUCE
(`-DCARTOGRAPHER_JUCE_FETCH=OFF` to forbid the download):

```
cmake -S . -B build-plugin -G "Visual Studio 18 2026" -DCARTOGRAPHER_BUILD_PLUGIN=ON
cmake --build build-plugin --config Release --target cartographer_plugin
cmake --build build-plugin --config Release --target cartographer_plugin_tests
ctest --test-dir build-plugin -C Release --output-on-failure
```

Artifacts: `build-plugin/Source/plugin/CartographerPlugin_artefacts/Release/VST3/Cartographer.vst3` and
`.../Standalone/Cartographer.exe`. `COPY_PLUGIN_AFTER_BUILD` is off; copy the `.vst3` to
`C:\Program Files\Common Files\VST3` yourself. Debug builds work but the engine tests render many seconds of audio, so
prefer Release for test runs.

## Parameters (61, IDs are stable and lowercase)

Globals: `root` (MIDI note 24-72, default A2), `scale_mode` (7 modes), `drone_always_on`, `drone_level`, `bells_level`,
`moons_mix`, `grain_level`, `noise_level`, `solar_activity`, `gravity`, `time_scale` (0.05-8x), `snap`, `reverb_mix`,
`reverb_size`, `master_volume` (dB), `align_tolerance` (2-30 deg), `seed` (0-9999), `force_alignment` (momentary).

Per planet `pN_*` for N = 1..6: `enable`, `radius` (0.1-0.55, semi-major axis), `phase` (turns, 0-1; orbital phase offset),
`ecc` (0-0.9), `level`, `moons` (0-2).

Appended after the planets (parameter version hint 2): `comet_rate` (0-1, default 0 = off) and `comet_level` (0-1,
default 0.6). Older states and presets that lack them load with comets off.

Appended after the comets (parameter version hint 3): `belt_level` (0-1, default 0 = off) and `belt_radius` (0.1-0.55,
default 0.3). Older states and presets that lack them load with the belt off.

Appended after the belt (parameter version hint 4): `belt_count` ("Rocks", 1-24, default 8), `belt_size` (40-600 ms,
default 200) and `belt_width` (0-0.2, default 0.006). States and presets written before them load these defaults, and
with `belt_level` at 0 they render exactly as before.

State is the APVTS tree plus a `schemaVersion` property; planet positions are the radius/phase parameters, so they persist
and automate. The current preset name is stored as an extra `presetName` property (old states without it load fine; the
schema version stays 1). The orbit clock (each planet's orbital advance in turns) is saved as an additive `orbitClock`
property (six 16-digit hex words, the exact bit patterns of the doubles) and restored on load, so planets resume at
the same positions and rendering after a restore is deterministic. It is applied by the audio thread at the next
32-sample control tick. States without the property, or with a corrupt one, start the orbits at 0; presets never
change it. Other time-dependent state (moon phases and note walks, solar activity walk, alignment cooldown, voice and
reverb tails) is not persisted: it re-seeds from the Seed parameter on load.

## Editor

Resizable (default 900x640). Star chart with rings, angle ticks, glowing star with solar-flare pulse, elliptical orbit paths,
planets (hover highlight), moons, gravity lines (alpha follows the pull), alignment flash, current mode and last alignment
event. Drag a planet to move it, mouse wheel over a planet for eccentricity, double-click to enable/disable. Drag the
belt ring to change Belt Radius and use the mouse wheel over it to change Belt Width (a planet wins where it overlaps
the ring). Right panel: mode selector, Drone Always On, Force Alignment, 15 global knobs in a 5x3 grid with the level
meter as a narrow strip beside it, then a tab strip (Planet, Belt, Comets) over the panel of the chosen object. Planet:
the per-planet inspector. Belt: Level, Radius, Rocks, Size and Width. Comets: Rate and Level. Pressing a planet shows
the Planet tab and pressing or wheeling over the ring shows the Belt tab; the tabs can also be switched by hand, which
never changes the chart or any parameter, and the active tab is not saved. The panel is `clamp(width * 0.36, 330, 400)`
pixels wide.

### Comets

Rare, seeded comets cross the chart on highly eccentric orbits. **Comet Rate** sets how often one appears (0 = never,
the default, which keeps the output bit-identical to a build without comets; the chance per second grows with the
square of the rate) and **Comet Level** sets how strong the effect is (0 = silent). There is at most one comet at a
time, the first appears no sooner than 10 s after start, and a pass takes 20-45 s at Time Scale 1 (shorter when Time
Scale is higher). While it is near the star it bends the drone pitch by up to 3 semitones times Comet Level (up while
approaching, down while leaving, none at the edges or at periapsis), opens the filter and raises the grain cloud. At
periapsis a bright bell sounds, followed by up to three softer, lower tail bells; these never steal a voice from an
alignment or a moon. The orbits come from the Seed, so a given Seed and parameter set always renders the same comets,
whatever the host block size. In the editor the comet is a bright head with a tail pointing away from the star (longer
the closer it is) and a flash ring at periapsis, drawn only from the engine telemetry.

### Asteroid belt

A parametric belt on the shared grain stream, with no sound source of its own, drawn on the star chart as a ring of
real grains. **Belt Level** (0 = off, the default, which keeps the output bit-identical to a build without the belt)
turns the belt up: it adds `Level x Rocks / Size` grains per second (40 at the defaults, at most 600) and up to 0.25 of
grain level on top of the Solar and comet terms; because the grains listen to the gated drone mix, the belt is audible
even with Grains at 0, and it is silent when the drone gate is closed. **Rocks** (1-24) is the mean number of live belt
grains at Level 1 and **Size** (40-600 ms) is the length of a belt grain; a belt grain keeps its own length, pitch
spread and pan and ignores the Solar grain size and scatter. **Belt Radius** (0.1-0.55, default 0.3) sets the pitch
through the same period-law mapping, scale and Snap as a planet radius: 0.3 means no transposition, a smaller radius
plays higher (up to 2.5 octaves) and a larger one lower. **Width** (0-0.2, default 0.006) spreads each grain over the
radii `Radius +- Width`, so a wider ring spreads the pitch; with Snap above 0 a grain plays a scale step plus a detune of
at most half a semitone, which keeps a narrow ring shimmering. Each grain orbits the star with the same Kepler speed as a
planet (scaled by Time) and its pan follows its x position, so a larger ring has a wider stereo image. Only the belt's
share of the spawned grains is transposed, so the Solar and comet grains keep their pitch and the sound grows in smoothly
as the level leaves 0.

The ring is always drawn as a faint guide band spanning `Radius +- Width` (at least 2 px thick), even at Level 0. With
Level above 0 each live belt grain is an asteroid drawn at the radius and angle it is sounding at, fading in and out with
the grain; when the drone gate is closed the asteroids keep moving but dim to 30%. Drag the ring to set Belt Radius and
use the wheel over it for Belt Width. Gestures are one host change gesture each, and the ring is drawn below the
planets, which win where they overlap it.

### Presets

A preset bar sits above the star chart: a combo box (Factory presets, then User presets), previous/next buttons (wrap
around), Save (name prompt, asks before overwriting) and Delete (user presets only). The combo shows "(modified)" when the
parameters differ from the loaded preset. There are 8 factory presets (including a deterministic `Init` equal to the
parameter defaults); they are read-only and embedded in code. User presets are `*.cartographerpreset` XML files (the APVTS
state plus `schemaVersion` and `presetName`) in `%APPDATA%/Cartographer/Presets` (the per-user application data folder on
other platforms). Names are sanitised for file systems; corrupt, foreign or newer-schema files are rejected and leave the
current sound untouched. Loading writes parameters from the message thread and does not restore orbit time or Force Alignment.

## MIDI

Omni-channel (the channel is ignored); everything below is transient: it is not saved in the plugin state, presets and
state loads do not touch it, and `prepareToPlay` resets it. Events are applied on the engine's 32-sample control grid
(smoothed there), so the output is bit-identical for any host block size and any position of an event inside a chunk.

| Control | Behaviour |
|---|---|
| Note on / off | Transposes the system relative to C4 (60 = neutral), ~0.25 s glide; the newest held key wins, releasing falls back to the previous one. |
| Pitch bend | Standard +-2 semitones, 14-bit, centre (8192) = no change, ~30 ms smoothing. It adds to the note transposition *before* the pitch mapping, so drones, moon notes and alignment chords move together and snapped intervals keep their ratios (drift and gravity detune ride on top as before). |
| Mod wheel (CC1) | 0..1 (~50 ms smoothing) adds up to **+0.6 Solar Activity** and **+0.5 Gravity** inside the engine, capped at 1 (a value already above 1 is not lowered). The parameters themselves are never written, so host automation and saved state are untouched. |
| Velocity | With **Drone Always On** off, the drone gate of a held-note session opens to `0.3 + 0.7 * velocity` (0 -> 0.3, 0.5 -> 0.65, 1 -> 1.0): never silent, never above the Drone level. The gate glides (~0.8 s), and releasing back to an earlier held key uses that key's velocity. Ignored with Drone Always On. |
| Sustain (CC64) | `>= 64` is down. With Drone Always On off, a key released (or played) while the pedal is down keeps the gate open until the pedal is released. Pedal down with no keys opens nothing; releasing it while keys are held keeps them sounding. |
| CC123 / CC120 | All notes off: clears held and sustained keys (the transposition stays). |
| CC121 | Reset all controllers: bend centre, mod wheel 0, sustain up (held keys are kept). |

Out-of-range data bytes are clamped; all other messages are ignored.

## Known limitations

See the project hand-over notes: MIDI is limited to root transposition and the performance controls above (no per-moon or
per-planet mapping, no MIDI learn, no aftertouch/channel handling), the editor shows no performance feedback, the editor is not tested with real mouse events (only the drag maths and hit testing).
