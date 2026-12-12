# Cartographer - Research 02: Generative Music, Tuning, Bells, Granular, Reverb

Status: research notes (not a spec). Date: 2026-12-12.
Verification legend: [V] = verified against the repo/page in this session (GitHub API/files); [M] = established domain knowledge, not re-fetched (URL given so you can confirm); [?] = uncertain, check before relying.

---------------------------------------------------------------------------
## 0. TL;DR (value/cost ranked recommendations)

| # | Recommendation | Value | Cost |
|---|---|---|---|
| 1 | Incommensurate-period scheduling (Eno loops): each moon/event stream gets its own period from orbital period ratios; never reset phases | Very high | Very low |
| 2 | Tuning as data: one `Tuning` object (ratios, cents table, .scl import) + harmonic-distance weighted scale-degree picker | Very high | Low |
| 3 | Drone = additive partial bank (8-24 partials) with per-partial OU random-walk amplitudes + 2-4 detuned unisons (Hz-based beating) | Very high | Low-Med |
| 4 | Bell voice = modal bank of 8-12 decaying sines (Risset/inharmonic ratios), per-partial exp decay | High | Low |
| 5 | Alignment event = 8-30 s tuning/mode morph (glide in cents domain, new voices use new tuning; ringing bells finish in old one) | High | Low-Med |
| 6 | Granular engine on circular buffer fed by own drone/bell bus, 16-48 grains, Hann/Tukey, pitch quantised to current tuning | High | Med |
| 7 | Reverb: Dattorro plate or 8-line FDN with modulated delays; optional shimmer in feedback | High | Med |
| 8 | Sethares dissonance-curve tuning morph (scale adapts to partials of bell voice) | Medium (wow) | Med |

Licensing headline: DSP from Mutable Instruments STM32 firmware (Clouds, Rings, Plaits, stmlib) is MIT [V] - usable with attribution. Surge XT, Vital, Helm, Dexed, SuperCollider, Tidal are GPL-3.0 [V]; Strudel AGPL-3.0 [V]; Sonic Pi AGPL-3.0-or-later [V]: study ideas only, do not copy code. JUCE itself is AGPLv3 or commercial [V] - decide the plugin's own license early.

---------------------------------------------------------------------------
## 1. Theory and techniques

### 1.1 Eno, Reich, Riley, Young, Xenakis
- **Eno - Music for Airports (1978), "1/1"**: tape loops of different lengths, each carrying a few notes; lengths are incommensurate so the combined pattern practically never repeats (period = LCM). Technique: N independent loops with periods P_i (e.g. 17.8 s, 19.5 s, 21.3 s). https://en.wikipedia.org/wiki/Ambient_1:_Music_for_Airports [M]
- **Eno/Chilvers - Bloom (2008), Reflection (2017)**: seed gestures + slow decay/mutation, notes constrained to a scale. https://www.generativemusic.com/ [M]
- **Reich - phasing / process music** (Piano Phase 1967; "Music as a Gradual Process" 1968): two identical loops, one slightly faster; drift (1-2 %) sweeps through every alignment. Maps directly to orbital periods: two moons with period ratio 1 : 1.013 give a slow phase sweep. [M]
- **Riley - In C (1964)**: shared motif pool, each performer advances independently -> heterophony. Take-away: shared motif pool, independent advance probabilities per voice. [M]
- **La Monte Young - Dream House / Well-Tuned Piano**: sustained pure tones locked to just ratios (primes 2, 3, 7...), sub-Hz beating creates standing-wave "rooms". Few, pure, exactly just-tuned drones with slow beating. https://en.wikipedia.org/wiki/Dream_House_(installation) [M]
- **Xenakis - Formalized Music (1971)**: stochastic distributions (Poisson event density, Gaussian pitch spread, "clouds") - ancestor of granular. Event times from a Poisson process with density driven by "solar activity"; pitch from a Gaussian over a pitch lattice. [M]

