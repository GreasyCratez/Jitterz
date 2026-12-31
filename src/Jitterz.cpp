// Jitterz - what you just played, stuck. The input is always being recorded; switch the loop on and the last piece of it
// stutters round, its length set by the big dial (in milliseconds, or in note values of the MPC's tempo).
// The sound is made in jt_engine.h; this file is the front panel: parameters, programs and the clock.
//
// input -> [recorder / loop / layer delay -> echo chip colour -> tone, fade, width] -> Dry + Mix -> Level
//
// MIT, (c) 2026 GreasyCratez.
#include "mpc_plugin.h"
#include "gc_preset_report.h"
#include "jt_engine.h"

#include <atomic>
#include <cstdio>
#include <initializer_list>
#include <utility>

namespace {
// Order and ids are permanent once released.
enum P { pLevel, pDry, pFeedback, pDepth, pRate, pEffect, pSize, pAuto, pMode, pSource, pLength, pLatch, pHold, pOn,
         pSync, pQuant, pRatchet, pSlide, pReverse, pFade, pTone, pChip, pWidth, pMix,
         bSkip, bStick, bRot, bClock, bSag, bCross, bWhine, bBend, kCount };
}

class Jitterz : public mpc::Plugin
{
    static mpc::PluginInfo infoForHost()
    {
        mpc::PluginInfo i;
        i.name = "Jitterz"; i.vendor = "GreasyCratez";
        i.uniqueId = MPC_FOURCC('J', 't', 't', 'z');
        i.version = 1020; i.isInstrument = false;
        i.numInputs = i.numOutputs = 2; i.tailSamples = 44100 * 10;
        return i;
    }

    jt::Engine engine;
    float sr = 44100;
    std::atomic<bool> clocked{false};                              // the MPC told us its tempo
    std::atomic<float> bpmNow{120};

public:
    Jitterz() : mpc::Plugin(infoForHost())
    {
        addParam(mpc::floatParam("level", "Level", -24, 12, 0, "", 1));              // harmless when the host nudges it
        addParam(mpc::intParam("dry", "Dry Out", 0, 100, 0, ""));
        addParam(mpc::intParam("feedback", "Feedback", 0, 100, 52, ""));             // 45..62 holds for ever
        addParam(mpc::intParam("depth", "Mod Depth", 0, 100, 0, ""));
        addParam(mpc::intParam("rate", "Rate / Sens", 0, 100, 50, ""));
        addParam(mpc::choiceParam("effect", "Effect", {"Layer", "Loop", "Mute"}, 1));
        addParam(mpc::choiceParam("size", "Loop Size", {"Short", "Medium", "Long"}, 1));
        addParam(mpc::choiceParam("auto", "Auto", {"Gate", "Off", "Duck"}, 0));
        addParam(mpc::choiceParam("mode", "Mod Mode", {"Up", "Smooth", "Down"}, 1));
        addParam(mpc::choiceParam("source", "Source", {"LFO", "Both", "Env"}, 0));
        addParam(mpc::intParam("length", "Length", 0, 100, 100, ""));
        addParam(mpc::boolParam("latch", "Latch", true));                            // turns the momentary switch round
        addParam(mpc::floatParam("hold", "Hold", 0, 1, 0, ""));                      // momentary: down is anything above 0 (the touch key is a strip). Shows a number: "On"/"Off" would make it a two-step switch, deaf on its left half
        addParam(mpc::boolParam("on", "Engage", true));
        addParam(mpc::choiceParam("sync", "Sync", {"Free", "MPC"}, 1));
        addParam(mpc::choiceParam("quant", "Quantize", {"Off", "1/16", "1/8", "1/4"}, 0));
        addParam(mpc::choiceParam("ratchet", "Ratchet", {"Off", "1", "2", "4", "8"}, 0));
        addParam(mpc::intParam("slide", "Slide", -100, 100, 0, ""));
        addParam(mpc::boolParam("reverse", "Reverse", false));
        addParam(mpc::intParam("fade", "Fade", 0, 100, 0, ""));
        addParam(mpc::intParam("tone", "Tone", 0, 100, 50, ""));
        addParam(mpc::intParam("chip", "Chip", 0, 100, 32, ""));
        addParam(mpc::intParam("width", "Width", 0, 100, 0, ""));
        addParam(mpc::intParam("mix", "Mix", 0, 100, 100, ""));
        addParam(mpc::intParam("b_skip", "Skip", 0, 100, 0, ""));
        addParam(mpc::intParam("b_stick", "Stick", 0, 100, 0, ""));
        addParam(mpc::intParam("b_rot", "Rot", 0, 100, 0, ""));
        addParam(mpc::intParam("b_clock", "Starve", 0, 100, 0, ""));
        addParam(mpc::intParam("b_sag", "Sag", 0, 100, 0, ""));
        addParam(mpc::intParam("b_cross", "Cross", 0, 100, 0, ""));
        addParam(mpc::intParam("b_whine", "Whine", 0, 100, 0, ""));
        addParam(mpc::boolParam("b_bend", "Bend", false));
        programs();
    }

