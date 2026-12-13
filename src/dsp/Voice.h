// One note: up to four layers, each with its own oscillator type and envelope.
#pragma once
#include "../bank/Patch.h"
#include "Simd.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace fmvst {
constexpr double kTau = 6.283185307179586;

// sin(2*pi*x) by parabola with one refinement, error about 0.1 %
inline double fastSin(double turns) {
    const double x = turns - std::floor(turns + .5);
    const double y = 8 * x - 16 * x * std::fabs(x);
    return y * (.775 + .225 * std::fabs(y));
}

struct Rng {
    uint32_t x = 0x9E3779B9u;
    void seed(uint32_t s) { x = s * 2654435761u | 1u; }
    float next() { x ^= x << 13; x ^= x >> 17; x ^= x << 5; return (float)(x / 2147483648.0 - 1.0); }
};

struct LayerState {
    double ph[8] {}, env = 0, loop = 0, low = 0, band = 0, delay = 0, fb = 0;
    bool attacking = true, done = false;
    int wr = 0;
    std::vector<float> line;    // string delay line, allocated in prepare()
};

class Voice {
public:
    bool active = false, held = false, sustained = false, dying = false;
    float level = 0;
    int channel = 0, note = 0;
    uint64_t age = 0;
    const Patch* patch = nullptr;

    void prepare(double rate) {
        sr = rate; active = false;
        for (auto& l : st) l.line.assign((size_t)(rate / 6.0) + 8, 0.f);
    }

    void start(int ch, int n, int velocity, const Patch& p, uint64_t stamp) {
        dying = false; fade = 1; level = 1;
        channel = ch; note = n; age = stamp; patch = &p;
        active = held = true; sustained = false; t = 0; lp1 = lp2 = 0;
        vel = velocity / 127.0;
        freq = 440.0 * std::pow(2.0, (n - 69) / 12.0);
        rng.seed((uint32_t)stamp);
        for (int i = 0; i < 4; ++i) {
            auto& s = st[i];
            std::fill(std::begin(s.ph), std::end(s.ph), 0.0);
            s.env = s.loop = s.low = s.band = 0; s.attacking = true;
            s.done = p.layers[i].type == Type::Off;
            if (p.layers[i].type == Type::String) pluck(p.layers[i], s);
        }
    }

    void release() { held = false; }
    void kill() { if (!dying) { dying = true; fadeStep = float(1.0 / (.006 * sr)); } }

    // Writes up to kChunk samples (mono) into out.
    void render(float* out, int n, double bend, double modWheel) {
        const bool down = held || sustained;
        const double vib = 1 + (patch->vibrato + modWheel * .012) * fastSin(5.3 * t) * std::min(1.0, t * 3.0);
        const double cut = std::min(patch->cutoff * (.45 + .55 * vel), sr * .45);
        const double g = 1 - std::exp(-kTau * cut / sr);
        const double amp = vel * std::sqrt(vel) * .35;
        std::fill(out, out + n, 0.f);
        bool alive = false;
        for (int i = 0; i < 4; ++i) {
            const Layer& l = patch->layers[i];
            auto& s = st[i];
            if (s.done) continue;
            alive = true;
            const double f = freq * l.ratio * bend * vib;
            const Rates rates { std::exp(-6.9 / (patch->layers[0].r * sr)),   // all layers end together
                                 1.0 / (l.a * sr), 1 - std::exp(-4.0 / (l.d * sr)),
                                std::exp(-t / std::max(.001f, l.p3)), std::exp(-t * 4) };
            for (int k = 0; k < n && !s.done; ++k) {
                envelope(l, s, down, rates);
                out[k] += (float)(oscillator(l, s, f, rates) * s.env * l.level);
            }
        }
        float peak = 0;
        for (int k = 0; k < n; ++k) {
            lp1 += g * (out[k] - lp1); lp2 += g * (lp1 - lp2);
            if (dying) fade = std::max(0.f, fade - fadeStep);
            out[k] = (float)(lp2 * amp) * fade;
            peak = std::max(peak, std::fabs(out[k]));
        }
        level = std::max(peak, level * .9f);
        t += n / sr;
        if (!alive || t > 90 || (dying && fade <= 0)) active = false;
    }

private:
    struct Rates { double release, attack, decay, indexDecay, filterDecay; };
    double sr = 48000, t = 0, freq = 440, vel = 1, lp1 = 0, lp2 = 0;
    float fade = 1, fadeStep = 0;
    LayerState st[4];
    Rng rng;

    void envelope(const Layer& l, LayerState& s, bool down, const Rates& rates) {
        if (!down) s.env *= rates.release;
        else if (s.attacking) { s.env += rates.attack; if (s.env >= 1) { s.env = 1; s.attacking = false; } }
        else s.env += (l.s - s.env) * rates.decay;
        if (s.env < 1e-4 && (!down || (!s.attacking && l.s == 0))) s.done = true;
    }