### 1.2 Algorithmic-composition tools
- **Markov chains**: transition matrix over scale degrees; build the matrix from harmonic distance rather than training data. Alignment event swaps/interpolates matrices. [M]
- **Weighted degree selection**: p(d) ~ exp(-beta * HD(d)) with HD = Tenney height; beta ~ 0.3-1.0 (low = adventurous, high = tonic-centric); times a recency penalty (see 4.1).
- **L-systems**: rewrite rules (A->AB, B->A gives Fibonacci word) as rest/note slot patterns; cheap, deterministic. [M]
- **Cellular automata**: 1-D rule 30/90/110 rows as gate patterns; CAMUS (Miranda). Tick once per moon revolution to mutate a 16-step pattern. [M]
- **Euclidean rhythms (Toussaint 2005)**: E(k,n) spreads k onsets over n steps (Bjorklund); rotate by orbital phase. "The Euclidean Algorithm Generates Traditional Musical Rhythms", Bridges 2005, http://cgm.cs.mcgill.ca/~godfried/publications/banff.pdf [M]. For ambient keep k/n <= 0.25.
- **Surveys**: Fernandez & Vico, "AI Methods in Algorithmic Composition: A Comprehensive Survey", JAIR 48:513-582 (2013), arXiv:1402.0585, DOI 10.1613/jair.3908 [M]. Nierhaus, "Algorithmic Composition", Springer 2009 [M].

