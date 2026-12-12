# Cartographer - Astronomy Research for Sound Design

Scope: astronomical concepts that map believably and usefully onto synthesis and interaction.
Priority key: MUST / SHOULD / NICE. RT cost = cost on the audio thread (per block unless stated).

Verification legend:
- [V] = number checked against a fetched source this session (URL given).
- [K] = standard textbook value from memory, NOT re-verified here; double-check before hard-coding.
- [!] = uncertain or source inconsistency.

---

## 0. Design principle (read first)

Two time scales must be decoupled:

1. Orbital clock (musical): planets move on a "musical time" axis. One reference planet period = a user-set musical duration (e.g. 8 bars, or 20-120 s). Everything else is derived from period ratios. Real periods are irrelevant; real RATIOS are the gold.
2. Audio rate: oscillators run at audio rate. Orbital state (angle, radius) is updated at control rate (per block or 100-500 Hz), never per sample.

Key insight: Kepler's third law (T^2 ~ a^3) is the single mapping that turns "distance" into "pitch" in a physically-grounded way, and it produces ratios that are consonant exactly when real systems are in resonance. So the map position -> a -> T -> frequency ratio is the backbone. Everything else is modulation of or on top of it.

---

## 1. Orbital mechanics core

### 1.1 Kepler's laws
- Physics: (1) orbits are ellipses with the star at one focus; (2) the radius vector sweeps equal areas in equal time (fast at periapsis, slow at apoapsis); (3) T^2 ∝ a^3. [V] Third law statement confirmed: https://en.wikipedia.org/wiki/Harmonices_Mundi
- Mapping:
  - Period: T = k * a^1.5 (a in map units). Frequency ratio between planets i and j: f_i/f_j = (a_j/a_i)^1.5. Pitch in semitones: s = -18 * log2(a/a_ref) (since 12 * 1.5 = 18 st per octave of distance... precisely: s = 12*1.5*log2(a_ref/a) = 18*log2(a_ref/a)).
  - Variant ("exponent knob"): f ∝ a^-p with p in [0.5, 2], default 1.5. Lower p compresses range so a big map does not span 8 octaves.
  - Pitch quantization: optional snap of a to the nearest value giving a ratio in the active scale (see 2.x "resonance snap").
  - Kepler's 2nd law gives "swing": angular speed ω(t) varies as (1+e cos ν)^2 / (1-e^2)^1.5, which is a free, physically correct non-sinusoidal LFO shape for eccentric planets (fast pass at periapsis = accent/pitch bend peak).
- RT cost: trivial (pow, log2 at control rate). Risk: low. Clamp a in [a_min, a_max] to avoid inf pitch.
- Priority: MUST.

### 1.2 Kepler's equation (solver)
- Physics: M = E - e sin E links mean anomaly M (uniform in time) to eccentric anomaly E; position follows x = a(cos E - e), y = b sin E. [V] https://en.wikipedia.org/wiki/Kepler%27s_equation
- Solver recommendations (cheap, bounded, deterministic):
  - Newton: E_{n+1} = E_n - (E_n - e sin E_n - M)/(1 - e cos E_n). Start E0 = M for e < 0.8, E0 = π for higher e [V, same source]. For e ≤ 0.9 a fixed 4-6 iterations is enough for audio-visual use. Risk: derivative 1 - e cos E → 0 as e → 1 (unstable) [V].
  - Safer for a plugin: clamp e ≤ 0.9 (musically that is already extreme) and use a FIXED iteration count (no data-dependent loop), e.g. 3 Halley steps from a good starting guess E0 = M + e sin M (+ 0.5 e^2 sin 2M). Halley/Danby (cubic convergence) and Markley (1995) are the standard references (named in the Wikipedia reference list; method details [K]).
  - Fallback: 8-12 bisection steps on [M - e, M + e] (guaranteed bracket) if you want absolute robustness; ~17-18 iterations for 4-5 digits [V].
  - Wrap M to [-π, π] first. Use float math, no allocations, no exceptions.
- True anomaly: ν = 2 atan2( sqrt(1+e) sin(E/2), sqrt(1-e) cos(E/2) ); r = a(1 - e cos E).
- Cost: ~50-150 flops per planet per control tick; 8 planets at 200 Hz is negligible. Risk: low with clamped e and fixed iterations.
- Priority: MUST.

### 1.3 Eccentricity as modulation (the user's e -> modulation idea)
- Physical basis: distance varies r = a(1-e) .. a(1+e); speed varies ~ (1+e)/(1-e) between periapsis and apoapsis (vis-viva).
- Mappings:
  - Pitch glide: instantaneous frequency f = f0 * (a/r)^p. Over one orbit pitch sweeps a ratio of ((1+e)/(1-e))^p. For e=0.2, p=1.5 → ratio 1.83^... compute: (1.2/0.8)^1.5 = 1.84 (~10.5 st). This is large; scale by a "depth" knob (suggest default 0.15-0.3 of the physical swing so the planet stays tonal).
  - Filter cutoff / brightness follows 1/r (closer to the star = brighter, "hotter"). Equation: fc = fc0 * (a/r)^q, q ∈ [0, 2].
  - Amplitude: ∝ (a/r)^2 (inverse-square "irradiance"), soft-limited.
  - Stereo pan: x = r cos ν projected, orbit angle as azimuth.
  - Vibrato: the 2nd-law angular speed profile as LFO shape (see 1.1).
