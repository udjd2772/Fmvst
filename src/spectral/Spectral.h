// Analysis-driven voice: measured partials (or modes) and band noise, each with its own envelope.
#pragma once
#include "../dsp/Simd.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace fmvst {
constexpr int kFrames = 24, kBands = 20, kMaxPartials = 48;
// seconds; the analyser (tools/fmvstlib.py) uses the same grid
constexpr float kTimes[kFrames] = {0, .004f, .009f, .016f, .026f, .040f, .060f, .090f, .13f, .19f, .27f, .38f,
                                   .52f, .70f, .95f, 1.3f, 1.75f, 2.3f, 3.0f, 3.9f, 5.0f, 6.2f, 7.5f, 9.0f};
constexpr float kBandLow = 45, kBandHigh = 15000;

struct SpecNote {
    uint8_t key, velocity, partials;
    float hz;                    // pitch of the recording (0 for drums)
    const uint16_t* freq;        // pitched: ratio*512, drums: Hz
    const uint8_t* amp;          // partials x kFrames, value = 2*(dB+120)
    const uint8_t* noise;        // kBands x kFrames, band RMS, same coding
    const int8_t* pitch;         // kFrames, units of 10 cents
};

struct SpecPatch {
    bool sustained, oneShot, drum;
    float release, vibratoRate, vibratoCents, width;
    int keys, layers;            // notes[key * layers + layer], keys ascending, layers soft to loud
    const SpecNote* notes;
};

const SpecPatch* spectralPatch(int program);   // nullptr when the program has no data
const SpecPatch* spectralDrum(int note);
// playing noises (data/Noises.cpp): keys = number of takes
extern const SpecPatch kGuitarRelease, kGuitarSlide, kBassRelease, kBassSlide, kKeyRelease;

// How a variation (bank select) changes a sound; the default leaves it as fitted.
struct Variation {
    float pitch = 1;          // frequency factor
    float gain = 1, pan = 0;  // pan -1..1 moves a doubled layer aside
    float attack = 0;         // extra fade in, seconds
    float release = 1;        // factor on the release time
    float decay = 1;          // factor on the speed of the decay
    float tilt = 0;           // dB per octave above the fundamental
    float skip = 0;           // seconds of the onset left out: a note joined to the one before it
    float glide = 1;          // portamento: the note starts at this frequency factor and slides to its own pitch
    float glideTime = 0;      // seconds the slide takes
    float hfNoise = 1;        // factor on the noise bands above about 3 kHz (voices: the analysis leaves too much hiss there)
    float onsetNoise = 1;     // noise level at the very start of the note, rising to 1 within 0.15 s (plucked sounds: the analysis smears the click)
    float metal = 0;          // cymbals and hats: share of the upper noise power that is turned into ringing modes (0 = none)
};

// Synth sounds (programs 81-104) are not fitted to anything: they are designed here.
enum class Wave { Saw, Square, Pulse, Triangle, Voice, Glass, Bell };
struct Design {
    Wave wave;
    float bright, dark, resonance, filterDecay;     // cutoff Hz at the strike and later, peak height, seconds
    float attack, decay, sustain, release;          // amplitude envelope
    float detune; int unison; float width;          // cents between the outer readers, how many, stereo
    float interval, intervalLevel, sub;             // second pitch (frequency ratio), octave below
    float noise, noiseHz, noiseDecay;               // breath or chiff; decay 0 = held
    float vibratoRate, vibratoCents;
    float sweep, sweepDepth;                        // slow filter movement, Hz and 0..1
    float echo;                                     // repeats, seconds apart
};

// Held sounds repeat one period, computed from the measured harmonics when the note starts.
// No recording is involved: this is additive synthesis done ahead of time.
constexpr int kTable = 2048;              // 2^11, readers rely on it

inline void inverseFft(float* re, float* im) {
    static const std::array<float, kTable> cosines = [] {
        std::array<float, kTable> t {};
        for (int i = 0; i < kTable; ++i) t[(size_t)i] = (float)std::cos(6.283185307179586 * i / kTable);
        return t;
    }();
    for (int i = 1, j = 0; i < kTable; ++i) {
        int bit = kTable >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j |= bit;
        if (i < j) { std::swap(re[i], re[j]); std::swap(im[i], im[j]); }
    }
    for (int len = 2; len <= kTable; len <<= 1) {
        const int half = len / 2, stride = kTable / len;
        for (int k = 0; k < half; ++k) {
            const float wr = cosines[(size_t)(k * stride)], wi = cosines[(size_t)((k * stride + kTable * 3 / 4) % kTable)];
            for (int i = k; i < kTable; i += len) {
                const int m = i + half;
                const float tr = re[m] * wr - im[m] * wi, ti = re[m] * wi + im[m] * wr;
                re[m] = re[i] - tr; im[m] = im[i] - ti; re[i] += tr; im[i] += ti;
            }
        }
    }
}

class SpecVoice {
public:
    bool active = false, held = false, sustained = false, dying = false;
    int channel = 0, note = 0, program = 0;
    uint64_t age = 0;
    float level = 0;