    void pluck(const Layer& l, LayerState& s) {
        const double f = freq * l.ratio, damp = l.p2;
        const int size = (int)s.line.size();
        s.delay = std::clamp(sr / f - damp / (1 - damp), 2.0, size - 2.0);   // loop filter adds delay
        s.fb = std::pow(.001, 1.0 / (f * l.p1 * std::pow(261.6 / f, .4)));
        std::fill(s.line.begin(), s.line.end(), 0.f);
        const int len = std::min((int)std::ceil(s.delay) + 2, size - 1);
        const int pick = std::max(1, (int)(len * l.p3));
        float prev = 0;
        const float bright = (float)(.25 + .7 * vel);
        for (int i = 0; i < len; ++i) { prev += bright * (rng.next() - prev); s.line[i] = prev; }
        for (int i = len - 1; i >= pick; --i) s.line[i] -= s.line[i - pick];   // pick position comb
        double mean = 0;
        for (int i = 0; i < len; ++i) mean += s.line[i];
        for (int i = 0; i < len; ++i) s.line[i] -= (float)(mean / len);
        s.wr = len;
    }

    static double advance(double& phase, double inc) { phase += inc; phase -= std::floor(phase); return phase; }
    double sine(double& phase, double f) const { return fastSin(advance(phase, f / sr)); }

    static double blep(double p, double dt) {
        if (p < dt) { p /= dt; return p + p - p * p - 1; }
        if (p > 1 - dt) { p = (p - 1) / dt; return p * p + p + p + 1; }
        return 0;
    }

    double saw(double& phase, double f, bool square) const {
        const double dt = std::min(f / sr, .45), p = advance(phase, dt);
        if (!square) return 2 * p - 1 - blep(p, dt);
        return (p < .5 ? 1 : -1) + blep(p, dt) - blep(std::fmod(p + .5, 1.0), dt);
    }

    double oscillator(const Layer& l, LayerState& s, double f, const Rates& rates) {
        const double nyq = sr * .45;
        switch (l.type) {
        case Type::FM: {
            const double decay = rates.indexDecay;
            double index = l.p2 * (.35 + .65 * vel) * (l.s > 0 ? .6 + .4 * decay : decay);
            // limit index for high notes (Carson's rule) to reduce aliasing
            index = std::min(index, std::max(0.0, (nyq - f) / std::max(1.0, f * l.p1) - 1));
            const double m = sine(s.ph[1], f * l.p1);
            return fastSin(advance(s.ph[0], f / sr) + index * m / kTau); }
        case Type::Additive: {
            static const double bars[8] = {1, .8, .6, .45, 0, .3, 0, .25};
            double sum = 0, norm = 0;
            for (int h = 1; h <= 8; ++h) {
                if (f * h > nyq) break;
                const double a = l.p3 > 0 ? bars[h - 1] * std::pow((double)h, -l.p1)
                                          : std::pow((double)h, -l.p1) * ((h & 1) ? 1.0 : l.p2);
                sum += a * sine(s.ph[h - 1], f * h); norm += a;
            }
            return sum / std::max(1.0, norm * .6); }
        case Type::VA: {
            const bool sq = l.p1 > .5f;
            double v = (saw(s.ph[0], f, sq) + saw(s.ph[1], f * (1 + l.p2), sq) + saw(s.ph[2], f * (1 - l.p2), sq)) / 3.0;
            if (l.p3 > 0) {   // decaying filter envelope
                const double c = std::min(f * 2 + patch->cutoff * .25 + patch->cutoff * l.p3 * rates.filterDecay, nyq);
                s.low += std::min(1.0, kTau * c / (sr + kTau * c * .5)) * (v - s.low); v = s.low;
            }
            return v; }
        case Type::String: {
            const int size = (int)s.line.size();
            const double d = std::clamp(s.delay * freq * l.ratio / f, 2.0, size - 2.0);   // bend and vibrato
            double rp = s.wr - d; if (rp < 0) rp += size;
            const int i0 = (int)rp; const double frac = rp - i0;
            const double y = s.line[i0 % size] * (1 - frac) + s.line[(i0 + 1) % size] * frac;
            s.loop = (1 - l.p2) * y + l.p2 * s.loop;
            s.line[s.wr] = (float)(s.loop * s.fb); s.wr = (s.wr + 1) % size;
            return y * 1.4; }
        case Type::Modal: {
            static const double ratio[4][5] = {{1, 4, 10, 17, 24}, {1, 3.93, 9.2, 16, 22},
                                               {1, 2, 3, 4.16, 5.43}, {1, 1.59, 2.14, 2.3, 2.65}};
            static const double amp[4][5] = {{1, .25, .08, .03, .01}, {1, .35, .1, .03, .01},
                                             {1, .7, .55, .45, .3}, {1, .45, .3, .2, .15}};
            const int m = (int)l.p1;
            double sum = 0;
            for (int k = 0; k < 5; ++k) {
                if (f * ratio[m][k] > nyq) continue;
                const double hard = k == 0 ? 1.0 : .4 + l.p2 * vel;
                sum += amp[m][k] * hard * sine(s.ph[k], f * ratio[m][k]) * (k == 0 ? 1.0 : 1.0 / (1 + t * k * (m == 2 ? .25 : 2.0) * (1 + t * k)));
            }
            return sum * .7; }
        case Type::Noise: {   // state variable bandpass
            const double c = 2 * fastSin(std::min(f, sr / 6.5) / sr / 2), damp = 1.0 / std::max(.7f, l.p1);   // damping above 1.43 is unstable here
            s.low += c * s.band;
            const double high = rng.next() - s.low - damp * s.band;
            s.band += c * high;
            return s.band * std::sqrt(damp); }
        case Type::Off: break;
        }
        return 0;
    }
};
} // namespace fmvst