- RT cost: trivial. Priority: MUST.

---

## 2. Resonances: the source of consonance

### 2.1 Mean-motion resonance (MMR) basics
- Physics: when orbital periods are in small integer ratio p:q, repeated conjunctions occur at the same orbital phase and gravitationally lock the bodies. Resonant systems survive for billions of years, and period ratios ARE consonant musical intervals (3:2 fifth, 2:1 octave, 4:3 fourth, 5:3 major sixth, 8:5 minor sixth).
- Verified examples [V] https://en.wikipedia.org/wiki/Orbital_resonance :
  - Laplace resonance Io:Europa:Ganymede period ratio 1:2:4 (i.e. 4:2:1 in orbital frequency); resonant angle λIo - 3λEu + 2λGa ≈ 180°, librating with amplitude 0.03° and period ≈ 2000 days. Individual periods ≈ 1.769 / 3.551 / 7.155 d [K].
  - Neptune:Pluto 3:2 (Pluto 2 orbits per 3 of Neptune); actual long-term ratio ≈ 1.503 due to perihelion precession; minimum Pluto-Neptune separation 17 AU.
  - Kepler-223: period ratio 3:4:6:8 (7.3845, 9.8456, 14.7887, 19.7257 d), first confirmed 4-body resonance.
  - Saturn moons: Dione-Enceladus 1:2, Hyperion-Titan 3:4, Tethys-Mimas 1:2 type.
  - Jupiter-Saturn near 5:2 ("Great Inequality", ~800 yr randomization), but no true libration (no dynamical significance, per the same page).
- Mapping ("resonance snap" / "lock"):
  - Compute ratio R = T_outer/T_inner. Find nearest simple fraction p/q (p,q ≤ 8) via Stern-Brocot / small search table (precomputed list of ~25 ratios).
  - Detune δ = R - p/q. If |δ| < capture width (e.g. 3-4%), apply a soft "gravitational pull" that nudges a_outer toward the exact ratio (restoring force ∝ -δ), producing an audible lock: beating slows and stops. This IS the physics (resonant capture) and is musically the same as a "magnetic" pitch snap, but smooth and organic.
  - Visual: draw resonance bands (rings) on the map at a values where p:q is exact relative to selected planet: a_res = a_ref (p/q)^(2/3).
  - Beating: leave detuned 1-3% ratios unsnapped by default = slow chorus/beat between oscillators ("near-resonance shimmer"), exactly as real near-resonant systems (TRAPPIST-1, 8:5 = 1.603).
- RT cost: low; the fraction search runs at control rate on ≤ 8 planets; no allocation. Risk: avoid chatter at the capture boundary (hysteresis).
- Priority: MUST.

### 2.2 Resonant chains (preset gold)
- TRAPPIST-1 [V] https://en.wikipedia.org/wiki/TRAPPIST-1 and Orbital_resonance page:
  - Periods (d): b 1.510826, c 2.421937, d 4.049219, e 6.101013, f 9.207540, g 12.352446, h 18.772866.
  - Neighbor ratios ≈ 1.603 (8:5), 1.672 (5:3), 1.507 (3:2), 1.509 (3:2), 1.342 (4:3), 1.520 (3:2). Overall chain ≈ 24:15:9:6:4:3:2.
  - Star: M8V, 0.0898 Msun. [!] Wikipedia gives Teff 2,325 K in the infobox and ~2,566 K in the text; use ~2,500 K and treat as approximate.
  - Semi-major axes (AU): 0.01154, 0.01580, 0.02227, 0.02925, 0.03849, 0.04683, 0.06189.
- Kepler-90 [V] https://en.wikipedia.org/wiki/Kepler-90 : periods (d) b 7.008, c 8.719, i 14.449, d 59.737, e 91.939, f 124.914, g 210.735, h 331.603. Near-ratios b:c ≈ 4:5, c:i ≈ 3:5, i:d ≈ 1:4, d:e:f:g:h ≈ 2:3:4:7:11, f:g:h ≈ 3:5:8. Note: Wikipedia's own spectral class is inconsistent (F9IV/V vs "G-type") [!].
- PSR B1257+12 [V] https://en.wikipedia.org/wiki/PSR_B1257%2B12 : planets A/B/C periods 25.262 / 66.5419 / 98.2114 d; B:C ≈ 1.476 (near 3:2, computed). Pulsar spin 6.2185 ms (160.8 Hz) - literally an audible-rate pulse train, see 5.4.
- Laplace-type triples: every consecutive triple in a chain satisfies a 3-body angle relation; a musically natural "chord" mapping: a triple 4:2:1 = octave stack, 6:4:3 = open major/sus voicing, 3:2 with 4:3 = fifth+fourth.
- Priority: MUST (as preset data), SHOULD (as UI "resonance chain" visualisation).

### 2.3 Solar-system near resonances (for default system)
- Jupiter:Saturn ≈ 5:2 [V]. Venus:Earth ≈ 13:8 (8 Earth yr ≈ 13 Venus yr; periods 224.70 d / 365.26 d, ratio 1.6255 vs 1.625) [K]. Planet periods used: Mercury 87.97, Venus 224.70, Earth 365.256, Mars 686.98, Jupiter 4332.6, Saturn 10759 d [K].
- Use: default "Sol-like" preset gives mostly NON-simple ratios (an inharmonic, dissonant-but-calm spectrum). Excellent contrast with resonant presets: a "resonance quality" metric (section 6.3) can drive consonance.

