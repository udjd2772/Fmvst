// Shared send effects: stereo chorus and a feedback-delay-network room reverb.
#pragma once
#include <algorithm>
#include <cmath>
#include <vector>

namespace fmvst {
class Chorus {
public:
    void prepare(double rate) { sr = rate; buf.assign((size_t)(rate * .05) + 4, 0.f); wr = 0; phase = 0; }
    void process(float in, float& l, float& r) {
        buf[wr] = in;
        phase += .8 / sr; if (phase >= 1) phase -= 1;
        l += tap(.012 + .004 * std::sin(6.283185307 * phase));
        r += tap(.015 + .004 * std::cos(6.283185307 * phase));
        wr = (wr + 1) % (int)buf.size();
    }
private:
    float tap(double sec) const {
        const int n = (int)buf.size();
        double p = wr - sec * sr; if (p < 0) p += n;
        const int i = (int)p; const float f = (float)(p - i);
        return buf[i % n] * (1 - f) + buf[(i + 1) % n] * f;
    }
    std::vector<float> buf;
    double sr = 48000, phase = 0;
    int wr = 0;
};

// Early reflections plus an 8-line feedback delay network with a damped tail.
class Reverb {
public:
    void prepare(double rate, double t60 = 2.4, double dampHz = 4500) {
        static const double ms[8] = {31.3, 37.1, 41.9, 47.3, 53.7, 59.9, 67.1, 73.3};
        for (int i = 0; i < 8; ++i) {
            line[i].set((int)(ms[i] * .001 * rate));
            gain[i] = (float)std::pow(10.0, -3.0 * ms[i] * .001 / t60);
        }
        damp = (float)(1 - std::exp(-6.283185307 * dampHz / rate));
        input.set((int)(.05 * rate));
        static const double early[2][4] = {{7.1, 13.7, 19.9, 29.3}, {9.3, 15.1, 23.3, 31.9}};
        for (int c = 0; c < 2; ++c) for (int k = 0; k < 4; ++k) tap[c][k] = (int)(early[c][k] * .001 * rate);
    }
    void process(float in, float& l, float& r) {
        input.put(in);
        float er[2] = {0, 0};
        for (int c = 0; c < 2; ++c)
            for (int k = 0; k < 4; ++k) er[c] += input.ago(tap[c][k]) * (.34f - .06f * k);
        const float pre = input.ago((int)input.buf.size() - 1) * .22f;

        float v[8];
        for (int i = 0; i < 8; ++i) {
            line[i].store += damp * (line[i].buf[line[i].pos] - line[i].store);
            v[i] = line[i].store * gain[i];
        }
        l += er[0] * .5f + .55f * (v[0] - v[2] + v[4] - v[6]);
        r += er[1] * .5f + .55f * (v[1] - v[3] + v[5] - v[7]);
        for (int step = 1; step < 8; step <<= 1)            // Hadamard feedback mix
            for (int i = 0; i < 8; ++i)
                if (!(i & step)) { const float a = v[i], b = v[i + step]; v[i] = a + b; v[i + step] = a - b; }
        for (int i = 0; i < 8; ++i) line[i].put(v[i] * .35355339f + pre * ((i & 2) ? -1.f : 1.f));
    }
private:
    struct Delay {
        std::vector<float> buf; int pos = 0; float store = 0;
        void set(int n) { buf.assign((size_t)std::max(1, n), 0.f); pos = 0; store = 0; }
        void put(float x) { buf[pos] = x; pos = (pos + 1) % (int)buf.size(); }
        float ago(int n) const { const int size = (int)buf.size(); return buf[(pos - n - 1 + 2 * size) % size]; }
    };
    Delay line[8], input;
    float gain[8] {}, damp = .5f;
    int tap[2][4] {};
};
} // namespace fmvst
