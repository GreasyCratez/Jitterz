// jt_engine.h - Jitterz: an input recorder that is always running, and a loop that is the last piece of it.
//
// input -> [recorder: stops while the loop runs] -> loop reader (length = chip clock: longer/shorter re-pitches) +
//          Layer delay line -> echo chip colour (band limit, sample-and-hold, hiss, soft clip) -> tone / fade / width
//          -> Dry + Mix -> output (not engaged or not looping: the input, bit for bit)
//
// SPDX-License-Identifier: MIT   (c) 2026 GreasyCratez
#pragma once
#include "gc_memory.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace jt {

enum Effect { Layer, Repeat, Mute };
enum Size { Short, Medium, Long };
enum AutoMode { Gate, AutoOff, Duck };
enum ModMode { Up, Smooth, Down };
enum Source { Lfo, Both, Env };

inline float clampf(float x, float a, float b) { return x < a ? a : x > b ? b : x; }
inline float lerp(float a, float b, float t) { return a + (b - a) * t; }
// unity up to `knee`, then bends; never above knee + room
inline float ceiling(float x, float knee, float room)
{
    const float a = std::fabs(x);
    if (a <= knee) return x;
    const float o = a - knee;
    return std::copysign(knee + room * o / (room + o), x);
}

// A control on its way to where it was put: two one-poles in a row, so it starts and ends without a corner (about 25 ms).
// It arrives exactly, so a control left alone costs nothing and leaves the sound bit for bit.
struct Glide
{
    float t = 0, a = 0, v = 0;
    void snap() { a = v = t; }
    float next(float k)
    {
        if (v != t || a != t)
        {
            a += (t - a) * k; v += (a - v) * k;
            const float eps = std::max(1e-5f, std::fabs(t) * 2e-5f);
            if (std::fabs(t - v) < eps && std::fabs(t - a) < eps) v = a = t;
        }
        return v;
    }
};

// ---- note values, in quarter notes --------------------------------------------------------------------------------------
static const float kNote[18] = {.0625f, 1 / 12.f, .09375f, .125f, 1 / 6.f, .1875f, .25f, 1 / 3.f, .375f, .5f, 2 / 3.f, .75f, 1, 4 / 3.f, 1.5f, 2, 3, 4};
static const char* const kNoteName[18] = {"1/64", "1/32T", "1/64.", "1/32", "1/16T", "1/32.", "1/16", "1/8T", "1/16.", "1/8", "1/4T", "1/8.", "1/4", "1/2T", "1/4.", "1/2", "1/2.", "1 Bar"};
static const int kNotesIn[3] = {7, 10, 18};                                                    // how far the dial goes, per Loop Size
inline int noteIndex(float v, int size) { return int(clampf(v, 0, 1) * (kNotesIn[size] - 1) + .5f); }
inline float freeSeconds(float v, int size)
{
    static const float top[3] = {.090f, .300f, 10.f};
    return .027f * std::pow(top[size] / .027f, clampf(v, 0, 1));
}
// the Rate knob when it is tied to the MPC: one cycle, in quarters, slow to fast
static const float kCycle[11] = {16, 8, 4, 2, 1.5f, 1, .75f, .5f, 1 / 3.f, .25f, .125f};
static const char* const kCycleName[11] = {"4 Bars", "2 Bars", "1 Bar", "1/2", "1/4.", "1/4", "1/8.", "1/8", "1/8T", "1/16", "1/32"};
inline int cycleIndex(float v) { return int(clampf(v, 0, 1) * 10 + .5f); }
inline float freeHz(float v) { return .15f * std::pow(20.f / .15f, clampf(v, 0, 1)); }
inline float modSemis(float depth) { return 12.f * std::pow(clampf(depth, 0, 1), 1.6f); }
// Feedback knob -> gain per repeat. The middle holds for ever.
constexpr float kHoldLo = .45f, kHoldHi = .62f;
inline float feedbackGain(float f)
{
    if (f < kHoldLo) return std::pow(std::max(0.f, f) / kHoldLo, .7f);
    if (f <= kHoldHi) return 1.f;
    return 1.f + .35f * (f - kHoldHi) / (1 - kHoldHi);
}

