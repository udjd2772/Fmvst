// Renders every GM program and drum note; fails on silence, NaN, or stuck voices.
#include "../src/dsp/Synth.h"
#include <cstdio>
#include <cstring>
#include <memory>
using namespace fmvst;

constexpr int SR = 48000;
static int failures = 0;

static float render(Synth& s, double sec, std::vector<float>* out = nullptr) {
    const int n = (int)(sec * SR);
    std::vector<float> l(n), r(n);
    s.render(l.data(), r.data(), n);
    float peak = 0;
    for (int i = 0; i < n; ++i) {
        if (!std::isfinite(l[i]) || !std::isfinite(r[i])) { ++failures; std::puts("non-finite sample"); return 0; }
        peak = std::max({peak, std::fabs(l[i]), std::fabs(r[i])});
        if (out) { out->push_back(l[i]); out->push_back(r[i]); }
    }
    return peak;
}

static void writeWav(const char* path, const std::vector<float>& x) {
    FILE* f = std::fopen(path, "wb");
    const uint32_t bytes = (uint32_t)x.size() * 2;
    auto u32 = [&](uint32_t v) { std::fwrite(&v, 4, 1, f); };
    auto u16 = [&](uint16_t v) { std::fwrite(&v, 2, 1, f); };
    std::fputs("RIFF", f); u32(36 + bytes); std::fputs("WAVEfmt ", f);
    u32(16); u16(1); u16(2); u32(SR); u32(SR * 4); u16(4); u16(16); std::fputs("data", f); u32(bytes);
    for (float v : x) u16((uint16_t)(int16_t)(std::clamp(v, -1.f, 1.f) * 32767));
    std::fclose(f);
}

int main(int argc, char** argv) {
    auto synth = std::make_unique<Synth>();
    std::vector<float> demo;
    std::vector<float>* rec = argc > 1 ? &demo : nullptr;
    float lo = 10, hi = 0;
    for (int p = 0; p < 128; ++p) {
        synth->prepare(SR); synth->programChange(0, p); synth->noteOn(0, 60, 100);
        const float peak = render(*synth, p == 119 ? 2.0 : 0.8, rec);
        lo = std::min(lo, peak); hi = std::max(hi, peak);
        if (peak < .01f) { ++failures; std::printf("silent: %d %s (%f)\n", p, gmPatch(p).name, peak); }
        synth->noteOff(0, 60); render(*synth, .5, rec);
        render(*synth, 9);                       // reverb and releases finish
        const float tail = render(*synth, .2);
        if (tail > .002f) { ++failures; std::printf("stuck: %d %s (%f)\n", p, gmPatch(p).name, tail); }
    }
    std::printf("melodic peak range %.3f .. %.3f\n", lo, hi);
    for (int n = 35; n <= 81; ++n) {
        synth->prepare(SR); synth->noteOn(9, n, 100);
        const float peak = render(*synth, .3, rec);
        if (peak < .01f) { ++failures; std::printf("silent drum %d (%f)\n", n, peak); }
    }
    // piano: dampers, sustain pedal, sympathetic ring
    {
        auto level = [&](bool pedal) {
            synth->prepare(SR); synth->controller(0, 91, 0); synth->tone.space = 0;
            if (pedal) synth->controller(0, 64, 127);
            synth->noteOn(0, 60, 100); render(*synth, .5); synth->noteOff(0, 60); render(*synth, 1.0);
            return render(*synth, .2);
        };
        const float damped = level(false), pedalled = level(true);
        synth->controller(0, 64, 0); render(*synth, 6);
        const float after = render(*synth, .2);
        std::printf("piano after release %.5f, with pedal %.5f, pedal lifted %.5f\n", damped, pedalled, after);
        if (!(pedalled > damped * 5) || after > .002f) { ++failures; std::puts("piano pedal behaviour"); }
        synth->tone = {};
    }
    // extremes: every program at the lowest and highest notes, two sample rates
    for (double rate : {44100.0, 96000.0})
        for (int p = 0; p < 128; ++p) {
            synth->prepare(rate); synth->programChange(0, p); synth->pitchWheel(0, 16383);
            synth->noteOn(0, 0, 127); synth->noteOn(0, 127, 127); render(*synth, .05);
        }
    if (rec) writeWav(argv[1], demo);
    std::printf("failures: %d\n", failures);
    return failures ? 1 : 0;
}