    void prepare(double rate) {
        sr = rate; active = false;
        // every voice uses the same noise filters: work them out once per sample rate
        struct Bank { double rate = 0; float b0[kBands], a1[kBands], a2[kBands], norm[kBands]; };
        static thread_local Bank bank;
        if (bank.rate != rate) {
            bank.rate = rate;
            for (int b = 0; b < kBands; ++b) {
                const double ratio = std::pow((double)kBandHigh / kBandLow, 1.0 / (kBands - 1));
                const double fc = std::min(kBandLow * std::pow(ratio, b), rate * .45), q = std::sqrt(ratio) / (ratio - 1);
                const double om = 6.283185307179586 * fc / rate, alpha = std::sin(om) / (2 * q), a0 = 1 + alpha;
                bank.b0[b] = float(alpha / a0); bank.a1[b] = float(-2 * std::cos(om) / a0); bank.a2[b] = float((1 - alpha) / a0);
                // RMS of this filter driven by uniform white noise (variance 1/3), from its impulse response
                double x1 = 0, x2 = 0, y1 = 0, y2 = 0, energy = 0;
                for (int i = 0; i < 16000; ++i) {
                    const double x = i == 0 ? 1 : 0, y = bank.b0[b] * (x - x2) - bank.a1[b] * y1 - bank.a2[b] * y2;
                    x2 = x1; x1 = x; y2 = y1; y1 = y; energy += y * y;
                }
                bank.norm[b] = float(1.0 / std::sqrt(energy / 3.0 + 1e-12));
            }
        }
        for (int b = 0; b < kBands; ++b) { nb0[b] = bank.b0[b]; na1[b] = bank.a1[b]; na2[b] = bank.a2[b]; norm[b] = bankNorm[b] = bank.norm[b]; }
    }

    void start(int ch, int n, int velocity, const SpecPatch& p, int prog, uint64_t stamp, const Variation& v = {}, int round = 0) {
        channel = ch; note = n; program = prog; age = stamp; patch = &p; design = nullptr; var = v;
        noteHz = 440.0 * std::pow(2.0, (n - 69) / 12.0);
        active = held = true; sustained = dying = false; t = var.skip; releaseGain = 1; fade = 1; level = 1;
        rng = (uint32_t)stamp * 2654435761u | 1u;

        int k = 0;
        for (int i = 1; i < p.keys; ++i)
            if (std::abs(p.notes[i * p.layers].key - n) < std::abs(p.notes[k * p.layers].key - n)) k = i;
        if (p.drum) k = round % p.keys;                                             // another take of the same strike
        const SpecNote* row = &p.notes[k * p.layers];
        int lo = 0;
        while (lo < p.layers - 2 && velocity >= row[lo + 1].velocity) ++lo;
        a = &row[lo]; b = &row[std::min(lo + 1, p.layers - 1)];
        mix = a == b ? 0.f : std::clamp((velocity - a->velocity) / float(b->velocity - a->velocity), 0.f, 1.f);
        main = mix < .5f ? a : b;

        gain = std::pow(velocity / 127.f, 1.5f) * 1.3f * var.gain;
        base = p.drum ? 1.0 : 440.0 * std::pow(2.0, (n - 69) / 12.0) / main->hz;   // transposition of the recording
        if (p.drum) base = 1.0 + .006 * random();                                  // no two hits alike
        count = main->partials; groups = (count + 3) / 4;
        for (int i = 0; i < groups * 4; ++i) {
            const float phase = p.drum ? 3.14159f * random() : .9f * random();
            re[i] = std::cos(phase); im[i] = std::sin(phase);
            amp[i] = 0; pan[i] = i < count ? p.width * random() : 0;
            wobble[i] = 3.14159f * random(); speed[i] = .6f + .5f * std::fabs(random());
            // percussion: every strike excites the resonances a little differently
            shape[i] = p.drum ? 1.f + .14f * random() : 1.f;
            if (var.tilt != 0 && i < count)
                shape[i] *= tiltGain(p.drum ? main->freq[i] : main->freq[i] / 512.0 * noteHz, p.drum ? 500.0 : noteHz);
        }
        // only the noise bands that the recording actually uses
        int top = 0;
        for (int bnd = 0; bnd < kBands; ++bnd)
            for (int f = 0; f < kFrames; ++f) if (main->noise[bnd * kFrames + f] > 70) { top = bnd + 1; break; }
        bandGroups = (top + 3) / 4;
        for (int i = 0; i < kBands; ++i) { z1[i] = z2[i] = bandAmp[i] = 0; noiseKeep[i] = 1; }
        if (var.hfNoise < 1) for (int i = kHfBand; i < kBands; ++i) noiseKeep[i] = var.hfNoise;
        modes = 0; modeGroups = 0; modeShare = 0;
        if (p.drum && var.metal > 0 && top > kFirstModeBand) {
            const double ratio = std::pow((double)kBandHigh / kBandLow, 1.0 / (kBands - 1));
            modeShare = std::min(.9f, var.metal);
            for (int bnd = kFirstModeBand; bnd < std::min(top, kBands); ++bnd) {
                const double fc = kBandLow * std::pow(ratio, bnd);
                if (fc > sr * .42) break;
                noiseKeep[bnd] = std::sqrt(1.f - modeShare);
                const int first = modes;
                const float sigma = .6f + 3.6f * (modeShare - .6f);                  // a ride rings more unevenly than a hat
                for (int j = 0; j < kModesPerBand && modes < kModes; ++j, ++modes) {
                    mgain[modes] = std::exp(sigma * (random() + random() + random()) * 1.f);
                    const double u = (j + .5 + .4 * random()) / kModesPerBand;     // spread over the band, in log frequency
                    mfreq[modes] = float(fc * std::pow(ratio, u - .5));
                    const float ph = 3.14159f * random();
                    mre[modes] = std::cos(ph); mim[modes] = std::sin(ph); mamp[modes] = 0;
                    mflut[modes] = 3.14159f * random(); mrate[modes] = .7f + 5.f * std::fabs(random());
                    mpan[modes] = .8f * random(); mband[modes] = (uint8_t)bnd;
                }
                float power = 0; for (int i = first; i < modes; ++i) power += mgain[i] * mgain[i];
                if (power > 0) for (int i = first; i < modes; ++i) mgain[i] *= std::sqrt((modes - first) / power);   // the band keeps its total power
            }
            modeGroups = (modes + 3) / 4;
            for (int i = modes; i < modeGroups * 4; ++i) { mre[i] = 1; mim[i] = mamp[i] = mfreq[i] = mflut[i] = mrate[i] = mpan[i] = mgain[i] = 0; mband[i] = 0; }
        }
        if (var.tilt != 0) {
            const double step = std::pow((double)kBandHigh / kBandLow, 1.0 / (kBands - 1));
            for (int i = 0; i < kBands; ++i) norm[i] = bankNorm[i] * tiltGain(kBandLow * std::pow(step, i), p.drum ? 500.0 : noteHz);
        } else
            for (int i = 0; i < kBands; ++i) norm[i] = bankNorm[i];
        x1 = x2 = 0;
        noiseScale = 1;
        readers = 0;
        if (p.sustained) startTable(p, prog);
    }