---

## 3. Music of the spheres history and sonification prior art

| Item | Content | Source |
|---|---|---|
| Pythagorean harmonia mundi | Planets' distances/speeds assigned to string-length ratios; the "music" is inaudible. | https://en.wikipedia.org/wiki/Musica_universalis [K, page not fetched] |
| Kepler, Harmonices Mundi (1619) | Assigns musical intervals to the ratio of a planet's extreme angular velocities seen from the sun: Earth 16:15 (semitone, mi-fa), Venus 25:24 (diesis); Mars-Jupiter neighbour orbits 18:19 is the "exception". Third law announced here. | [V] https://en.wikipedia.org/wiki/Harmonices_Mundi |
| Kepler's other ratios | Saturn ~4:5 (major third), Jupiter 5:6 (minor third), Mars 2:3 (fifth), Mercury ~ a ninth or larger with high e [K, unverified; the Wikipedia page lists only Earth/Venus/Mars-Jupiter]. | |
| TRAPPIST-1 sonification (2017) | Matt Russo, Dan Tamayo, Andrew Santaguida (SYSTEM Sounds): each orbit = piano note, drum hit when planets align, periods scaled up by ~ 1e5 to audible rhythm; resonance heard as rhythm/harmony. | https://www.space.com/37176-trappist-1-planets-resonance-musical-harmony-video.html (also search listing: scientificamerican.com podcast "Song of the Stars") [scaling factor K, verify] |
| Saturn moons/rings music | U of T SYSTEM Sounds. | https://www.utoronto.ca/news/u-t-astrophysicists-make-music-moons-and-rings-saturn |
| Chandra "A Universe of Sound" | Pixel-to-pitch image sonification (frequency vs. height, time vs. x). | https://www.chandra.harvard.edu/sound/ |

Takeaways for design:
- Prior art maps each orbit to a RHYTHM first (periods scaled to audible tempo), then to PITCH by octave-shifting the orbital FREQUENCY up by 2^n. This is the same approach: Cartographer's frequency f_i = f_base * 2^k * (T_ref/T_i) with k chosen to land in range. Same planet gives both its rhythmic pulse (orbital phase = trigger) and pitch (orbit freq folded by octaves). That gives genuine "music of the spheres" coherence: rhythm and pitch are the same ratio at two scales.
- Kepler's idea (angular-velocity extremes → interval) maps directly onto eccentricity: interval = (1+e)^2/(1-e)^2 ratio of max/min angular velocity... [K derived: ω_max/ω_min = ((1+e)/(1-e))^2]. Check: Earth e=0.0167 → 1.0692 ≈ 16:15 = 1.0667 (Kepler's value). Good, we can quote this as a "Kepler interval" readout per planet, e.g. e=0.1 → ratio 1.494 ≈ perfect fifth. Cute UI: show the interval name next to each planet's eccentricity. Priority: SHOULD (cheap UI, strong story).

---

## 4. Orbital zones and relationships (dragging on the map)

### 4.1 Hill sphere
- Physics: region where a planet's gravity dominates the star's: r_H ≈ a (m/3M)^(1/3). Stable prograde moons live within roughly 1/2-1/3 r_H [K]; Wikipedia gives Earth r_H ≈ 1.47e6 km and the Moon at 0.262 r_H; Jupiter r_H ≈ 0.338 AU, farthest moon at 0.49 r_H [V] https://en.wikipedia.org/wiki/Hill_sphere (page carries citation-needed tags [!]).
- Mapping: moon capture/escape on the map. A moon is "bound" if its distance from the planet < 0.4 r_H; dragging a planet closer to the star shrinks r_H, so outer moons are stripped (voice fades out, then re-parents to star or becomes a "free" bell). Dragging near another heavy planet transfers moons ("capture event").
- Moon orbit sizing: moon periods follow the same Kepler law around the planet: T_moon = k_m * a_moon^1.5 / sqrt(m_planet). Planet mass → how fast/high its bells ring.
- RT cost: trivial (cube root at control rate). Priority: MUST for moons (it gives a rule for how many/where).

