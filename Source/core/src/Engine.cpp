#include <cartographer/Engine.h>

#include <algorithm>
#include <cmath>

namespace cartographer {

namespace {
constexpr double kDroneBusGain = 0.8;
constexpr double kModeFadeSec = 6.0;
constexpr double kParamModeFadeSec = 3.0;

double degToRad(double d) { return d * kPi / 180.0; }

constexpr double kBendSmoothSec = 0.03;
constexpr double kModSmoothSec = 0.05;

// What a comet's grain boost (0..1) adds to the texture: grains per second, scatter in semitones, output level.
constexpr double kCometGrainDensity = 30.0;
constexpr double kCometGrainScatter = 5.0;
constexpr double kCometGrainLevel = 0.2;

// Adds a non-negative offset to a parameter, capped at `ceiling`; never pulls a value that is already above the
// ceiling down.
double addOffset(double base, double offset, double ceiling) { return std::max(base, std::min(base + offset, ceiling)); }

// One-pole step that lands exactly on the target once it is close, so a released control is exactly neutral.
double glide(double value, double target, double coeff)
{
    value += (target - value) * coeff;
    return std::fabs(target - value) < 1e-7 ? target : value;
}
} // namespace

const char* Engine::alignmentName(int type) noexcept
{
    switch (type) {
        case static_cast<int>(AlignmentType::Conjunction): return "Conjunction";
        case static_cast<int>(AlignmentType::Opposition): return "Opposition";
        default: return "None";
    }
}

void Engine::prepare(double sampleRate)
{
    sr_ = std::max(sampleRate, 8000.0);
    sDrone_.setup(sr_, 0.03);
    sBells_.setup(sr_, 0.03);
    prepared_ = true;
    reset();
}

void Engine::reset()
{
    // Everything is re-initialised exactly as at first prepare, so a reset engine renders like a new one.
    for (auto& v : voices_) {
        v.setParams(DroneParams{});
        v.prepare(sr_);
    }
    bells_.prepare(sr_);
    grains_.setParams(GrainParams{});
    grains_.prepare(sr_, 1);
    noise_.setParams(NoiseParams{});
    noise_.prepare(sr_, 1);
    master_.setParams(MasterParams{});
    master_.prepare(sr_);
    detector_.reset();
    solar_.reset();
    comets_.reset();
    cometBellsSounded_ = 0;
    xf_.reset(0);
    advance_.fill(0.0);
    for (auto& o : orbit_) o = OrbitState{};
    gainStartL_.fill(0.0);
    gainStartR_.fill(0.0);
    gainEndL_.fill(0.0);
    gainEndR_.fill(0.0);
    held_.fill(0);
    heldVelocity_.fill(1.0f);
    heldCount_ = 0;
    sessionVelocity_ = 1.0;
    sustainDown_ = sustainLatched_ = false;
    bendTarget_ = bendSemis_ = 0.0;
    modTarget_ = modSmooth_ = 0.0;
    transposeSemis_ = transposeTarget_ = 0.0;
    gate_ = gatePrev_ = 1.0;
    seeded_ = false;
    lastParamMode_ = -1;
    prevForce_ = false;
    chunkPos_ = 0;
    time_ = 0.0;
    publishOrbitClock(); // the clock is back at zero (a pending setOrbitClock request is kept)
    alignFlash_ = 0.0f;
    peakL_ = peakR_ = 0.0f;
    sDrone_.snap(0.0);
    sBells_.snap(0.0);
    for (auto& w : telemetry_.beltSlot) w.store(0u, std::memory_order_relaxed);
}

void Engine::setOrbitClock(const OrbitClock& clock) noexcept
{
    // Single writer: bump to odd, write, bump to even. The audio thread only accepts an even, unchanged version.
    requestVersion_.fetch_add(1, std::memory_order_acq_rel);
    for (std::size_t i = 0; i < clock.size(); ++i) requested_[i].store(clock[i], std::memory_order_relaxed);
    requestVersion_.fetch_add(1, std::memory_order_release);
}

bool Engine::getOrbitClock(OrbitClock& out) const noexcept
{
    for (int attempt = 0; attempt < 64; ++attempt) {
        const auto req = requestVersion_.load(std::memory_order_acquire);
        if ((req & 1u) != 0u) continue; // a request is being written
        const bool pending = req != appliedVersion_.load(std::memory_order_acquire);
        const std::uint32_t seq0 = pending ? 0u : telemetry_.orbitClockSeq.load(std::memory_order_acquire);
        if (!pending && (seq0 & 1u) != 0u) continue;
        OrbitClock tmp{};
        for (std::size_t i = 0; i < tmp.size(); ++i)
            tmp[i] = pending ? requested_[i].load(std::memory_order_relaxed) : telemetry_.orbitClock[i].load(std::memory_order_relaxed);
        std::atomic_thread_fence(std::memory_order_acquire);
        if (requestVersion_.load(std::memory_order_relaxed) != req) continue;
        if (!pending && telemetry_.orbitClockSeq.load(std::memory_order_relaxed) != seq0) continue;
        if (pending) {
            // The pending values are raw; report what the audio thread will apply.
            for (auto& v : tmp) v = wrapTurns(v);
        }
        out = tmp;
        return true;
    }
    return false;
}

void Engine::applyPendingOrbitClock() noexcept
{
    const auto req = requestVersion_.load(std::memory_order_acquire);
    if ((req & 1u) != 0u || req == appliedVersion_.load(std::memory_order_relaxed)) return;
    std::array<double, kMaxPlanets> tmp{};
    for (std::size_t i = 0; i < tmp.size(); ++i) tmp[i] = requested_[i].load(std::memory_order_relaxed);
    std::atomic_thread_fence(std::memory_order_acquire);
    if (requestVersion_.load(std::memory_order_relaxed) != req) return; // rewritten meanwhile: retry next chunk
    for (std::size_t i = 0; i < tmp.size(); ++i) advance_[i] = wrapTurns(tmp[i]);
    appliedVersion_.store(req, std::memory_order_release);
}

void Engine::publishOrbitClock() noexcept
{
    const auto seq = telemetry_.orbitClockSeq.load(std::memory_order_relaxed);
    telemetry_.orbitClockSeq.store(seq + 1, std::memory_order_release);
    std::atomic_thread_fence(std::memory_order_release);
    for (std::size_t i = 0; i < advance_.size(); ++i) telemetry_.orbitClock[i].store(advance_[i], std::memory_order_relaxed);
    telemetry_.orbitClockSeq.store(seq + 2, std::memory_order_release);
}

void Engine::removeHeldAt(int index) noexcept
{
    for (int j = index; j + 1 < heldCount_; ++j) {
        held_[static_cast<std::size_t>(j)] = held_[static_cast<std::size_t>(j + 1)];
        heldVelocity_[static_cast<std::size_t>(j)] = heldVelocity_[static_cast<std::size_t>(j + 1)];
    }
    --heldCount_;
}

void Engine::noteOn(int note, float velocity) noexcept
{
    note = std::clamp(note, 0, 127);
    const auto vel = static_cast<float>(sanitize(static_cast<double>(velocity), 0.0, 1.0, 1.0));
    // Move an already held note to the top of the stack.
    for (int i = 0; i < heldCount_; ++i)
        if (held_[static_cast<std::size_t>(i)] == note) {
            removeHeldAt(i);
            break;
        }
    if (heldCount_ >= static_cast<int>(held_.size())) removeHeldAt(0);
    held_[static_cast<std::size_t>(heldCount_)] = note;
    heldVelocity_[static_cast<std::size_t>(heldCount_)] = vel;
    ++heldCount_;
    sessionVelocity_ = static_cast<double>(vel);
    if (sustainDown_) sustainLatched_ = true;
    // C4 (60) leaves the system at the Root parameter.
    transposeTarget_ = std::clamp(static_cast<double>(note) - 60.0, -36.0, 36.0);
}

void Engine::noteOff(int note) noexcept
{
    for (int i = 0; i < heldCount_; ++i)
        if (held_[static_cast<std::size_t>(i)] == note) {
            removeHeldAt(i);
            if (sustainDown_) sustainLatched_ = true; // released under the pedal: the gate stays open
            break;
        }
    // Releasing keys falls back to the most recent still-held note; the last release keeps the root.
    if (heldCount_ > 0) {
        const auto top = static_cast<std::size_t>(heldCount_ - 1);
        transposeTarget_ = std::clamp(static_cast<double>(held_[top]) - 60.0, -36.0, 36.0);
        sessionVelocity_ = static_cast<double>(heldVelocity_[top]);
    }
}

void Engine::allNotesOff() noexcept
{
    heldCount_ = 0;
    sustainLatched_ = false;
}

void Engine::pitchBend(int value14) noexcept
{
    const int v = std::clamp(value14, 0, 16383);
    const double norm = v >= 8192 ? (v - 8192) / 8191.0 : (v - 8192) / 8192.0; // exactly -1 .. +1
    bendTarget_ = norm * kPitchBendRangeSemitones;
}

void Engine::controlChange(int controller, int value) noexcept
{
    const int v = std::clamp(value, 0, 127);
    switch (controller) {
        case 1: modTarget_ = v / 127.0; break;
        case 64:
            if (v >= 64) {
                sustainDown_ = true;
            } else {
                sustainDown_ = false;
                sustainLatched_ = false;
            }
            break;
        case 120: // all sound off
        case 123: allNotesOff(); break;
        case 121: // reset all controllers (held keys and the transposition are not controllers)
            bendTarget_ = 0.0;
            modTarget_ = 0.0;
            sustainDown_ = false;
            sustainLatched_ = false;
            break;
        default: break;
    }
}

double Engine::gateTarget(const EngineParams& p) const noexcept
{
    if (p.droneAlwaysOn) return 1.0;
    return (heldCount_ > 0 || sustainLatched_) ? velocityToGate(sessionVelocity_) : 0.0;
}

double Engine::rootWithTransposeHz(const EngineParams& p) const noexcept
{
    const double root = sanitize(p.rootHz, 20.0, 2000.0, 110.0);
    return root * std::exp2((transposeSemis_ + bendSemis_) / 12.0);
}

void Engine::applySeed(int seed) noexcept
{
    const auto s = static_cast<std::uint64_t>(static_cast<std::uint32_t>(seed));
    solar_.reseed(s);
    comets_.reseed(s);
    cometBellsSounded_ = 0;
    grains_.reseed(s);
    noise_.reseed(s);
    chordRng_.seed(Rng::mixSeed(s, 77));
    for (int i = 0; i < kMaxPlanets; ++i)
        for (int k = 0; k < kMaxMoons; ++k) {
            auto& m = moons_[static_cast<std::size_t>(i)][static_cast<std::size_t>(k)];
            m.rng.seed(Rng::mixSeed(s, static_cast<std::uint64_t>(1000 + i * 2 + k)));
            m.phase = m.rng.nextDouble();
            m.ecc = 0.35 + 0.2 * k;
            m.degree = 0;
        }
    lastSeed_ = seed;
    seeded_ = true;
}

void Engine::triggerAlignmentChord(const EngineParams& p, int newMode) noexcept
{
    const double root = rootWithTransposeHz(p) * 2.0;
    const int degrees[4] = {0, 2, 4, 7};
    const double pans[4] = {-0.6, -0.2, 0.2, 0.6};
    for (int i = 0; i < 4; ++i) {
        double f = root * degreeRatio(newMode, degrees[i]);
        while (f > 5000.0) f *= 0.5;
        bells_.trigger(f, 0.55, pans[i] + 0.1 * chordRng_.nextRange(-1.0, 1.0), 10.0, 1.5);
    }
}

void Engine::render(const EngineParams& p, float* left, float* right, int n) noexcept
{
    if (!prepared_ || n <= 0) return;
    const bool first = !seeded_;
    if (first || p.seed != lastSeed_) applySeed(p.seed);
    const int mode = std::clamp(p.scaleMode, 0, kNumModes - 1);
    if (lastParamMode_ < 0) {
        xf_.reset(mode);
        lastParamMode_ = mode;
    } else if (mode != lastParamMode_) {
        xf_.setTarget(mode, kParamModeFadeSec);
        lastParamMode_ = mode;
    }
    if (first) {
        // First block: start with the drone gate already where it belongs (no fade from a wrong state).
        gate_ = gatePrev_ = gateTarget(p);
    }
    if (p.forceAlignment && !prevForce_) detector_.force();
    prevForce_ = p.forceAlignment;

    // Control-rate work runs once per 32-sample chunk on a global grid, so the output does not depend on how
    // the host splits its blocks. Rendering itself is per-sample and may start/stop anywhere inside a chunk.
    int done = 0;
    while (done < n) {
        if (chunkPos_ == 0) {
            applyPendingOrbitClock();
            controlChunk(p);
        }
        const int m = std::min(kControlBlock - chunkPos_, n - done);
        renderSpan(p, left + done, right + done, chunkPos_, m);
        done += m;
        chunkPos_ = (chunkPos_ + m) % kControlBlock;
    }
}

void Engine::controlChunk(const EngineParams& p) noexcept
{
    const double dt = static_cast<double>(kControlBlock) / sr_;
    time_ += dt;
    const double timeScale = sanitize(p.timeScale, 0.0, 16.0, 1.0);

    // Performance controls: smoothed here, once per chunk, so MIDI events (which only store targets) take effect on
    // the global control grid. The mod wheel adds to the parameters inside the engine; it never writes them.
    bendSemis_ = glide(bendSemis_, bendTarget_, 1.0 - std::exp(-dt / kBendSmoothSec));
    modSmooth_ = glide(modSmooth_, modTarget_, 1.0 - std::exp(-dt / kModSmoothSec));
    const double solarEff = addOffset(sanitize(p.solarActivity, 0.0, 1.0, 0.0), kModSolarDepth * modSmooth_, 1.0);
    const double gravityEff = addOffset(sanitize(p.gravity, 0.0, 2.0, 0.0), kModGravityDepth * modSmooth_, 1.0);

    solar_.update(dt, solarEff);
    xf_.advance(dt);

    // MIDI root transposition (glides) and the drone gate.
    transposeSemis_ += (transposeTarget_ - transposeSemis_) * (1.0 - std::exp(-dt / 0.25));
    const double gateGoal = gateTarget(p);
    gatePrev_ = gate_;
    gate_ += (gateGoal - gate_) * (1.0 - std::exp(-dt / 0.8));
    if (std::fabs(gateGoal - gate_) < 1e-6) gate_ = gateGoal;

    const double rootHz = rootWithTransposeHz(p);
    const double snap = sanitize(p.snap, 0.0, 1.0, 1.0);

    GravityBody bodies[kMaxPlanets];
    int enabledCount = 0;
    double angles[kMaxPlanets];
    bool enabled[kMaxPlanets];
    for (int i = 0; i < kMaxPlanets; ++i) {
        const auto idx = static_cast<std::size_t>(i);
        const auto& pp = p.planets[idx];
        const double a = sanitize(pp.radius, kMinOrbitRadius, kMaxOrbitRadius, 0.3);
        const double e = sanitize(pp.eccentricity, 0.0, kMaxEccentricity, 0.0);
        const double lvl = sanitize(pp.level, 0.0, 1.0, 0.0);
        advance_[idx] = wrapTurns(advance_[idx] + meanMotionTurnsPerSec(a) * timeScale * dt);
        meanAnomaly_[idx] = kTwoPi * (sanitize(pp.phaseTurns, -1e6, 1e6, 0.0) + advance_[idx]);
        orbit_[idx] = ellipseState(a, e, meanAnomaly_[idx], planetPeriapsisAngle(i));
        mappedLog2_[idx] = xf_.map(orbitToLog2Ratio(a), snap);
        baseFreq_[idx] = rootHz * std::exp2(mappedLog2_[idx]);

        enabled[i] = pp.enabled;
        angles[i] = orbit_[idx].angle;
        enabledCount += pp.enabled ? 1 : 0;
        bodies[i].enabled = pp.enabled;
        bodies[i].x = orbit_[idx].x;
        bodies[i].y = orbit_[idx].y;
        bodies[i].mass = 0.5 + lvl;
        bodies[i].log2Freq = std::log2(baseFreq_[idx]);
    }

    GravityEffect gfx[kMaxPlanets];
    computeGravity(bodies, kMaxPlanets, gravityEff, gfx);

    // Alignment: rare conjunctions/oppositions transform the harmony.
    {
        AlignmentEvent ev;
        const double tol = degToRad(sanitize(p.alignmentToleranceDeg, 2.0, 30.0, 12.0));
        if (detector_.update(angles, enabled, kMaxPlanets, tol, dt, ev)) {
            const int newMode = (xf_.targetMode() + 1) % kNumModes;
            xf_.setTarget(newMode, kModeFadeSec);
            triggerAlignmentChord(p, newMode);
            alignFlash_ = 1.0f;
            telemetry_.lastAlignmentType.store(static_cast<int>(ev.type), std::memory_order_relaxed);
            telemetry_.lastAlignmentPlanets.store(ev.count, std::memory_order_relaxed);
            telemetry_.alignmentCount.fetch_add(1, std::memory_order_relaxed);
        }
    }
    alignFlash_ *= static_cast<float>(std::exp(-dt / 1.5));
    if (alignFlash_ < 1e-4f) alignFlash_ = 0.0f;

    // The comet runs on the same grid and real-time dt; its frame is the identity unless a comet is flying.
    const auto& cf = comets_.update(dt, timeScale, sanitize(p.cometRate, 0.0, 1.0, 0.0), sanitize(p.cometLevel, 0.0, 1.0, 0.6));

    const double inten = solar_.intensity();
    const double flare = solar_.flare();
    const double planetNorm = 1.0 / std::sqrt(static_cast<double>(std::max(1, enabledCount)));

    for (int i = 0; i < kMaxPlanets; ++i) {
        const auto idx = static_cast<std::size_t>(i);
        const auto& pp = p.planets[idx];
        const auto& o = orbit_[idx];
        const double e = sanitize(pp.eccentricity, 0.0, kMaxEccentricity, 0.0);
        const auto mod = modulationFor(e, o.closeness);
        const double freq = baseFreq_[idx] * std::exp2(mod.driftSemitones / 12.0 + gfx[i].detuneCents / 1200.0) * cf.freqMul;
        const double bright = std::clamp(0.3 * gfx[i].brightness + 0.6 * flare + 0.2 * inten, 0.0, 1.0);
        const double morph = std::clamp(0.15 + 0.5 * (0.5 - 0.5 * std::cos(meanAnomaly_[idx])) + 0.4 * gfx[i].brightness + 0.3 * flare, 0.0, 1.0);
        DroneParams dp;
        dp.freqHz = freq;
        dp.level = static_cast<float>(pp.enabled ? std::min(1.0, sanitize(pp.level, 0.0, 1.0, 0.0) * 0.6 * planetNorm * mod.ampScale * gfx[i].ampScale * 2.5) : 0.0);
        dp.cutoffHz = static_cast<float>(freq * std::exp2(1.5 + 3.0 * bright + mod.cutoffOctaves + cf.cutoffOctaves));
        dp.morph = static_cast<float>(morph);
        dp.fmDepth = static_cast<float>(mod.fmDepth * 0.8);
        dp.sawBlend = static_cast<float>(0.2 + 0.4 * bright);
        voices_[idx].setParams(dp);

        pan_[idx] = std::clamp(o.x / 0.7, -1.0, 1.0);
        gainStartL_[idx] = gainEndL_[idx];
        gainStartR_[idx] = gainEndR_[idx];
        panGains(pan_[idx], gainEndL_[idx], gainEndR_[idx]);

        // Telemetry
        telemetry_.planetX[i].store(static_cast<float>(o.x), std::memory_order_relaxed);
        telemetry_.planetY[i].store(static_cast<float>(o.y), std::memory_order_relaxed);
        telemetry_.planetR[i].store(static_cast<float>(o.r), std::memory_order_relaxed);
        telemetry_.planetAngle[i].store(static_cast<float>(o.angle), std::memory_order_relaxed);
        telemetry_.planetCloseness[i].store(static_cast<float>(o.closeness), std::memory_order_relaxed);
        telemetry_.planetAdvanceTurns[i].store(static_cast<float>(advance_[idx]), std::memory_order_relaxed);
        telemetry_.planetFreqHz[i].store(static_cast<float>(freq), std::memory_order_relaxed);
        telemetry_.planetPull[i].store(static_cast<float>(gfx[i].pull), std::memory_order_relaxed);
    }

    // Moons: each periapsis / apoapsis crossing plays a note from the current scale (seeded walk).
    for (int i = 0; i < kMaxPlanets; ++i) {
        const auto idx = static_cast<std::size_t>(i);
        const auto& pp = p.planets[idx];
        const int moonCount = std::clamp(pp.moons, 0, kMaxMoons);
        for (int k = 0; k < kMaxMoons; ++k) {
            auto& mn = moons_[idx][static_cast<std::size_t>(k)];
            const double period = (6.0 + 4.5 * k) / std::max(timeScale, 0.05);
            const double prev = mn.phase;
            mn.phase = wrapTurns(mn.phase + dt / period);
            const double M = kTwoPi * mn.phase;
            const auto ms = ellipseState(0.055, mn.ecc, M, 0.0);
            telemetry_.moonX[i][k].store(static_cast<float>(ms.x), std::memory_order_relaxed);
            telemetry_.moonY[i][k].store(static_cast<float>(ms.y), std::memory_order_relaxed);

            const bool crossPeri = mn.phase < prev;
            const bool crossApo = prev < 0.5 && mn.phase >= 0.5;
            if (!(crossPeri || crossApo)) continue;
            if (!pp.enabled || k >= moonCount) continue;
            const double periSpeed = ellipseState(0.055, mn.ecc, 0.0, 0.0).speed;
            const double speedNorm = periSpeed > 0.0 ? std::clamp(ms.speed / periSpeed, 0.0, 1.0) : 1.0;
            // Random walk over the scale degrees of the current mode.
            if (mn.rng.nextDouble() < 0.12)
                mn.degree = 0;
            else
                mn.degree = std::clamp(mn.degree + mn.rng.nextInt(5) - 2, -3, 9);
            double f = baseFreq_[idx] * 2.0 * degreeRatio(xf_.targetMode(), mn.degree);
            while (f > 6000.0) f *= 0.5;
            while (f < 80.0) f *= 2.0;
            const double vel = (0.2 + 0.8 * speedNorm) * sanitize(p.moonsMix, 0.0, 1.0, 0.0) * sanitize(pp.level, 0.0, 1.0, 0.0);
            if (vel < 0.002) continue;
            const double t60 = std::clamp(6.0 * std::pow(440.0 / f, 0.3), 1.5, 9.0);
            bells_.trigger(f, vel, pan_[idx] + (k == 0 ? -0.25 : 0.25), t60, 0.003);
            telemetry_.moonNoteCount.fetch_add(1, std::memory_order_relaxed);
            telemetry_.lastMoonNoteHz.store(static_cast<float>(f), std::memory_order_relaxed);
        }
    }

    // Comet bells: polite, they only ever take a free voice (never steal a moon or alignment chord voice), and they
    // sound whether or not the drone gate is open. The scale degree is mapped here so the comet model stays pitch-free.
    for (int b = 0; b < cf.bellCount; ++b) {
        if (bells_.activeVoices() >= kMaxBellVoices) continue;
        const auto& cb = cf.bells[static_cast<std::size_t>(b)];
        double f = rootHz * 4.0 * degreeRatio(xf_.targetMode(), cb.degree);
        while (f > 5000.0) f *= 0.5;
        while (f < 80.0) f *= 2.0;
        bells_.trigger(f, cb.velocity, cb.pan, cb.t60, cb.attack);
        ++cometBellsSounded_;
        telemetry_.lastCometBellHz.store(static_cast<float>(f), std::memory_order_relaxed);
    }

    // Solar -> noise bed + granular texture.
    NoiseParams np;
    np.level = p.noiseLevel;
    np.color = static_cast<float>(0.3 + 0.5 * inten);
    np.intensity = static_cast<float>(inten);
    noise_.setParams(np);
    GrainParams gp;
    gp.density = static_cast<float>(3.0 + 40.0 * inten);
    gp.sizeMs = static_cast<float>(220.0 - 150.0 * inten);
    gp.pitchScatterSemitones = static_cast<float>(0.5 + 9.0 * inten);
    gp.level = p.grainLevel;
    if (cf.grainBoost > 0.0) { // the comet's tail thickens the texture; exactly nothing is added when it is idle
        const double b = cf.grainBoost;
        gp.density += static_cast<float>(kCometGrainDensity * b);
        gp.pitchScatterSemitones += static_cast<float>(kCometGrainScatter * b);
        gp.level = static_cast<float>(addOffset(static_cast<double>(gp.level), kCometGrainLevel * b, 1.0));
    }
    const double beltLevel = sanitize(p.beltLevel, 0.0, 1.0, 0.0);
    if (beltLevel > 0.0) { // the belt retunes a share of the grains and adds density and level; its fields are read only here
        const double count = sanitize(p.beltCount, 1.0, 24.0, 8.0);
        const double sizeMs = sanitize(p.beltSizeMs, 40.0, 600.0, 200.0);
        gp.belt.radius = static_cast<float>(sanitize(p.beltRadius, kMinOrbitRadius, kMaxOrbitRadius, 0.3));
        gp.belt.width = static_cast<float>(sanitize(p.beltWidth, 0.0, 0.2, 0.006));
        gp.belt.sizeMs = static_cast<float>(sizeMs);
        gp.belt.snap = static_cast<float>(snap);
        fillBeltTable(xf_, gp.belt); // once per chunk: the 17 snapped pitches across the ring
        applyBelt(asteroidBelt(beltLevel, count, sizeMs), gp);
    }
    grains_.setParams(gp);
    grains_.control(dt * timeScale); // the belt grains turn on the global grid, like the planets
    BeltSlot slots[kMaxGrains];
    grains_.snapshot(slots);
    if (publishBelt_)
        for (int i = 0; i < kMaxGrains; ++i) telemetry_.beltSlot[i].store(packBeltSlot(slots[i]), std::memory_order_relaxed);
    MasterParams mp;
    mp.reverbMix = p.reverbMix;
    mp.reverbSize = p.reverbSize;
    mp.masterGain = p.masterGain;
    master_.setParams(mp);

    telemetry_.currentMode.store(xf_.currentMode(), std::memory_order_relaxed);
    telemetry_.targetMode.store(xf_.targetMode(), std::memory_order_relaxed);
    telemetry_.modeMix.store(static_cast<float>(xf_.active() ? xf_.mix() : 0.0), std::memory_order_relaxed);
    telemetry_.alignmentFlash.store(alignFlash_, std::memory_order_relaxed);
    telemetry_.solarIntensity.store(static_cast<float>(inten), std::memory_order_relaxed);
    telemetry_.solarFlare.store(static_cast<float>(flare), std::memory_order_relaxed);
    telemetry_.flareCount.store(static_cast<std::uint32_t>(solar_.flareCount()), std::memory_order_relaxed);
    telemetry_.timeSec.store(time_, std::memory_order_relaxed);
    telemetry_.droneGate.store(static_cast<float>(gate_), std::memory_order_relaxed);
    telemetry_.performanceBendSemitones.store(static_cast<float>(bendSemis_), std::memory_order_relaxed);
    telemetry_.performanceModWheel.store(static_cast<float>(modSmooth_), std::memory_order_relaxed);
    telemetry_.performanceSolarActivity.store(static_cast<float>(solarEff), std::memory_order_relaxed);
    telemetry_.performanceGravity.store(static_cast<float>(gravityEff), std::memory_order_relaxed);
    telemetry_.cometActive.store(cf.active, std::memory_order_relaxed);
    telemetry_.cometX.store(static_cast<float>(cf.x), std::memory_order_relaxed);
    telemetry_.cometY.store(static_cast<float>(cf.y), std::memory_order_relaxed);
    telemetry_.cometR.store(static_cast<float>(cf.r), std::memory_order_relaxed);
    telemetry_.cometProximity.store(static_cast<float>(cf.proximity), std::memory_order_relaxed);
    telemetry_.cometFlash.store(static_cast<float>(cf.flash), std::memory_order_relaxed);
    telemetry_.cometCount.store(static_cast<std::uint32_t>(comets_.cometCount()), std::memory_order_relaxed);
    telemetry_.cometBellCount.store(cometBellsSounded_, std::memory_order_relaxed);
    publishOrbitClock();
}

void Engine::renderSpan(const EngineParams& p, float* left, float* right, int pos, int m) noexcept
{
    std::fill_n(dL_.begin(), m, 0.0f);
    std::fill_n(dR_.begin(), m, 0.0f);
    std::fill_n(bL_.begin(), m, 0.0f);
    std::fill_n(bR_.begin(), m, 0.0f);
    std::fill_n(grL_.begin(), m, 0.0f);
    std::fill_n(grR_.begin(), m, 0.0f);
    std::fill_n(nzL_.begin(), m, 0.0f);
    std::fill_n(nzR_.begin(), m, 0.0f);

    for (int i = 0; i < kMaxPlanets; ++i) {
        const auto idx = static_cast<std::size_t>(i);
        std::fill_n(voiceBuf_.begin(), m, 0.0f);
        if (!voices_[idx].silent()) voices_[idx].process(voiceBuf_.data(), m);
        const double l0 = gainStartL_[idx], r0 = gainStartR_[idx];
        const double l1 = gainEndL_[idx], r1 = gainEndR_[idx];
        for (int s = 0; s < m; ++s) {
            const double t = static_cast<double>(pos + s + 1) / kControlBlock;
            const auto si = static_cast<std::size_t>(s);
            dL_[si] += static_cast<float>(voiceBuf_[si] * (l0 + (l1 - l0) * t));
            dR_[si] += static_cast<float>(voiceBuf_[si] * (r0 + (r1 - r0) * t));
        }
    }
    // Drone gate (ramped across the chunk). The grain cloud listens to the gated drone mix.
    for (int s = 0; s < m; ++s) {
        const double t = static_cast<double>(pos + s + 1) / kControlBlock;
        const auto g = static_cast<float>(gatePrev_ + (gate_ - gatePrev_) * t);
        const auto si = static_cast<std::size_t>(s);
        dL_[si] *= g;
        dR_[si] *= g;
        grIn_[si] = 0.5f * (dL_[si] + dR_[si]);
    }
    grains_.process(grIn_.data(), grL_.data(), grR_.data(), m);
    noise_.process(nzL_.data(), nzR_.data(), m);
    bells_.process(bL_.data(), bR_.data(), m);

    for (int s = 0; s < m; ++s) {
        const auto si = static_cast<std::size_t>(s);
        const auto droneLvl = static_cast<float>(sDrone_.next(sanitize(p.droneLevel, 0.0, 1.0, 0.0)) * kDroneBusGain);
        const auto bellLvl = static_cast<float>(sBells_.next(sanitize(p.bellsLevel, 0.0, 1.0, 0.0)));
        left[s] = dL_[si] * droneLvl + grL_[si] + nzL_[si] + bL_[si] * bellLvl;
        right[s] = dR_[si] * droneLvl + grR_[si] + nzR_[si] + bR_[si] * bellLvl;
    }
    master_.process(left, right, m);

    float pl = 0.0f, pr = 0.0f;
    for (int s = 0; s < m; ++s) {
        pl = std::max(pl, std::fabs(left[s]));
        pr = std::max(pr, std::fabs(right[s]));
    }
    const auto decay = static_cast<float>(std::exp(-static_cast<double>(m) / (0.3 * sr_)));
    peakL_ = std::max(pl, peakL_ * decay);
    peakR_ = std::max(pr, peakR_ * decay);
    telemetry_.peakL.store(peakL_, std::memory_order_relaxed);
    telemetry_.peakR.store(peakR_, std::memory_order_relaxed);
}

} // namespace cartographer