struct Settings
{
    float level = 1, dry = 0, feedback = .5f, depth = 0, rate = .5f, length = .5f;
    int effect = Repeat, size = Medium, autoMode = AutoOff, modMode = Smooth, source = Lfo;
    bool latch = false, hold = false, engage = true, sync = true, reverse = false;
    int quantize = 0, ratchet = 0;                       // quantize: off, 1/16, 1/8, 1/4. ratchet: off, halve every 1, 2, 4, 8 repeats
    float slide = 0, chip = .35f, fade = 0, tone = .5f, width = 0, mix = 1;
    // bends
    float skip = 0, stick = 0, rot = 0, clock = 0, sag = 0, cross = 0, whine = 0;
    double bpm = 120, ppq = 0;
    bool ppqValid = false;                               // the MPC is playing: its song position
};

class Engine
{
public:
    static constexpr float kMaxSeconds = 10.f;

    void prepare(float rate)
    {
        sr = rate;
        size_t n = 1;
        while (n < size_t(sr * (kMaxSeconds + 1.2f))) n <<= 1;
        mask = n - 1;
        power.assign((n >> 6) + 1, 0.f);
        for (int c = 0; c < 2; c++) { rec[c].assign(n, 0.f); lay[c].assign(n, 0.f); }
        w = 0; written = 0; layWritten = 0;
        std::fill(power.begin(), power.end(), 0.f);
        clearState();
    }
    void reset()
    {
        for (int c = 0; c < 2; c++) { rec[c].clear(written); lay[c].clear(layWritten); }
        w = 0; written = 0; layWritten = 0;
        std::fill(power.begin(), power.end(), 0.f);
        clearState();
    }

    bool looping() const { return active; }
    float loopSamples() const { return lenNow; }
    float grabbedSamples() const { return n0; }
    uint64_t grabs() const { return grabCount; }

    void process(const Settings& s, const float* inL, const float* inR, float* outL, float* outR, int frames)
    {
        for (int c = 0; c < 2; c++) { rec[c].tend(); lay[c].tend(); }
        // Many controls at once is a program change: the sound steps aside for the dry signal, everything arrives, it returns.
        const float now[21] = {s.level, s.dry, s.feedback, s.depth, s.rate, s.length, float(s.effect), float(s.size), float(s.autoMode), float(s.modMode), float(s.source),
                               float(s.sync), float(s.quantize), float(s.ratchet), s.slide, float(s.reverse), s.fade, s.tone, s.chip, s.width, s.mix};
        int moved = 0;
        for (int k = 0; k < 21; k++) { moved += now[k] != seen[k]; seen[k] = now[k]; }
        if (moved >= 4 && !fresh) dipping = true;
        done = 0;
        for (int at = 0; at < frames;)
        {
            const int m = std::min(frames - at, 16 - tick);
            if (tick == 0) control(s);
            run(s, inL + at, inR + at, outL + at, outR + at, m);
            at += m; done += m; tick = (tick + m) & 15;
        }
    }

private:
    void clearState()
    {
        active = false; act = 0; tick = 0; n0 = 1; lenNow = lenGoal = 0; pos = 0; passes = 0; env = 0; envSlow = 0; gateOpen = false; gateHold = 0; onsetWait = 0;
        freeQ = 0; lfoPh = 0; recFade = 0; wasRec = true; splice = false; fresh = true; dipping = false; dip = 1; wasLoop = true; xf = 1; key = 0; holdPhase = 0; holdL = holdR = 0;
        for (auto& v : lp) v = 0;
        for (auto& v : tn) v = 0;
        rng = 0x2545f491; gSpeed.t = 1; gSpeed.snap(); skipOff = 0; stickLen = 0; stickLeft = 0; rotAim = 1; rotLeft = 0; clockMul = 1; clockLeft = 0; whinePh = 0;
        inPow = 0; inSeen = 0; blockPow = 0; trim = 1; passAim = 1; dark = 0; shift = 0; passes = 0; waiting = false; lw = 0;
    }

    float noise() { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return float(int32_t(rng)) * 4.6566129e-10f; }
    float frand() { return .5f + .5f * noise(); }

