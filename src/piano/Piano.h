// Dedicated grand piano (GM program 1 "concert": dark and resonant, program 2 "bright"): measured partials on three strings per key,
// hammer noise, soundboard body, dampers and sympathetic resonance. Block based.
#pragma once
#include "PianoData.h"
#include "PianoVcslData.h"
#include "Cp80Data.h"
#include "../dsp/Simd.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace fmvst {
struct PianoTone {                       // all 0..1
    float brightness = .5f, warmth = .65f, resonance = .5f, space = .45f;
};

class PianoVoice {
public:
    static constexpr int kOsc = pianodata::kPartials * 3, kBody = 8;
    bool active = false, held = false, sustained = false, dying = false;
    int channel = 0, note = 0;
    uint64_t age = 0;
    float level = 0;                     // recent peak, used for voice stealing

    void prepare(double rate) { sr = rate; active = false; }
    int oscillators() const { return used; }

    void start(int ch, int n, int velocity, const PianoTone& tone, uint64_t stamp, int voicingIndex) {   // 0 concert, 1 bright, 2 CP80
        voicing = voicingIndex;
        concert = voicing == 0;
        if (voicing == 2) { startCp80(ch, n, velocity, tone, stamp); return; }
        using namespace pianodata;
        channel = ch; note = n; age = stamp; active = held = true; sustained = dying = false; tuned = 1; detune = 1; glide = 1; glideTime = glideAge = 0;
        damping = false; t = 0; count = 0; level = 1; fade = 1; rng = (uint32_t)stamp * 2654435761u | 1u;

        const int key = std::clamp(n, 21, 108);   // outside the keyboard: transpose the end keys
        int k0 = 0;
        while (k0 < kKeys - 2 && key >= kMidi[k0 + 1]) ++k0;
        const float kx = std::clamp((key - kMidi[k0]) / float(kMidi[k0 + 1] - kMidi[k0]), 0.f, 1.f);
        int v0 = 0;
        while (v0 < kLayers - 2 && velocity >= kVelocity[v0 + 1]) ++v0;
        const float vx = std::clamp((velocity - kVelocity[v0]) / (kVelocity[v0 + 1] - kVelocity[v0]), 0.f, 1.f);
        const float soft = velocity < kVelocity[0] ? std::pow(velocity / kVelocity[0], 1.4f) : 1.f;

        // program 1 is fitted to two grands, program 2 to one
        const auto& model = concert ? kConcertNotes : kBrightNotes;
        const Note* src[4] = {&model[k0][v0], &model[k0 + 1][v0], &model[k0][v0 + 1], &model[k0 + 1][v0 + 1]};
        const float w[4] = {(1 - kx) * (1 - vx), kx * (1 - vx), (1 - kx) * vx, kx * vx};
        float cents = 0, logB = 0;
        for (int i = 0; i < 4; ++i) { cents += w[i] * src[i]->cents; logB += w[i] * std::log(src[i]->inharmonicity); }
        // real treble strings are stiff, but the fit overestimates it there
        const double B = std::min<double>(std::exp(logB), .00012 * std::pow(2.0, std::max(0, key - 40) / 13.0));
        const double f0 = 440.0 * std::pow(2.0, (n - 69) / 12.0 + std::clamp(cents * .4f, -14.f, 14.f) / 1200.0)
                          / std::sqrt(1 + B);     // keeps the first partial in tune

        const float treble = std::clamp((n - 72) / 36.f, 0.f, 1.f);
        // middle and lower register: a firmer strike (stronger early upper partials, more felt thump, quicker onset);
        // upper middle: the 70 % grand blend rang longer than the recordings, so the late decay is a little shorter
        const float mid = std::clamp((n - 30) / 10.f, 0.f, 1.f) * std::clamp((76 - n) / 10.f, 0.f, 1.f);
        const float x = std::clamp((n - 52) / 26.f, 0.f, 1.f);
        const float decayScale = 1 - .25f * x * x * (3 - 2 * x);
        float loudest = 0, tonalPower = 0;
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
            float a1, a2, t1, t2;
            if (sum >= .05f) {
                const float presence = std::min(1.f, sum) * gainFor((float)f, tone, concert) * soft;
                a1 = std::exp(la1 / sum) * presence; a2 = std::exp(la2 / sum) * presence;
                t1 = std::exp(lt1 / sum); t2 = std::min((concert ? .85f : .7f) * std::exp(lt2 / sum), (concert ? 34.f : 28.f) / (1 + (float)f / 800));
                beat = beat / sum; bal = std::clamp(bal / sum, -.6f, .6f);
                if (h >= 2 && h <= 10) a1 *= 1 + (concert ? .32f : .24f) * mid;
                t2 *= decayScale;
            } else if (h == 1) {                  // every key must have a tone
                a1 = .03f * soft; a2 = .015f * soft; t1 = .2f; t2 = 1.f; beat = .5f; bal = 0;
            } else continue;
            if (h <= 3) {                          // singing top octaves instead of a click
                t1 = std::max(t1, .12f);
                t2 = std::max(t2, (1.6f - 1.1f * treble) / h * decayScale);
                // below the treble the measured decay is kept: a held-up fundamental there sounds like a harp
                if (h == 1) a2 = std::max(a2, a1 * .6f * treble);
            }
            if (h == 1 && treble > 0) {            // keep the top keys pitched, not percussive
                a1 = std::max(a1, .06f * treble * soft);
                a2 = std::max(a2, .03f * treble * soft);
            }
            loudest = std::max(loudest, a1 + a2);
            if (h > 3 && a1 + a2 < loudest * 6e-4f) continue;
            tonalPower += .5f * (a1 + a2) * (a1 + a2);

            // unison: strings a few tenths of a cent apart make one thick, moving tone
            const float spread = (float)std::min(f * .00045 * (1 + .6 * random()), 2.2);
            // concert: tight unisons keep the middle clean instead of shimmering like brushed wire
            const float detune = concert ? std::clamp(.22f * std::min(beat, 1.2f) + .25f * spread, .04f, h <= 6 ? .55f : .3f)
                                         : std::clamp(.5f * std::min(beat, 2.f) + .5f * spread, .08f, 2.2f);
            const float phase = (concert ? .6f : 1.3f) * random();   // hammer dispersion: no buzzy phase alignment
            if (concert) bal *= .6f;               // focused centre for clarity
            add((float)f - .3f * detune, .95f * a1, t1, bal, phase);
            add((float)f + .2f * detune, .9f * a2, t2, .4f * bal + (h & 1 ? .12f : -.12f), phase);
            if (h <= (concert ? 8 : 48))
                add((float)f - .8f * detune, concert ? .2f * a2 : .38f * a2 + .1f * a1, t2 * .8f,
                    -bal - (h & 1 ? .2f : -.2f), phase + (concert ? .5f : 1.2f) * random());
        }
        for (int i = count; i < kOsc; ++i) re[i] = im[i] = cr[i] = ci[i] = gl[i] = gr[i] = 0;
        used = (count + 3) & ~3;

