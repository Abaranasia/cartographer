# 03 - UI Technology for the Cartographer "Living Star Chart"

Status: research, read-only on code. Date: 2026-12-12.
Scope: how to build the animated, interactive cosmic map (star, planets on elliptical orbits, moons, glow, gravity lines, flares, nebula/starfield, alignment effects, particles) driven by lock-free audio-thread state.

Confidence legend: **[V]** verified in the local JUCE checkout or an official doc fetched during this research; **[F]** forum/anecdotal report (symptom reports, not confirmed root causes); **[U]** unverified or from background knowledge, must be checked before relying on it.

---

## 0. Local facts that shape the decision

- JUCE checkout at `H:/Proyectos/Juce/JUCE` is **9.0.1** (`CMakeLists.txt`: `project(JUCE VERSION 9.0.1)`; `juce_gui_extra` module version 9.0.1). Dual-licensed AGPLv3 / commercial JUCE 9 licence (`LICENSE.md`). **[V]**
- In this checkout `WebBrowserComponent::Options::Backend::defaultBackend` still means Internet Explorer on Windows; the header says "the default may change to webview2 in the future". WebView2 must be selected explicitly with `withBackend(Backend::webview2)`, `JUCE_USE_WIN_WEBVIEW2=1` (or `..._WITH_STATIC_LINKING`) and, in CMake, `NEEDS_WEBVIEW2`. **[V]** (`juce_WebBrowserComponent.h`, `JUCEUtils.cmake`)
- JUCE 9.0.1 moved the JS interop package to `modules/juce_gui_extra/native/typescript/webview-interop` and publishes it to npm as `@juce-framework/webview`. **[V]** (`BREAKING_CHANGES.md`)
- JUCE 9 headline UI items: lunasvg-based SVG parser (radial gradients, blend modes, clip paths), `Drawable` moved into `juce_graphics`, variable fonts, a faster auto-vectorised software renderer (`PixelARGB`), OpenGL ES auto-select on embedded Linux. No Direct2D or WebView headline change found in the 9.0 announcement. **[V/F]** (forum announcement)
- Direct2D is the Windows peer renderer introduced in JUCE 8 (the JUCE 8 line made it the default on Windows). `juce_Direct2D*` sources exist in `juce_graphics/native`, including `setBackupEnabled`. **[V]** local sources; "default" status **[F]** (forum). Could not fetch the official JUCE 8 Direct2D blog page (404), so the exact default/opt-out flag should be confirmed in `juce_graphics.h` / `juce_gui_basics` config docs before use.
- **User's prior UI approaches (sibling plugins, read-only):**
  - **Berlin**: React + TypeScript + Vite in `juce::WebBrowserComponent`, `Backend::webview2`, WebView2 user-data folder under `userApplicationDataDirectory`, assets embedded at build time by `ui/scripts/embed-assets.mjs`, a pure-C++ `UiBridge` (command dispatch + snapshot) kept separate from the WebView (hexagonal). Its plan lists WebView2 runtime-missing fallback, two instances, DPI, focus, close/reopen as go/no-go checks. This is a reusable pipeline and real experience on the WebView path.
  - **Ethernauta**, **Grains**: native `juce::Graphics` components (`paint()` overrides; Grains' `WaveformView` explicitly owns no Timer). No OpenGL, Direct2D tuning, WebView or third-party UI libs found in Ethernauta/Grains/Millenia source. Millenia: no matches.
  - The Cartographer editor currently being written is also `Component`/`Graphics` based.
  - Implication: the user has shipped-style experience with both extremes (Graphics and WebView2) and none with OpenGL.

---

## 1. Option analysis

### A1. `juce::Graphics` (software renderer or Direct2D peer on Windows)

- What it is: CPU rasteriser (all platforms) or, on Windows 10/11 with JUCE 8+, a Direct2D-backed `LowLevelGraphicsContext`. CoreGraphics on macOS (GPU-composited by the OS, not a JUCE renderer).
- Strengths: zero extra dependencies, no host-window hacks, hit-testing/mouse/DPI/accessibility inherited from Components, easiest to test, lowest DAW risk. Anti-aliased vector shapes, gradients (radial/linear), `Image` caching, `setBufferedToImage(true)`.
- Weaknesses for this product:
  - No additive blending mode in `Graphics` to my knowledge **[U - verify]**. Glow must be faked with alpha-blended pre-rendered sprites (reads well on a dark background) or manual pixel math on `Image::BitmapData` (CPU-expensive per frame).
  - No per-pixel shader, so FBM nebula must be pre-baked into an image (slowly scrolled/cross-faded) rather than computed live.
  - Full-window repaint at 60 fps with many gradients/paths is CPU-heavy in software mode. Direct2D helps fill-rate for simple paints, but **[F]** reports show mixed results: some benchmarks 12 ms (software) vs 3 ms (D2D), others show D2D slower with paths/images, and JUCE-7 software beating JUCE-8 D2D for some projects.
  - JUCE 8 Direct2D multi-instance stalls: forum thread "Host freezing when multiple plugin UI instances are open since JUCE 8.0.8" (Windows, VST3/AAX, Reaper/Ableton/Bitwig-in-process); patches (swap-chain thread removed, throttle) were being merged; no confirmed released fix named in the thread. Workaround reported: `getPeer()->setCurrentRenderingEngine(0)` (software). **[F]**
  - Matt Tytel's "Direct2D Performance Update" advice: for images repainted every frame, create with native image type and `setBackupEnabled(false)` before first paint (backup GPU-to-CPU copies can cost milliseconds). **[F, from JUCE forum; the `setBackupEnabled` API exists locally [V]]**
- Mitigations (the 60 fps toolkit for this path): see section 6.
- Real-world examples: Surge XT (sst-jucegui, mostly vector/Graphics), most JUCE plugins. **[U]** for exact current Surge internals.

### A2. `juce::OpenGLContext` (OpenGLRenderer, GLSL, OpenGLGraphicsContext)

- Two usage modes: (i) attach context to a top-level component and let JUCE render all Components through `OpenGLGraphicsContext` (`setComponentPaintingEnabled(true)`); (ii) attach and set `setComponentPaintingEnabled(false)` + custom `OpenGLRenderer::renderOpenGL()` with your own GLSL (full control: fragment-shader nebula, starfield, glow, additive blending, instanced sprite particles, FBO bloom).
- Strengths: highest native visual ceiling; additive blending and shaders are trivial; GPU does the work so CPU can be low; no runtime dependency beyond a GL driver; Linux is EGL in JUCE 9 (changed from GLX) **[V]** (`BREAKING_CHANGES.md`); OpenGL ES auto-select on embedded Linux in JUCE 9 **[F]**.
- Weaknesses / documented pain (all **[F]**, JUCE forum, many old):
  - Multiple instances: contexts compete; reports of "massive performance hit with multiple instances", Ableton Windows "freeze-out" on high workload + multi-instance, Cubase deadlocks around the MessageManager lock in `renderFrame`, Linux + NVIDIA problems with multiple contexts. Counter-report: 8 instances OK in Reaper/Live with GL. Mixed evidence; depends on driver and host.
  - Black rendering after JUCE 8 on Windows in some hosts with a custom `OpenGLRenderer` component; `newOpenGLContextCreated` not called until resize in one JUCE 8 report.
  - `setContinuousRepainting(true)` has been reported to hog a core/stall the message thread; alternatives: swap interval tuned on GL thread, or a 60 Hz Timer + `triggerRepaint()`.
  - Attaching the whole editor to GL and still using Component painting for moving components can stutter ("OpenGL is unlikely to help if you use JUCE drawing for moving components").
  - Apple deprecated OpenGL (macOS still ships it but frozen at 4.1; JUCE's GL on macOS is on a deprecation path) **[U - well known, verify current macOS status]**. No JUCE Metal renderer found in this research.
  - Hosts that run each plugin in its own process (e.g. Bitwig option) avoid several of these (**[F]**).
- Real-world: Vital is a JUCE-based synth with an OpenGL UI **[U - from background knowledge; not re-verified here]**; the same author's newer **visage** library moves off GL (see D).
- Interaction with D2D: JUCE's D2D peer and GL are alternative rendering engines per top-level peer; GL attaches to a native child/overlay. Keep the GL area a single component and test both peer modes **[U]**.

### B. `WebBrowserComponent` (WebView2 / WKWebView / WebKitGTK)

- JUCE 8/9 features **[V: JUCE blog "WebView UIs" + local header]**: `Options` with `withNativeIntegrationEnabled`, `withNativeFunction` (async, Promise-returning), `withEventListener`, `withInitialisationData`, `withUserScript`, `withResourceProvider` (serve BinaryData or dev-server origin via `allowsOriginIn`), `emitEventIfBrowserIsVisible`, `WebSliderRelay` / `WebToggleButtonRelay` / `WebComboBoxRelay` + `*ParameterAttachment`, JS side `Juce.getSliderState("id")` with value + drag start/end (so drag gestures map correctly to `beginChangeGesture/endChangeGesture`).
- Strengths: highest visual ceiling per hour of work (WebGL/Canvas2D/PixiJS/Three.js, GLSL in WebGL2, CSS filters, SVG/Lottie/Rive), hot reload via dev server, Chrome DevTools on Windows, huge ecosystem, user already has the Berlin pipeline (Vite + embed + user-data folder + UiBridge).
- Windows distribution **[V: Microsoft docs]**: WebView2 Evergreen Runtime ships with Windows 11; "vast majority" of Windows 10 have it; recommended to detect (registry `pv` key / `GetAvailableCoreWebView2BrowserVersionString`) and install the ~2 MB Evergreen bootstrapper silently if missing (`/silent /install`; per-machine if elevated). Offline: Standalone Installer. Fixed Version >250 MB, needs `icacls` grants for unpackaged Win32 apps on Windows 10 from v120, cannot run from UNC path. A user-data folder is required and tied to a single browser process group per folder; two environments with the same folder but different config fail to create WebViews (so all instances of your plugin must use identical options). `WebView2Loader` can be linked statically via JUCE flag.
- Memory **[F]**: one Windows measurement: WebView2 manager ~100 MB base, +~80 MB while loading an instance, settling ~35 MB per UI. Process model is Chromium (browser + GPU + renderer), so WebGL goes through a separate GPU process and DAW cannot see it.
- Known DAW/host issues **[F]** (JUCE forum threads, versions vary):
  - Keyboard focus: WebView swallows keys, DAW shortcuts (space) lost on macOS Ableton/Logic; Reaper receives keys first through its hook (user option "Send all keyboard input to plug-in"); SendInput hacks reported inconsistently. A star map needs little keyboard input, so this is a small risk for Cartographer, bigger for text fields.
  - Backend fallback: Reaper using IE instead of WebView2 when `defaultBackend` used; FL Studio not scanning the plugin in one report; Reaper needs explicit user data folder.
  - Multi-instance/multi-host: freezes with several instances in FL/Cubase (Windows); a second DAW process freezing while a WebView2 plugin is open in the first (NULL controller in `CreateCoreWebView2Controller` callback). No confirmed root cause or fix in threads.
  - macOS: intermittent `WebKit ProcessThrottler` crash reports in JUCE 8 WebView plugins; Ableton Live 11 blurry text.
  - Pro Tools/AAX: JUCE docs do not make WebView a supported AAX path in my reading **[U]**; irrelevant while shipping VST3 + Standalone.
  - Mouse capture outside the view does not behave like a browser **[F]** - relevant for drag interactions that leave the window (use pointer capture and clamp).
  - Linux WebKitGTK is the weakest platform, and GPU acceleration/WebGL varies **[U]**.
- Performance: no rigorous published benchmark of WebGL inside a JUCE WebView plugin was found. Anecdote: a web UI had similar CPU to native in one test. Real WebGL plugins exist: 3DVerb (Three.js reverb visual), Sound Field (React + Three.js visualiser VST3/AU) **[F, marketplace/forum]**. A forum thread flags a WebView2-WebGL blocking-UI case when mixed with a JUCE OpenGL app (do not mix GL and WebView in one UI).
- Data bridge cost: `emitEvent` marshals JSON via the JS bridge; avoid 60 Hz JSON of large state. Use a binary pull: JS `requestAnimationFrame` fetches a `Float32Array` snapshot via a `ResourceProvider` backend URL (`juce.getBackendResourceAddress`), or send at 30 Hz compact arrays and let JS dead-reckon orbits. **[U - design suggestion, must be measured]**
- Security/offline: assets embedded as BinaryData, no network required; disable devtools in release; resource provider limits origins. Accessibility: DOM gives real ARIA for free; Canvas/WebGL needs a parallel DOM tree.
- Licensing: WebView2 SDK is free to redistribute under Microsoft licence **[U - confirm terms]**; npm deps need licence audit.
- Pitfall from forum advice: pick 100% WebView or 100% JUCE UI, mixing is painful.

### C. Hybrid: JUCE OpenGL shaders vs WebGL

| Aspect | JUCE OpenGL | WebGL in WebView2 |
|---|---|---|
| Shader language | GLSL (version via `OpenGLHelpers::getGLSLVersionString`), desktop GL 3.2 core on Win/Mac | GLSL ES 3.0 (WebGL2), identical across platforms, ANGLE-translated to D3D11 on Windows |
| Where it runs | In-process in the host (driver crashes take the DAW down) | Out-of-process GPU/renderer; a GPU crash does not kill the DAW |
| Frame pacing | JUCE GL thread + vsync, message-lock interplay | Browser compositor + rAF, vsync-aligned, throttled when occluded |
| Tooling | RenderDoc, manual | Chrome DevTools, Shadertoy code pastes with small edits |
| Cross-platform | macOS GL deprecation risk, Linux EGL | WKWebView WebGL ok, WebKitGTK uneven |
| Extras (bloom, trails) | FBOs by hand | PixiJS/Three.js filters, postprocessing libs |

Shadertoy techniques port to both (fragment-only, `iTime`/`iResolution` uniforms mapped to your own). Nebula = domain-warped FBM (3-5 octaves, value/gradient noise, optional curl warp) rendered at 0.5x resolution and bilinearly upscaled; starfield = hash-grid layers with parallax and twinkle; glow = `1/(r^2+eps)` or exp falloff sprite, additive; bloom = downsample chain + blur (dual Kawase) on a half-res FBO; lensing = radial UV distortion around heavy bodies `uv += normalize(d) * k/ (r+eps)`; orbit trails = ring buffer of last N positions drawn as a fading polyline/instanced quads.

### D. Other native options

| Option | Status / licence (verified where possible) | JUCE fit | Verdict for Cartographer |
|---|---|---|---|
| **visage** (Matt Tytel / Vital Audio) | GitHub `VitalAudio/visage`, **MIT [V, repo page]**, ~645 stars, 1,554 commits, no releases listed, **no named shipping products on the repo page**. Backends: D3D11 (Win), Metal (macOS), Vulkan (Linux, Wayland/X11), WebGL via Emscripten. Shaders written once and transpiled. Canvas drawing, SVG, gradients, blend modes, post-shader effects, built-in bloom and blur, plugin-embedding support, flexbox layout, partial redraw. | JUCE integration is community-level: a guide tested JUCE 7/8 in Logic, Ableton, Reaper (macOS-focused). Not a JUCE-supported path. **[F]** | Technically the best fit on paper (bloom, blend modes, shaders, no GL), but young, unversioned, and unproven in shipping plugins from public evidence. Candidate for a time-boxed spike only. |
| **Skia** | BSD-style licence **[U]**. | A forum user says a synth they use renders with Skia (software only); the JUCE team did not see big wins; a developer who tried Skia+Metal/Vulkan reported complexity and leaks **[F]**. No official integration. | High effort, large binary, little benefit over JUCE Graphics unless GPU backend works. Reject. |
| **NanoVG / NanoGUI** | zlib-licence NanoVG **[U]**; GL-based. | Via iPlug2/DPF or custom; forum threads mention a JUCE renderer built on iPlug2's NanoVG **[F]**. | Gives vector AA fast but still needs GL and lacks shader/post. Reject. |
| **Dear ImGui** (`imgui_juce`) | LGPLv3 backend, ~38 stars, last push mid-2024 **[F]**. ImGui global state crashes with multiple plugin instances unless patched to thread-local **[F]**. | Needs an OpenGL context. Author recommends for prototyping/debug. | Wrong look (tool-style), multi-instance hazard. Use only for an internal debug overlay, if at all. |
| **Blend2D / Cairo** | Permissive/LGPL-MPL **[U]**; CPU rasterisers. | Draw into `juce::Image`. Blend2D is fast (JIT) but you gain little over JUCE's software renderer for glow-style content. | Optional, low value. |
| **bgfx** | BSD **[U]**. | Abstracts D3D/Metal/Vulkan/GL; needs window plumbing in a plugin view. | Powerful but heavy integration; possible later if GL becomes untenable. |
| **Qt (QML/Qt Quick)** | LGPL/GPL or commercial **[U]**. | Plugin windows from Qt need its own event loop integration; JUCE x Qt blog exists. | Licence + dependency + event-loop risks. Reject. |
| **VSTGUI** | BSD **[U]**, Steinberg-maintained, has OpenGL view. | Not JUCE-native. | Reject (would replace the framework). |
| **iPlug2** (Skia/NanoVG backends) | Permissive **[U]**. | Different plugin framework. | Reject unless leaving JUCE. |
| **DPF** | ISC/GPL mix **[U]**; "dear-plugins" use ImGui. | Different framework. | Reject. |
| **Cmajor patch UIs / CLAP GUIs** | **[U]** | Cmajor GUI is web-view based; CLAP GUI is a host window protocol only. | Not applicable to a JUCE VST3-first product. |
| **Rive / Lottie runtimes** | Rive runtime MIT **[U]**; forum thread on Rive in JUCE exists (data-driven visualisers like waveforms are awkward) **[F]**. | Needs a GPU backend. | Good for authored decorative loops; unsuitable for physics-driven map. |

---

## 2. Comparison table

Scale: ++ best, + good, o neutral, - weak, -- poor. Estimates are judgement, not measurement.

| Criterion | A1 JUCE Graphics (SW/D2D, cached layers) | A2 JUCE OpenGL (custom GLSL) | B WebView2 + WebGL/PixiJS | D visage | D ImGui/Skia/NanoVG/Qt |
|---|---|---|---|---|---|
| Visual ceiling | o (additive/shader faked via baked sprites) | ++ | ++ | ++ | o to + |
| Dev speed (for this user) | + (already started; C++-first) | o (GLSL + lifecycle) | ++ visually, - bridge/packaging (Berlin pipeline exists) | - (new lib, thin docs) | -- |
| CPU cost | o to - (CPU raster; D2D helps fill) | + (GPU does the work, UI thread light) | + CPU in JS/GPU process, o memory (100+ MB/instance) | + | varies |
| GPU cost | low | moderate (controllable) | moderate; Chromium compositor overhead | moderate | varies |
| DAW robustness | ++ (but D2D multi-instance freezes in 8.0.8+ **[F]**) | o (long forum history of multi-instance/host issues) | o to - (focus, Reaper/FL/Cubase reports, multi-DAW freeze) | unknown | - |
| Install/redistribution | ++ none | ++ none (GL driver) | - WebView2 runtime check/installer, user-data folder, loader | + none | varies |
| Cross-platform | ++ | + (macOS GL deprecation, Linux EGL) | o (3 different engines, Linux weakest) | + (Metal/D3D11/Vulkan) | varies |
| Testability | ++ (pure C++ model, headless; screenshot to Image) | o | + (Playwright/Vitest + C++ bridge tests) | o | - |
| Maintainability, C++-first dev | ++ | o | o (two toolchains, Node, web-engine drift) | o | - |
| Licensing | JUCE AGPL/commercial only | same | + MS WebView2 terms, npm licences | MIT + JUCE | mixed (Qt commercial, ImGui LGPL backend) |

---

## 3. RECOMMENDATION

**Build the map as a native C++ view behind a renderer interface. Ship v1 on cached-layer `juce::Graphics`. Prove a single, isolated OpenGL "map layer" as the visual-ceiling upgrade with a hard software fallback, and decide by measured numbers at Milestone 2. Do not use WebView for the core map.**

Rationale
1. **The product is C++-first and its state is real-time audio state.** A native view reads the snapshot directly, with no JSON/IPC hop, no second process, no second toolchain, and the interaction (dragging bodies -> parameters) stays in JUCE's component and parameter-gesture model.
2. **DAW robustness dominates for a plugin.** Evidence in this research is lopsided: WebView2 carries documented focus, host-fallback and multi-instance/multi-host freeze reports with no confirmed fixes; GL carries multi-instance history; plain Graphics carries the least risk (D2D multi-instance stalls exist on 8.0.8+ but have an easy software opt-out). Isolating GL to one component with fallback gives the cosmic look while bounding risk.
3. **Redistribution burden is zero** versus a runtime check/installer, user-data folder and loader on Windows for WebView2, plus three different engines cross-platform.
4. **Visual ceiling is not lost.** Glow, flares, trails and alignment effects are achievable with baked additive-looking sprites on a dark background; the true shader nebula/bloom comes through the GL layer, where additive blending and FBO bloom are native.
5. **Licensing is simplest** (JUCE only).

When to flip to WebView2 + WebGL (the honest counter-case): if Milestone 1 shows software + cached layers cannot reach the budget AND the GL spike is flaky on the test matrix, AND the first release is Windows-only, then the Berlin pipeline (React/Vite/WebView2, `UiBridge`) makes the web path the fastest route to a high visual ceiling. Accept its risks (section 9) and run Berlin's go/no-go checklist (two instances, DPI, focus, reopen, runtime missing).

Why not visage/Skia/ImGui/Qt: visage is promising (MIT, shaders, bloom, blend modes, MIT, plugin embedding) but has no public shipping-plugin evidence, no tagged releases, and only community JUCE integration; treat it as a watch item and a possible time-boxed spike if both GL and software fail. The others add dependencies without clear advantage over JUCE GL.

Key risks of the recommendation
- Software path might not hold 60 fps with the full effect set on low-end CPUs, so we need an adaptive quality governor (30 fps / reduced layers) and reduced-motion mode.
- GL in-process failures take the host down; mitigate with an opt-in "Enhanced graphics" toggle (persisted globally, default decided after the host matrix), a one-time crash-guard flag file (if the previous GL init did not finish, start in software), and a single GL context per instance.
- JUCE 8/9 Direct2D behaviour is still evolving; keep a build/runtime switch to the software peer.
- macOS GL deprecation: keep the renderer interface clean so a Metal/visage backend can replace GL later.

---

## 4. Proposed UI architecture

```
Audio thread (processBlock)                    UI/message thread (vsync Timer or GL thread)
 ------------------------                      ------------------------------------------
 Sim/Engine state  --publish-->  TripleBuffer<MapSnapshot> --read latest--> MapModelView (UI-side copy)
 events (flare, align) --push-->  SPSC ring<MapEvent>     --drain per frame--> Effects (particles, flares)
 APVTS params (atomic)  <--setValueNotifyingHost-- Gestures (drag/rotate/zoom)
 UI->engine non-param cmds <--SPSC ring<UiCommand>-- Gestures
```

- **Snapshot struct**: trivially-copyable POD, fixed capacity (e.g. `std::array<Body, kMaxBodies>` with `pos/phase/angularVel/eccentricity/energy/level/colorIndex`, `transportTimeSamples`, `bpm`, `sequence` counter). No `std::string`/heap/`juce::var` on the audio thread.
- **Transport**: **triple buffer** (writer owns slot A, publishes via an atomic index exchange; reader grabs the latest) is the safest wait-free choice with a large struct. A **seqlock** (sequence counter odd during write, reader retries) also works for small structs but the memcpy of non-atomic data is a formal data race (UB) unless implemented with relaxed atomic words; prefer the triple buffer.
- **Dead-reckoning**: publish phase + angular velocity + the sample timestamp; the UI extrapolates positions per frame, so motion is smooth at 60/120 Hz regardless of audio block size, and you only need to publish at ~30 Hz or on change.
- **Events** (note-on, flare, alignment hit) go through an SPSC queue (`juce::AbstractFifo` over a POD array) with sample timestamps; the UI converts to wall-clock offsets. On overflow, drop oldest non-critical events (particles), never block.
- **Gestures**: dragging a planet/orbit -> `AudioProcessorParameter::beginChangeGesture` / `setValueNotifyingHost` / `endChangeGesture` via `juce::ParameterAttachment` (or direct) so DAW automation and undo work. Non-parameter structural edits (add/remove body, seeds) go through the UI->engine command ring or are applied under the processor's non-RT state lock, never from the audio thread blocking. For high-rate drags, coalesce to one write per frame.
- **Renderer interface**: `IMapRenderer { setViewport(), render(const MapFrame&), setQuality(Quality), isGpu() }` with implementations `LayeredGraphicsRenderer` (default) and `GlMapRenderer`. `MapFrame` is the UI-side derived data (screen positions, glow radii, trail ring buffers) so renderers stay dumb and unit-testable.
- **Ownership**: trails (ring buffers), particles, and camera/zoom are UI-only state, never touch audio. The pure C++ model (`MapModelView`) is testable headlessly, as Berlin's `UiBridge` is.
- If WebView were chosen instead: same `MapModelView`, delivered as `Float32Array` via a `ResourceProvider` pull from `requestAnimationFrame`, parameters via the JUCE relays (drag start/end propagate gestures).

## 5. Performance budget (targets to validate, not facts)

- Frame budget 16.6 ms at 60 Hz. UI-thread paint/submit <= 3-4 ms median at 1x, <= 6 ms at 200% DPI on a mid-range laptop iGPU.
- Plugin CPU from UI: <= 3-5% of one core with one instance visible, <= 1% when editor hidden/occluded (no timers running).
- 8 instances open in Reaper and Ableton: no host UI stalls (>100 ms message-thread gaps), no cumulative growth.
- Memory: UI textures/images <= 64 MB per instance at 4K-equivalent; no per-frame allocations.
- Particle budget: <= 300 live on software path, <= 5,000 instanced on GL path; trails <= 64 points/body; hard caps per quality tier.

## 6. 60 fps technique shortlist ("living star chart")

1. **Layered caching**: static layers rendered once into `juce::Image` (nebula, base starfield, orbit guide ellipses, labels) and re-baked only on resize/DPI/theme change. Move parallax/slow drift with `drawImageTransformed` of an oversized cached bitmap instead of re-rendering.
2. **Dirty-region repaint**: `repaint(rect)` only around moving bodies and effects; keep the dynamic layer small. Background layer is a separate Component with `setBufferedToImage(true)`; foreground uses `setOpaque` where possible.
3. **Pre-baked glow sprites**: radial-gradient Images at a few sizes/colours, drawn with alpha on a dark bg (approximate additive); tint by pre-baking palettes. On the GL path use real additive blending (`glBlendFunc(GL_SRC_ALPHA, GL_ONE)`).
4. **Shader-based background (GL/WebGL)**: domain-warped FBM nebula at half resolution, hash-grid starfield layers with twinkle and parallax; render the background at lower resolution/lower rate (e.g. 30 fps) than the foreground.
5. **Bloom** (GL): half-res bright-pass + dual Kawase downsample/upsample chain. Skip on low tier.
6. **Trails via ring buffers**: fixed-size ring of positions per body, drawn as one path with alpha gradient or instanced quads; sample every N ms, not per frame.
7. **Particles**: pooled structure-of-arrays, no allocation, capped, spawned only from events; GL: one instanced draw; software: batched tiny sprites, fewer when quality < high.
8. **Gravity lines/flare pulses**: draw with `PathStrokeType` caching; flares are scaled/faded pre-baked sprites driven by an envelope on the UI thread.
9. **Quality governor**: measure frame time EMA; step down tier (particles, bloom, background rate, 60->30 fps) when over budget for N frames; step up cautiously.
10. **Pause when invisible**: stop timers/GL when the editor is not showing; use `VBlankAttachment` for pacing on the message thread rather than a plain `Timer`, **[U - confirm `juce::VBlankAttachment` behaviour in the JUCE 9 checkout]**.
11. **Reduced-motion fallback**: a global setting (also seeded from OS "reduce animations") that disables parallax drift, flare flashes, camera shake and trails fade, keeps orbits moving at lower rate or paused with a clear static "state" indication, never relies on colour or motion alone for information.
12. **Accessibility basics**: Components expose `AccessibilityHandler` (JUCE) with named controls for each body and a text summary of musical state; do not flash > 3 times/second (WCAG 2.3.1); keyboard-operable selection and parameter nudge for each body; sufficient contrast for labels over the nebula (add a subtle dark halo behind text).

## 7. Incremental plan

**M0 (1-2 days): decouple.** Introduce `MapSnapshot` + triple buffer + event ring + `MapModelView`, plus `IMapRenderer`. Move the current Graphics editor behind it as `LayeredGraphicsRenderer` (no visual change). Add an on-screen frame-time/CPU overlay (debug builds).
**M1 (3-5 days): software baseline at full art direction.** Cached layers, sprite glows, trails, particles, quality governor, DPI 100/150/200%. Measure against section 5 on the dev machine and one low-end machine.
**M2 (3-5 days): GL spike, time-boxed.** `GlMapRenderer` as a single GL-attached child component: shader nebula + starfield + instanced glow/particles + optional bloom; JUCE Graphics for UI chrome on top (test that overlaying a non-GL component works in your peer mode). Software fallback on init failure; crash-guard flag.
**Decision gate** after M2: ship GL as default / opt-in / drop. Criteria: median frame time, CPU %, no stalls with 8 instances in Reaper, Ableton, FL Studio, Cubase, Bitwig on Windows 11; resize and close/reopen 50x with no leaks; macOS check if available.
**M3: polish.** Alignment events, lensing, reduced-motion, accessibility, preset-driven palettes.
**What to measure and how**: per-frame time histogram (steady_clock around paint and `renderOpenGL`), message-thread latency (a 10 ms timer measuring jitter), CPU via Windows Performance Monitor/Process Explorer, GPU via PresentMon + Task Manager GPU engines, frame capture with RenderDoc (GL), allocation tracing with Tracy or VS memory profiler, long-run soak (1 hour) for leaks, and a scripted "open 8 editors" host test. Run with Direct2D on and off.

## 8. Fallback plan

- Level 1: GL fails/slow -> automatic fall to `LayeredGraphicsRenderer` with reduced tier.
- Level 2: Direct2D problems on a host -> force software peer (`setCurrentRenderingEngine(0)`, or compile-time opt-out) and ship a "Use software rendering" setting.
- Level 3: native path cannot meet the visual bar on target hardware -> switch the map view to WebView2 + PixiJS/WebGL reusing Berlin's pipeline, with the same `MapSnapshot` delivered as binary. Keep the native renderer as the no-runtime fallback for hosts/machines without WebView2.
- Level 4: watch/spike visage if it gains releases and a JUCE integration guide.

## 9. What to do with the current Graphics-based editor

Keep it. It is not throwaway: it becomes `LayeredGraphicsRenderer` and the permanent fallback/low-quality tier. Ask the other agent to (without rewriting everything now): (1) draw from a UI-side `MapFrame`/model, not from processor state directly; (2) never allocate or lock in `paint()`; (3) separate static layers (cached `Image`) from dynamic layers; (4) drive animation with one timer/vsync source and `repaint(dirtyRect)`; (5) read audio state only through the snapshot/event interfaces in section 4; (6) isolate dragging into a gesture controller that talks to parameters. Avoid investing in per-pixel effects there.

## 10. Risk register

| Risk | Likelihood | Impact | Mitigation |
|---|---|---|---|
| D2D multi-instance host stalls (JUCE 8.0.8+) | medium **[F]** | high | software peer opt-out, test 8 instances, track JUCE fixes in 9.0.x |
| GL context issues in some hosts | medium **[F]** | high | single context, fallback, crash guard, opt-in toggle |
| Software path cannot hit 60 fps at high DPI | medium | medium | quality governor, half-res bg, 30 fps tier |
| macOS GL deprecation | long-term | medium | renderer interface; evaluate Metal/visage later |
| WebView route (if flipped): runtime missing, focus, multi-instance freeze | medium **[F]** | high | Berlin checklist, binary bridge, fallback renderer |
| Unverified claims here (Direct2D default flag, additive blend absence, VBlankAttachment) | n/a | low | verify in the local JUCE 9.0.1 sources during M0 |

---

## 11. Design inspiration and technique references

- Shadertoy techniques: domain-warped FBM nebulae, hash-based starfields with parallax, additive glow `1/(r^2)`, dual-Kawase bloom, orbital trails, gravitational lensing by radial UV warp (search Shadertoy for "nebula", "starfield", "black hole lensing", "orbit").
- Visual language to keep consistent: restrained palette per planet class, glow encodes audio energy, line weight encodes coupling strength, motion speed encodes tempo; avoid constant full-screen flashing.

## 12. Sources

JUCE / local (verified)
- Local JUCE 9.0.1: `H:/Proyectos/Juce/JUCE/CMakeLists.txt`, `LICENSE.md`, `BREAKING_CHANGES.md`, `modules/juce_gui_extra/misc/juce_WebBrowserComponent.h`, `extras/Build/CMake/JUCEUtils.cmake`, `modules/juce_graphics/native/juce_Direct2D*`
- Sibling plugin UI approach: `H:/Proyectos/Juce/Plugins/Berlin/docs/proposal/ui-redesign-plan.md`, `Berlin/Source/ui/WebEditor.cpp`
- JUCE 8 WebView UIs feature overview: https://juce.com/blog/juce-8-feature-overview-webview-uis/
- JUCE 9 announcement: https://forum.juce.com/t/juce-9-is-available-now/69175
- JUCE 9 releases (9.0.0/9.0.2 notes): https://newreleases.io/project/github/juce-framework/JUCE/release/9.0.0 , https://newreleases.io/project/github/juce-framework/JUCE/release/9.0.2
- Microsoft WebView2 distribution: https://learn.microsoft.com/en-us/microsoft-edge/webview2/concepts/distribution
- Microsoft WebView2 process model: https://learn.microsoft.com/en-us/microsoft-edge/webview2/concepts/process-model

Forum/community reports (anecdotal)
- Host freezing with multiple UI instances since 8.0.8 (Direct2D/OpenGL): https://forum.juce.com/t/host-freezing-when-multiple-plugin-ui-instances-are-open-since-juce-8-0-8/67441
- Direct2D Performance Update: https://forum.juce.com/t/direct2d-performance-update/65008
- Direct2D performance drop thread: https://forum.juce.com/t/direct2d-causes-considerable-performance-drop/64009
- Crash/freeze with WebView2 plugins in multiple DAWs: https://forum.juce.com/t/crash-when-using-webview2-plugins-in-multiple-daws-in-parallel-on-windows/64853
- WebView keyboard focus: https://forum.juce.com/t/fixing-webview-keyboard-focus-issue/63987 , https://forum.juce.com/t/webview-and-keyboard-input-propagation-issue-to-the-host/62439
- IE instead of WebView2 on Windows 10: https://forum.juce.com/t/ie-is-still-loading-instead-of-webview2-on-windows-10/63829
- WebView vs JUCE graphics: https://forum.juce.com/t/webview-vs-juce-graphics/61156
- 3DVerb (Three.js in JUCE WebView): https://forum.juce.com/t/introducing-3dverb-utilizing-juce-webview-to-visualize-algorithmic-reverb-in-three-dimensions/66950
- WebKit ProcessThrottler crash (macOS): https://forum.juce.com/t/webkit-processthrottler-crash-in-juce-8-webview-plugin-macos/68055
- OpenGL multi-instance: https://forum.juce.com/t/openglrenderer-massive-performance-hit-with-multiple-instances/29913 , https://forum.juce.com/t/ableton-windows-opengl-freeze-out-on-high-work-load-and-multi-instance/48675 , https://forum.juce.com/t/how-to-kill-cubase-with-juce-plug-in-s-opengl-some-locks-windows/25458
- OpenGL continuous repaint: https://forum.juce.com/t/br-fr-opengl-context-with-continuous-repaint-hogs-one-core-100/61253 , https://forum.juce.com/t/newopenglcontextcreated-doesnt-start-in-juce-8/63788
- Skia/other renderers discussion: https://forum.juce.com/t/another-software-renderer/35236
- WebGPU feature request: https://forum.juce.com/t/webgpu/68876
- Rive in JUCE: https://forum.juce.com/t/what-is-the-best-way-to-implement-rive-boards-in-juce/67168
- Visage repo: https://github.com/VitalAudio/visage ; HISE forum discussion: https://forum.hise.audio/post/97125
- imgui_juce: https://www.github.com/Krasjet/imgui_juce
- tomduncalf JUCE web UI module: https://github.com/tomduncalf/tomduncalf_juce_web_ui/

Not verified (needs a primary-source check before decisions): Skia/Qt/NanoVG/Blend2D/bgfx licence terms; Vital's exact rendering stack; Surge XT/Serum 2/Pigments/Arturia/Output internals; macOS OpenGL deprecation status in current macOS; `VBlankAttachment` details in JUCE 9; whether JUCE 9 changed Direct2D defaults; Pro Tools/AAX WebView support.