    // ---- every 16 samples ---------------------------------------------------------------------------------------------
    void control(const Settings& s)
    {
        const float dt = 16 / sr;
        spq = float(60.0 / clampf(float(s.bpm), 20, 400) * sr);                                  // samples per quarter note

        // the length the dial asks for
        float want = s.sync ? kNote[noteIndex(s.length, s.size)] * spq : freeSeconds(s.length, s.size) * sr;
        while (want > kMaxSeconds * sr) want *= .5f;
        if (!s.sync) want = std::floor(want + .5f);                            // Free: whole samples, the repeats are the recording itself
        lenGoal = want;
        const float oct = std::fabs(std::log2(lenGoal / std::max(1.f, lenNow)));
        if (fresh || !active || oct < .002f) lenNow = lenGoal;
        else lenNow *= std::pow(lenGoal / lenNow, 1 - std::exp(-dt / .025f));              // a clock does not jump: you hear it bend

        // ---- the chip -------------------------------------------------------------------------------------------------
        const float c = clampf(s.chip, 0, 1), secs = lenNow / sr;
        const float slow = clampf(std::log(std::max(secs, .3f) / .3f) / std::log(10.f / .3f), 0, 1);         // 0 up to 300 ms, 1 at 10 s
        longness = s.size == Long ? slow : 0;
        const float fcChip = (s.size == Short ? 7600.f : 6200.f) * std::pow(.17f, longness);
        const float k = std::sqrt(std::min(1.f, c * 1.5f));
        const float fc = clampf(18500.f * std::pow(fcChip / 18500.f, k) * (1 - .55f * std::max(0.f, c - .66f) * 2) * (1 - dark), 300, sr * .45f);
        gLp.t = 1 - std::exp(-6.2831853f * fc / sr);
        const float fsChip = clampf(30000.f * std::pow(.2f, longness) * (1 - .75f * std::max(0.f, c - .5f) * 2), 2200, sr);
        gHold.t = c < .4f ? 1.f : clampf(lerp(1.f, fsChip / sr, std::min(1.f, (c - .4f) * 3.f)), .02f, 1.f);
        gHiss.t = c * c * (.0007f + .006f * longness + .004f * std::max(0.f, c - .7f));
        gDrive.t = 1 + 1.6f * c * c;
        gCrush.t = std::max(0.f, c - .7f) / .3f + s.sag;
        gAmt.t = std::min(1.f, c * 6);
        gOn.t = gAmt.t > 0 || gLp.t < .9f ? 1.f : 0.f;                          // off: the piece itself, bit for bit

        // ---- tone: below noon a low-pass, above a high-pass ----------------------------------------------------------
        const float tl = std::max(0.f, .5f - s.tone) * 2, th = std::max(0.f, s.tone - .5f) * 2;
        gTlA.t = 1 - std::exp(-6.2831853f * std::min(16000.f * std::pow(.035f, tl), sr * .45f) / sr);
        gThA.t = 1 - std::exp(-6.2831853f * 30.f * std::pow(50.f, th) / sr);
        gTl.t = std::min(1.f, tl * 8); gTh.t = std::min(1.f, th * 8);

        // ---- the movement: LFO, envelope, the clock's speed ------------------------------------------------------------
        const bool synced = s.sync;
        cyc = kCycle[cycleIndex(s.rate)];
        lfoInc = synced ? 1.0 / double(cyc * spq) : double(freeHz(s.rate) / sr);
        if (synced && s.ppqValid) lfoPh = frac((s.ppq + done / double(spq)) / cyc);
        const float e01 = clampf(envSlow * 2.4f, 0, 1);
        const float ph = float(lfoPh);
        const float shape = s.modMode == Smooth ? std::sin(6.2831853f * ph) : s.modMode == Up ? ph : -ph;
        const float m = s.source == Lfo ? shape : s.source == Env ? (s.modMode == Down ? -e01 : e01) : shape * (.3f + .7f * e01);
        float target = s.depth > .001f ? std::exp2(m * modSemis(s.depth) / 12.f) : 1.f;

        // bends on the clock
        if (s.clock > 0)
        {
            if ((clockLeft -= 16) <= 0) { clockMul = frand() < .25f + .6f * s.clock ? std::exp2(noise() * s.clock) : 1.f; clockLeft = int(sr * (.015f + .12f * frand())); }
            target *= clockMul;
        }
        if (s.slide != 0 && active)
            target *= std::exp2(clampf((float(passes) + float(pos) / std::max(1.f, span)) * s.slide * std::fabs(s.slide), -3.f, 2.f));
        gSpeed.t = target;

        if (s.rot > 0)
        {
            if ((rotLeft -= 16) <= 0) { rotAim = frand() < s.rot * .55f ? 0.f : 1.f; rotLeft = int(sr * (.004f + .05f * frand())); }
        }
        else rotAim = 1;
        if (s.stick > 0 && active)
        {
            if (stickLeft > 0) stickLeft -= 16;
            else if (frand() < dt * 5 * s.stick) { stickLen = sr * (.004f + .02f * frand()); stickLeft = int(sr * (.08f + .5f * frand() * s.stick)); }
        }
        else stickLeft = 0;

        // ---- levels -------------------------------------------------------------------------------------------------------
        const float dryAmt = std::pow(s.dry, 1.5f);
        gDry.t = s.effect == Layer ? -dryAmt : dryAmt;
        gMute.t = s.dry <= .5f ? std::pow(s.dry * 2, 2.f) : 1 + (s.dry - .5f) * 2;          // Mute: Dry is the cut or the boost
        fbGain = feedbackGain(s.feedback);
        gFb.t = std::min(fbGain, 1.25f) * (1 - .3f * s.fade);
        gLevel.t = s.level; gMix.t = s.mix; gWidth.t = s.width;
        gLoop.t = s.effect != Mute ? 1.f : 0.f;
        gLay.t = s.effect == Layer ? 1.f : 0.f;
        gRot.t = rotAim;
        gWhine.t = s.whine;
        gDelay.t = std::floor(std::max(64.f, lenNow) + .5f);
        gPass.t = passAim;
        if (fresh) { arrive(); gPan.t = 0; gPan.snap(); gPass.snap(); }
    }