    void release() { held = false; }
    void kill() { if (!dying) { dying = true; fadeStep = float(1.0 / (.006 * sr)); } }

    // Adds up to 32 samples into left/right.
    void render(float* left, float* right, int n, double bend, double modWheel) {
        if (design) { renderDesign(left, right, n, bend, modWheel); return; }
        const float end = float((t + n / sr) * var.decay);
        int f = 0;
        while (f < kFrames - 2 && kTimes[f + 1] <= end) ++f;
        const float x = std::clamp((end - kTimes[f]) / (kTimes[f + 1] - kTimes[f]), 0.f, 1.f);
        if (!patch->oneShot && !held && !sustained) releaseGain *= float(std::exp(-6.9 * n / (patch->release * var.release * sr)));
        float tail = 1;
        if (end > kTimes[kFrames - 1] && !patch->sustained) tail = std::exp(-(end - kTimes[kFrames - 1]) * 1.5f);
        float g = gain * releaseGain * tail;
        if (var.attack > 0) g *= std::min(1.f, float((t - var.skip + n / sr) / var.attack));

        const float cents = 10.f * (main->pitch[f] * (1 - x) + main->pitch[f + 1] * x);
        const double depth = patch->vibratoCents * std::min(1.0, std::max(0.0, t - .15) * 2.5) + modWheel * 35;
        const double vib = std::sin(6.283185307179586 * (patch->vibratoRate > 0 ? patch->vibratoRate : 5.3) * t);
        const double pitch = base * bend * var.pitch * slideFactor() * std::pow(2.0, (cents + depth * vib) / 1200.0);

        if (readers > 0) { renderTable(left, right, n, f, x, g, pitch); return; }

        float om[kMaxPartials], c[kMaxPartials], s[kMaxPartials], step[kMaxPartials], gl[kMaxPartials], gr[kMaxPartials];
        bool sounding[kMaxPartials / 4] = {};
        float loud = 0;
        for (int i = 0; i < groups * 4; ++i) {
            float target = 0; double hz = 0;
            if (i < count) {
                hz = (patch->drum ? (double)main->freq[i] : main->freq[i] / 512.0 * main->hz) * pitch;
                if (hz < sr * .46) {
                    target = value(&Source::amp, i, f, x) * g * shape[i];
                    if (patch->sustained && t > 1) target *= 1 + .07f * wave(float(speed[i] * t) + wobble[i] * .159155f);
                }
            }
            om[i] = hz < sr * .46 ? float(6.283185307179586 * hz / sr) : 0.f;    // above the band: silent, keep the maths in range
            step[i] = (target - amp[i]) / n;
            gl[i] = 1 - pan[i]; gr[i] = 1 + pan[i];
            loud += target;
            if (target > kInaudible || amp[i] > kInaudible) sounding[i / 4] = true;
            const float m = 1.5f - .5f * (re[i] * re[i] + im[i] * im[i]);     // keep the phasor on the unit circle
            re[i] *= m; im[i] *= m;
        }
        for (int i = 0; i < groups * 4; i += 4) if (sounding[i / 4]) rotation(om + i, c + i, s + i);

        float acc[2][32][4] = {};
        for (int i = 0; i < groups * 4; i += 4) {
            if (!sounding[i / 4]) continue;
            F4 u = F4::load(re + i), v = F4::load(im + i), e = F4::load(amp + i);
            const F4 cr = F4::load(c + i), sr4 = F4::load(s + i), d = F4::load(step + i), l = F4::load(gl + i), r = F4::load(gr + i);
            for (int k = 0; k < n; ++k) {
                const F4 nu = u * cr - v * sr4;
                v = u * sr4 + v * cr; u = nu; e = e + d;
                const F4 y = v * e;
                (F4::load(acc[0][k]) + y * l).store(acc[0][k]);
                (F4::load(acc[1][k]) + y * r).store(acc[1][k]);
            }
            u.store(re + i); v.store(im + i); e.store(amp + i);
        }

        if (modes > 0) renderModes(acc, n, f, x, g, base * bend * var.pitch * slideFactor(), loud);   // fixed lines: no pitch track
        addNoise(acc, n, f, x, g, loud);

        finish(left, right, n, acc, loud);
    }

private:
    // portamento: the pitch glides in equal steps of the logarithm from the earlier note
    double slideFactor() const {
        return var.glideTime > 0 && t < var.glideTime ? std::pow((double)var.glide, 1.0 - t / var.glideTime) : 1.0;
    }
    using Source = SpecNote;
    float noiseScale = 1, envelope[kFrames] = {}, partialSum = 0, lastLevel = 0;
    float pairs[(kTable + 1) * 2];          // two spectra side by side: one memory line serves both
    uint32_t phase[6] = {};                  // the whole range is one period
    float ratio[6] = {}, readerLeft[6] = {}, readerRight[6] = {}, drift[6] = {}, driftRate[6] = {};
    float driftCents = 0, bow = 0, bowLow = 0, bowHigh = 0, morph = 0;
    int readers = 0;

