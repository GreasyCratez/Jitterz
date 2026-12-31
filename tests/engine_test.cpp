// Measurements with limits. python tools/run_tests.py
#include "rig.h"
#include <algorithm>
static int fails = 0;
static void check(bool ok, const char* what) { std::printf("  %s  %s\n", ok ? "ok  " : "FAIL", what); if (!ok) ++fails; }
static double rms(const Buf& b, size_t a, size_t z) { double e = 0; for (size_t i = a; i < z; i++) e += double(b[i]) * b[i]; return std::sqrt(e / double(z - a)); }
static float peak(const Buf& b, size_t a, size_t z) { float p = 0; for (size_t i = a; i < z; i++) p = std::max(p, std::fabs(b[i])); return p; }
static float maxD2(const Buf& b, size_t a, size_t z) { float p = 0; for (size_t i = a + 2; i < z; i++) p = std::max(p, std::fabs(b[i] - 2 * b[i - 1] + b[i - 2])); return p; }
static double db(double x) { return 20 * std::log10(x + 1e-12); }
static float dialFor(double ms, int size) { static const float top[3] = {.09f, .3f, 10.f}; return float(100 * std::log(ms / 27.0) / std::log(top[size] * 1000 / 27.0)); }

// ---- moving a control must not click ------------------------------------------------------------------------------------
// A 200 Hz sine; one parameter steps every 11000 samples. "Lone" = a second difference standing alone above its neighbourhood
// (a step or a kink), as a multiple of the local median; under .0006 it is not counted. What is rough on purpose (bit steps,
// the joins, the bends) is judged against the same two settings standing still.
struct Lone { float ratio = 0, d2 = 0; int at = 0; float top = 0; };   // top: the biggest second difference at all
static Lone lone(const Buf& y)
{
    Buf d(y.size(), 0.f); for (size_t i = 2; i < d.size(); i++) d[i] = std::fabs(y[i] - 2 * y[i - 1] + y[i - 2]);
    Lone r;
    for (size_t i = 33000; i < d.size(); i++) r.top = std::max(r.top, d[i]);
    for (size_t i = 33000; i + 300 < d.size(); i++)
        if (d[i] > .0006f && d[i] >= d[i + 1])
        {
            Buf w(d.begin() + long(i) - 220, d.begin() + long(i) + 220); std::nth_element(w.begin(), w.begin() + 220, w.end());
            const float q = d[i] / std::max(w[220], .00005f);
            if (q > r.ratio) { r.ratio = q; r.d2 = d[i]; r.at = int(i % 11000); }
        }
    return r;
}
static const Buf& smoothSine() { static const Buf x = sineBuf(11000 * 22, 200, 44100, .2f); return x; }
// p < 0: nothing moves; hold: looping. 'at' = the value p stands on when still.
static Lone moved(int p, bool hold, bool moving, float a, float b, bool bend)
{
    Rig q; q.set(pFeedback, 52); q.set(pLatch, 0); q.set(pAuto, 1); q.set(pChip, 0); q.set(pLength, 60);
    if (bend) q.set(bBend, 1);
    if (p == bBend) for (int k = bSkip; k <= bWhine; k++) q.set(k, 50);
    if (p >= 0) q.set(p, a);
    q.run(smoothSine().data(), 22000); if (hold) q.set(pHold, 1);
    for (int k = 2; k < 22; k++)
    {
        if (moving) q.set(p, b - a <= 4 && a == 0 ? float(k % int(b + 1)) : (k & 1 ? b : a));
        q.run(smoothSine().data() + k * 11000, 11000);
    }
    return lone(q.l);
}
static void smoothMoves()
{
    std::printf("moving one control at a time: no lone step (limit 6, or 1.3 x the same settings standing still)\n");
    const struct { int p; const char* name; float a, b; bool bend; } m[] = {
        {pLevel, "Level", -12, 6}, {pDry, "Dry Out", 0, 100}, {pFeedback, "Feedback", 0, 100}, {pDepth, "Mod Depth", 0, 100}, {pRate, "Rate / Sens", 0, 100},
        {pEffect, "Effect", 0, 2}, {pSize, "Loop Size", 0, 2}, {pAuto, "Auto", 0, 2}, {pMode, "Mod Mode", 0, 2}, {pSource, "Source", 0, 2}, {pLength, "Length", 0, 100},
        {pLatch, "Latch", 0, 1}, {pHold, "Hold", 0, 1}, {pOn, "Engage", 0, 1}, {pSync, "Sync", 0, 1}, {pQuant, "Quantize", 0, 3}, {pRatchet, "Ratchet", 0, 4},
        {pSlide, "Slide", -100, 100}, {pReverse, "Reverse", 0, 1}, {pFade, "Fade", 0, 100}, {pTone, "Tone", 0, 100}, {pChip, "Chip", 0, 100}, {pWidth, "Width", 0, 100},
        {pMix, "Mix", 0, 100}, {bSkip, "Skip", 0, 70, true}, {bStick, "Stick", 0, 70, true}, {bRot, "Rot", 0, 70, true}, {bClock, "Starve", 0, 70, true},
        {bSag, "Sag", 0, 70, true}, {bCross, "Cross", 0, 70, true}, {bWhine, "Whine", 0, 70, true}, {bBend, "Bend", 0, 1}};
    int bad = 0;
    for (int hold = 0; hold < 2; hold++)
        for (auto& t : m)
        {
            const Lone got = moved(t.p, hold, true, t.a, t.b, t.bend);
            float still = 0, stillTop = 0;
            const bool rough = t.bend || t.p == pChip || t.p == bBend;       // bit steps and bends: their own corners are lone by nature
            if (got.ratio > 6) for (float v = t.a; v <= t.b + .5f; v += (t.b - t.a <= 4 && t.a == 0) ? 1 : t.b - t.a) { const Lone l = moved(t.p, hold, false, v, v, t.bend); still = std::max(still, l.ratio); stillTop = std::max(stillTop, l.top); }
            const float limit = std::max(6.f, 1.3f * still);
            const bool over = got.ratio > limit && !(rough && got.d2 <= 1.1f * stillTop);
            if (over) ++bad;
            std::printf("  %s %-11s lone %6.1f  d2 %.4f%s%s\n", hold ? "looping" : "live   ", t.name, got.ratio, got.d2, still > 0 ? "  still " : "", still > 0 ? std::to_string(int(still + .5f)).c_str() : "");
            if (over) std::printf("    ^ over %.1f, %d samples after a move\n", limit, got.at);
        }
    for (int hold = 0; hold < 2; hold++)          // many controls in one block, as a program change does
    {
        Rig q; q.set(pFeedback, 52); q.set(pLatch, 0); q.set(pAuto, 1); q.set(pChip, 0); q.set(pLength, 60);
        q.run(smoothSine().data(), 22000); if (hold) q.set(pHold, 1);
        for (int k = 2; k < 22; k++)
        {
            const bool o = k & 1;
            q.set(pLevel, o ? -9.f : 0.f); q.set(pTone, o ? 10.f : 50.f); q.set(pWidth, o ? 100.f : 0.f); q.set(pReverse, o ? 1.f : 0.f);
            q.set(pMix, o ? 60.f : 100.f); q.set(pChip, o ? 35.f : 0.f); q.set(pLength, o ? 30.f : 60.f); q.set(pEffect, o ? 0.f : 1.f);
            q.run(smoothSine().data() + k * 11000, 11000);
        }
        const Lone got = lone(q.l);
        const bool over = got.ratio > 6;
        if (over) ++bad;
        std::printf("  %s eight at once lone %6.1f  d2 %.4f, %d after\n", hold ? "looping" : "live   ", got.ratio, got.d2, got.at);
    }
    std::printf("  %d over the limit\n", bad);
    check(!bad, "every control moves without a step");
}

