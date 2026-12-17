// Shared send effects: stereo chorus and a feedback-delay-network room reverb.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace fmvst {
class Chorus {
public:
    void prepare(double rate) { sr = rate; buf.assign((size_t)(rate * .08) + 4, 0.f); wr = 0; phase = 0; fed = 0; }
    // rate in Hz, depth and delay in seconds, feedback 0..0.8
    void set(double hz, double depthSec, double delaySec, double feed) {
        lfo = std::clamp(hz, .05, 10.0); depth = std::clamp(depthSec, 0.0, .01);
        base = std::clamp(delaySec, .001, .06); feedback = (float)std::clamp(feed, 0.0, .8);
    }
    void process(float in, float& l, float& r) {
        buf[wr] = in + fed * feedback;
        phase += lfo / sr; if (phase >= 1) phase -= 1;
        const float a = tap(base + depth * std::sin(6.283185307 * phase));
        const float b = tap(base + .003 + depth * std::cos(6.283185307 * phase));
        l += a; r += b;
        fed = (a + b) * .5f;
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
    double sr = 48000, phase = 0, lfo = .8, depth = .004, base = .012;
    float feedback = 0, fed = 0;
    int wr = 0;
};

// Stereo echo: the two sides have their own times, the repeats get duller.
class Echo {
public:
    void prepare(double rate) { sr = rate; for (auto& b : buf) b.assign((size_t)(rate * 1.6) + 4, 0.f); wr = 0; lp[0] = lp[1] = 0; }
    void set(double left, double right, double feed) {
        timeL = std::clamp(left, .005, 1.5); timeR = std::clamp(right, .005, 1.5); feedback = (float)std::clamp(feed, 0.0, .85);
    }
    void process(float in, float& l, float& r) {
        const int n = (int)buf[0].size();
        const float a = read(0, timeL), b = read(1, timeR);
        lp[0] += .45f * (a - lp[0]); lp[1] += .45f * (b - lp[1]);
        buf[0][wr] = in + lp[1] * feedback;           // cross feedback: the repeats bounce from side to side
        buf[1][wr] = in + lp[0] * feedback;
        l += a; r += b;
        wr = (wr + 1) % n;
    }
private:
    float read(int c, double sec) const {
        const int n = (int)buf[0].size();
        double p = wr - sec * sr; while (p < 0) p += n;
        const int i = (int)p; const float f = (float)(p - i);
        return buf[(size_t)c][(size_t)i % n] * (1 - f) + buf[(size_t)c][(size_t)(i + 1) % n] * f;
    }
    std::vector<float> buf[2];
    double sr = 48000, timeL = .25, timeR = .375;
    float feedback = .35f, lp[2] = {0, 0};
    int wr = 0;
};

// Early reflections plus an 8-line feedback delay network with a damped tail.
class Reverb {
public:
    void prepare(double rate, double t60 = 2.4, double dampHz = 4500) {
        sr = rate;
        static const double ms[8] = {31.3, 37.1, 41.9, 47.3, 53.7, 59.9, 67.1, 73.3};
        for (int i = 0; i < 8; ++i) {
            line[i].set((int)(ms[i] * .001 * rate));
            gain[i] = (float)std::pow(10.0, -3.0 * ms[i] * .001 / t60);
        }
        damp = (float)(1 - std::exp(-6.283185307 * dampHz / rate));
        lineMs = {31.3, 37.1, 41.9, 47.3, 53.7, 59.9, 67.1, 73.3};
        input.set((int)(.05 * rate));
        static const double early[2][4] = {{7.1, 13.7, 19.9, 29.3}, {9.3, 15.1, 23.3, 31.9}};
        for (int c = 0; c < 2; ++c) for (int k = 0; k < 4; ++k) tap[c][k] = (int)(early[c][k] * .001 * rate);
    }
    // Change decay time and brightness while running; the delay lines keep their contents.
    void tune(double t60, double dampHz) {
        for (int i = 0; i < 8; ++i) gain[i] = (float)std::pow(10.0, -3.0 * lineMs[(size_t)i] * .001 / std::clamp(t60, .2, 12.0));
        damp = (float)(1 - std::exp(-6.283185307 * std::clamp(dampHz, 800.0, 16000.0) / sr));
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
    double sr = 48000;
    std::array<double, 8> lineMs {};
    int tap[2][4] {};
};

// Output stage: two shelving equalisers, a saturator and a compressor. With everything at zero it does nothing at all.
class MasterFx {
public:
    void prepare(double rate) { sr = rate; env = 0; for (auto& b : bq) b.z1 = b.z2 = 0; lowDb = highDb = 1e9f; set(0, 0, 0, 0); }
    // shelves in dB (-12..12), drive and compressor amount 0..1
    void set(float low, float high, float driveAmount, float compAmount) {
        low = std::clamp(low, -12.f, 12.f); high = std::clamp(high, -12.f, 12.f);
        if (low != lowDb) { lowDb = low; shelf(bq[0], bq[1], 180.0, low, false); }
        if (high != highDb) { highDb = high; shelf(bq[2], bq[3], 4500.0, high, true); }
        drive = std::clamp(driveAmount, 0.f, 1.f); comp = std::clamp(compAmount, 0.f, 1.f);
        const double thr = 1.0 - .75 * comp;                       // threshold falls as the amount rises
        threshold = (float)thr; makeup = (float)std::pow(1.0 / (thr + (1 - thr) / 4.0), .6);
        attack = (float)std::exp(-1.0 / (.008 * sr)); releaseC = (float)std::exp(-1.0 / (.14 * sr));
    }
    bool active() const { return lowDb != 0 || highDb != 0 || drive > 0 || comp > 0; }
    void process(float& l, float& r) {
        if (lowDb != 0) { l = bq[0].run(l); r = bq[1].run(r); }
        if (highDb != 0) { l = bq[2].run(l); r = bq[3].run(r); }
        if (drive > 0) {
            const float k = 1.f + 6.f * drive, g = (1.f + .5f * drive) / k;
            l = std::tanh(l * k) * g; r = std::tanh(r * k) * g;
        }
        if (comp > 0) {
            const float level = std::max(std::fabs(l), std::fabs(r));
            env = level > env ? attack * env + (1 - attack) * level : releaseC * env + (1 - releaseC) * level;
            float gain = 1.f;
            if (env > threshold) gain = (threshold + (env - threshold) * .25f) / env;
            gain *= makeup;
            l *= gain; r *= gain;
        }
    }
private:
    struct Biquad {
        float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
        float run(float x) { const float y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
    };
    void shelf(Biquad& a, Biquad& b, double hz, double db, bool high) {
        const double A = std::pow(10.0, db / 40.0), w = 6.283185307179586 * hz / sr, cw = std::cos(w), sw = std::sin(w);
        const double alpha = sw / 2 * std::sqrt(2.0), t = 2 * std::sqrt(A) * alpha;
        double b0, b1, b2, a0, a1, a2;
        if (!high) {
            b0 = A * ((A + 1) - (A - 1) * cw + t); b1 = 2 * A * ((A - 1) - (A + 1) * cw); b2 = A * ((A + 1) - (A - 1) * cw - t);
            a0 = (A + 1) + (A - 1) * cw + t; a1 = -2 * ((A - 1) + (A + 1) * cw); a2 = (A + 1) + (A - 1) * cw - t;
        } else {
            b0 = A * ((A + 1) + (A - 1) * cw + t); b1 = -2 * A * ((A - 1) + (A + 1) * cw); b2 = A * ((A + 1) + (A - 1) * cw - t);
            a0 = (A + 1) - (A - 1) * cw + t; a1 = 2 * ((A - 1) - (A + 1) * cw); a2 = (A + 1) - (A - 1) * cw - t;
        }
        for (Biquad* q : {&a, &b}) { q->b0 = float(b0 / a0); q->b1 = float(b1 / a0); q->b2 = float(b2 / a0); q->a1 = float(a1 / a0); q->a2 = float(a2 / a0); }
    }
    Biquad bq[4];
    double sr = 48000;
    float lowDb = 0, highDb = 0, drive = 0, comp = 0, threshold = 1, makeup = 1, env = 0, attack = .99f, releaseC = .999f;
};

// Short bursts of filtered noise: the thump of the sustain pedal, the swish of the dampers falling back on the strings.
class Pulse {
public:
    void prepare(double rate) { sr = rate; env = 0; lowL = lowR = 0; }
    void fire(float level, double lowpassHz, double decaySeconds) {
        env = std::min(.3f, env + level);
        coef = (float)(1 - std::exp(-6.283185307 * lowpassHz / sr));
        fall = (float)std::exp(-1.0 / (decaySeconds * sr));
    }
    bool active() const { return env > 1e-5f; }
    void process(float& l, float& r) {
        if (!active()) return;
        seed = seed * 1664525u + 1013904223u; const float a = (seed >> 8) * (2.f / 16777216.f) - 1.f;
        seed = seed * 1664525u + 1013904223u; const float b = (seed >> 8) * (2.f / 16777216.f) - 1.f;
        lowL += coef * (a - lowL); lowR += coef * (b - lowR);
        l += lowL * env; r += lowR * env;
        env *= fall;
    }
private:
    double sr = 48000;
    float env = 0, coef = .1f, fall = .999f, lowL = 0, lowR = 0;
    uint32_t seed = 12345u;
};
} // namespace fmvst