    void startTable(const SpecPatch& p, int prog) {
        const bool strings = (prog >= 40 && prog <= 44) || (prog >= 48 && prog <= 51);
        const bool synth = prog == 62 || prog == 63 || (prog >= 80 && prog <= 103);
        // bowed and electronic sounds come without the noise layer; wind instruments keep half of it
        noiseScale = strings || synth ? 0.f : .5f;
        if (noiseScale == 0) bandGroups = 0;
        const int steady = 17;                                   // about 2 s in
        const double hz = 440.0 * std::pow(2.0, (note - 69) / 12.0);
        const int top = std::clamp((int)(15000.0 / hz), 1, kTable / 2 - 1);
        float harmonic[kTable / 2] = {};
        float power[kFrames] = {};
        partialSum = 0;
        for (int i = 0; i < main->partials; ++i) {
            const int h = (int)(main->freq[i] / 512.f + .5f);
            for (int f = 0; f < kFrames; ++f) { const float a2 = decode((float)main->amp[i * kFrames + f]); power[f] += a2 * a2; }
            const float amplitude = decode((float)main->amp[i * kFrames + steady]);
            if (h >= 1 && h <= top) harmonic[h] = std::sqrt(harmonic[h] * harmonic[h] + amplitude * amplitude);
        }
        // Without a noise layer, what the analysis filed as noise (harmonics above the measured ones,
        // the spread of several players) goes back onto the harmonics of its band: tone instead of hiss.
        if (noiseScale == 0) {
            const float step = std::log(kBandHigh / kBandLow) / (kBands - 1);
            auto bandOf = [&](int h) { return (int)std::floor(std::log((float)(h * hz) / kBandLow) / step + .5f); };
            int members[kBands] = {};
            for (int h = 1; h <= top; ++h) { const int b = bandOf(h); if (b >= 0 && b < kBands) ++members[b]; }
            for (int h = 1; h <= top; ++h) {
                const int b = bandOf(h);
                if (b < 0 || b >= kBands) continue;
                const float noise = decode((float)main->noise[b * kFrames + steady]);
                harmonic[h] = std::sqrt(harmonic[h] * harmonic[h] + 2 * noise * noise / (float)members[b]);
            }
        }
        // the colour shortly after the onset, scaled to the steady loudness: bowing and breath settle from it
        float early[kTable / 2] = {};
        for (int i = 0; i < main->partials; ++i) {
            const int h = (int)(main->freq[i] / 512.f + .5f);
            if (h >= 1 && h <= top) early[h] = decode((float)main->amp[i * kFrames + 8]);
        }
        float steadyPower = 0, earlyPower = 0;
        for (int h = 1; h <= top; ++h) { steadyPower += harmonic[h] * harmonic[h]; earlyPower += early[h] * early[h]; }
        const float match = earlyPower > 1e-12f ? std::sqrt(steadyPower / earlyPower) : 0.f;
        float angle[kTable / 2];
        for (int h = 1; h <= top; ++h) angle[h] = 6.2831853f * random();
        if (var.tilt != 0)
            for (int h = 1; h <= top; ++h) { const float k = tiltGain(h * hz, hz); harmonic[h] *= k; early[h] *= k; }
        for (int h = 1; h <= top; ++h) {
            partialSum += harmonic[h];
            early[h] = match > 0 ? std::max(early[h] * match, .5f * harmonic[h]) : harmonic[h];
        }
        makeTable(pairs, harmonic, angle, top);
        makeTable(pairs + 1, early, angle, top);
        for (int f = 0; f < kFrames; ++f) envelope[f] = std::min(2.f, std::sqrt(power[f] / (power[steady] + 1e-20f)));

        // several detuned readers give an ensemble its width
        readers = p.width >= .6f ? 3 : p.width >= .3f ? 2 : 1;
        const float detune = strings ? 7.f : 9.f;
        for (int r = 0; r < readers; ++r) {
            const float side = readers == 1 ? 0.f : r * 2.f / (readers - 1) - 1;
            ratio[r] = std::pow(2.f, side * detune * (1 + .15f * random()) / 1200);
            phase[r] = rng;
            const float pan = .8f * p.width * side + (readers == 1 ? p.width * .3f * random() : 0.f);
            const float share = 1 / std::sqrt((float)readers);
            readerLeft[r] = share * (1 - pan); readerRight[r] = share * (1 + pan);
            drift[r] = 3.14159f * random(); driftRate[r] = .35f + .5f * std::fabs(random());
        }
        // "fifths" lead and "soundtrack" carry a second pitch: a fourth below, a fifth above
        const float interval = prog == 86 ? .7492f : prog == 97 ? 1.4983f : 0.f;
        if (interval > 0) {
            ratio[readers] = interval; phase[readers] = 0u; readerLeft[readers] = readerRight[readers] = .7f;
            drift[readers] = driftRate[readers] = 0; ++readers;
        }
        const bool organ = prog >= 16 && prog <= 20, solo = prog >= 40 && prog <= 43;
        driftCents = organ ? .6f : solo ? 2.5f : strings ? 4.5f : 2.f;
        bow = solo || prog == 110 ? .05f : 0.f;
        bowLow = bowHigh = 0; morph = 1;
        lastLevel = 0;
    }