// Letting go (and pressing again) anywhere around the join of a pass. The material is a cosine with a whole number of
// periods in the piece, pressed on its crest, so the loop matches what is being played, forwards and backwards: anything
// left over is a step the engine made itself.
static void releases()
{
    std::printf("letting go around the join of a pass: second difference against the material's own (limit 2 x)\n");
    static const char* by[] = {"Hold", "Latch", "Engage", "Auto", "Quantize", "re-press"};
    const float amp = .1f;
    for (int how = 0; how < 6; how++)
    {
        float worst = 0; int where = 0, freeLen = 0;
        for (int sync = 0; sync < 2; sync++) for (int rev = 0; rev < 2; rev++)
        {
            auto fresh = [&](Rig& q) { q.plain(); q.set(pSync, float(sync)); q.set(pReverse, float(rev)); q.set(pLength, sync ? 100.f : 62.f); q.set(pFeedback, 52); };
            // how long one pass is: hold a burst and find the piece
            int len = 11025;                                          // synced, dial full: 1/8 at 120 BPM
            if (!sync)                                                  // free: whole samples; hold a burst and find the repeat
            { Rig q; fresh(q); Buf x = noiseBuf(66000, .1f); q.run(x.data(), 22050); q.set(pHold, 1); q.run(x.data() + 22050, 40000);
              double best = 1e30;
              for (int d = 1000; d < 20000; d++) { double e = 0; for (int i = 0; i < 200 && e < best; i++) e += std::fabs(q.l[23000 + i] - q.l[23000 + i + d]); if (e < best) { best = e; len = d; } if (e < 1) { len = d; break; } } }
            if (!sync) freeLen = len;
            const double f = std::floor(200.0 * len / 44100 + .5) * 44100 / len;
            const double own = amp * std::pow(6.283185307 * f / 44100, 2);
            const int press = 22050;
            Buf x(size_t(press + 4 * len + 3000));
            for (size_t i = 0; i < x.size(); i++) x[i] = amp * float(std::cos(6.283185307 * f * (double(i) - press) / 44100));
            for (int off = -220; off <= 220; off += 1)
            {
                const int let = press + 2 * len + off;
                Rig q; fresh(q);
                if (how == 4) q.set(pQuant, 1);
                if (how == 3) q.set(pAuto, jt::AutoOff);
                if (how == 1) q.set(pLatch, 0);
                q.block = 128;
                q.run(x.data(), press); q.set(how == 1 ? pLatch : pHold, 1);
                q.run(x.data() + press, size_t(let - press));
                if (how == 2) q.set(pOn, 0); else if (how == 3) q.set(pAuto, jt::Gate), q.set(pSource, jt::Env), q.set(pRate, 0);
                else q.set(how == 1 ? pLatch : pHold, 0);
                size_t n = size_t(let);
                if (how == 5) { const size_t gap = size_t(1 + (off + 220) % 220); q.run(x.data() + n, gap); n += gap; q.set(pHold, 1); }
                const size_t end = how == 4 ? std::min(x.size(), n + size_t(len) + 1500) : n + 1500;
                q.run(x.data() + n, end - n);
                const float got = maxD2(q.l, size_t(let) - 2, end) / float(own);
                if (got > worst) worst = got, where = off;
            }
        }
        std::printf("  %-8s worst %7.2f x, %+d samples from the join (free piece %d)\n", by[how], worst, where, freeLen);
        check(worst <= 2, "no step on letting go");
    }
}