### 1.3 Tuning, consonance, harmonic distance
- **Just intonation / harmonic series**: ratios of small integers; the harmonic series is the natural source for "orbital distance -> pitch ratio". Raw Kepler ratios (a^1.5) give non-musical numbers (e.g. 1.88); instead snap period ratio to the nearest ratio with Tenney height <= ~6-8 bits. Real orbital resonances (Io:Europa:Ganymede Laplace resonance 1:2:4) are a natural justification for octave/fifth relations.
- **Partch** (Genesis of a Music, 1949): 11-limit, 43 tones. **Wendy Carlos**: alpha/beta/gamma scales (steps 78 / 63.8 / 35.1 cents), 1986. [M]
- **Scala .scl format**: '!' comment lines, a description line, note count, then each degree as cents (contains '.') or ratio n/d; last degree is the period. Archive of 5000+ scales: https://www.huygens-fokker.org/scala/ [M]. A parser is ~60 lines and gives users thousands of tunings.
- **Tenney harmonic distance (1983)**: HD(n/d) = log2(n*d). Euler gradus: 1 + sum k*(p-1) over prime factorization p^k. Both trivial to compute. [M]
- **Plomp & Levelt 1965** (JASA 38:548, https://doi.org/10.1121/1.1909741): sine-pair dissonance peaks at ~25 % of critical bandwidth. **Sethares, Tuning, Timbre, Spectrum, Scale (Springer 2005)**: dissonance curve of a timbre = sum over all partial pairs; minima = best-fitting scale steps. Parametrisation: d(f1,f2,a1,a2) = a1*a2*(exp(-3.5*s*(f2-f1)) - exp(-5.75*s*(f2-f1))), s = 0.24/(0.0207*f1 + 18.96), f2 > f1. D(alpha) = sum_{i,j} d(f_i, alpha*f_j). https://sethares.engr.wisc.edu/consemi.html [M]. Compute D(alpha) for alpha in [1,2] (~512 points) on a background thread for the current bell partial set and pick local minima as scale steps.
- **Shepard/Risset**: Shepard tone = octave-spaced sines under a fixed Gaussian envelope over log-frequency (centre ~500-1000 Hz); Risset glissando = continuous version. 8-10 sines gliding at r semitones/s, wrapped. Fits an endless rising/falling drone layer. [M]
- **Spectral music**: Grisey *Partiels* (instrumental additive synthesis from a trombone spectrum); Murail *Gondwana* (FM-derived inharmonic spectra). Take-away: FM bells with irrational c:m ratios. [M]

### 1.4 Bells and modal synthesis
- **Risset bell** (Risset 1969; Csound manual instrument). 11 partials, ratios to nominal f: 0.56, 0.56 (+1 Hz), 0.92, 0.92 (+1.7 Hz), 1.19, 1.7, 2.0, 2.74, 3.0, 3.76, 4.07; relative amplitudes 1, 0.67, 1, 1.8, 2.67, 1.67, 1.46, 1.33, 1.33, 1, 1.33; relative durations 1, 0.9, 0.65, 0.55, 0.325, 0.35, 0.25, 0.2, 0.15, 0.1, 0.075. [M - recalled; verify at https://csound.com/docs/manual/ before hard-coding]
- **Church bell (idealised)**: hum 0.5, prime 1.0, tierce 1.2, quint 1.5, nominal 2.0, then ~2.5, 3, 4. [M]
- **Free-free bar / tubular**: 1 : 2.756 : 5.404 : 8.933. **Stiff string inharmonicity**: f_n = n*f0*sqrt(1 + B*n^2), B 0.0001-0.01. [M]
- **Modal synthesis**: y(t) = sum_k a_k exp(-t/tau_k) sin(2 pi f_k t); tau_k = tau_1*(f_1/f_k)^g, g ~ 0.7-1.3 (high partials die faster). Implementations: (a) sine + exp envelope per partial (simple); (b) 2-pole resonators excited by an impulse (cheaper, phase-continuous), pole radius r = exp(-pi*BW/fs). J.O. Smith, Physical Audio Signal Processing: https://ccrma.stanford.edu/~jos/pasp/ [M]
- **Recipes for moon voices**:
  - Glass: ratios 1, 2.32, 4.25, 6.63, 9.38; tau1 6-12 s; g = 1.0; +/-0.2 % random detune per note.
  - Temple bell: Risset table, tau1 8-20 s.
  - Metal bar: 1, 2.756, 5.404, 8.933; tau1 3-6 s.
  - FM bell: c:m = 1:1.4 (or 1:3.5); index I(t) = I0*exp(-t/(0.3*tau)), I0 = 3-8.
  Map moon mass -> pitch octave (heavier = lower), size -> decay length, solar activity -> inharmonic stretch B 0 -> 0.01. (All ratio tables above are aesthetic starting points, [M].)

### 1.5 Granular synthesis and spectral freezing
- **Roads, Microsound (MIT Press 2001)**; **Truax** real-time granular synthesis, CMJ 12(2) 1988; https://www.sfu.ca/~truax/gran.html [M]. Parameters: grain 10-250 ms (ambient 40-250), density 1-50 grains/s (clouds up to 100+), position jitter, pitch jitter, pan spread, window shape. Asynchronous (Poisson) scheduling avoids periodic comb artefacts.
- **Mutable Instruments Clouds** (MIT [V]): granular, pitch-shifter/time-stretcher, looping delay, spectral modes; params position, size, pitch, density, texture, blend, spread, feedback, reverb. See `clouds/dsp/granular_processor.cc`, `grain.h` in https://github.com/pichenettes/eurorack/tree/master/clouds [V header; internals M].
- **Spectral freeze**: STFT (2048-4096, hop 512-1024), keep magnitudes of one frame, replay with randomised phase each hop. Cheaper: granular freeze of a circular buffer (no FFT). FFT libs: juce::dsp::FFT; pffft/KissFFT [? verify licenses before adding].
- **Pitch quantisation**: grain rate = tuning ratio (x octave jitter), i.e. rate = 2^(cents/1200) from the active Tuning.

### 1.6 Drones that evolve for hours; slow modulation
- **OU process**: exact discretisation x1 = mu + (x0-mu)*e^{-theta*dt} + sigma*sqrt((1-e^{-2*theta*dt})/(2*theta))*N(0,1). theta = 1/(10..300 s). Bounded, stationary, never repeats. [M]
- **1/f modulation**: sum 5-8 OU/sample-and-hold processes at octave-spaced rates (Voss-McCartney); more natural than a single LFO. [M]
- **Perlin/value noise**: multi-octave 1-D with cosine interpolation; cheap alternative. [M]
- **Avoiding repetition fatigue** (design synthesis): (1) incommensurate periods; (2) every parameter on its own slow stochastic process with different time constants (10 s - 20 min); (3) Poisson events with refractory period; (4) anti-repeat memory in the note picker; (5) a very slow "weather" variable (30-90 min) scaling density/brightness.

---------------------------------------------------------------------------
## 2. Papers and books

| Item | Link | Why |
|---|---|---|
| Fernandez & Vico, JAIR 2013 | https://arxiv.org/abs/1402.0585 , DOI 10.1613/jair.3908 [M] | Survey of Markov/grammar/CA/evolutionary methods |
| Nierhaus, Algorithmic Composition, 2009 | https://link.springer.com/book/10.1007/978-3-211-75540-2 [M] | Textbook |
| Toussaint, Euclidean rhythms, 2005 | http://cgm.cs.mcgill.ca/~godfried/publications/banff.pdf [M] | Rhythm seeding |
| Plomp & Levelt 1965 | https://doi.org/10.1121/1.1909741 [M] | Roughness model |
| Sethares, TTSS 2005 | https://sethares.engr.wisc.edu/ttss.html [M] | Dissonance curves, adaptive tuning |
| Tenney, "John Cage and the Theory of Harmony" (1983) | [?] | Harmonic distance |
| Dattorro, "Effect Design Part 1", JAES 45(9), 1997 | https://ccrma.stanford.edu/~dattorro/EffectDesignPart1.pdf [M] | Plate reverb topology |
| Jot & Chaigne, Digital Delay Networks for Artificial Reverberators, AES 1991 | [?] | FDN theory |
| Roads, Microsound 2001; Truax CMJ 1988 | [M] | Granular |
| Risset 1969 catalogue; Risset & Wessel 1982 | [M] | Bells, Shepard-Risset |
| J.O. Smith, Physical Audio Signal Processing | https://ccrma.stanford.edu/~jos/pasp/ [M] | Modal, FDN |
| Xenakis, Formalized Music | [M] | Stochastic distributions |
| Hermann, Hunt, Neuhoff, The Sonification Handbook (2011) | https://sonification.de/handbook/ [M] | Parameter-mapping guidance for orbits -> sound |
| Kepler, Harmonices Mundi (1619) | https://en.wikipedia.org/wiki/Harmonices_Mundi [M] | Kepler's planetary interval ratios: historic "music of the spheres" table |
| Eno, "Generative Music" talk (1996) | https://inmotionmagazine.com/eno1.html [?] | Philosophy |

---------------------------------------------------------------------------
## 3. Open-source / commercial references

| Project | License | What to learn | Link |
|---|---|---|---|
| MI eurorack: Clouds | STM32 code MIT, AVR code GPL3, hardware CC-BY-SA 3.0 [V README + file header] | Grain scheduler, windows, diffusion, reverb. Reuse allowed with copyright notice (check per-file header). | https://github.com/pichenettes/eurorack/tree/master/clouds |
| MI Rings | same repo-level [V]; file not individually checked | Modal resonator bank, string model, inharmonicity/stiffness | .../rings |
| MI Plaits | same repo-level [V] | Macro engines: inharmonic bells, FM, granular formant, additive; CPU-cheap | .../plaits |
| stmlib | MIT "except when noted otherwise" [V] | SVF, delay lines, param smoothing, random | https://github.com/pichenettes/stmlib |
| DaisySP | MIT [V LICENSE text] | Clean C++ modules; reverbsc (origin Csound/Costello - upstream license [?]) | https://github.com/electro-smith/DaisySP |
| AudibleInstruments (VCV ports) | src GPL-3.0-or-later; panel art (c) E. Gillet used with permission [V] | Do NOT copy wrapper; use upstream MIT code | https://github.com/VCVRack/AudibleInstruments |
| VCV Rack | GPL-3.0 + non-commercial plugin exception + commercial option [V] | UX reference only | https://github.com/VCVRack/Rack |
| Vult DSL | MIT [V]; VultModules license "Other" per GitHub [V metadata; text unchecked ?] | DSP DSL, example reverbs/delays | https://github.com/modlfo/vult |
| Surge XT | GPL-3.0 [V] | Tuning (Scala/MTS-ESP), modulation routing, JUCE arch. Study, do not copy | https://github.com/surge-synthesizer/surge |
| Vital | GPL-3.0 [V] | Spectral warping, modulation UI | https://github.com/mtytel/vital |
| Helm | GPL-3.0 [V] | Simple JUCE synth architecture | https://github.com/mtytel/helm |
| Dexed | GPL-3.0 [V] | DX7 FM; FM bell reference | https://github.com/asb2m10/dexed |
| Csound | LGPL-2.1 [V] | Origin of Risset bell instrument; opcode manual (granule, partikkel, pvs freeze) | https://github.com/csound/csound |
| SuperCollider | GPL-3.0 [V] | Pbind/Pdef idioms, Dust, Klank, PV_Freeze, GrainBuf. Ideas only | https://github.com/supercollider/supercollider |
| Pure Data | Standard Improved BSD [V] | Granular/tabread4~ patches; permissive | https://github.com/pure-data/pure-data |
| Orca | MIT [V] | Spatial/cellular sequencing UX (relevant to a map UI) | https://github.com/hundredrabbits/Orca |
| TidalCycles | GPL-3.0 [V] | Cyclic patterns, polymeter, Euclid | https://github.com/tidalcycles/Tidal |
| Strudel | AGPL-3.0 [V] | Same, JS | https://github.com/tidalcycles/strudel |
| Sonic Pi | AGPL-3.0-or-later, mixed sub-parts [V] | Ring/choose/tick randomisation idioms | https://github.com/sonic-pi-net/sonic-pi |
| STK | MIT-style permissive [V header] | BandedWG, ModalBar, Resonate classes with presets | https://github.com/thestk/stk |
| Faust libraries | Mixed per file (licenses/ folder holds stk-4.3.0.md) [V partial, ?] | reverbs.lib (zita_rev1, greyhole), physmodels.lib, mi.lib; Faust can emit C++ for JUCE - check each lib license and output terms | https://github.com/grame-cncm/faustlibraries |
| JUCE | AGPLv3 or commercial [V README] | Host framework; juce::dsp::Reverb is Freeverb-style (basic) | https://github.com/juce-framework/JUCE |
| HarmonyOfTheSpheres | No license declared [V] -> all rights reserved by default | Closest prior art: "Solar System sonification VST3 instrument and MIDI generator". Look, do not copy | https://github.com/InterplanetaryMatt/HarmonyOfTheSpheres |
| Bloom / Reflection | Commercial [M] | UX/algorithm of minimal-interaction generative ambient | https://www.generativemusic.com/ |
| Noatikl / Wotja (Intermorphic) | Commercial [M] | Rule/probability-driven generative engine, voice+motif model | https://wotja.com/ |
| Eventide Blackhole/Mangle; Valhalla Shimmer; Output Portal/Arcade; Tonsturm | Commercial closed [M] | Sonic targets (huge decays, gravity, granular-spectral); ideas only | n/a |
| Max for Live generative devices, Reaktor Blocks | Commercial/mixed [M] | Concept references | n/a |
| GitHub astronomy+sound search | [V] only one relevant hit (above); "orbit sonification" query returned nothing | Market gap = differentiation | n/a |

Caveats:
- MI eurorack has no top-level LICENSE file (API 404) [V]; license is per-file in headers and in the README. Keep headers and attribute Emilie Gillet.
- Do not reuse MI names or panel art.
- DaisySP modules may carry other-origin headers; check before copying.
- Closed-source products: do not copy names or trade dress.

---------------------------------------------------------------------------
## 4. Design recommendations for Cartographer

### 4.1 Making moon fragments musical
1. Pitch = planet fundamental x tuning ratio x 2^oct, from the current `Tuning` plus a mode mask (5-7 degrees).
2. Degree weight: w_d = exp(-beta*HD_d) * (1 - recency_d) * exp(-|step|/2); recency decays 1 -> 0 over the last ~6 notes; roulette selection; beta 0.5 default (raise with planet "stability").
3. Rhythm by orbital phase: phi_i(t) = (t/P_i + phi0_i) mod 1; a note fires when phi_i crosses one of m gates at k/m (m 1..5) or at Euclidean E(k,n) positions rotated by phase. Kepler-derived periods are non-integer related, so Reich-style phasing is automatic.
4. Incommensurability guard: reject period pairs with |P_i/P_j - p/q| < 0.01 for q <= 8 unless the user pins "resonance mode" (continued-fraction test).
5. Density: p_event = base*(0.3 + 0.7*solarActivity); refractory >= 0.5*tau(bell); polyphony cap 8-16, steal oldest-quietest.
6. Motifs: each moon holds 3-7 notes; per revolution repeat (0.6), transpose +/-1 mode step (0.2), add/drop note (0.2); optional L-system/CA mutation.
7. Dynamics: velocity ~ moon size/distance, +/-3 dB log-normal jitter; bowed-bell attack 5-80 ms for non-percussive feel.

### 4.2 Alignment -> harmonic transformation
Trigger: alignment metric (3+ bodies within ~8-12 deg) with hysteresis and a minimum real-time spacing of 3-10 minutes ("rare").
Menu (choose by weights/seed so cycles do not repeat):
- Mode rotation along the brightness ladder (Lydian ... Locrian) by one step.
- Neo-Riemannian-like moves on the drone triad in just terms: P: 4:5:6 <-> 10:12:15 (major/minor); L and R analogues; apply to the partial set.
- Harmonic-series remap: new root = old partial h in {3, 5, 7} (root moves to 3/2, 5/4, 7/4); the target pitch is already sounding, so no jump.
- Tuning morph: interpolate cents tables A -> B linearly in cents over 10-30 s; or morph toward Sethares minima of the bell timbre.
Safety: do not retune ringing bells (they finish in the old tuning); new voices use the new tuning; drones glide; equal-power crossfade only for amplitude states (two drone banks).

### 4.3 Drone recipe
- Per planet: 12-24 partials of f_p; a_k = k^-alpha*(1 + m*x_k(t)), alpha 0.8-1.6 (brighter with eccentricity); x_k an OU process (theta 1/60..1/300 s, sigma 0.3). Favour odd/just partials (3, 5, 7, 9, 11).
- Beating: 2-4 unison oscillators detuned +/-(0.05..0.6 Hz) (Hz-based for constant beat rate across registers); the detune drifts by OU.
- Sub: sine at f/2 or f/4, -12..-20 dB.
- Brightness: 1-pole LPF, cutoff 300-3000 Hz, slow modulated.
- Weather: OU with tau 20-60 min scales alpha, density, reverb send. Store seed + elapsed time in plugin state so reloads continue the evolution.
- Skip partials above 0.45*fs.
- Cost: 16 partials x 4 unisons x 6 planets = 384 sines: use phase accumulators + polynomial/table sine or complex-rotator oscillators (renormalise every N samples); SIMD for 4-8x.

### 4.4 Granular engine
- Source: stereo circular buffer 4-8 s fed by the dry drone+bell bus (textures made of the instrument itself); freeze on alignment.
- Grain 60-250 ms; Hann or Tukey(0.5) via 1024-point table; optional texture morph Hann -> Gaussian -> exponential (Clouds-style).
- Poisson scheduling, rate 4-40 grains/s scaled by solarActivity; pool of 32-48 preallocated grain structs (start, pos, rate, window phase/inc, gainL/R).
- Read position = write head - offset(0.1-4 s) + N(0, 20-500 ms).
- Pitch: tuning ratio x octave {-1,0,+1,+2} with weights {0.2, 0.5, 0.2, 0.1}, +/-3 cents jitter; Hermite interpolation for pitched, linear for noisy.
- Gain per grain 1/sqrt(lambda*dur).
- Noise layer: white -> SVF band-pass (200 Hz-8 kHz, Q 2-20) with OU-moving centre; sparse "flare" events (0.02-0.3/s) with 5 ms attack, 0.3-2 s exponential decay.
- juce::ScopedNoDenormals everywhere.

### 4.5 Reverb
- Dattorro plate: 4 input allpass (142, 107, 379, 277 samples @29761 Hz, coefs 0.75/0.625), two cross-coupled tank branches with modulated allpass (672, 908) and delays (4453, 3720, ...), decay 0.5-0.95, damping 1-pole LPF. Scale lengths by fs/29761. About 100 flops/sample. [M - verify constants against the PDF]
- FDN: 8 mutually-prime lines (30-80 ms), Householder/Hadamard feedback matrix, per-line damping filters with g_i = 10^(-3*L_i/(fs*T60)), slow delay modulation. Smoother long tails.
- Shimmer: add +12 st (and/or +7 st) pitch-shifted copy of the wet output to the tank input at gain 0.15-0.45; pitch shifting via two overlapping Hann grains (50-100 ms), or reuse the granular engine.
- Targets: RT60 8-30 s, pre-delay 20-80 ms, HF damping at 4-6 kHz, wet low-cut ~150 Hz.
- juce::dsp::Reverb is prototype-only (metallic at long times).

### 4.6 Real-time constraints
- No allocation/locks/IO on the audio thread; preallocate in prepareToPlay.
- Control-rate updates every 32-64 samples (OU, orbits); per-sample smoothing only on audibly stepped params.
- Heavy work (Sethares curve, .scl parse, ephemeris) on background thread; hand to audio via lock-free FIFO or atomic pointer swap.
- Per-voice seedable xorshift/minstd; never std::random_device on audio thread.
- Rough budget goal: 6 drones x 16 partials + 12 bell voices x 11 modes + 32 grains + reverb under ~10-15 % of one core at 48 kHz [?] - profile.
- No oversampling needed for additive/modal/granular.
- Expose few automatable macros (solar activity, drift, brightness, reverb size) via AudioProcessorValueTreeState; keep the rest in non-automated state.
- Determinism: seed from (user seed, start time), saved in state.

### 4.7 Differentiation ideas
- The map is score and UI: draw alignment rays, moon phase ripples in sync with audio.
- Tuning choices: Kepler-snapped / Pythagorean / JI / Partch / Carlos / user .scl; tuning wheel display.
- Optional real ephemerides (Kepler elements) and a built-in Laplace-resonance preset (Io:Europa:Ganymede 1:2:4); data https://nssdc.gsfc.nasa.gov/planetary/factsheet/ [M].

---------------------------------------------------------------------------
## 5. Verify before implementation
1. Risset bell table vs. Csound manual.
2. Dattorro constants vs. the paper PDF.
3. Per-file licenses of any MI/DaisySP file copied (header, not README); reverbsc upstream license.
4. Faust library per-file licenses and generated-code implications.
5. VultModules license text.
6. Cartographer's own license given JUCE AGPL/commercial.
7. FFT library licenses (pffft, KissFFT); MTS-ESP SDK terms if wanted.