    static void makeTable(float* out, const float* harmonic, const float* angle, int top) {
        float re[kTable] = {}, im[kTable] = {};
        for (int h = 1; h <= top; ++h) { re[h] = harmonic[h] * std::cos(angle[h]); im[h] = harmonic[h] * std::sin(angle[h]); }
        inverseFft(re, im);
        for (int i = 0; i < kTable; ++i) out[i * 2] = im[i];
        out[kTable * 2] = out[0];
    }

    // every reader walks through a crossfade of the two tables; loudness and morph move linearly over the block
    void readTables(float (&acc)[2][32][4], int n, double hz, float target, float toMorph, float shimmer) {
        const float rise = (target - lastLevel) / n, turn = (toMorph - morph) / n;
        for (int r = 0; r < readers; ++r) {
            const float wave_ = driftCents > 0 ? wave(float(driftRate[r] * t) + drift[r]) : 0.f;
            const float wander = 1 + .00058f * driftCents * wave_;
            const float amount = 1 + shimmer * wave(float(driftRate[r] * 1.7 * t) + drift[r] * 2);
            const uint32_t step = (uint32_t)(std::min(hz * ratio[r] * wander / sr, .45) * 4294967296.0);
            uint32_t at = phase[r];
            float level_ = lastLevel, w = morph;
            const float gl = readerLeft[r] * amount, gr = readerRight[r] * amount;
            for (int k = 0; k < n; ++k) {
                const float* c = pairs + (at >> 21) * 2;                  // 11 bits: kTable entries
                const float frac = (float)(int)(at & 0x1fffffu) * (1.f / 2097152.f);
                const float one = c[0] + (c[2] - c[0]) * frac, two = c[1] + (c[3] - c[1]) * frac;
                const float y = (one + (two - one) * w) * level_;
                acc[0][k][r & 3] += y * gl;
                acc[1][k][r & 3] += y * gr;
                level_ += rise; w += turn; at += step;
            }
            phase[r] = at;
        }
        lastLevel = target;
        morph = toMorph;
    }

    void renderTable(float* left, float* right, int n, int f, float x, float g, double pitch) {
        const float target = g * (envelope[f] * (1 - x) + envelope[f + 1] * x);
        float loud = target * partialSum;
        float acc[2][32][4] = {};
        const double hz = noteHz * pitch / base;
        // from the onset colour to the steady one in about a second, then a slow breathing between them
        const float toMorph = std::max(0.f, 1 - float(t) / .9f) * .8f + .14f * (.5f + wave(float(.23 * t) + drift[0]));
        readTables(acc, n, hz, target, toMorph, .07f);
        if (bow > 0) {                                  // rosin: noise that follows the waveform, not a hiss on top
            for (int k = 0; k < n; ++k) {
                const float white = random();
                bowLow += .4f * (white - bowLow); bowHigh += .06f * (white - bowHigh);
                const float rough = (bowLow - bowHigh) * 3 * bow;
                for (int c = 0; c < 2; ++c) acc[c][k][0] += (acc[c][k][0] + acc[c][k][1] + acc[c][k][2] + acc[c][k][3]) * rough;
            }
        }
        addNoise(acc, n, f, x, g * noiseScale, loud);
        finish(left, right, n, acc, loud);
    }