    void arrive()
    {
        for (Glide* g : {&gLp, &gHold, &gHiss, &gDrive, &gCrush, &gAmt, &gOn, &gTlA, &gThA, &gTl, &gTh, &gSpeed, &gDry, &gMute, &gFb, &gLevel, &gMix, &gWidth, &gLoop, &gLay, &gRot, &gWhine, &gDelay}) g->snap();
    }

    static double frac(double x) { return x - std::floor(x); }

    // Should the loop run? The switches, then Auto.
    bool wanted(const Settings& s)
    {
        const bool sw = s.engage && (s.latch != s.hold);                     // Latch turns the momentary switch round
        if (!sw) return false;
        if (s.autoMode == AutoOff) return true;
        const bool byLfo = lfoPh >= (s.autoMode == Gate ? .5 : .9);
        if (s.autoMode == Gate) return s.source == Lfo ? byLfo : s.source == Env ? gateOpen : gateOpen && byLfo;
        return s.source == Lfo ? byLfo : s.source == Env ? !gateOpen : !gateOpen && byLfo;
    }

    void grab()
    {
        lenNow = lenGoal;                                                      // a new piece takes the dial as it stands
        n0 = std::max(64.f, lenNow);
        n0 = std::min(n0, std::max(64.f, float(written) - 8));
        n0 = float(int(n0 + .5f));                                             // whole samples: the hold never drifts inside the loop
        start = (w - size_t(n0)) & mask;
        readScale = n0 / std::max(64.f, lenGoal);
        pos = 0; passes = 0; passAim = 1; gPass.t = 1; gPass.snap(); gSpeed.snap(); xf = 1; dark = 0; skipOff = 0; stickLeft = 0;
        ++grabCount;
        // A piece picked from the loudest part of the playing (a kick and not its tail) would come out louder than what it
        // replaces: it is turned down towards the level of the last two seconds (7 dB at most). Steady sound: exactly 1.
        trim = 1;
        const int blocks = int(n0) >> 6, ring = int((mask + 1) >> 6);
        if (blocks >= 2)
        {
            float sum = 0;
            for (int k = 0, at = int(start >> 6) + 1; k < blocks; ++k) sum += power[size_t((at + k) % ring)];
            trim = clampf(1.015f * std::sqrt(inPow / (sum / float(blocks) + 1e-12f)), .45f, 1.f);
        }
    }

    // One sample of the piece at content position p (0 .. span): near its end it turns into what came just before its start,
    // so the join is what the recording itself did there.
    float piece(int c, float p) const
    {
        auto at = [&](float q) {
            const int i = int(std::floor(q));
            const float f = q - float(i);
            const size_t b = (start + size_t(ptrdiff_t(i))) & mask;
            if (f == 0) return rec[c][b];
            const float y0 = rec[c][(b - 1) & mask], y1 = rec[c][b], y2 = rec[c][(b + 1) & mask], y3 = rec[c][(b + 2) & mask];
            const float c1 = .5f * (y2 - y0), c2 = y0 - 2.5f * y1 + 2 * y2 - .5f * y3, c3 = .5f * (y3 - y0) + 1.5f * (y1 - y2);
            return ((c3 * f + c2) * f + c1) * f + y1;
        };
        float v = at(p);
        if (p > span - seam)
        {
            const float t = (p - (span - seam)) / seam, a = t * t * (3 - 2 * t);
            v = lerp(v, at(p - span), a);
        }
        return v;
    }

