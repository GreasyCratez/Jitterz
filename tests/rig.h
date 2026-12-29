// Drives the plugin class the way a host would, with a tempo and a song position (host_sim has neither).
#include "../src/Jitterz.cpp"
#include <chrono>
#include <cstdio>
#include <string>
using Buf = std::vector<float>;
struct Rig
{
    Jitterz g; Buf l, r; double bpm = 120, ppq = 0, sr; bool playing = true, tempo = true; int block = 128;
    explicit Rig(double rate = 44100) : sr(rate) { g.prepare(sr, 512); }
    void set(int i, float v) { g.set(i, v); }
    // process a stretch of input (mono copied to both, or two), appending to l / r
    void run(const float* inL, size_t n, const float* inR = nullptr)
    {
        for (size_t at = 0; at < n; at += size_t(block))
        {
            const int m = int(std::min(n - at, size_t(block)));
            float a[512], b[512]; for (int i = 0; i < m; i++) { a[i] = inL[at + i]; b[i] = (inR ? inR : inL)[at + i]; }
            float* io[2] = {a, b};
            mpc::ProcessContext c; c.inputs = io; c.outputs = io; c.numInputs = c.numOutputs = 2; c.numFrames = m; c.sampleRate = sr;
            c.transport.valid = true; c.transport.tempoValid = tempo; c.transport.bpm = bpm; c.transport.playing = playing; c.transport.ppqValid = true; c.transport.ppqPos = ppq;
            g.process(c);
            ppq += m * bpm / 60 / sr;
            l.insert(l.end(), a, a + m); r.insert(r.end(), b, b + m);
        }
    }
    void run(const Buf& x) { run(x.data(), x.size()); }
    void plain() { set(pAuto, jt::AutoOff); set(pLatch, 0); set(pChip, 0); set(pFeedback, 52); }   // press Hold to loop, no colour
};
static uint32_t seedv = 7;
static inline float rnd() { seedv = seedv * 1664525u + 1013904223u; return float(int32_t(seedv)) / 2147483648.f; }
static inline Buf noiseBuf(size_t n, float a = .3f) { Buf b(n); for (auto& v : b) v = a * rnd(); return b; }
static inline Buf sineBuf(size_t n, double f, double sr, float a = .4f) { Buf b(n); for (size_t i = 0; i < n; i++) b[i] = a * float(std::sin(6.283185307 * f * double(i) / sr)); return b; }
// a little drum loop of our own: kick, snare, hats at 'bpm'
static inline Buf drumBuf(size_t n, double bpm, double sr)
{
    Buf o(n, 0.f); const double q = 60 / bpm * sr;
    auto add = [&](double at, double len, auto fn) { const size_t s = size_t(at * q); for (size_t i = 0; i < size_t(len * sr) && s + i < n; i++) o[s + i] += fn(float(i / sr)); };
    for (int bar = 0; bar * 4 * q < n; bar++)
    {
        for (double k : {0.0, 1.75, 2.5}) { float ph = 0; add(bar * 4 + k, .3, [&](float t) { ph += float((48 + 110 * std::exp(-t * 32)) / sr); return .55f * std::sin(6.2832f * ph) * std::exp(-t * 11); }); }
        for (double k : {1.0, 3.0}) add(bar * 4 + k, .22, [&](float t) { return .28f * rnd() * std::exp(-t * 22) + .25f * std::sin(6.2832f * 190 * t) * std::exp(-t * 28); });
        for (int h = 0; h < 8; h++) { float z = 0; add(bar * 4 + h * .5 + (h & 1 ? .05 : 0), .05, [&](float t) { const float x = rnd(), y = x - z; z = x; return .08f * y * std::exp(-t * 90); }); }
    }
    return o;
}