    // ------------------------------------------------------------ designed synth sounds
    static float cycle(Wave wave_, int h) {
        switch (wave_) {
        case Wave::Saw: return 1.f / h;
        case Wave::Square: return h & 1 ? 1.f / h : 0.f;
        case Wave::Pulse: return std::fabs(std::sin(3.14159265f * h * .22f)) / h;
        case Wave::Triangle: return h & 1 ? 1.f / (h * h) : 0.f;
        case Wave::Voice: return 1.f / h;
        case Wave::Glass: return h == 1 ? 1.f : h == 3 ? .45f : h == 5 ? .22f : h == 8 ? .12f : h == 13 ? .08f : 0.f;
        case Wave::Bell: return h == 1 ? 1.f : h == 4 ? .5f : h == 7 ? .3f : h == 11 ? .2f : h == 17 ? .1f : 0.f;
        }
        return 0;
    }

    void designTable(float* out, const float* angle, double cutoff, int top) {
        float harmonic[kTable / 2] = {};
        float power = 0;
        for (int h = 1; h <= top; ++h) {
            const double f = h * noteHz;
            const float rel = float(f / cutoff), r4 = rel * rel * rel * rel;
            float a = cycle(design->wave, h) / std::sqrt(1 + r4 * r4);          // four pole low pass
            const float near = std::log2(rel) / .22f;
            a *= 1 + design->resonance * 2.5f * std::exp(-near * near);
            if (design->wave == Wave::Voice) {                                  // the vowel "ah"
                auto formant = [f](double at, double wide) { const double d = (f - at) / wide; return (float)std::exp(-d * d); };
                a *= .08f + 2.2f * formant(750, 160) + 1.5f * formant(1150, 180) + .7f * formant(2700, 300);
            }
            if (var.tilt != 0) a *= tiltGain(f, noteHz);
            harmonic[h] = a; power += a * a * .5f;
        }
        const float level_ = power > 0 ? .2f / std::sqrt(power) : 0.f;
        for (int h = 1; h <= top; ++h) harmonic[h] *= level_;
        makeTable(out, harmonic, angle, top);
    }

    void renderDesign(float* left, float* right, int n, double bend, double modWheel) {
        const Design& d = *design;
        const float now = float(t + n / sr), attack = std::max(d.attack, var.attack);
        float env = attack > 0 ? std::min(1.f, now / attack) : 1.f;
        if (now > attack) env = d.sustain + (1 - d.sustain) * std::exp(-4.f * var.decay * (now - attack) / d.decay);
        if (d.echo > 0 && now > d.echo) env *= std::pow(.62f, std::floor(now / d.echo)) * (1 + 2.f * std::exp(-14 * std::fmod(now, d.echo))) ;
        if (!held && !sustained) releaseGain *= float(std::exp(-6.9 * n / (d.release * var.release * sr)));
        const float target = gain * releaseGain * env;

        float bright = std::exp(-now / d.filterDecay);
        if (d.sweepDepth > 0) bright = std::clamp(bright * (1 - d.sweepDepth) + d.sweepDepth * (.5f + 4 * wave(float(d.sweep * t) - .25f) * .125f), 0.f, 1.f);
        const double depth = d.vibratoCents * std::min(1.0, std::max(0.0, t - .2) * 2.0) + modWheel * 35;
        const double vib = std::sin(6.283185307179586 * (d.vibratoRate > 0 ? d.vibratoRate : 5.3) * t);
        const double hz = noteHz * bend * var.pitch * slideFactor() * std::pow(2.0, depth * vib / 1200.0);

        float acc[2][32][4] = {};
        readTables(acc, n, hz, target, bright, .03f);                   // table = dark, second = bright
        float loud = target * .2f * readers;
        const float hiss = d.noise * target * (d.noiseDecay > 0 ? std::exp(-now / d.noiseDecay) : 1.f);
        if (hiss > kInaudible) {
            const float k = float(std::min(.9, 6.283185307179586 * d.noiseHz / sr));
            for (int i = 0; i < n; ++i) {
                bowLow += k * (random() - bowLow); bowHigh += k * .25f * (bowLow - bowHigh);
                const float y = (bowLow - bowHigh) * hiss;
                acc[0][i][0] += y; acc[1][i][0] += y;
            }
        }
        if (now < attack + .02f) loud = 1;                              // still rising: do not drop the voice
        finish(left, right, n, acc, loud);
    }

public:
    void startDesign(int ch, int n, int velocity, const Design& d, int prog, uint64_t stamp, const Variation& v = {}) {
        channel = ch; note = n; program = prog; age = stamp; design = &d; var = v; patch = nullptr;
        active = held = true; sustained = dying = false; t = 0; releaseGain = 1; fade = 1; level = 1;
        rng = (uint32_t)stamp * 2654435761u | 1u;
        noteHz = 440.0 * std::pow(2.0, (n - 69) / 12.0);
        gain = std::pow(velocity / 127.f, 1.5f) * 1.3f * var.gain;
        bowLow = bowHigh = 0; lastLevel = 0; driftCents = 1.5f;
        const int top = std::clamp((int)(15000.0 / noteHz), 1, kTable / 2 - 1);
        float angle[kTable / 2];
        // saw, square and pulse keep their shape (aligned phases); the rest gets random ones
        const bool aligned = d.wave == Wave::Saw || d.wave == Wave::Square || d.wave == Wave::Pulse;
        for (int h = 1; h <= top; ++h) angle[h] = aligned ? 0.f : 6.2831853f * random();
        const double harder = .45 + .55 * velocity / 127.0;             // soft playing is duller
        designTable(pairs, angle, std::max(noteHz * 1.5, d.dark * harder), top);
        designTable(pairs + 1, angle, std::max(noteHz * 2.0, d.bright * harder), top);
        morph = 1;

        readers = 0;
        auto add = [&](float r, float amount, float place) {
            if (readers >= 6 || amount <= 0) return;
            ratio[readers] = r; random(); phase[readers] = rng;
            readerLeft[readers] = amount * (1 - place); readerRight[readers] = amount * (1 + place);
            drift[readers] = 3.14159f * random(); driftRate[readers] = .2f + .4f * std::fabs(random());
            ++readers;
        };
        const int u = std::clamp(d.unison, 1, 4);
        for (int r = 0; r < u; ++r) {
            const float side = u == 1 ? 0.f : r * 2.f / (u - 1) - 1;
            add(std::pow(2.f, side * d.detune * .5f / 1200), 1 / std::sqrt((float)u), .8f * d.width * side);
        }
        add(d.interval, d.intervalLevel, -.4f * d.width);
        add(.5f, d.sub, 0);
    }

private:
    float tiltGain(double hz, double reference) const {
        return std::clamp((float)std::pow(std::max(.25, hz / reference), var.tilt / 6.02), .08f, 4.f);
    }