    void prepare(double rate, int) override { sr = float(rate > 0 ? rate : 44100); engine.prepare(sr); }
    void reset() override { engine.reset(); }

    bool formatValue(int i, float v, std::string& out) override
    {
        char s[32];
        const bool synced = getInt(pSync) == 1;
        if (i == pLength)
        {
            const int size = getInt(pSize);
            if (synced) { out = jt::kNoteName[jt::noteIndex(v * .01f, size)]; return true; }
            const float t = jt::freeSeconds(v * .01f, size);
            if (t < 1) std::snprintf(s, sizeof s, "%d ms", int(t * 1000 + .5f)); else std::snprintf(s, sizeof s, "%.2f s", double(t));
        }
        else if (i == pRate)
        {
            const bool env = getInt(pSource) == jt::Env;
            if (env) std::snprintf(s, sizeof s, "Sens %d", int(v + .5f));
            else if (synced) { out = jt::kCycleName[jt::cycleIndex(v * .01f)]; return true; }
            else std::snprintf(s, sizeof s, jt::freeHz(v * .01f) < 10 ? "%.2f Hz" : "%.1f Hz", double(jt::freeHz(v * .01f)));
        }
        else if (i == pFeedback)
        {
            const float f = v * .01f;
            if (f < .005f) std::snprintf(s, sizeof s, "1 repeat");
            else if (f < jt::kHoldLo) std::snprintf(s, sizeof s, "%d %%", int(jt::feedbackGain(f) * 100 + .5f));
            else if (f <= jt::kHoldHi) std::snprintf(s, sizeof s, "Hold");
            else std::snprintf(s, sizeof s, "Runaway %d", int((f - jt::kHoldHi) / (1 - jt::kHoldHi) * 10 + .9f));
        }
        else if (i == pDepth) std::snprintf(s, sizeof s, "%.1f st", double(jt::modSemis(v * .01f)));
        else if (i == pChip) { if (v < 12) std::snprintf(s, sizeof s, "Clean"); else std::snprintf(s, sizeof s, v < 67 ? "Mid-fi %d" : "Broken %d", int(v + .5f)); }
        else if (i == pTone) { if (std::fabs(v - 50) < .5f) std::snprintf(s, sizeof s, "Flat"); else std::snprintf(s, sizeof s, v < 50 ? "Dark %d" : "Thin %d", int(std::fabs(v - 50) * 2 + .5f)); }
        else if (i == pSlide) { if (std::fabs(v) < .5f) std::snprintf(s, sizeof s, "Off"); else std::snprintf(s, sizeof s, v > 0 ? "Rise %d" : "Fall %d", int(std::fabs(v) + .5f)); }
        else if (i == pRatchet) { const int k = int(v + .5f); static const char* const t[5] = {"Off", "Every 1", "Every 2", "Every 4", "Every 8"}; out = t[std::max(0, std::min(4, k))]; return true; }
        else if (i == pLevel) std::snprintf(s, sizeof s, v > .04f ? "+%.1f dB" : v < -.04f ? "%.1f dB" : "0.0 dB", double(v));
        else if (i == pDry || i == pFade || i == pWidth || i == pMix || (i >= bSkip && i <= bWhine)) std::snprintf(s, sizeof s, "%d %%", int(v + .5f));
        else return false;
        out = s; return true;
    }

