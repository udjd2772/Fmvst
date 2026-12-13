// Shared send effects: stereo chorus and a small Schroeder/Freeverb-style reverb.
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

class Reverb {
public:
    void prepare(double rate) {
        static const int combs[8] = {1116, 1188, 1277, 1356, 1422, 1491, 1557, 1617}, alls[4] = {556, 441, 341, 225};
        for (int c = 0; c < 2; ++c) {
            for (int i = 0; i < 8; ++i) comb[c][i].set((int)((combs[i] + c * 23) * rate / 44100));
            for (int i = 0; i < 4; ++i) all[c][i].set((int)((alls[i] + c * 23) * rate / 44100));
        }
    }
    void process(float in, float& l, float& r) {
        float* out[2] = {&l, &r};
        for (int c = 0; c < 2; ++c) {
            float sum = 0;
            for (auto& d : comb[c]) {
                const float y = d.buf[d.pos];
                d.store = y * .75f + d.store * .25f;
                d.put(in * .015f + d.store * .84f);
                sum += y;
            }
            for (auto& d : all[c]) {
                const float y = d.buf[d.pos];
                d.put(sum + y * .5f);
                sum = y - sum;
            }
            *out[c] += sum;
        }
    }
private:
    struct Delay {
        std::vector<float> buf; int pos = 0; float store = 0;
        void set(int n) { buf.assign((size_t)std::max(1, n), 0.f); pos = 0; store = 0; }
        void put(float x) { buf[pos] = x; pos = (pos + 1) % (int)buf.size(); }
    };
    Delay comb[2][8], all[2][4];
};
} // namespace fmvst