    // How the piece is read: where, how long, which way, and what the bends do to the order. A change of anything but the
    // position is crossfaded from the old way of reading, which goes on for those few milliseconds.
    struct Voice { double pos = 0; float span = 64, skipOff = 0; bool rev = false, skip = false; int cross = 0; };
    static float soft(float t) { t = clampf(t, 0, 1); return t * t * (3 - 2 * t); }   // a fade without corners
    void read(const Voice& v, float out[2])
    {
        seam = std::max(2.f, std::min(.0028f * sr, v.span / 6));
        span = v.span;
        float p = float(v.rev ? double(v.span) - v.pos : v.pos);
        if (p >= v.span) p -= v.span;
        const float ramp = 1.f / (.0015f * sr);
        float edge = 1;                                        // where the bends cut the piece, a short fade on both sides
        if (v.cross > 0)
        {
            const float slice = v.span / 8, u = std::fmod(p, slice);
            const int k = int(p / slice);
            const int to = (k ^ (v.cross > 2 ? 5 : v.cross > 1 ? 3 : 1)) & 7;
            p += float(to - k) * slice;
            edge = soft(std::min(u, slice - u) * ramp);
        }
        if (v.skip)
        {
            p = std::fmod(p + v.skipOff, v.span);
            edge *= soft(std::min(float(v.pos), v.span - float(v.pos)) * ramp);
        }
        p = clampf(p, 0, v.span - .001f);
        out[0] = piece(0, p) * edge; out[1] = piece(1, p) * edge;
    }