    void process(mpc::ProcessContext& ctx) override
    {
        const int n = ctx.numFrames;
        if (n <= 0 || ctx.numOutputs < 1 || !ctx.outputs) return;
        const bool tempo = ctx.transport.valid && ctx.transport.tempoValid && ctx.transport.bpm >= 20 && ctx.transport.bpm <= 400;
        if (tempo) bpmNow.store(float(ctx.transport.bpm), std::memory_order_relaxed);
        clocked.store(tempo, std::memory_order_relaxed);

        jt::Settings s;
        auto pc = [&](int i) { return get(i) * .01f; };
        s.level = std::fabs(get(pLevel)) < .05f ? 1.f : std::pow(10.f, get(pLevel) * .05f);
        s.dry = pc(pDry); s.feedback = pc(pFeedback); s.depth = pc(pDepth); s.rate = pc(pRate); s.length = pc(pLength);
        s.effect = getInt(pEffect); s.size = getInt(pSize); s.autoMode = getInt(pAuto); s.modMode = getInt(pMode); s.source = getInt(pSource);
        s.latch = get(pLatch) > .5f; s.hold = get(pHold) > 0; s.engage = get(pOn) > .5f; s.sync = getInt(pSync) == 1;
        s.quantize = getInt(pQuant); s.ratchet = getInt(pRatchet); s.slide = pc(pSlide); s.reverse = get(pReverse) > .5f;
        s.fade = pc(pFade); s.tone = pc(pTone); s.chip = pc(pChip); s.width = pc(pWidth); s.mix = get(pMix) > 99.5f ? 1.f : pc(pMix);
        if (get(bBend) > .5f)
        {
            s.skip = pc(bSkip); s.stick = pc(bStick); s.rot = pc(bRot); s.clock = pc(bClock); s.sag = pc(bSag); s.cross = pc(bCross); s.whine = pc(bWhine);
        }
        s.bpm = bpmNow.load(std::memory_order_relaxed);
        s.ppqValid = tempo && ctx.transport.ppqValid && ctx.transport.playing;
        s.ppq = ctx.transport.ppqPos;

        // In-place buffers are fine: every frame is read before it is written.
        const float* in[2] = {nullptr, nullptr};
        for (int c = 0; c < 2; c++) if (ctx.inputs && ctx.numInputs > 0) in[c] = ctx.inputs[std::min(c, ctx.numInputs - 1)];
        float zero[64], spare[64];
        for (int at = 0; at < n;)
        {
            const int m = std::min(n - at, 64);
            if (!in[0] || !in[1]) std::fill(zero, zero + m, 0.f);
            engine.process(s, in[0] ? in[0] + at : zero, in[1] ? in[1] + at : zero, ctx.outputs[0] + at,
                           ctx.numOutputs > 1 && ctx.outputs[1] ? ctx.outputs[1] + at : spare, m);
            at += m;
            s.ppq += m * double(s.bpm) / 60.0 / sr;
        }
    }

    const jt::Engine& core() const { return engine; }

private:
    using Set = std::initializer_list<std::pair<int, float>>;
    void prog(const char* name, Set set)
    {
        //                      lvl dry fb  dep rate eff size auto mode src len latch hold on sync q rat sld rev fade tone chip wid mix  bends
        std::vector<float> v = {0, 0, 52, 0, 50, 1, 1, 0, 1, 0, 100, 1, 0, 1, 1, 0, 0, 0, 0, 0, 50, 32, 0, 100, 0, 0, 0, 0, 0, 0, 0, 0};
        for (auto& p : set) v[(size_t)p.first] = p.second;
        addProgram(name, v);
    }
    static float note(int i, int size = 1) { return 100.f * i / (jt::kNotesIn[size] - 1); }        // the dial on note i
    static float cycle(int i) { return 10.f * i; }                                                  // the Rate dial on cycle i
    static float ms(float t, int size) { static const float top[3] = {.09f, .3f, 10.f}; return 100.f * std::log(t * .001f / .027f) / std::log(top[size] / .027f); }   // the dial on t ms, Free