        // hammer noise, one bandpass per measured band, never louder than the string tone
        float noisePower = 0;
        std::array<float, kNoiseBands> levels {};
        for (int b = 0; b < kNoiseBands; ++b) {
            for (int i = 0; i < 4; ++i) levels[b] += w[i] * src[i]->noise[b];
            levels[b] *= soft * gainFor(std::sqrt(kNoiseHz[b] * kNoiseHz[b + 1]), tone, concert)
                         * (concert ? (b < 2 ? .8f * (1 + .7f * mid) : b < 4 ? .22f : .15f) : (b < 4 ? .8f : .4f) * (b < 2 ? 1 + .4f * mid : 1.f));
            noisePower += levels[b] * levels[b];
        }
        const float limit = std::min(1.f, (concert ? .12f : .18f) * (1 + .4f * mid) * std::sqrt(tonalPower / (noisePower + 1e-12f)));
        for (int b = 0; b < kNoiseBands; ++b) setBand(b, levels[b] * limit);

        // soundboard and rim: low modes that the hammer blow excites, giving the bass its wood
        static const float modeHz[kBody] = {57, 92, 128, 171, 226, 297, 385, 510};
        const float blow = std::sqrt(tonalPower) * (.10f + .10f * tone.warmth) * (1 - .75f * treble) * (concert ? 1.5f : 1.f);
        for (int m = 0; m < kBody; ++m) {
            const double om = 6.283185307179586 * modeHz[m] * (1 + .03 * random()) / sr;
            const double r = std::exp(-1.0 / ((.16 - .012 * m) * (concert ? 1.6 : 1.0) * sr));
            bre[m] = blow * (1 - .07f * m); bim[m] = 0;
            bcr[m] = float(r * std::cos(om)); bci[m] = float(r * std::sin(om));
        }
        attack = 0;
        attackStep = float(1.0 / (((concert ? .0045 : .0035) - .0025 * velocity / 127.0) * (1 - .45 * mid) * sr));
    }

    // Electric grand: the recorded partials of the nearest key, with their measured phases.
    void startCp80(int ch, int n, int velocity, const PianoTone& tone, uint64_t stamp) {
        using namespace cpdata;
        channel = ch; note = n; age = stamp; active = held = true; sustained = dying = false; tuned = 1; detune = 1; glide = 1; glideTime = glideAge = 0;
        damping = false; t = 0; count = 0; level = 1; fade = 1; rng = (uint32_t)stamp * 2654435761u | 1u;

        int key = 0;
        for (int k = 1; k < kKeys; ++k) if (std::abs(kMidi[k] - n) < std::abs(kMidi[key] - n)) key = k;
        int layer = 0;
        for (int l = 1; l < kLayers; ++l)
            if (std::fabs(velocity - kVelocity[l]) < std::fabs(velocity - kVelocity[layer])) layer = l;
        const Note& src = kNotes[key][layer];

        double ratio = std::pow(2.0, (n - kMidi[key]) / 12.0);
        const double nominal = 440.0 * std::pow(2.0, (kMidi[key] - 69) / 12.0);
        const double cents = 1200 * std::log2(src.partial[0].hz / nominal);
        if (std::fabs(cents) < 40) ratio *= std::pow(2.0, -.7 * cents / 1200);   // keep a little of its stretch

        const float gain = 2.9f * std::pow(velocity / 127.f, 1.5f);          // level matched to the grand
        const float tilt = 6.f * (velocity - kVelocity[layer]) / 127.f;          // brighter when hit harder
        auto voice = [&](float hz) {   // neutral at the default knob positions
            const float octaves = std::log2(std::max(hz, 30.f) / 1000);
            const float db = tilt * std::max(0.f, octaves) * .5f + (tone.brightness - .5f) * 4 * octaves
                           - (tone.warmth - .65f) * 4 * std::clamp(octaves, -3.f, 3.f);
            return std::pow(10.f, std::clamp(db, -18.f, 12.f) / 20);
        };
        for (const Partial& p : src.partial) {
            const double f = p.hz * ratio;
            if (p.hz <= 0 || f > std::min(16000.0, sr * .45)) break;
            const float g = gain * voice((float)f);
            for (const Comp& c : p.comp)
                if (c.amp * g > 2e-5f) add((float)(f + c.offset), c.amp * g, std::min(c.tau, 40.f / (1 + (float)f / 1200)), 0.f, c.phase);
        }
        for (int i = count; i < kOsc; ++i) re[i] = im[i] = cr[i] = ci[i] = gl[i] = gr[i] = 0;
        used = (count + 3) & ~3;

        for (int b = 0; b < pianodata::kNoiseBands; ++b)
            setBand(b, src.noise[b] * gain * .8f * voice(std::sqrt(pianodata::kNoiseHz[b] * pianodata::kNoiseHz[b + 1])));
        bre = {}; bim = {}; bcr = {}; bci = {};          // no soundboard
        attack = 0;
        attackStep = float(1.0 / (.001 * sr));
    }

    void release() { held = false; }

    // Pitch bend and tuning: the oscillators turn a little faster or slower. Only calls with a change of 0.3 cent or more do the work.
    void retune(double ratio) {
        const double rel = ratio / tuned;
        if (std::fabs(std::log2(rel)) * 1200 < .3 || used <= 0) return;
        for (int i = 0; i < used; ++i) {
            const double c = cr[i], s = ci[i], mag = std::sqrt(c * c + s * s);
            if (mag <= 0) continue;
            const double a = std::atan2(s, c) * rel;
            cr[i] = float(mag * std::cos(a)); ci[i] = float(mag * std::sin(a));
        }
        tuned = ratio;
    }
    void retrigger() { held = sustained = false; damp(.3); }   // same key struck again
    void kill() { if (!dying) { dying = true; fadeStep = float(1.0 / (.006 * sr)); } }

    // Adds up to kChunk samples into left/right.
    void render(float* left, float* right, int n) {
        if (!held && !sustained && !damping && note < 90) damp(damperSeconds());
        float acc[2][kChunk][4] = {};
        for (int i = 0; i < used; i += 4) {
            F4 x = F4::load(&re[i]), y = F4::load(&im[i]);
            const F4 c = F4::load(&cr[i]), s = F4::load(&ci[i]), l = F4::load(&gl[i]), r = F4::load(&gr[i]);
            for (int k = 0; k < n; ++k) {
                const F4 nx = x * c - y * s;
                y = x * s + y * c; x = nx;
                (F4::load(acc[0][k]) + y * l).store(acc[0][k]);
                (F4::load(acc[1][k]) + y * r).store(acc[1][k]);
            }
            x.store(&re[i]); y.store(&im[i]);
        }
        const bool hammer = t < .12 * sr;
        float peak = 0;
        for (int k = 0; k < n; ++k) {
            float l = acc[0][k][0] + acc[0][k][1] + acc[0][k][2] + acc[0][k][3];
            float r = acc[1][k][0] + acc[1][k][1] + acc[1][k][2] + acc[1][k][3];
            if (t < sr) {
                float body = 0;
                for (int m = 0; m < kBody; ++m) {
                    const float nx = bre[m] * bcr[m] - bim[m] * bci[m];
                    bim[m] = bre[m] * bci[m] + bim[m] * bcr[m]; bre[m] = nx;
                    body += bim[m];
                }
                l += body; r += body;
            }
            if (hammer) {
                const float noise = random();
                float s = 0;
                for (auto& z : band) {
                    const float y = z.b0 * (noise - z.x2) - z.a1 * z.y1 - z.a2 * z.y2;
                    z.x2 = z.x1; z.x1 = noise; z.y2 = z.y1; z.y1 = y;
                    s += y * z.env; z.env *= z.decay;
                }
                l += s; r += s;
            }
            attack = std::min(1.f, attack + attackStep);
            if (dying) fade = std::max(0.f, fade - fadeStep);
            l *= attack * fade; r *= attack * fade;
            left[k] += l; right[k] += r;
            peak = std::max(peak, std::fabs(l) + std::fabs(r));
            ++t;
        }
        level = std::max(peak, level * .9f);
        if ((dying && fade <= 0) || (t > sr / 4 && level < 6e-5f)) active = false;
        else if (++blocks >= 24) { blocks = 0; compact(); }
    }