### 4.2 Roche limit
- Physics: inside d ≈ 2.44 R (ρ_M/ρ_m)^(1/3) a fluid satellite is torn apart; rigid-body coefficient 1.26 [V] https://en.wikipedia.org/wiki/Roche_limit (1.26 is arithmetic of 2^(1/3) from the page's formula).
- Mapping: a moon crossing the Roche limit "shatters" into a granular ring (spawn N short grains at the moon's pitch plus harmonics, an elegant "planetary ring" texture). Ring = continuous granular cloud around the planet with density ∝ ring mass.
- RT cost: grain spawner with fixed pool; risk: grain count clamp (≤ 64-128 grains). Priority: SHOULD (great set-piece event, cheap).

### 4.3 Lagrange points
- Physics: five equilibria; L4/L5 (60° ahead/behind) stable if mass ratio > 24.96; L1-L3 unstable. L1/L2 sit about one Hill radius from the small body [V] https://en.wikipedia.org/wiki/Lagrange_point
- Mapping: place "trojan" fragment voices at L4/L5 that follow the planet at ±60° (a perfect, fixed, bounded phase offset = the same melody 1/6 of a cycle early/late = delay/echo canon locked to orbit). L1-L3 = unstable points where a dragged moon/asteroid wobbles: use a bounded saddle (see 7.2) for a "wobbling tension" effect.
- Dragging rule (cheap): trojans are kinematic (angle = planet angle ± 60°), no integration. Zero stability risk.
- Priority: NICE (SHOULD for the L4/L5 echo trick; it is almost free).

### 4.4 Tidal locking and precession
- Tidal locking: spin period = orbital period (1:1 spin-orbit), e.g. Moon. Mapping: a moon's amplitude modulation LFO (its own "rotation") locked 1:1 to its orbit = steady "face" timbre. Unlocked = free-running spin LFO ≠ orbit rate → phasing. Mercury 3:2 spin-orbit [K] = a 3:2 tremolo/orbit rate.
- Precession: the argument of periapsis slowly rotates (Pluto's perihelion precession makes the Neptune ratio 1.503 not 1.5 [V]). Mapping: slow drift of the orbit's ellipse orientation → long-time-scale evolution of stereo field and of detune. This provides non-looping evolution for generative ambient. Cost: one extra angle per planet. Priority: SHOULD.

---

## 5. Alignment events (calibrating "rare")

### 5.1 Synodic periods and conjunction frequency
- Pairwise synodic period: S_ij = 1/|1/T_i - 1/T_j| = T_i T_j / |T_i - T_j|.
- Verified examples:
  - Jupiter-Saturn great conjunction every ~19.86 yr (range 18y10m - 20y8m); every 3rd one ~60 yr (trigon, ~8° shift); pattern returns after ~800-900 yr; last 21 Dec 2020 (≈6 arcmin separation, closest since 1623); next 4 Nov 2040; triple conjunction 2238-39 [V] https://en.wikipedia.org/wiki/Great_conjunction
  - Venus transit pairs 8 yr apart separated by 121.5 and 105.5 yr, cycle ≈ 243 yr; last 2004 and 2012, next 2117 and 2125 [V] https://en.wikipedia.org/wiki/Transit_of_Venus
- Solar system multi-planet "all within N°" alignments are extremely rare [K; no source verified this session; the Wikipedia "Planetary alignment" page is only a disambiguation]. Use the formula below instead of quoting numbers.
- Frequency estimate for N planets with random phases, all inside an arc of width w (fraction of circle φ = w/360°): P ≈ N φ^(N-1). Example: 6 planets, 60° arc (φ=1/6): P ≈ 6 * (1/6)^5 = 7.7e-4. For a "rare" event ≈ once per ~10-20 minutes of music, tune φ so P_event * (events per sample interval) matches. Because planets are not random (resonances create correlation), measure empirically: simulate the preset offline and set the threshold so the event rate lands in target range.

### 5.2 Alignment detection math (cheap)
- Kuramoto-style order parameter on orbital angles θ_k (for a chosen subset or all): Z = (1/N) Σ e^{iθ_k}; R = |Z| ∈ [0,1]. R→1 = full syzygy (all same heliocentric longitude), R near 0 = spread out. Also the mean direction arg(Z) tells where the "alignment axis" points.
- For opposition/collinear (either side): use doubled angles, Z2 = (1/N) Σ e^{i2θ_k}. R2→1 means all on a line through the star (syzygy in the strict sense).
- Pair conjunction: |wrap(θ_i - θ_j)| < ε. Opposition: |wrap(θ_i - θ_j) - π| < ε. Transit/eclipse in the observer's frame: treat a viewer direction (e.g. map "up") and test if planet angle ≈ viewer axis within ε and radius ordering (inner in front).
- Event hysteresis: fire when R > R_hi (e.g. 0.92), re-arm when R < R_lo (0.7); cooldown timer (musical bars) to prevent spam.
- Cost: O(N) trig per control tick (can reuse cos/sin already computed for positions). Risk: none. Priority: MUST.

### 5.3 Mapping: what an alignment DOES (harmonic transformations)
Options, ranked by musical payoff:
1. Mode/chord transformation: syzygy of k planets triggers a pitch-set rotation: e.g. shift the active scale by a fixed interval, or move the root along the circle of fifths one step (a "great conjunction" = modulation). Use a 5-state or 7-state harmonic scheme so every event is audibly meaningful but never jarring.
2. Reharmonization of ratio snap: during an event raise the resonance capture width (planets are pulled into exact ratios for a few bars) = "gravitational choir" that resolves to consonance, then relax.
3. Spectral convergence: all oscillator detunes → 0 and partials align → a unison/"pure" moment (everything locks in tune), followed by slow re-spread. This is the audible signature of syzygy (rare = special).
4. Eclipse (occultation): when a planet crosses the star-listener axis, duck the star/noise layer (-12..-20 dB, 100-400 ms ramp) with a low-pass sweep; "totality" = brief near-silence with a reverb bloom. Transit = shallow (-1..-3 dB) amplitude dip of the star layer, rhythmic if the planet is fast (transit photometry). Cheap, great.
- Priority: MUST for 1+3, SHOULD for 2+4.

---

## 6. Gravity models safe for audio-rate use

### 6.1 Principle
Do not integrate N-body chaos per sample. Use control-rate (≤ 500 Hz) dynamics, fixed time step, bounded forces, and reduce to analytic Kepler orbits wherever possible. Options in order of safety:

A. Analytic Keplerian planets (recommended default): each planet on a fixed (a,e,ω,M0) orbit evaluated via the Kepler solver. 100% deterministic, no drift, no blow-up, exact periodic ratios. "Gravity" from dragging only edits orbital elements (a, e, ω). Cost: trivial. MUST.

B. Hierarchical systems: star → planets → moons each as a Keplerian two-body in a parent frame (moon pos = planet pos + moon Kepler orbit). Valid when moon a ≪ Hill radius, which is exactly 4.1's rule. Cost trivial. MUST.

C. Secular/perturbative nudges: slow time-averaged perturbations: precession rate ω̇ ∝ (m_perturber/M) (a/a_p)^k * n (k ~ 2-3 for outer perturbers) [K], eccentricity exchange via Laplace-Lagrange (linear ODE in (e cos ϖ, e sin ϖ); stable by construction if you use the analytic eigen-decomposition or keep it small). Cost: tiny; risk: low if clamped (e ≤ 0.9). SHOULD (makes "gravitational relationships change the music" real and slow, perfect for ambient).

D. Softened inverse-square with symplectic integration for a small set (≤ 8 bodies): F = -G m1 m2 r / (|r|^2 + ε^2)^(3/2), ε ~ 0.05-0.1 of the smallest orbit radius. Use leapfrog (kick-drift-kick) / velocity Verlet (symplectic, bounded energy error), fixed dt, 2-4 substeps per control tick; clamp max speed and max acceleration; if energy error exceeds threshold, project back to Keplerian elements (a "relax to analytic" fallback). Softening removes the 1/r² singularity. Cost: O(N²)=~64 force evals × substeps, trivial. Risk: moderate (chaos for close encounters is real physics; user dragging injects energy). Mitigate by running D in "gentle" mode: user drag moves the planet kinematically, others respond with damping. NICE/SHOULD.

E. Restricted three-body (star + 1 massive planet + test particles): test particles (moons/asteroid voices) feel the two massive bodies but exert no force, so cost is O(#particles) and the primaries stay on analytic circular/Kepler orbits (A). Gives horseshoe/tadpole/chaotic wobble for ambient "swarm" voices without destabilizing the main system. Integrate in the rotating frame (Lagrange points static) using Jacobi-bounded dynamics, with RK4 fixed step and a clamp that respawns a particle if |r| exceeds a bound (bounded by construction). SHOULD for an "asteroid belt / trojan swarm" granular voice cloud.

### 6.2 Determinism
Fixed dt per sample count (not wall-clock) and a seeded PRNG ⇒ the same project/host-transport position yields the same music (needed for offline bounce reproducibility). For hosts that jump transport, evaluate Keplerian state analytically at time t (A/B) rather than integrating; D/E need re-integration from a snapshot or must be flagged as non-deterministic across seeks.

### 6.3 "Resonance quality" metric
Q = Σ_pairs w_ij exp(-(δ_ij/σ)²), with δ_ij = distance of T_j/T_i to the nearest simple fraction, weight w_ij decreasing with p+q (simpler fractions weigh more). Use Q as the macro controller for consonance, reverb size, and visual "calm vs chaotic" state. Cost trivial. SHOULD.

---

## 7. Moons as bell-like secondary melodies
- Orbital fragments: a moon's orbital phase triggers a note per revolution (or per N revolutions); its orbital period relative to the planet's sets the rhythm; its pitch is a scale degree derived from its resonance with sibling moons (Galilean 4:2:1 gives octave-spaced triples, a natural arpeggio).
- Timbre: inharmonic bell via modal synthesis; a bell is a small set of damped sinusoids. Use partial ratios from section 8.2 (asteroseismic comb or classical bell 0.5, 1, 1.2, 1.5, 2, 2.5, 3 [K]). Moon mass → decay time and partial brightness; Hill radius fraction → distance from planet → stereo width.
- Resonant moon trios (Io/Europa/Ganymede 4:2:1, Titan-Hyperion 4:3 [V]) as presets for the bell layer.
- Cost: 8-12 modal partials per bell × ≤ 8 moons × ring-buffer polyphony (≤ 32 voices): ~0.5-1 µs/sample/voice; fine. Priority: MUST.

---

## 8. Stellar activity and textures

### 8.1 Solar activity (cycle, flares, wind)
- Physics: sunspot cycle ≈ 11 yr (range 9-14, mean maybe ~10.7), magnetic Hale cycle ≈ 22 yr; Maunder minimum ~1645-1715 had very few spots; flares/CMEs ~50× more frequent at maximum than at minimum (same-size flares) [V] https://en.wikipedia.org/wiki/Solar_cycle . Flare size distribution is a power law: dN/dE ∝ E^-α with α ≈ 1.5-2 [K].
- Mapping ("Activity" macro, 0..1, slowly modulated by a LFO with 8-64 bar period + random walk):
  - Noise layer level and spectral tilt: more active = brighter band-passed noise (centre 2-8 kHz).
  - Granular density: grains/s = g_min + (g_max - g_min) * A^1.5, e.g. 2 → 80 /s.
  - Flare events: Poisson process with rate λ = λ0 * 50^(A) per minute... use λ ∝ A^2, event magnitude drawn from a power law (Pareto α=1.8), each flare = short (50-300 ms) bright noise burst with fast-attack/exponential decay, plus pitch-up glissando of nearest planet by magnitude/…; big ones also trigger a "CME" slow swell (5-15 s) filtered noise.
  - Solar wind: constant 1/f^β (pink-to-brown) noise carried by slowly sweeping filters; wind speed ~ filter motion. Cost trivial.
- Each star can also vary the 'solar cycle' LFO to evolve the whole piece over minutes-hours (Maunder-minimum preset: activity ≈ 0 = quiet ambient).
- RT cost: low (noise + a few filters; granular needs a bounded grain pool). Priority: MUST.

### 8.2 Helioseismology and asteroseismology (spectral content for bells and textures)
- Solar p-modes: ~5 minute periods (around 3 mHz; Wikipedia says p-mode frequencies span about 1-5 mHz), low-degree modes (ℓ<4) show a comb-like regular spacing; granulation dominates the low frequencies and must be filtered out before analysing the modes [V] https://en.wikipedia.org/wiki/Helioseismology . Asteroseismology page confirms p/g/mixed modes and ℓ-degree concepts but gives no formulas [V] https://en.wikipedia.org/wiki/Asteroseismology .
- Scaling relations (from general literature, NOT confirmed this session [K]): asymptotic p-modes ν(n,ℓ) ≈ Δν (n + ℓ/2 + ε), large separation Δν ∝ sqrt(mean stellar density) (Sun ≈ 135 µHz), frequency of maximum power νmax ∝ g/√Teff (Sun ≈ 3090 µHz), small separation δν ≈ 9 µHz (Sun) [K]. Primary refs: Kjeldsen & Bedding 1995, https://arxiv.org/abs/astro-ph/9403015 [K, not opened]; Aerts, Christensen-Dalsgaard & Kurtz 2010 (book; cited by the asteroseismology page).
- Mapping to partial sets ("star timbre"):
  - Comb partials: f_n = f0 * (n + ℓ/2 + ε) / (1 + ε') — a near-harmonic but slightly stretched/shifted comb. With ε ≈ 1.2-1.5 (solar-like) [K] it gives a series like 1.0, 2.0, 3.0 stretched by a constant offset: spectrum looks harmonic with an off-origin, producing a characteristic "glassy" ambiguous-pitch sound. Randomize ℓ=0,1,2,3 sub-combs (ℓ-dependence = tiny offsets ½Δν, plus δν) → chorusing doublet/triplet peaks at each partial: natural chorus.
  - Bell voices and star "drone": use ~10-20 modes under a Gaussian envelope centred at νmax-equivalent (bell-shaped power envelope, FWHM ≈ 0.3-0.5 νmax [K]) with random excitation/damping (stochastic driven damped oscillators; each mode is a Lorentzian with lifetime days; compress to seconds). Stochastic re-excitation is an Ornstein-Uhlenbeck process = very granular, evolving, perfect for pad textures. Star type scales Δν and νmax (denser/smaller star = higher, wider-spaced partials).
  - Giants (red giants) have low νmax (~ 10-100 µHz) [K] → slow, deep, rich mixed-mode (dipole) textures = preset "Red Giant".
- Granulation/convection: Lorentzian ("Harvey") background, power ∝ 1/(1+(2πντ)²), solar granulation timescale ~ minutes [K] → generic pink-to-brown noise with a knee; implement with 1-2 one-pole filters on white noise. Cost trivial.
- Cost: each mode is a 2nd-order resonator (2 mults) driven by noise; 20 modes × 2 stars trivial. Priority: SHOULD (bells + pads), MUST for a basic "star noise".

### 8.3 Pulsars (timing and periodicity)
- Physics: rotating neutron stars emit a pulse train, millisecond pulsars ~1-10 ms (PSR B1257+12: 6.2185 ms = 160.8 Hz; hosted the first confirmed exoplanets) [V] https://en.wikipedia.org/wiki/PSR_B1257%2B12 .
- Mapping: a "pulsar" star type is a tonal source: pulse train at 20-400 Hz (band-limited impulse train, BLIT/PolyBLEP) with the planet timing residuals as phase modulation: frequency modulation of the pulse rate by Σ planet Doppler terms (the real detection method, "pulsar timing"). Rich possibility: planet orbital motion phase-modulates the carrier; vibrato rate = orbital frequency, depth ∝ planet mass / a. Very physical and cheap. Priority: NICE (distinctive preset "Pulsar planets").

---

## 9. Stars: spectral class, colour, temperature
- Sequence O B A F G K M, hottest to coolest, 0-9 subdivision; the Sun is G2V ≈ 5,800 K [V] https://en.wikipedia.org/wiki/Stellar_classification .
- Approximate Teff ranges [K, standard values; the fetched excerpt did not include the table]: O ≥ 30,000 K (blue); B 10,000-30,000 (blue-white); A 7,500-10,000 (white); F 6,000-7,500 (yellow-white); G 5,200-6,000 (yellow); K 3,700-5,200 (orange); M 2,400-3,700 (red). TRAPPIST-1 M8V ~2,500 K [!].
- Visual: blackbody colour from Teff (use a precomputed LUT of ~16 RGB values from 2,000 K to 30,000 K, interpolate in log T; the Tanner Helland/Mitchell Charity "blackbody color" tables are the standard).
- Sonic mapping (T = Teff in K, t = log2(T/5800), 5800 = Sun):
  - Master brightness: global filter tilt / high-shelf: +3 dB/octave of T above the Sun, -3 dB/oct below (hot star = bright, cool star = dark/warm). Cutoff ∝ T.
  - Noise colour: hot = white/blue noise, cool = brown.
  - Oscillator waveform morph: hot → sawtooth/bright, cool → sine-triangle.
  - Luminosity (L ∝ R²T⁴): global output level & reverb send (compressed: use log scale).
  - Habitable zone: a_HZ ≈ sqrt(L/Lsun) AU (~[K]); highlight a ring on the map where a planet gets "Earth-like" insolation: planets there are in the "sweet spot" → richer harmonics/most consonant default timbre. Pure UI/semantic sugar; cheap. SHOULD.
- Priority: MUST for colour↔brightness mapping (simple), NICE for HZ.

---

## 10. Exoplanet archetypes (preset flavours)
- Hot Jupiters: giant planet at P ≈ 1-4 d; sound: very low-pitched, large-amplitude, fast orbit = fast LFO/rhythm; the star is "tormented." [K]
- Compact multis (TRAPPIST-1, Kepler-90, Kepler-223): many planets in tiny orbits with resonant chains (sections 2.2).
- Circumbinary: Kepler-16b, binary of K-type 0.70 Msun + M 0.21 Msun, ~41 d period, planet ≈ 229 d (~1/3 Jupiter mass), nearly circular; eclipses visible (primary -0.15 mag, ~6 h) [V] https://en.wikipedia.org/wiki/Kepler-16 . Period ratio ≈ 229/41 ≈ 5.6 (planet ≈ 5.6x binary period; no resonance; use the binary frequency as an amplitude/pitch FM modulator of the planet voice: a natural beating/AM "two-sun" sound, with the eclipse ducking from 5.3).
- Pulsar planets (8.3).
- Priority: presets only (data).

---

## 11. Proposed system presets

Periods in days unless noted; "freq" columns are relative orbital frequencies (inverse period) normalized to the outermost planet = 1 (so audible pitch = f_base × ratio, octave-folded as needed). Eccentricities small (<0.1) for resonant chains unless noted.

1. TRAPPIST-1 "Resonant Chain" [V]
   - Planets b..h: 1.510826, 2.421937, 4.049219, 6.101013, 9.207540, 12.352446, 18.772866.
   - Relative freqs (h = 1): 12.43, 7.75, 4.64, 3.08, 2.04, 1.52, 1. Chain ≈ 24:15:9:6:4:3:2 (so h=2 base units gives 24,15,9,6,4,3,2 / 2).
   - Star: M8V red-orange, very dim, warm dark timbre; low activity but flare-prone (M dwarf; flare note [K]). Character: dense, consonant, glassy 7-voice pad of 3:2, 4:3, 5:3, 8:5. Preset "Home": perfect intervals + natural beating of 1-3% detunes.

2. Galilean "Laplace Trio" (Jupiter + Io/Europa/Ganymede [V ratios])
   - Moon periods ≈ 1.769 / 3.551 / 7.155 d [K]; ratio 1:2:4 [V]. Plus Callisto 16.69 d [K] (≈ 2.33× Ganymede, not resonant).
   - Single big planet with 4 moons as bell arpeggio; octave-stacked triple (4:2:1), Callisto adds a non-resonant "outlier" (ratio ≈ 2.33 of Ganymede, a 'out of tune' note). Star role is Jupiter itself (use tidal/Io volcanic crackle as the activity layer). Calm, bell-heavy.

3. Kepler-223 "Four Square"
   - Periods 7.3845, 9.8456, 14.7887, 19.7257 d = 3:4:6:8 [V]. Tones: 8:6:4:3 relative frequency = fifth+fourth structure. Compact, tight, resonance-locked, F/G-type star.

4. Kepler-90 "Little Solar System"
   - Periods b 7.008, c 8.719, i 14.449, d 59.737, e 91.939, f 124.914, g 210.735, h 331.603 [V].
   - Ratios b:c ≈ 4:5, c:i ≈ 3:5, i:d ≈ 1:4, d:e:f:g:h ≈ 2:3:4:7:11. Eight planets, mixed consonant/near-consonant: the "8-voice" showcase; inner dense cluster (major third/sixth) + wide outer giants (a spread chord). Star F9 [!] bright timbre.

5. Sol "Home System"
   - Planets 0.387/0.723/1.000/1.524/5.203/9.537 AU [K]; periods 87.97/224.70/365.26/686.98/4332.6/10759 d [K]; Jupiter:Saturn ≈ 5:2 [V], Venus:Earth ≈ 13:8 [K]. G2V, 5,800 K, 11-yr activity cycle, 22-yr Hale cycle [V]. Mostly irrational ratios → inharmonic, calm, spacious; solar cycle LFO is longest evolution. Add asteroid belt (granular swarm) between Mars and Jupiter [K].

6. Neptune-Pluto "Plutino"
   - 3:2 lock [V, true ratio ~1.503]; Pluto e ≈ 0.25 [K] (strong eccentricity modulation; Pluto also crosses Neptune's orbit while never approaching within 17 AU [V]). Two-planet duet with a heavy, slow Neptune drone and eccentric Pluto line (fifth, with periodic glissando); Kepler 'interval' for Pluto e≈0.25 = ((1.25/0.75)²) = 2.78 (≈ octave+major sixth-ish; flag as just a readout).

7. Kepler-16 "Tatooine" (circumbinary) [V]
   - Binary stars 41 d; planet 229 d; masses 0.70 + 0.21 Msun. Two suns: pair of sources (orange K + red M), beating between them as a vibrato/tremolo; eclipses duck the sound (5.3), planet pitch FM'd by the binary's barycentric wobble.

8. PSR B1257+12 "Pulsar Planets" [V]
   - Pulsar 6.2185 ms (160.8 Hz); planets 25.262 / 66.5419 / 98.2114 d; B:C ≈ 1.476 (near 3:2). The star's own tone is the pulse train (≈ E3, 160.8 Hz = ~E3 164.8 Hz minus 40 cents; nice coincidence for tuning [K, computed]); planets FM/PM the pulse train; sparse, stark, cold drone with slow phase modulation.

Optional 9: Red Giant (no real system; asteroseismic νmax low, slow mixed-mode textures), Hot Jupiter pair (51 Peg b / HD 209458b style, P ≈ 3-4 d [K]).

---

## 12. Prioritised implementation summary

| # | Concept | Mapping | RT risk | Priority |
|---|---|---|---|---|
| 1 | Kepler III | a → pitch (f ∝ a^-p, p≈1.5) and period | none | MUST |
| 2 | Kepler's equation (fixed-count Halley/Newton, e ≤ 0.9) | position, speed, eccentric modulation | low | MUST |
| 3 | Mean-motion resonance snap with hysteresis | consonant ratios, beating when detuned | low | MUST |
| 4 | Hierarchical Keplerian moons within Hill sphere | bell fragments, capture/stripping | low | MUST |
| 5 | Alignment order parameter R (and R2) with hysteresis | harmonic transformation events | none | MUST |
| 6 | Solar activity macro (cycle LFO + Poisson/power-law flares) | noise/granular density | low | MUST |
| 7 | Spectral class/temperature → brightness & colour | timbre tilt + visuals | none | MUST |
| 8 | Eclipse/transit ducking | star-layer dip | none | SHOULD |
| 9 | Asteroseismic comb partials + OU-driven modes | bells/pads/star drone | low | SHOULD |
| 10 | Roche-limit ring shatter | granular ring burst | low (pool cap) | SHOULD |
| 11 | Secular precession / Laplace-Lagrange drift | slow evolution | low | SHOULD |
| 12 | Resonance quality metric Q | macro consonance control | none | SHOULD |
| 13 | Kepler 'interval' readout per planet ((1+e)/(1-e))² | UI + story | none | SHOULD |
| 14 | Trojans at L4/L5 (±60° canon) | echo voices | none | NICE |
| 15 | Restricted three-body swarm | belt/granular cloud | moderate (bounds) | NICE |
| 16 | Softened N-body leapfrog | live gravitational interaction | moderate | NICE |
| 17 | Pulsar timing PM/FM | special preset | low | NICE |
| 18 | Habitable zone ring | visuals + timbre sweet spot | none | NICE |

### Implementation caveats
- Keep orbital state double precision; generate audio in float; update oscillator frequency with smoothed (one-pole/ramped) targets to avoid zipper noise when dragging.
- All random events via a seeded PRNG advanced on a musical clock; no allocation, locks, or logging on the audio thread; bounded loops everywhere.
- Never compute true N-body per sample. Prefer analytic evaluation so host seeking/offline bounce stays deterministic.
- Resonance snap: apply to the TARGET a (control rate) with slew, not the oscillator frequency directly.

---

## 13. Sources (URLs)

Fetched/verified this session:
- https://en.wikipedia.org/wiki/Orbital_resonance
- https://en.wikipedia.org/wiki/TRAPPIST-1
- https://en.wikipedia.org/wiki/Kepler%27s_equation
- https://en.wikipedia.org/wiki/Harmonices_Mundi
- https://en.wikipedia.org/wiki/Solar_cycle
- https://en.wikipedia.org/wiki/Helioseismology
- https://en.wikipedia.org/wiki/Asteroseismology (qualitative only)
- https://en.wikipedia.org/wiki/Roche_limit
- https://en.wikipedia.org/wiki/Hill_sphere
- https://en.wikipedia.org/wiki/Lagrange_point
- https://en.wikipedia.org/wiki/Transit_of_Venus
- https://en.wikipedia.org/wiki/Great_conjunction
- https://en.wikipedia.org/wiki/Kepler-16
- https://en.wikipedia.org/wiki/Kepler-90
- https://en.wikipedia.org/wiki/PSR_B1257%2B12
- https://en.wikipedia.org/wiki/Stellar_classification
- https://www.space.com/37176-trappist-1-planets-resonance-musical-harmony-video.html (from search listing; not opened)
- https://www.chandra.harvard.edu/sound/ , https://www.utoronto.ca/news/u-t-astrophysicists-make-music-moons-and-rings-saturn (from search listing)

Cited from memory, to verify before relying on them:
- Kjeldsen & Bedding 1995 (arXiv astro-ph/9403015) for νmax/Δν scalings; Markley 1995 and Danby & Burkardt 1983 for Kepler solvers; Musica universalis Wikipedia page; all [K]-tagged planet periods, spectral temperature table, Kepler's non-Earth/Venus intervals, flare power-law index, Pluto eccentricity, habitable zone scaling.
- Known source inconsistencies: TRAPPIST-1 Teff (2,325 vs 2,566 K), Kepler-90 spectral type (F9IV/V vs "G-type"), Hill sphere page has citation-needed tags.