int main()
{
    const size_t sec = 44100;
    std::printf("bypass and idle\n");
    { Rig q; q.plain(); Buf x = noiseBuf(sec); q.run(x); check(q.l == x && q.r == x, "no switch pressed: the output is the input, bit for bit");
      Rig e; e.set(pOn, 0); e.set(pHold, 0); e.run(x); check(e.l == x, "Engage off: bit for bit, even with Latch on");
      Rig z; z.run(Buf(sec * 4, 0.f)); check(peak(z.l, 0, z.l.size()) < 2e-4f, "silence in, only the chip's faint hiss out (Init)"); }

    std::printf("the hold key is a touch strip\n");
    for (float v : {.004f, .3f, 1.f})
    {
        Rig q; q.plain(); q.set(pSync, 0); q.set(pLength, dialFor(100, 1));
        Buf x = noiseBuf(sec); q.run(x);
        q.g.setNormalised(pHold, v); q.run(x.data(), sec / 4); const bool down = q.g.core().looping();
        q.g.setNormalised(pHold, 0); q.run(x.data(), sec / 4); const bool up = !q.g.core().looping();
        std::printf("  touched at %.3f: %s, let go: %s\n", double(v), down ? "loops" : "NOTHING", up ? "stops" : "KEEPS GOING");
        check(down && up, "holding anywhere on the key loops, letting go stops");
    }

    std::printf("grab\n");
    {
        Rig q; q.plain(); q.set(pSync, 0); q.set(pLength, dialFor(100, 1));
        Buf x = noiseBuf(sec); q.run(x.data(), sec / 2);
        q.set(pHold, 1); const size_t press = q.l.size(); q.run(x.data() + sec / 2, sec / 2);
        const size_t N = size_t(q.g.core().grabbedSamples());
        // after the 1.5 ms change-over the output is the last N samples before the press, from their start
        size_t lat = 0; for (size_t i = 0; i < 2000 && i < N; i++) if (std::fabs(q.l[press + i] - x[press - N + i]) > 2e-3f) lat = i + 1;
        std::printf("  grabbed %zu samples (dial %.1f ms); the loop is exact from sample %zu (%.2f ms)\n", N, N / 44.1, lat, lat / 44.1);
        check(lat <= 130, "grab latency: nothing beyond the 2.8 ms crossfade");
        double worst = 0; for (size_t i = 200; i < N - 200; i++) worst = std::max(worst, std::fabs(double(q.l[press + N * 3 + i]) - x[press - N + i]));
        std::printf("  4th repeat vs the input: worst difference %.6f\n", worst); check(worst < 1e-6, "the repeats are the recording itself (chip Clean, Hold)");
    }

    std::printf("loop length (samples): impulse in the piece, position of its 100th repeat\n");
    for (double bpm : {0.0, 73.0, 95.0, 120.0, 137.0, 174.0})
    {
        Rig q; q.plain(); const bool free_ = bpm == 0;
        if (free_) { q.set(pSync, 0); q.set(pLength, dialFor(137, 1)); } else { q.bpm = bpm; q.set(pLength, 100.f * 6 / 9); }   // 1/16
        const double want = free_ ? 0 : .25 * 60 / bpm * sec;
        Buf x(sec, 0.f); const size_t press = 20480; const size_t M = 300;
        x[press - M] = .5f; q.run(x.data(), press); q.set(pHold, 1); Buf z(sec * 26, 0.f); q.run(z);
        const double N = double(q.g.core().grabbedSamples());
        const double loop = free_ ? N : want;
        const double offset = N - double(M);                                  // where the click sits inside the piece
        const size_t k = 100; const double at = press + offset * (loop / N) + k * loop;
        size_t best = size_t(at) - 40; for (size_t i = size_t(at) - 40; i < size_t(at) + 40; i++) if (std::fabs(q.l[i]) > std::fabs(q.l[best])) best = i;
        const double err = double(best) - at;
        std::printf("  %s %.1f: loop %.2f samples, repeat 100 off by %+.2f samples\n", free_ ? "Free 137 ms" : "Sync 1/16 at", bpm, loop, err);
        check(std::fabs(err) <= 2.0, "within 2 samples after 100 repeats");
    }

    std::printf("seam clicks: biggest second difference in 2 s of loop, against the same material\n");
    {
        const char* nm[3] = {"sine 220", "drums", "noise"};
        for (int kind = 0; kind < 3; kind++)
        {
            Buf x = kind == 0 ? sineBuf(sec * 4, 220, sec) : kind == 1 ? drumBuf(sec * 4, 97, sec) : noiseBuf(sec * 4);
            const float control = maxD2(x, 0, x.size());
            float worst = 0;
            for (int t = 0; t < 5; t++)
            {
                Rig q; q.plain(); q.set(pSync, 0); q.set(pLength, dialFor(61 + 37 * t, 1));
                const size_t press = sec + size_t(t) * 3111; q.run(x.data(), press); q.set(pHold, 1); q.run(x.data() + press, sec * 2);
                worst = std::max(worst, maxD2(q.l, press - 100, q.l.size()) / control);
            }
            std::printf("  %-8s: %.2f x the material's own\n", nm[kind], worst);
            check(worst < 2.0f, "no click at the join");
        }
    }

    std::printf("release and re-press: no click\n");
    {
        Buf x = sineBuf(sec * 4, 180, sec); Rig q; q.plain(); q.set(pSync, 0); q.set(pLength, dialFor(120, 1));
        for (int i = 0; i < 24; i++) { q.set(pHold, float(i & 1)); q.run(x.data() + i * 4096 + 1000, 4096); }
        Buf y(x.begin() + 1000, x.begin() + 1000 + 24 * 4096);
        std::printf("  %.1f x the sine's own second difference\n", maxD2(q.l, 0, q.l.size()) / maxD2(y, 0, y.size()));
        check(maxD2(q.l, 0, q.l.size()) < 12 * maxD2(y, 0, y.size()) && maxD2(q.l, 0, q.l.size()) < .03f, "a 2.8 ms crossfade, not a step");
    }

    std::printf("60 s hold\n");
    for (float chip : {0.f, 32.f})
    {
        Rig q; q.plain(); q.set(pChip, chip); q.set(pSync, 0); q.set(pLength, dialFor(250, 1));
        Buf x = sineBuf(sec, 441, sec); q.run(x); q.set(pHold, 1); Buf z(sec * 61, 0.f); q.run(z);
        const size_t a = sec * 2, b = sec * 60;
        auto zc = [&](size_t s) { int n = 0; for (size_t i = s + 1; i < s + sec; i++) n += q.l[i - 1] < 0 && q.l[i] >= 0; return n; };
        const double d = db(rms(q.l, b, b + sec)) - db(rms(q.l, a, a + sec));
        std::printf("  chip %.0f: level drift %+.4f dB, cycles per second %d then %d\n", chip, d, zc(a), zc(b));
        check(std::fabs(d) < (chip == 0 ? .01 : .15) && std::abs(zc(a) - zc(b)) <= 1, "holds: no drift in level or pitch");
    }

    std::printf("bandwidth and noise by loop size and Chip\n");
    for (int size = 0; size < 3; size++)
        for (float chip : {0.f, 32.f, 90.f})
        {
            const double msv = size == 0 ? 60 : size == 1 ? 250 : 4000;
            auto level = [&](double f, double& noise) {
                Rig q; q.plain(); q.set(pChip, chip); q.set(pSync, 0); q.set(pSize, float(size)); q.set(pLength, dialFor(msv, size));
                Buf x = sineBuf(size_t(sec * (msv / 1000 + .6)), f, sec, .25f); q.run(x); q.set(pHold, 1); Buf z(size_t(sec * (msv / 1000 + .6)), 0.f); q.run(z);
                const size_t a = x.size() + 4000, b = q.l.size();
                if (f == 0) noise = rms(q.l, a, b);
                return rms(q.l, a, b);
            };
            double nz = 0; level(0, nz); double dummy = 0; const double ref = level(400, dummy);
            double f3 = 20000; for (double f : {1000., 1500., 2000., 3000., 4000., 5000., 6500., 8000., 10000., 12000., 15000., 18000.}) if (db(level(f, dummy)) < db(ref) - 3) { f3 = f; break; }
            std::printf("  %-6s chip %2.0f: -3 dB by %5.0f Hz, noise on a silent loop %6.1f dB\n", size == 0 ? "Short" : size == 1 ? "Medium" : "Long", chip, f3, db(nz));
            if (chip == 0) check(f3 >= 15000 && nz == 0, "Clean is full band and silent");
        }

    std::printf("runaway and layer are bounded\n");
    for (int eff : {int(jt::Repeat), int(jt::Layer)})
    {
        Rig q; q.plain(); q.set(pEffect, float(eff)); q.set(pFeedback, 100); q.set(pChip, 60); q.set(pDry, 100); q.set(pSync, 0); q.set(pLength, dialFor(90, 1));
        Buf x = drumBuf(sec * 20, 100, sec); for (auto& v : x) v *= 1.8f; q.run(x.data(), sec * 2); q.set(pHold, 1); q.run(x.data() + sec * 2, sec * 18);
        float p = 0; bool finite = true; for (size_t i = sec * 3; i < q.l.size(); i++) { finite = finite && std::isfinite(q.l[i]); p = std::max(p, std::fabs(q.l[i])); }
        std::printf("  %s: peak %.2f (input peak %.2f)\n", eff == jt::Repeat ? "Loop" : "Layer", p, peak(x, 0, x.size()));
        check(finite && p <= peak(x, 0, x.size()) + .1f, "finite and bounded");
    }

    std::printf("envelope gate chatter\n");
    {
        Rig q; q.set(pSource, jt::Env); q.set(pRate, 55); q.set(pSync, 0); q.set(pLength, dialFor(80, 1));
        Buf x(sec * 8, 0.f); for (int k = 0; k < 8; k++) for (size_t i = 0; i < sec / 3; i++) x[k * sec + i] = .5f * std::exp(-float(i) / 4000.f) * std::sin(i * .03f);
        q.run(x); std::printf("  8 separate notes: %llu grabs\n", (unsigned long long)q.g.core().grabs());
        check(q.g.core().grabs() >= 8 && q.g.core().grabs() <= 9, "one grab a note");
    }

    std::printf("tempo lock over 60 s (Auto Gate, LFO 1/4, Init)\n");
    for (double bpm : {87.3, 140.0})
    {
        Rig q; q.bpm = bpm; q.block = 128; Buf x = noiseBuf(sec * 62); std::vector<double> at; bool was = false;
        for (size_t i = 0; i + 128 <= x.size(); i += 128) { q.run(x.data() + i, 128); const bool on = q.g.core().looping(); if (on && !was) at.push_back(double(i + 128) / sec * bpm / 60); was = on; }
        double worst = 0; for (double t : at) worst = std::max(worst, std::fabs((t - std::floor(t)) - .5));
        std::printf("  %.1f BPM: %zu stutters, furthest from the off-beat %.4f beats (one 128 block = %.4f)\n", bpm, at.size(), worst, 128. / sec * bpm / 60);
        check(worst <= 128. / sec * bpm / 60 + .001 && std::abs(int(at.size()) - int(62 * bpm / 60)) <= 1, "locked to the song position");
    }

    std::printf("quantize: press and release wait for the grid\n");
    {
        Rig q; q.plain(); q.set(pQuant, 3); q.block = 64; Buf x = noiseBuf(sec * 8);
        q.run(x.data(), 30016); q.set(pHold, 1); q.run(x.data() + 30016, 60032);
        size_t first = 0; for (size_t i = 30016; i < q.l.size(); i++) if (std::fabs(q.l[i] - x[i]) > 1e-4f) { first = i; break; }
        const size_t beat = 22050; std::printf("  pressed at %d, loop from %zu (grid %zu)\n", 30016, first, beat * 2);
        check(first >= beat * 2 && first < beat * 2 + 40, "starts on the next quarter");
        q.set(pHold, 0); q.run(x.data() + 90048, 44096); size_t last = 0; for (size_t i = 90048; i < q.l.size(); i++) if (std::fabs(q.l[i] - x[i]) > 1e-4f) last = i;
        std::printf("  released at %d, live again from %zu (grid %zu)\n", 90048, last, beat * 5);
        check(last >= beat * 5 && last < beat * 5 + 140, "ends on the next quarter");
    }

    std::printf("turning Length while held: no zipper\n");
    {
        Rig q; q.plain(); q.set(pSync, 0); Buf x = sineBuf(sec * 4, 200, sec); q.set(pLength, 40); q.run(x.data(), sec); q.set(pHold, 1);
        for (int i = 0; i < 200; i++) { q.set(pLength, 40 + i * .2f); q.run(x.data() + sec + i * 512, 512); }
        std::printf("  %.1f x the sine's own second difference\n", maxD2(q.l, sec, q.l.size()) / maxD2(x, 0, x.size()));
        check(maxD2(q.l, sec, q.l.size()) < 8 * maxD2(x, 0, x.size()), "the pitch bends smoothly");
    }

    std::printf("programs\n");
    {
        Buf x = drumBuf(sec * 8, 100, sec); { Buf s = sineBuf(x.size(), 220, sec, .12f); for (size_t i = 0; i < x.size(); i++) x[i] += s[i]; }
        int silent = 0, loud = 0, same = 0; float pk = 0;
        for (int p = 0; p < 32; p++)
        {
            Rig q; q.bpm = 100; q.g.setProgram(p); const std::string nm = q.g.programName(p); if (nm.empty()) break;
            q.run(x.data(), sec * 2); if (q.g.get(pLatch) < .5f) q.set(pHold, 1); q.run(x.data() + sec * 2, sec * 6);
            double diff = 0; for (size_t i = sec * 2; i < q.l.size(); i++) diff += double(q.l[i] - x[i]) * (q.l[i] - x[i]);
            const double ratio = db(rms(q.l, sec * 2, q.l.size())) - db(rms(x, sec * 2, x.size()));
            if (std::sqrt(diff / (sec * 6)) < .005) { ++same; std::printf("  unchanged: %s\n", nm.c_str()); }
            if (ratio < -9) { ++silent; std::printf("  quiet: %s %.1f dB\n", nm.c_str(), ratio); }
            if (ratio > 5) { ++loud; std::printf("  loud: %s %.1f dB\n", nm.c_str(), ratio); }
            pk = std::max(pk, peak(q.l, 0, q.l.size()));
        }
        std::printf("  highest peak %.2f\n", pk);
        check(!same && !loud && !silent && pk < 1.f, "every program is heard, none too quiet or too loud");
    }

    smoothMoves();
    releases();

    std::printf("cpu\n");
    {
        double worst = 0; std::string who;
        for (int p = 0; p < 32; p++)
        {
            Rig q; q.g.setProgram(p); const std::string nm = q.g.programName(p); if (nm.empty()) break;
            Buf x = drumBuf(sec * 10, 120, sec); q.set(pHold, q.g.get(pLatch) < .5f);
            const auto t0 = std::chrono::steady_clock::now(); q.run(x); const double t = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() / 10 * 100;
            if (t > worst) { worst = t; who = nm; }
        }
        std::printf("  worst program: %.2f %% of one core (%s)\n", worst, who.c_str());
        check(worst < 3, "under 3 %");
    }
    { Rig q(96000); q.g.setProgram(23); Buf x = noiseBuf(96000 * 3); q.run(x); q.g.reset(); q.l.clear(); Rig& z = q; z.run(Buf(96000, 0.f)); check(peak(z.l, 0, z.l.size()) < .02f, "96 kHz runs; reset empties the memory"); }
    std::printf(fails ? "%d FAILED\n" : "all passed\n", fails);
    return fails != 0;
}