    void finish(float* left, float* right, int n, float (&acc)[2][32][4], float loud) {
        float peak = 0;
        for (int k = 0; k < n; ++k) {
            if (dying) fade = std::max(0.f, fade - fadeStep);
            const float l = (acc[0][k][0] + acc[0][k][1] + acc[0][k][2] + acc[0][k][3]) * fade;
            const float r = (acc[1][k][0] + acc[1][k][1] + acc[1][k][2] + acc[1][k][3]) * fade;
            left[k] += l * std::min(1.f, 1 - var.pan); right[k] += r * std::min(1.f, 1 + var.pan);
            peak = std::max(peak, std::fabs(l) + std::fabs(r));
        }
        level = std::max(peak, level * .9f);
        t += n / sr;
        if ((dying && fade <= 0) || (t > .1 && loud < 3e-5f) || t > 60) active = false;
    }

    void renderModes(float (&acc)[2][32][4], int n, int f, float x, float g, double pitch, float& loud) {
        float bandRms[kBands];
        for (int i = 0; i < kBands; ++i) bandRms[i] = -1.f;
        const float share = 1.12f * std::sqrt(2.f * modeShare / kModesPerBand);
        float om[kModes], c[kModes], s[kModes], step[kModes], gl[kModes], gr[kModes];
        bool sounding[kModes / 4] = {};
        for (int i = 0; i < modeGroups * 4; ++i) {
            float target = 0; double hz = 0;
            if (i < modes) {
                hz = mfreq[i] * pitch;
                if (hz < sr * .46) {
                    float& rms = bandRms[mband[i]];
                    if (rms < 0) rms = value(&Source::noise, mband[i], f, x);
                    target = rms * g * share * mgain[i] * (1 + .45f * wave(float(mrate[i] * t) + mflut[i] * .159155f));
                }
            }
            om[i] = hz < sr * .46 ? float(6.283185307179586 * hz / sr) : 0.f;
            step[i] = (target - mamp[i]) / n;
            gl[i] = 1 - mpan[i]; gr[i] = 1 + mpan[i];
            loud += target;
            if (target > kInaudible || mamp[i] > kInaudible) sounding[i / 4] = true;
            const float m = 1.5f - .5f * (mre[i] * mre[i] + mim[i] * mim[i]);
            mre[i] *= m; mim[i] *= m;
        }
        for (int i = 0; i < modeGroups * 4; i += 4) if (sounding[i / 4]) rotation(om + i, c + i, s + i);
        for (int i = 0; i < modeGroups * 4; i += 4) {
            if (!sounding[i / 4]) continue;
            F4 u = F4::load(mre + i), v = F4::load(mim + i), e = F4::load(mamp + i);
            const F4 cr = F4::load(c + i), sr4 = F4::load(s + i), d = F4::load(step + i), l = F4::load(gl + i), r = F4::load(gr + i);
            for (int k = 0; k < n; ++k) {
                const F4 nu = u * cr - v * sr4;
                v = u * sr4 + v * cr; u = nu; e = e + d;
                const F4 y = v * e;
                (F4::load(acc[0][k]) + y * l).store(acc[0][k]);
                (F4::load(acc[1][k]) + y * r).store(acc[1][k]);
            }
            u.store(mre + i); v.store(mim + i); e.store(mamp + i);
        }
    }