    void programs()
    {
        using namespace jt;
        enum { n64 = 0, n32t = 1, n32 = 3, n16t = 4, n16 = 6, n8t = 7, n16d = 8, n8 = 9, n4t = 10, n8d = 11, n4 = 12, n4d = 14, n2 = 15, bar = 17 };
        enum { c4bar = 0, c2bar = 1, c1bar = 2, c2 = 3, c4d = 4, c4 = 5, c8d = 6, c8 = 7, c8t = 8, c16 = 9, c32 = 10 };
        const int A = pAuto, S = pSize, L = pLength, R = pRate;
        prog("Init", {});
        // the pedal: press Hold
        prog("Press To Stutter", {{A, AutoOff}, {pLatch, 0}, {L, note(n16)}});
        prog("Held Eighths", {{A, AutoOff}, {pLatch, 0}, {L, note(n8)}, {pQuant, 3}});
        prog("Grab On The Beat", {{A, AutoOff}, {pLatch, 0}, {L, note(n8)}, {pQuant, 3}, {pDry, 30}});
        // rhythm, by itself
        prog("Offbeat Hiccup", {{R, cycle(c4)}, {L, note(n16t)}, {pTone, 52}});
        prog("Beat Four Stutter", {{A, Duck}, {R, cycle(c1bar)}, {L, note(n32)}, {pFeedback, 55}});
        prog("Half Bar Trade", {{R, cycle(c2)}, {L, note(n8)}, {pWidth, 45}});
        prog("Triplet Roll", {{R, cycle(c4)}, {L, note(n16t)}, {pRatchet, 2}, {pChip, 20}});
        prog("Snare Ratchet", {{R, cycle(c2)}, {L, note(n8)}, {pRatchet, 2}, {pChip, 14}});
        prog("Gated Pulse", {{pEffect, Mute}, {R, cycle(c8)}, {pDry, 6}});
        prog("Tremolo Chop", {{pEffect, Mute}, {pSync, 0}, {R, 74}, {pDry, 24}});
        // env
        prog("Note Catcher", {{pSource, Env}, {R, 56}, {L, note(n16)}, {pChip, 24}});
        prog("Ducking Echo", {{A, Duck}, {pSource, Env}, {R, 12}, {L, note(n8d)}, {pFeedback, 30}, {pDry, 30}, {pWidth, 60}});
        // clock work
        prog("Tape Stop", {{R, cycle(c1bar)}, {S, Long}, {L, note(n4, Long)}, {pSlide, -92}, {pChip, 40}});
        prog("Rising Riser", {{R, cycle(c1bar)}, {L, note(n16)}, {pSlide, 70}, {pChip, 14}});
        prog("Fifth Arp", {{R, cycle(c4)}, {L, note(n16)}, {pDepth, 71}, {pMode, Up}, {pSource, Lfo}});
        prog("Octave Drop", {{R, cycle(c2)}, {L, note(n8)}, {pDepth, 100}, {pMode, Down}, {pChip, 42}});
        prog("Seasick Loop", {{A, AutoOff}, {pLatch, 0}, {pSync, 0}, {L, ms(220, 1)}, {pDepth, 30}, {R, 40}, {pChip, 46}});
        prog("Backwards Bits", {{R, cycle(c2)}, {L, note(n8)}, {pReverse, 1}, {pWidth, 50}});
        // short and buzzing
        prog("Buzz Tone", {{A, AutoOff}, {pLatch, 0}, {S, Short}, {pSync, 0}, {L, ms(30, 0)}, {pDepth, 40}, {R, 30}});
        prog("Chorus Doubler", {{A, AutoOff}, {pLatch, 0}, {S, Short}, {pSync, 0}, {L, ms(34, 0)}, {pEffect, Layer}, {pDry, 78}, {pFeedback, 25}, {pDepth, 12}, {R, 36}, {pChip, 18}, {pWidth, 70}});
        // long and dirty
        prog("Long Memory", {{A, AutoOff}, {pLatch, 0}, {S, Long}, {L, note(bar, Long)}, {pFeedback, 52}, {pChip, 55}, {pDry, 55}, {pQuant, 3}});
        prog("Dusty Half Bar", {{A, AutoOff}, {pLatch, 0}, {S, Long}, {L, note(n2, Long)}, {pChip, 60}, {pTone, 44}, {pDry, 40}, {pQuant, 3}});
        prog("Layer Cake", {{A, AutoOff}, {pLatch, 0}, {pEffect, Layer}, {L, note(n4, 1)}, {S, Long}, {pFeedback, 56}, {pDry, 72}, {pChip, 30}, {pWidth, 55}});
        prog("Swelling Wall", {{pLevel, -2.5f}, {A, AutoOff}, {pLatch, 0}, {pEffect, Layer}, {S, Long}, {L, note(n4d, Long)}, {pFeedback, 38}, {pDry, 42}, {pChip, 40}, {pDepth, 10}, {R, 20}});
        prog("Runaway Chip", {{R, cycle(c2)}, {L, note(n16)}, {pFeedback, 82}, {pChip, 50}, {pTone, 46}});
        prog("Fading Trail", {{R, cycle(c2)}, {L, note(n16d)}, {pFeedback, 34}, {pFade, 18}, {pWidth, 80}});
        prog("Clean Room", {{R, cycle(c4)}, {L, note(n16)}, {pChip, 0}});
        // bent
        prog("Bent: Scratched Disc", {{bBend, 1}, {bSkip, 70}, {bRot, 20}, {R, cycle(c2)}, {L, note(n16)}});
        prog("Bent: Stuck Needle", {{bBend, 1}, {bStick, 80}, {bSag, 20}, {R, cycle(c2)}, {L, note(n8)}});
        prog("Bent: Crossed Lines", {{bBend, 1}, {bCross, 80}, {bClock, 30}, {R, cycle(c2)}, {L, note(n4, 1)}, {S, Long}});
        prog("Bent: Flat Battery", {{bBend, 1}, {bClock, 62}, {bSag, 60}, {bWhine, 36}, {R, cycle(c2)}, {L, note(n8)}, {pChip, 66}});
    }
};
GC_PLUGIN_ENTRY(Jitterz)
