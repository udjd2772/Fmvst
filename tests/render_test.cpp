// Renders every GM program and drum note; fails on silence, NaN, or stuck voices.
#include "../src/dsp/Synth.h"
#include <chrono>
#include <cstdio>
#include <cstring>
#include <memory>
using namespace fmvst;

constexpr int SR = 48000;
static void fresh(Synth& s, double rate) { s.prepare(rate); s.reset(); }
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
        fresh(*synth, SR); synth->programChange(0, p); synth->noteOn(0, 60, 100);
        const float peak = render(*synth, p == 119 ? 2.0 : 0.8, rec);
        lo = std::min(lo, peak); hi = std::max(hi, peak);
        if (peak < .01f) { ++failures; std::printf("silent: %d %s (%f)\n", p, gmPatch(p).name, peak); }
        synth->noteOff(0, 60); render(*synth, .5, rec);
        render(*synth, 11);                      // reverb and releases finish
        const float tail = render(*synth, .2);
        if (tail > .002f) { ++failures; std::printf("stuck: %d %s (%f)\n", p, gmPatch(p).name, tail); }
    }
    std::printf("melodic peak range %.3f .. %.3f\n", lo, hi);
    for (int n = 35; n <= 81; ++n) {
        fresh(*synth, SR); synth->noteOn(9, n, 100);
        const float peak = render(*synth, .3, rec);
        if (peak < .01f) { ++failures; std::printf("silent drum %d (%f)\n", n, peak); }
    }
    // every variation of every program sounds and ends; 8 variations x 128 programs
    for (const auto& kind : kKinds)
        for (int p = 0; p < 128; ++p) {
            fresh(*synth, SR); synth->controller(0, 0, kind.bank); synth->programChange(0, p); synth->noteOn(0, 60, 100);
            const float peak = render(*synth, p == 119 ? 2.0 : 0.6);
            if (peak < .006f) { ++failures; std::printf("silent: %d variation %d (%f)\n", p, kind.bank, peak); }
            synth->noteOff(0, 60);
            if (p % 8 == 0) { render(*synth, 14); if (render(*synth, .2) > .002f) { ++failures; std::printf("stuck: %d variation %d\n", p, kind.bank); } }
        }
    // repeated drum hits take turns between recordings, in every kit
    for (int kit : {0, 16, 32, 48}) {
        fresh(*synth, SR); synth->programChange(9, kit);
        for (int hit = 0; hit < 12; ++hit) { synth->noteOn(9, 38, 100); if (render(*synth, .1) < .01f) { ++failures; std::printf("silent snare, kit %d\n", kit); } }
    }
    // playing noises: guitar lines with releases and position changes
    {
        fresh(*synth, SR); synth->programChange(0, 25);
        for (int i = 0; i < 60; ++i) { const int n = 45 + i * 7 % 23; synth->noteOn(0, n, 100); render(*synth, .2); synth->noteOff(0, n); render(*synth, .05); }
        render(*synth, 14);
        if (render(*synth, .2) > .002f || synth->activeVoices() > 0) { ++failures; std::puts("guitar noises stuck"); }
    }
    // every piano key must sing: still audible 300 ms after the strike
    for (int program = 0; program < 3; ++program) for (int n = 0; n < 128; ++n) {
        fresh(*synth, SR); synth->programChange(0, program); synth->controller(0, 91, 0); synth->tone.resonance = synth->tone.space = 0;
        synth->noteOn(0, n, 100); render(*synth, .3);
        const float later = render(*synth, .05);
        if (later < .002f) { ++failures; std::printf("piano key %d has no tone (%f)\n", n, later); }
        synth->tone = {};
    }
    // 256 voice polyphony under load, in host sized blocks
    {
        fresh(*synth, SR); synth->controller(0, 64, 127);
        std::vector<float> l(128), r(128);
        double total = 0, worst = 0; int most = 0; float peak = 0, step = 0, last = 0;
        for (int block = 0; block < 1500; ++block) {
            const auto t0 = std::chrono::steady_clock::now();
            if (block % 8 == 0)
                for (int i = 0; i < 6; ++i) {
                    const int ch = i % 3; synth->programChange(ch, ch == 0 ? 0 : ch == 1 ? 48 : 4);
                    synth->noteOn(ch, 30 + (block / 8 * 7 + i * 11) % 66, 90);
                }
            synth->render(l.data(), r.data(), 128);
            const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            total += ms; worst = std::max(worst, ms); most = std::max(most, synth->activeVoices());
            for (float v : l) { if (!std::isfinite(v)) ++failures; peak = std::max(peak, std::fabs(v)); step = std::max(step, std::fabs(v - last)); last = v; }
        }
        std::printf("stress: %d voices, block avg %.3f ms, worst %.3f ms (budget 2.667), peak %.2f, max step %.2f\n",
                    most, total / 1500, worst, peak, step);
        if (most > Synth::kPolyphony || peak > 1.0f) { ++failures; std::puts("polyphony or level limit broken"); }
    }
    // piano: dampers, sustain pedal, sympathetic ring
    {
        auto level = [&](bool pedal) {
            fresh(*synth, SR); synth->controller(0, 91, 0); synth->tone.space = 0;
            if (pedal) synth->controller(0, 64, 127);
            synth->noteOn(0, 60, 100); render(*synth, .5); synth->noteOff(0, 60); render(*synth, 1.0);
            return render(*synth, .2);
        };
        const float damped = level(false), pedalled = level(true);
        synth->controller(0, 64, 0); render(*synth, 11);
        const float after = render(*synth, .2);
        std::printf("piano after release %.5f, with pedal %.5f, pedal lifted %.5f\n", damped, pedalled, after);
        if (!(pedalled > damped * 3) || after > .002f) { ++failures; std::puts("piano pedal behaviour"); }
        synth->tone = {};
    }
    // extremes: every program at the lowest and highest notes, two sample rates
    for (double rate : {44100.0, 96000.0})
        for (int p = 0; p < 128; ++p) {
            fresh(*synth, rate); synth->programChange(0, p); synth->pitchWheel(0, 16383);
            synth->noteOn(0, 0, 127); synth->noteOn(0, 127, 127); render(*synth, .05);
        }
    if (rec) writeWav(argv[1], demo);
    std::printf("failures: %d\n", failures);
    return failures ? 1 : 0;
}
