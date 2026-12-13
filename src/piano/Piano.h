// Dedicated grand piano (GM program 1): measured partials, hammer noise, dampers, sympathetic resonance.
#pragma once
#include "PianoData.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace fmvst {
struct PianoTone {                       // all 0..1
    float brightness = .5f, warmth = .6f, resonance = .5f, space = .5f;
};

class PianoVoice {
public:
    static constexpr int kOsc = pianodata::kPartials * 3;
    bool active = false, held = false, sustained = false;
    int channel = 0, note = 0;
    uint64_t age = 0;

    void prepare(double rate) { sr = rate; active = false; }

    void start(int ch, int n, int velocity, const PianoTone& tone, uint64_t stamp) {
        using namespace pianodata;
        channel = ch; note = n; age = stamp; active = held = true; sustained = false;
        damping = false; t = 0; count = 0; rng = (uint32_t)stamp * 2654435761u | 1u;

        int k0 = 0;
        while (k0 < kKeys - 2 && n >= kMidi[k0 + 1]) ++k0;
        const float kx = std::clamp((n - kMidi[k0]) / float(kMidi[k0 + 1] - kMidi[k0]), 0.f, 1.f);
        int v0 = 0;
        while (v0 < kLayers - 2 && velocity >= kVelocity[v0 + 1]) ++v0;
        const float vx = std::clamp((velocity - kVelocity[v0]) / (kVelocity[v0 + 1] - kVelocity[v0]), 0.f, 1.f);
        const float soft = velocity < kVelocity[0] ? std::pow(velocity / kVelocity[0], 1.4f) : 1.f;

        const Note* src[4] = {&kNotes[k0][v0], &kNotes[k0 + 1][v0], &kNotes[k0][v0 + 1], &kNotes[k0 + 1][v0 + 1]};
        const float w[4] = {(1 - kx) * (1 - vx), kx * (1 - vx), (1 - kx) * vx, kx * vx};
        float cents = 0, logB = 0;
        for (int i = 0; i < 4; ++i) { cents += w[i] * src[i]->cents; logB += w[i] * std::log(src[i]->inharmonicity); }
        const double B = std::exp(logB);
        const double f0 = 440.0 * std::pow(2.0, (n - 69) / 12.0 + std::clamp(cents * .6f, -25.f, 25.f) / 1200.0);

        for (int h = 1; h <= kPartials; ++h) {
            const double f = h * f0 * std::sqrt(1 + B * h * h);
            if (f > std::min(16000.0, sr * .45)) break;
            float la1 = 0, la2 = 0, lt1 = 0, lt2 = 0, beat = 0, bal = 0, sum = 0;
            for (int i = 0; i < 4; ++i) {
                const Partial& p = src[i]->partial[h - 1];
                if (p.a1 <= 0) continue;
                sum += w[i];
                la1 += w[i] * std::log(p.a1); la2 += w[i] * std::log(p.a2);
                lt1 += w[i] * std::log(p.t1); lt2 += w[i] * std::log(p.t2);
                beat += w[i] * p.beat; bal += w[i] * p.balance;
            }
            if (sum < .05f) continue;
            // neighbours that lack this partial pull its level down instead of muting it
            const float presence = std::min(1.f, sum) * gainFor((float)f, tone) * soft;
            const float a1 = std::exp(la1 / sum) * presence, a2 = std::exp(la2 / sum) * presence;
            const float t1 = std::exp(lt1 / sum);
            // calibrated against the recordings: weak high partials must not ring forever
            const float t2 = std::min(.75f * std::exp(lt2 / sum), 25.f / (1 + (float)f / 800));
            beat = std::min(beat / sum, h == 1 ? 1.2f : 2.5f);
            bal = std::clamp(bal / sum, -.7f, .7f);
            if (a1 + a2 < 2e-5f) continue;
            // prompt and after-sound stay in phase so the fitted decay is reproduced exactly;
            // a small detuned third string adds the beating and stereo shimmer
            add((float)f, a1, t1, bal, 0.f);
            add((float)f, a2, t2, bal, 0.f);
            add((float)(f + beat), .3f * a2 + .08f * a1, t2, -bal - (h & 1 ? .25f : -.25f), 1.5707963f);
        }
        for (int i = count; i < kOsc; ++i) re[i] = im[i] = cr[i] = ci[i] = gl[i] = gr[i] = 0;
        used = (count + 7) & ~7;

        // hammer and key noise, one bandpass per measured band
        for (int b = 0; b < kNoiseBands; ++b) {
            float level = 0;
            for (int i = 0; i < 4; ++i) level += w[i] * src[i]->noise[b];
            const double lo = kNoiseHz[b], hi = std::min<double>(kNoiseHz[b + 1], sr * .45);
            const double fc = std::sqrt(lo * hi), q = fc / (hi - lo);
            const double om = 6.283185307179586 * fc / sr, alpha = std::sin(om) / (2 * q), a0 = 1 + alpha;
            Band& z = band[b];
            z.b0 = float(alpha / a0); z.a1 = float(-2 * std::cos(om) / a0); z.a2 = float((1 - alpha) / a0);
            z.x1 = z.x2 = z.y1 = z.y2 = 0;
            const double expected = std::sqrt(2 * (hi - lo) / sr / 3.0);
            const double tau = b < 3 ? .030 : b < 5 ? .014 : .007;
            const double window = std::sqrt(tau / .06 * (1 - std::exp(-.06 / tau)));   // levels are 30 ms RMS
            z.env = float((b < 4 ? .9f : .6f) * level * soft / (std::max(.02, expected) * window) * gainFor((float)fc, tone));
            z.decay = float(std::exp(-1.0 / (tau * sr)));
        }
        attack = 0;
        attackStep = float(1.0 / ((.004 - .0032 * velocity / 127.0) * sr));
    }

