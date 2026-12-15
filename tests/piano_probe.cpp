// Renders single piano notes to raw float files for tools/compare_piano.py.
#include "../src/dsp/Synth.h"
#include <chrono>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>
using namespace fmvst;

int main(int argc, char** argv) {
    const std::string dir = argc > 1 ? argv[1] : ".";
    auto s = std::make_unique<Synth>();
    constexpr int SR = 48000;
    std::vector<float> l(SR * 8), r(SR * 8);
    for (int note : {24, 30, 36, 42, 45, 48, 51, 54, 57, 60, 63, 72, 84, 96})
        for (int vel : {30, 94, 126}) {
            s->prepare(SR); s->reset();
            s->tone = {.5f, .5f, 0, 0};
            s->controller(0, 91, 0); s->programChange(0, 1);
            s->noteOn(0, note, vel);
            s->render(l.data(), r.data(), SR * 8);
            FILE* f = std::fopen((dir + "/n" + std::to_string(note) + "v" + std::to_string(vel) + ".f32").c_str(), "wb");
            for (int i = 0; i < SR * 8; ++i) { std::fwrite(&l[i], 4, 1, f); std::fwrite(&r[i], 4, 1, f); }
            std::fclose(f);
        }
    // dry single CP80 notes for tools/compare_cp80.py
    for (int note : {27, 42, 50, 60, 68, 76, 85, 91})
        for (int vel : {66, 116}) {
            s->prepare(SR); s->reset(); s->tone = {.5f, .65f, 0, 0};
            s->controller(0, 91, 0); s->programChange(0, 2); s->noteOn(0, note, vel);
            s->render(l.data(), r.data(), SR * 6);
            FILE* f = std::fopen((dir + "/cp" + std::to_string(note) + "v" + std::to_string(vel) + ".f32").c_str(), "wb");
            for (int i = 0; i < SR * 6; ++i) { const float m = .5f * (l[i] + r[i]); std::fwrite(&m, 4, 1, f); }
            std::fclose(f);
        }

    // demo phrase, concert (0) and bright (1)
    for (int program = 0; program < 3; ++program) {
        s->prepare(SR); s->reset(); s->tone = {}; s->programChange(0, program);
        std::vector<float> out;
        auto wait = [&](double sec) {
            const int n = (int)(sec * SR);
            std::vector<float> a(n), b(n);
            s->render(a.data(), b.data(), n);
            for (int i = 0; i < n; ++i) { out.push_back(a[i]); out.push_back(b[i]); }
        };
        const int chords[4][5] = {{36, 55, 64, 71, 74}, {33, 52, 60, 67, 71}, {41, 57, 64, 69, 72}, {31, 53, 59, 65, 69}};
        for (const auto& c : chords) {                       // slow pedalled arpeggios
            s->controller(0, 64, 0); wait(.04); s->controller(0, 64, 127);
            for (int i = 0; i < 5; ++i) { s->noteOn(0, c[i], 62 + i * 7); wait(.2); }
            for (int i = 0; i < 5; ++i) s->noteOff(0, c[i]);
            for (int n : {c[4] + 12, c[3] + 12, c[2] + 12}) { s->noteOn(0, n, 56); wait(.3); s->noteOff(0, n); }
            wait(.6);
        }
        s->controller(0, 64, 0); wait(.3);
        for (int i = 0; i < 32; ++i) {                       // agility: fast repeated runs, no pedal
            const int scale[8] = {72, 74, 76, 79, 81, 79, 76, 74}, n = scale[i % 8] + (i / 16) * 5;
            s->noteOn(0, n, 70 + (i % 4 == 0) * 30); wait(.09); s->noteOff(0, n); wait(.01);
        }
        for (int n : {36, 48, 60, 64, 67, 72, 76}) s->noteOn(0, n, 112);
        wait(2.5);
        for (int n : {36, 48, 60, 64, 67, 72, 76}) s->noteOff(0, n);
        wait(4.5);
        FILE* f = std::fopen((dir + (program == 2 ? "/cp.f32" : program ? "/bright.f32" : "/demo.f32")).c_str(), "wb");
        std::fwrite(out.data(), 4, out.size(), f);
        std::fclose(f);
        float peak = 0;
        for (float v : out) peak = std::max(peak, std::fabs(v));
        std::printf("demo peak %.3f\n", peak);
    }

    // band demo: piano, finger bass, strings and drums together
    {
        s->prepare(SR); s->reset(); s->tone = {};
        s->programChange(1, 33); s->programChange(2, 48);
        std::vector<float> out;
        auto wait = [&](double sec) {
            const int n = (int)(sec * SR);
            std::vector<float> a(n), b(n);
            s->render(a.data(), b.data(), n);
            for (int i = 0; i < n; ++i) { out.push_back(a[i]); out.push_back(b[i]); }
        };
        const int chords[4][4] = {{60, 64, 67, 71}, {57, 60, 64, 67}, {53, 57, 60, 64}, {55, 59, 62, 65}};
        for (int bar = 0; bar < 8; ++bar) {
            const int* c = chords[bar % 4];
            for (int i = 0; i < 4; ++i) s->noteOn(2, c[i], 60);
            for (int step = 0; step < 8; ++step) {
                if (step % 2 == 0) { s->noteOn(1, c[0] - 24, 90); s->noteOn(9, step % 4 ? 38 : 36, 90); }
                s->noteOn(9, 42, 55);
                const int key = c[(step * 3) % 4] + 12;
                s->noteOn(0, key, 80 + (step % 4 == 0) * 20);
                if (step == 0) for (int i = 0; i < 4; ++i) s->noteOn(0, c[i], 72);
                wait(.25);
                s->noteOff(0, key); s->noteOff(1, c[0] - 24);
            }
            for (int i = 0; i < 4; ++i) { s->noteOff(2, c[i]); s->noteOff(0, c[i]); }
        }
        wait(3);
        FILE* f = std::fopen((dir + "/band.f32").c_str(), "wb");
        std::fwrite(out.data(), 4, out.size(), f);
        std::fclose(f);
    }

    s->prepare(SR); s->reset(); s->tone = {};
    s->controller(0, 64, 127);
    for (int i = 0; i < 40; ++i) s->noteOn(0, 36 + i, 100);
    const auto t0 = std::chrono::steady_clock::now();
    s->render(l.data(), r.data(), SR * 5);
    std::printf("40 piano voices + resonance: %.1fx realtime\n",
                5 / std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count());
}