private:
    struct Band { float b0, a1, a2, x1, x2, y1, y2, env, decay; };
    std::array<float, kOsc> re {}, im {}, cr {}, ci {}, gl {}, gr {};
    std::array<float, kBody> bre {}, bim {}, bcr {}, bci {};
    std::array<Band, pianodata::kNoiseBands> band {};
    double sr = 48000;
    long t = 0;
    int count = 0, used = 0, blocks = 0;
    uint32_t rng = 1;
    float attack = 0, attackStep = 1, fade = 1, fadeStep = 0;
    bool damping = false;
public:
    bool concert = true;
    int voicing = 0;
    double glide = 1, glideTime = 0, glideAge = 0;   // portamento: start ratio, seconds, seconds so far
    double detune = 1;                   // tuning of this note (octave tuning tables, key shift), applied by the synth
private:
    double tuned = 1;                    // pitch factor the oscillators are running at
public:
private:

    // level: RMS of the band during the first 30 ms
    void setBand(int b, float rms) {
        const double lo = pianodata::kNoiseHz[b], hi = std::min<double>(pianodata::kNoiseHz[b + 1], sr * .45);
        const double fc = std::sqrt(lo * hi), q = fc / (hi - lo);
        const double om = 6.283185307179586 * fc / sr, alpha = std::sin(om) / (2 * q), a0 = 1 + alpha;
        Band& z = band[b];
        z.b0 = float(alpha / a0); z.a1 = float(-2 * std::cos(om) / a0); z.a2 = float((1 - alpha) / a0);
        z.x1 = z.x2 = z.y1 = z.y2 = 0;
        const double tau = b < 3 ? .028 : b < 5 ? .011 : .004;
        const double window = std::sqrt(tau / .06 * (1 - std::exp(-.06 / tau)));
        z.env = float(rms / (std::max(.02, std::sqrt(2 * (hi - lo) / sr / 3.0)) * window));
        z.decay = float(std::exp(-1.0 / (tau * sr)));
    }

    float random() { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return (float)(rng / 2147483648.0 - 1.0); }

    void add(float hz, float amp, float tau, float bal, float phase) {
        const int i = count++;
        const double om = 6.283185307179586 * hz / sr, r = std::exp(-1.0 / (tau * sr));
        cr[i] = float(r * std::cos(om)); ci[i] = float(r * std::sin(om));
        re[i] = amp * std::cos(phase); im[i] = amp * std::sin(phase);
        bal = std::clamp(bal, -.8f, .8f);
        gl[i] = 1 - bal; gr[i] = 1 + bal;
    }

    // Drop oscillators that have decayed below audibility, so long notes get cheaper.
    void compact() {
        int w = 0;
        for (int i = 0; i < count; ++i) {
            if ((re[i] * re[i] + im[i] * im[i]) < 4e-11f) continue;
            re[w] = re[i]; im[w] = im[i]; cr[w] = cr[i]; ci[w] = ci[i]; gl[w] = gl[i]; gr[w] = gr[i]; ++w;
        }
        count = w;
        for (int i = count; i < used; ++i) re[i] = im[i] = cr[i] = ci[i] = gl[i] = gr[i] = 0;
        used = (count + 3) & ~3;
    }

    double damperSeconds() const { return std::clamp(.6 - (note - 21) * .0065, .14, .6) * (concert ? 1.6 : 1.0); }   // T60

    void damp(double t60) {
        damping = true;
        const float g = float(std::exp(-6.9 / (t60 * sr))), high = float(std::exp(-6.9 * 2.5 / (t60 * sr)));
        for (int i = 0; i < count; ++i) {
            const float k = i < 36 ? g : high;          // upper partials stop first
            cr[i] *= k; ci[i] *= k;
        }
    }

    // Voicing. Concert: heavy bass, clean middle, dark top. Bright: a clear "bell" region.
    static float gainFor(float hz, const PianoTone& tone, bool concert) {
        auto bump = [hz](float centre, float octaves) { const float x = std::log2(hz / centre) / octaves; return std::exp(-x * x); };
        if (concert) {
            const float above = std::max(0.f, std::log2(hz / 1100));
            const float db = 3.5f                                             // make-up level
                           + (1.f + (tone.warmth - .5f) * 8) * bump(150, 1.5f)
                           + 1.f * bump(700, .8f)                       // keeps the note defined
                           - 1.f * bump(2600, .9f)                      // the wiry region
                           - std::min(18.f, (2.f - (tone.brightness - .5f) * 7) * above);
            return std::pow(10.f, db / 20);
        }
        const float db = (1.5f + (tone.warmth - .5f) * 8) * bump(200, 1.6f)
                       + (1.f + (tone.brightness - .5f) * 8) * bump(2800, 1.1f)
                       + (tone.brightness - .5f) * 10 * std::clamp(std::log2(hz / 2000) / 3, 0.f, 1.f)
                       - (1.f + (tone.warmth - .5f) * 6) * std::clamp(std::log2(hz / 5000) / 1.5f, 0.f, 1.f);
        return std::pow(10.f, db / 20);
    }
};