    void release() { held = false; }

    // Fast fade used when the same key is struck again.
    void retrigger() { held = sustained = false; damp(.25); }

    void render(float& left, float& right) {
        if (!held && !sustained && !damping && note < 90) damp(damperSeconds());   // top strings have no damper
        float l = 0, r = 0;
        for (int i = 0; i < used; ++i) {
            const float x = re[i] * cr[i] - im[i] * ci[i], y = re[i] * ci[i] + im[i] * cr[i];
            re[i] = x; im[i] = y;
            l += y * gl[i]; r += y * gr[i];
        }
        if (t < .12 * sr) {
            const float n = random();
            float s = 0;
            for (auto& z : band) {
                const float y = z.b0 * (n - z.x2) - z.a1 * z.y1 - z.a2 * z.y2;
                z.x2 = z.x1; z.x1 = n; z.y2 = z.y1; z.y1 = y;
                s += y * z.env; z.env *= z.decay;
            }
            l += s; r += s;
        }
        attack = std::min(1.f, attack + attackStep);
        left = l * attack; right = r * attack;
        if ((++t & 2047) == 0) {
            float energy = 0;
            for (int i = 0; i < used; ++i) energy += (re[i] * re[i] + im[i] * im[i]) * gl[i] * gl[i];
            if (energy < 2e-10f) active = false;
        }
    }

private:
    struct Band { float b0, a1, a2, x1, x2, y1, y2, env, decay; };
    std::array<float, kOsc> re {}, im {}, cr {}, ci {}, gl {}, gr {};
    std::array<Band, pianodata::kNoiseBands> band {};
    double sr = 48000;
    long t = 0;
    int count = 0, used = 0;
    uint32_t rng = 1;
    float attack = 0, attackStep = 1;
    bool damping = false;

    float random() { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return (float)(rng / 2147483648.0 - 1.0); }

    void add(float hz, float amp, float tau, float bal, float phase) {
        const int i = count++;
        const double om = 6.283185307179586 * hz / sr, r = std::exp(-1.0 / (tau * sr));
        cr[i] = float(r * std::cos(om)); ci[i] = float(r * std::sin(om));
        re[i] = amp * std::cos(phase); im[i] = amp * std::sin(phase);
        gl[i] = 1 - bal; gr[i] = 1 + bal;
    }

    double damperSeconds() const { return std::clamp(.55 - (note - 21) * .0062, .13, .55); }   // T60

    void damp(double t60) {
        damping = true;
        for (int i = 0; i < used; ++i) {
            const double speed = 1 + (i / 3) * .06;      // upper partials stop first
            const float g = float(std::exp(-6.9 * speed / (t60 * sr)));
            cr[i] *= g; ci[i] *= g;
        }
    }

    // Voicing: warm low mids, clear "bell" region, gentle top.
    static float gainFor(float hz, const PianoTone& tone) {
        auto bump = [hz](float centre, float octaves) { const float x = std::log2(hz / centre) / octaves; return std::exp(-x * x); };
        float db = (tone.warmth - .5f) * 8 * bump(250, 1.3f)
                 + (1.5f + (tone.brightness - .5f) * 8) * bump(2800, 1.1f)
                 + (tone.brightness - .5f) * 10 * std::clamp(std::log2(hz / 2000) / 3, 0.f, 1.f)
                 - (tone.warmth - .5f) * 6 * std::clamp(std::log2(hz / 5000) / 1.5f, 0.f, 1.f);
        return std::pow(10.f, db / 20);
    }
};

// Strings that are free to vibrate (pedal down, key held, or top octave) ring along.
class Sympathetic {
public:
    static constexpr int kStrings = 64, kLowest = 36;

    void prepare(double rate) {
        sr = rate;
        for (int i = 0; i < kStrings; ++i) {
            const double f = 440.0 * std::pow(2.0, (kLowest + i - 69) / 12.0);
            om[i] = 6.283185307179586 * f / sr;
            re[i] = im[i] = 0; open[i] = false; set(i, false);
        }
    }

    // damperUp(note) tells whether that string is free.
    template <class F> void update(F damperUp) {
        for (int i = 0; i < kStrings; ++i) {
            const int n = kLowest + i;
            const bool up = n >= 90 || damperUp(n);
            if (up != open[i]) set(i, up);
        }
    }

    void process(float in, float amount, float& left, float& right) {
        float l = 0, r = 0;
        for (int i = 0; i < kStrings; ++i) {
            const float x = re[i] * cr[i] - im[i] * ci[i] + in * drive[i], y = re[i] * ci[i] + im[i] * cr[i];
            re[i] = x; im[i] = y;
            (i & 1 ? l : r) += y;
        }
        left += (l + .35f * r) * amount; right += (r + .35f * l) * amount;
    }

private:
    void set(int i, bool up) {
        const double t60 = up ? 5.0 - 3.5 * i / kStrings : .09;
        const double rad = std::exp(-6.9 / (t60 * sr));
        open[i] = up;
        cr[i] = float(rad * std::cos(om[i])); ci[i] = float(rad * std::sin(om[i]));
        drive[i] = up ? float((1 - rad) * .22) : 0.f;
    }

    std::array<float, kStrings> re {}, im {}, cr {}, ci {}, drive {};
    std::array<double, kStrings> om {};
    std::array<bool, kStrings> open {};
    double sr = 48000;
};
} // namespace fmvst