    void run(const Settings& s, const float* inL, const float* inR, float* outL, float* outR, int n)
    {
        const float actStep = 1.f / (.0028f * sr);
        const float aAtt = 1 - std::exp(-1.f / (.001f * sr)), aRel = 1 - std::exp(-1.f / (.060f * sr)), aSlow = 1 - std::exp(-1.f / (.030f * sr));
        const float aSm = 1 - std::exp(-1.f / (.004f * sr));
        const float spliceStep = 1.f / (.006f * sr);
        const float dipStep = 1.f / (.004f * sr), xStep = 1.f / (.004f * sr);
        const float thr = std::pow(10.f, (-8.f - 40.f * s.rate) / 20.f);
        static const float qz[4] = {0, .25f, .5f, 1};

        for (int i = 0; i < n; i++)
        {
            const float x[2] = {std::isfinite(inL[i]) ? clampf(inL[i], -8, 8) : 0, std::isfinite(inR[i]) ? clampf(inR[i], -8, 8) : 0};
            const float level = std::max(std::fabs(x[0]), std::fabs(x[1]));
            env += (level - env) * (level > env ? aAtt : aRel);
            envSlow += (env - envSlow) * aSlow;
            const float p2 = .5f * (x[0] * x[0] + x[1] * x[1]);
            if (p2 > 1e-6f)                                                    // while something plays: the average so far, then of ~2 s
            {
                if (inSeen < int(2 * sr)) ++inSeen;
                inPow += (p2 - inPow) / float(inSeen);
            }
            if (gateHold > 0) --gateHold;
            if (!gateOpen && env > thr && gateHold == 0) { gateOpen = true; gateHold = int(.05f * sr); onsetWait = int(std::min(lenGoal, .09f * sr)); }
            else if (gateOpen && env < thr * .5f && gateHold == 0) { gateOpen = false; gateHold = int(.03f * sr); }

            // ---- the clock of the song (or our own) ----
            const double q = s.ppqValid ? s.ppq + double(i + done) / spq : freeQ;
            freeQ += 1.0 / spq;
            lfoPh += lfoInc; if (lfoPh >= 1) lfoPh -= 1;

            bool want = wanted(s);
            // pressed again while the loop is still fading out (under 3 ms): it goes first, then the new piece is taken
            if (want && !active && act > 0 && s.effect != Mute) want = false;
            // nothing to loop until the tape holds the whole piece (and a little before it, for the join)
            if (want && !active && s.effect != Mute && double(written) + .004 * sr < double(lenGoal)) want = false;
            // an envelope trigger waits until the hit it heard is on the tape
            if (s.autoMode == Gate && s.source != Lfo && want && !active && onsetWait > 0) { --onsetWait; want = false; }
            if (s.quantize > 0 && want != active)
            {
                const long long cell = (long long)std::floor(q / qz[s.quantize] + 1e-6);
                if (!waiting) { waiting = true; waitCell = cell; if (std::fabs(q / qz[s.quantize] - double(cell)) * qz[s.quantize] * spq < 24) waitCell = cell - 1; }
                if (cell != waitCell) waiting = false;
                else want = active;
            }
            else waiting = false;

            const bool loop = s.effect != Mute;
            if (want != active)
            {
                if (want && loop) { grab(); shift = 0; }
                active = want;
            }
            else if (loop && !wasLoop && active && gLoop.v == 0) { grab(); shift = 0; }        // Mute turned into a loop under a pressed switch
            wasLoop = loop;
            act = clampf(act + (active ? actStep : -actStep), 0, 1);

            // ---- the recorder: stops while the loop runs ----
            const bool recording = !(active && (loop || gLoop.v > 0));       // not while the loop can still be heard
            if (recording)
            {
                if (!wasRec) { recFade = 0; spliceAt = w; splice = true; }        // the tape starts again: the new side fades in
                const float g = recFade < 1 ? recFade * recFade * (3 - 2 * recFade) : 1.f;
                recFade = std::min(1.f, recFade + spliceStep);
                for (int c = 0; c < 2; c++) rec[c].put(w, x[c] * g);
                blockPow += .5f * g * g * (x[0] * x[0] + x[1] * x[1]);
                if ((w & 63) == 63) { power[w >> 6] = blockPow / 64; blockPow = 0; }
                w = (w + 1) & mask;
                if (written <= mask) ++written;
            }
            wasRec = recording;
            // the other side of that join fades out, in place: not before the loop that may be reading it has gone silent
            if (splice && (act == 0 || gLoop.v == 0))
            {
                splice = false;
                const int f = int(1.f / spliceStep);
                for (int k = 1; k <= f && size_t(k) + size_t(recFade / spliceStep) < written; k++)
                {
                    const size_t at = (spliceAt - size_t(k)) & mask;
                    const float t = float(k - 1) / float(f);
                    for (int c = 0; c < 2; c++) rec[c].put(at, rec[c][at] * t * t * (3 - 2 * t));
                }
            }

            // ---- the loop ----
            float wet[2] = {0, 0};
            const float loopMix = gLoop.next(aSm), speed = gSpeed.next(aSm);
            const bool sounding = loopMix > 0 && act > 0;
            if (sounding)
            {
                Voice now;
                now.span = std::max(32.f, stickLeft > 0 ? std::min(stickLen, n0) : n0 / float(1 << shift));
                if (now.span < span && stickLeft <= 0 && shift > 0 && pos >= now.span) pos = std::fmod(pos, double(now.span));
                now.rev = s.reverse; now.skip = s.skip > 0; now.skipOff = skipOff;
                now.cross = s.cross > .66f ? 3 : s.cross > .33f ? 2 : s.cross > 0 ? 1 : 0;
                const int k = now.cross * 8 + (now.rev ? 4 : 0) + (now.skip ? 2 : 0) + (stickLeft > 0 ? 1 : 0);
                if (act < 1) key = k;                                   // fading in or out: nothing to protect
                else if (k != key && xf >= 1) { old = last; xf = 0; key = k; }
                while (pos >= now.span) pos -= now.span;
                now.pos = pos;
                read(now, wet);
                if (xf < 1)
                {
                    float was[2]; read(old, was);
                    const float a = xf * xf * (3 - 2 * xf);
                    wet[0] = lerp(was[0], wet[0], a); wet[1] = lerp(was[1], wet[1], a);
                    old.pos += readScale * speed; while (old.pos >= old.span) old.pos -= old.span;
                    xf += xStep;
                }
                last = now; last.pos += readScale * speed; while (last.pos >= last.span) last.pos -= last.span;
                span = now.span;

                pos += readScale * speed;
                while (pos >= span)
                {
                    pos -= span; ++passes;
                    if (s.ratchet > 0) shift = std::min(5, passes >> (s.ratchet - 1));
                    const float next = std::max(32.f, n0 / float(1 << shift));
                    if (next < span && stickLeft <= 0) span = next;
                    passAim = std::min(8.f, passAim * fbGain) * (1 - .55f * s.fade);
                    if (fbGain < .02f) passAim = 0;
                    if (std::fabs(fbGain - 1) > .001f) dark = std::min(.8f, dark + .06f * (.3f + s.chip));
                    skipOff = s.skip > 0 && frand() < s.skip ? span * frand() * .9f : 0;
                    gPass.t = passAim;
                }
                readScale = n0 / std::max(64.f, lenNow);
            }
            const float pass = gPass.next(aSm);
            if (sounding) { wet[0] *= pass * trim; wet[1] *= pass * trim; }

            // ---- Layer: what is played goes round a delay line of the same length ----
            const float layMix = gLay.next(aSm), fb = gFb.next(aSm);
            if (s.effect == Layer || layMix > 0)
            {
                if (layWritten == 0) gDelay.snap();
                const float d = gDelay.next(aSm);
                const size_t di = size_t(d);
                const float df = d - float(di);
                for (int c = 0; c < 2; c++)
                {
                    float back = layWritten >= di + 1 ? lay[c][(lw - di) & mask] : 0.f;
                    if (df > 0 && layWritten >= di + 1) back += ((layWritten >= di + 1 ? lay[c][(lw - di - 1) & mask] : 0.f) - back) * df;
                    lay[c].put(lw, ceiling((x[c] * layMix + back * fb) * act, .7f, .3f));      // comes in gently: no edge on the line
                    wet[c] += back * layMix;
                }
                lw = (lw + 1) & mask;
                if (layWritten <= mask) ++layWritten;
            }
            else if (layWritten > 0) { lay[0].clear(layWritten); lay[1].clear(layWritten); layWritten = 0; lw = 0; }                                  // left Layer: the line is emptied

            // ---- the echo chip ----
            const float aLp = gLp.next(aSm), holdInc = gHold.next(aSm), hiss = gHiss.next(aSm), drive = gDrive.next(aSm), crush = gCrush.next(aSm), chipAmt = gAmt.next(aSm), on = gOn.next(aSm);
            const float aTl = gTlA.next(aSm), aTh = gThA.next(aSm), tlMix = gTl.next(aSm), thMix = gTh.next(aSm);
            const float rotG = gRot.next(aSm * 3 < 1 ? aSm * 3 : 1.f), whine = gWhine.next(aSm), width = gWidth.next(aSm);
            // Width: the repeats take turns left and right
            gPan.t = (passes & 1) ? -width : width;
            const float pan = gPan.next(aSm);
            if (act > 0)
            {
                holdPhase += holdInc;
                const bool take = holdPhase >= 1 || holdInc >= 1;
                if (holdPhase >= 1) holdPhase -= 1;
                for (int c = 0; c < 2; c++)
                {
                    // the chain always runs, so it has the sound in it when it is turned in
                    float v = wet[c];
                    lp[c * 4] += (v - lp[c * 4]) * aLp; v = lp[c * 4];
                    if (take) (c ? holdR : holdL) = v;
                    v = c ? holdR : holdL;
                    if (hiss > 0) v += hiss * noise() * (.35f + std::min(1.f, std::fabs(v) * 4));
                    if (crush > 0) { const float st = 1.f / (512.f - 480.f * std::min(1.f, crush)); v = lerp(v, std::floor(v / st + .5f) * st, std::min(1.f, crush * 8)); }
                    const float d = v * drive;
                    v = d / std::sqrt(1 + .45f * d * d) / (1 + (drive - 1) * .45f);
                    v = lerp(wet[c], v, chipAmt);
                    lp[c * 4 + 1] += (v - lp[c * 4 + 1]) * aLp; v = lp[c * 4 + 1];
                    lp[c * 4 + 2] += (v - lp[c * 4 + 2]) * std::min(1.f, aLp * 1.6f);
                    if (on >= 1) wet[c] = lp[c * 4 + 2];
                    else if (on > 0) wet[c] = lerp(wet[c], lp[c * 4 + 2], on);

                    v = wet[c] * rotG;
                    tn[c] += (v - tn[c]) * aTl;
                    if (tlMix > 0) v = lerp(v, tn[c], tlMix);
                    tn[2 + c] += (v - tn[2 + c]) * aTh;
                    if (thMix > 0) v -= tn[2 + c] * thMix;
                    wet[c] = v;
                }
                if (whine > 0)
                {
                    whinePh += (2600.f + 3400.f * clampf(speed * readScale, 0, 2)) / sr; if (whinePh >= 1) whinePh -= 1;
                    const float t = whine * (.02f + .5f * env) * (std::fabs(whinePh * 4 - 2) - 1);
                    wet[0] += t; wet[1] += t;
                }
                wet[0] *= 1 - std::max(0.f, pan) * .75f; wet[1] *= 1 - std::max(0.f, -pan) * .75f;
                wet[0] = ceiling(wet[0], .82f, .14f); wet[1] = ceiling(wet[1], .82f, .14f);
            }
            else { for (auto& v : lp) v = 0; for (auto& v : tn) v = 0; }

            const float dryG = gDry.next(aSm), muteG = gMute.next(aSm), mix = gMix.next(aSm), lvl = gLevel.next(aSm);
            // a program change: out, everything arrives at once, back
            float dipG = 1;
            if (dipping)
            {
                dip -= dipStep;
                if (dip <= 0)
                {
                    dip = 0; dipping = false;
                    const float lay_ = gLay.a, layV = gLay.v; arrive(); gLay.a = lay_; gLay.v = layV;      // the Layer line always comes in gently
                    lenNow = lenGoal; shift = 0; dark = 0; passAim = 1; gPass.t = 1; gPass.snap(); xf = 1;
                }
            }
            else if (dip < 1) dip = std::min(1.f, dip + dipStep);
            if (dip < 1) dipG = dip * dip * (3 - 2 * dip);
            for (int c = 0; c < 2; c++)
            {
                float y = x[c];
                if (act > 0 && mix > 0)
                {
                    float out = muteG * x[c];
                    if (loopMix > 0)
                    {
                        const float looped = ceiling(wet[c] + dryG * x[c], std::max(.9f, std::fabs(dryG * x[c])), .09f);
                        out = loopMix >= 1 ? looped : lerp(out, looped, loopMix);
                    }
                    const float a = act * act * (3 - 2 * act) * mix;
                    y = x[c] + a * (out - x[c]);
                }
                y *= lvl;
                if (dipG < 1) y = x[c] + (y - x[c]) * dipG;
                (c ? outR : outL)[i] = y;
            }
            fresh = false;
        }
    }