// Strings that are free to vibrate (pedal down, key held, or top octave) ring along.
class Sympathetic {
public:
    static constexpr int kStrings = 64, kLowest = 33;

    void prepare(double rate, double sustainScale = 1.0) {
        sr = rate; scale = sustainScale;
        for (int i = 0; i < kStrings; ++i) {
            om[i] = 6.283185307179586 * 440.0 * std::pow(2.0, (kLowest + i - 69) / 12.0) / sr;
            re[i] = im[i] = 0; open[i] = false; set(i, false);
        }
    }

    template <class F> void update(F damperUp) {
        for (int i = 0; i < kStrings; ++i) {
            const int n = kLowest + i;
            const bool up = n >= 90 || damperUp(n);
            if (up != open[i]) set(i, up);
        }
    }

    // Adds the ringing of the free strings to left/right, driven by their sum.
    void process(float amount, float* left, float* right, int n) {
        float in[kChunk], acc[2][kChunk][4] = {};
        for (int k = 0; k < n; ++k) in[k] = .5f * (left[k] + right[k]);
        for (int i = 0; i < kStrings; i += 4) {
            F4 x = F4::load(&re[i]), y = F4::load(&im[i]);
            const F4 c = F4::load(&cr[i]), s = F4::load(&ci[i]), d = F4::load(&drive[i]);
            auto& out = acc[(i >> 2) & 1];
            for (int k = 0; k < n; ++k) {
                const F4 nx = x * c - y * s + F4::set(in[k]) * d;
                y = x * s + y * c; x = nx;
                (F4::load(out[k]) + y).store(out[k]);
            }
            x.store(&re[i]); y.store(&im[i]);
        }
        for (int k = 0; k < n; ++k) {
            const float a = acc[0][k][0] + acc[0][k][1] + acc[0][k][2] + acc[0][k][3];
            const float b = acc[1][k][0] + acc[1][k][1] + acc[1][k][2] + acc[1][k][3];
            left[k] += (a + .35f * b) * amount; right[k] += (b + .35f * a) * amount;
        }
    }

private:
    void set(int i, bool up) {
        const double t60 = up ? (5.0 - 3.5 * i / kStrings) * scale : .09;
        const double rad = std::exp(-6.9 / (t60 * sr));
        open[i] = up;
        cr[i] = float(rad * std::cos(om[i])); ci[i] = float(rad * std::sin(om[i]));
        drive[i] = up ? float((1 - rad) * .22) : 0.f;
    }

    std::array<float, kStrings> re {}, im {}, cr {}, ci {}, drive {};
    std::array<double, kStrings> om {};
    std::array<bool, kStrings> open {};
    double sr = 48000, scale = 1;
};
} // namespace fmvst
