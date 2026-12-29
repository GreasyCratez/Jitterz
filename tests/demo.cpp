// Listening demos with our own material: build/demos/*.wav   (drum loop, 808, chords, bass line)
#include "rig.h"
static void wav(const std::string& p, const Buf& l, const Buf& r)
{
    FILE* f = std::fopen(p.c_str(), "wb"); if (!f) return;
    const uint32_t n = uint32_t(l.size()), d = n * 4, v[11] = {0x46464952, 36 + d, 0x45564157, 0x20746d66, 16, 0x00020001, 44100, 176400, 0x00100004, 0x61746164, d};
    std::fwrite(v, 4, 11, f);
    for (uint32_t i = 0; i < n; i++) { int16_t s[2] = {int16_t(std::max(-1.f, std::min(1.f, l[i])) * 32767), int16_t(std::max(-1.f, std::min(1.f, r[i])) * 32767)}; std::fwrite(s, 2, 2, f); }
    std::fclose(f);
}
int main(int, char** a)
{
    const double sr = 44100, bpm = 92, q = 60 / bpm * sr;
    const size_t N = size_t(q * 16);
    Buf drums = drumBuf(N, bpm, sr), sub(N, 0.f), keys(N, 0.f), bass(N, 0.f);
    auto add = [&](Buf& o, double at, double len, auto fn) { const size_t s = size_t(at * q); for (size_t i = 0; i < size_t(len * sr) && s + i < N; i++) o[s + i] += fn(float(i / sr)); };
    static const float ch[4][4] = {{220, 261.63f, 329.63f, 392}, {174.61f, 220, 261.63f, 329.63f}, {146.83f, 220, 261.63f, 349.23f}, {164.81f, 207.65f, 293.66f, 392}};
    static const float bl[8] = {55, 55, 65.41f, 49, 43.65f, 43.65f, 73.42f, 41.2f};
    for (int bar = 0; bar < 4; bar++)
    {
        for (double k : {0.0, 2.5}) { float ph = 0; add(sub, bar * 4 + k, 1.2, [&](float t) { ph += float((43 + 90 * std::exp(-t * 40)) / sr); return .5f * std::sin(6.2832f * ph) * std::exp(-t * 2.2f) * std::min(1.f, t * 800); }); }
        for (double at : {0.0, 1.5, 3.0}) for (int v = 0; v < 4; v++) { const float f = ch[bar][v]; add(keys, bar * 4 + at + v * .02, 1.1, [&](float t) { return .10f * std::sin(6.2832f * f * t + 1.7f * std::exp(-t * 5) * std::sin(6.2832f * f * t)) * std::min(1.f, t * 300) * std::exp(-t * 2.4f); }); }
        for (int k = 0; k < 8; k++) { const float f = bl[(bar * 2 + k / 4) % 8] * (k == 3 || k == 6 ? 2.f : 1.f); float ph = 0, z = 0; add(bass, bar * 4 + k * .5, .28, [&](float t) { ph += f / float(sr); ph -= std::floor(ph); z += ((2 * ph - 1) - z) * (.04f + .2f * std::exp(-t * 18)); return .4f * z * std::min(1.f, t * 500) * std::min(1.f, (.28f - t) * 60); }); }
    }
    const struct { const char* name; int src; } list[] = {{"Init", 0}, {"Init", 2}, {"Init", 3}, {"Offbeat Hiccup", 0}, {"Beat Four Stutter", 0}, {"Half Bar Trade", 2}, {"Triplet Roll", 0}, {"Snare Ratchet", 0}, {"Gated Pulse", 2},
        {"Note Catcher", 3}, {"Tape Stop", 0}, {"Rising Riser", 0}, {"Fifth Arp", 2}, {"Octave Drop", 3}, {"Backwards Bits", 2}, {"Buzz Tone", 2}, {"Chorus Doubler", 2}, {"Layer Cake", 3},
        {"Runaway Chip", 0}, {"Fading Trail", 1}, {"Bent: Scratched Disc", 0}, {"Bent: Stuck Needle", 2}, {"Bent: Crossed Lines", 0}, {"Bent: Flat Battery", 2}, {"Press To Stutter", 1}, {"Long Memory", 2}};
    const char* sn[4] = {"drums", "808", "chords", "bass"}; const Buf* src[4] = {&drums, &sub, &keys, &bass};
    for (auto& it : list)
    {
        Rig g; g.bpm = bpm; int p = 0; for (; p < 32; p++) if (g.g.programName(p) == std::string(it.name)) break;
        g.g.setProgram(p); const Buf& x = *src[it.src];
        const bool press = g.g.get(pLatch) < .5f;
        for (size_t at = 0; at + 128 <= N; at += 128) { if (press) g.set(pHold, std::fmod(at / q, 4.0) >= 2.0); g.run(x.data() + at, 128); }
        std::string f = std::string(it.name) + "-" + sn[it.src]; for (char& c : f) if (c == ':' || c == ' ') c = '-';
        wav(std::string(a[1]) + "/" + f + ".wav", g.l, g.r);
        float pk = 0; for (float v : g.l) pk = std::max(pk, std::fabs(v)); std::printf("%s peak %.2f\n", f.c_str(), pk);
    }
    wav(std::string(a[1]) + "/_dry-drums.wav", drums, drums);
}