    float sr = 44100, spq = 22050;
    size_t spliceAt = 0, mask = 0, w = 0, lw = 0, start = 0, written = 0, layWritten = 0;
    gc::Memory<float> rec[2], lay[2];
    int tick = 0, done = 0;

    bool splice = false, active = false, waiting = false, wasRec = true, fresh = true, gateOpen = false;
    long long waitCell = 0;
    double pos = 0;
    float act = 0, n0 = 1, span = 1, seam = 2, lenNow = 0, lenGoal = 0, readScale = 1;
    Glide gLp, gHold, gHiss, gDrive, gCrush, gAmt, gOn, gTlA, gThA, gTl, gTh, gSpeed, gDry, gMute, gFb, gLevel, gMix, gWidth, gLoop, gLay, gRot, gWhine, gDelay, gPass, gPan;
    Voice old, last;
    float xf = 1, dip = 1, seen[21] = {};
    int key = 0;
    bool dipping = false, wasLoop = true;
    int passes = 0, shift = 0, gateHold = 0, onsetWait = 0;
    uint64_t grabCount = 0;
    double freeQ = 0, lfoPh = 0, lfoInc = 0;
    float cyc = 1, env = 0, envSlow = 0, recFade = 0;

    float longness = 0, dark = 0, holdPhase = 0, holdL = 0, holdR = 0;
    float lp[8]{}, tn[4]{};
    std::vector<float> power;                       // mean square of every 64 samples on the tape
    float inPow = 0, blockPow = 0, trim = 1;
    int inSeen = 0;
    float fbGain = 1, passAim = 1;

    uint32_t rng = 1;
    float skipOff = 0, stickLen = 0, rotAim = 1, clockMul = 1, whinePh = 0;
    int stickLeft = 0, rotLeft = 0, clockLeft = 0;
};

}  // namespace jt