    void addNoise(float (&acc)[2][32][4], int n, int f, float x, float g, float& loud) {
        const float u = std::clamp((float)(t / .15), 0.f, 1.f);
        const float onsetGain = var.onsetNoise + (1.f - var.onsetNoise) * u * u * (3.f - 2.f * u);
        if (bandGroups <= 0) return;
        float bstep[kBands] = {};
        bool heard[kBands / 4] = {};
        for (int i = 0; i < bandGroups * 4; ++i) {
            const float target = value(&Source::noise, i, f, x) * g * norm[i] * noiseKeep[i] * noiseTrim * onsetGain;
            bstep[i] = (target - bandAmp[i]) / n;
            loud += target / norm[i];
            if (target > kInaudible || bandAmp[i] > kInaudible) heard[i / 4] = true;
        }
        float white[32];
        for (int k = 0; k < n; ++k) white[k] = random();
        for (int i = 0; i < bandGroups * 4; i += 4) {
            if (!heard[i / 4]) continue;
            F4 s1 = F4::load(z1 + i), s2 = F4::load(z2 + i), e = F4::load(bandAmp + i);
            const F4 bb = F4::load(nb0 + i), p1 = F4::load(na1 + i), p2 = F4::load(na2 + i), d = F4::load(bstep + i);
            float px1 = x1, px2 = x2;
            for (int k = 0; k < n; ++k) {
                const F4 y = bb * F4::set(white[k] - px2) - p1 * s1 - p2 * s2;
                px2 = px1; px1 = white[k]; s2 = s1; s1 = y; e = e + d;
                const F4 o = y * e;
                (F4::load(acc[0][k]) + o).store(acc[0][k]);
                (F4::load(acc[1][k]) + o).store(acc[1][k]);
            }
            s1.store(z1 + i); s2.store(z2 + i); e.store(bandAmp + i);
        }
        x2 = n > 1 ? white[n - 2] : x1; x1 = white[n - 1];
    }
    const SpecPatch* patch = nullptr;
    const Design* design = nullptr;
    Variation var;
    double noteHz = 440;
    float shape[kMaxPartials], bankNorm[kBands];
    const SpecNote *a = nullptr, *b = nullptr, *main = nullptr;
    double sr = 48000, t = 0, base = 1;
    float gain = 1, mix = 0, releaseGain = 1, fade = 1, fadeStep = 0, x1 = 0, x2 = 0;
    int count = 0, groups = 0, bandGroups = 0;
    // Cymbals: a smooth noise band is a hiss. Part of the upper bands is played as many ringing modes at fixed frequencies instead.
    static constexpr int kHfBand = 13;   // 45 Hz * 1.36^13 = 2.5 kHz
    static constexpr int kModes = 136, kModesPerBand = 12, kFirstModeBand = 9;
    int modes = 0, modeGroups = 0;
public:
    float noiseTrim = 1;                 // the NOISE knob: scale of the analysed noise (set by the synth for every block)
private:
    float modeShare = 0, noiseKeep[kBands];
    float mre[kModes], mim[kModes], mamp[kModes], mfreq[kModes], mflut[kModes], mrate[kModes], mpan[kModes], mgain[kModes];
    uint8_t mband[kModes];
    uint32_t rng = 1;
    float re[kMaxPartials], im[kMaxPartials], amp[kMaxPartials], pan[kMaxPartials], wobble[kMaxPartials], speed[kMaxPartials];
    float z1[kBands], z2[kBands], bandAmp[kBands], nb0[kBands], na1[kBands], na2[kBands], norm[kBands];

    float random() { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return (float)(rng / 2147483648.0 - 1.0); }

    static constexpr float kInaudible = 2e-5f;

    // amplitude of an envelope code, from a table
    static float decode(float code) {
        static const std::array<float, 257> table = [] {
            std::array<float, 257> v {};
            for (int i = 1; i < 257; ++i) v[(size_t)i] = std::pow(10.f, (i * .5f - 120) / 20);
            return v;
        }();
        const int i = (int)code;
        return table[(size_t)i] + (table[(size_t)i + 1] - table[(size_t)i]) * (code - (float)i);
    }

    // sine of a phase given in turns, parabolic: good enough for slow level wobble
    static float wave(float turns) {
        float x = turns - std::floor(turns) - .5f;
        return x * (std::fabs(x) * 16 - 8);
    }

    // cos and sin of four rotation angles (0 .. 2.9 rad) through their half angles
    static void rotation(const float* angle, float* c, float* s) {
        const F4 h = F4::load(angle) * F4::set(.5f), q = h * h, one = F4::set(1);
        const F4 sh = h * (one - q * F4::set(1 / 6.f) * (one - q * F4::set(1 / 20.f) * (one - q * F4::set(1 / 42.f) * (one - q * F4::set(1 / 72.f)))));
        const F4 ch = one - q * F4::set(1 / 2.f) * (one - q * F4::set(1 / 12.f) * (one - q * F4::set(1 / 30.f) * (one - q * F4::set(1 / 56.f) * (one - q * F4::set(1 / 90.f)))));
        (one - F4::set(2) * sh * sh).store(c);
        (F4::set(2) * sh * ch).store(s);
    }

    // envelope value of one partial or band, blended between velocity layers (in dB) and frames
    float value(const uint8_t* const Source::* table, int index, int f, float x) const {
        if (table == &Source::amp && (index >= a->partials || index >= b->partials)) {
            if (index >= main->partials) return 0;
            const uint8_t* m = main->amp + index * kFrames + f;
            return decode(m[0] * (1 - x) + m[1] * x);
        }
        const uint8_t* p = a->*table + index * kFrames + f;
        const uint8_t* q = b->*table + index * kFrames + f;
        const float u = p[0] * (1 - x) + p[1] * x, v = q[0] * (1 - x) + q[1] * x;
        return decode(u + (v - u) * mix);
    }
};
} // namespace fmvst
