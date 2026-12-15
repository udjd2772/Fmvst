// 16-part multitimbral synth, 256-voice polyphony. Call order per audio block: MIDI events, then render().
#pragma once
#include "Drums.h"
#include "Effects.h"
#include "../piano/Piano.h"
#include "../spectral/Spectral.h"
#include "../bank/Variations.h"
#include "Designs.h"
#include <atomic>
#include <array>

namespace fmvst {
class Synth {
public:
    static constexpr int kPolyphony = 256;
    static constexpr int kSlots = kPolyphony + 32;       // spare slots let stolen voices fade out
    static constexpr int kDrumSlots = 64;

    PianoTone tone;                  // piano voicing, may change between blocks

    // Keeps programs and controllers, so a host restarting audio does not change the sounds.
    void prepare(double newRate) {
        rate = newRate;
        for (auto& v : piano) v.prepare(rate);
        for (auto& d : drums) d.prepare(rate);
        for (auto& v : spec) v.prepare(rate);
        prepareSympathetic();
        chorus.prepare(rate); reverb.prepare(rate);
        hall.prepare(rate, 4.2, 3200);             // long, dark tail for the concert piano
        limit = 0; tick = 0; clock = 0;
        for (int i = 0; i < 16; ++i) parts[(size_t)i].struck = parts[(size_t)i].quiet = -1;
        release = (float)std::exp(-1.0 / (.12 * rate));
    }

    void reset() {                   // GM system on
        for (int ch = 0; ch < 16; ++ch) parts[ch] = {};
        prepare(rate);
    }

    void noteOn(int ch, int note, int velocity) {
        if (velocity <= 0) { noteOff(ch, note); return; }
        ++stamp;
        if (ch == 9) { drumOn(note, velocity); return; }
        const int program = parts[ch].program;
        const Kind& kind = kindOf(parts[ch].bank);
        const long long since = parts[ch].struck < 0 ? (1LL << 40) : clock - parts[ch].struck;
        const int before = parts[ch].last;
        slide(ch, program, note);
        const int struck = std::clamp((int)std::lround(velocity * kind.velocity), 1, 127);
        parts[ch].velocity[(size_t)note] = (uint8_t)struck;
        if (program <= 2) {
            for (auto& v : piano) if (v.active && v.channel == ch && v.note == note) v.retrigger();
            PianoTone voiced = tone;              // the piano takes a variation through its voicing
            voiced.brightness = std::clamp(voiced.brightness + .13f * kind.voice.tilt, 0.f, 1.f);
            voiced.warmth = std::clamp(voiced.warmth - .08f * kind.voice.tilt, 0.f, 1.f);
            voiced.space = std::clamp(voiced.space + kind.reverb, 0.f, 1.f);
            if (kind.voice.release > 1) voiced.resonance = std::min(1.f, voiced.resonance + .3f);
            makeRoom();
            slot(piano).start(ch, note, struck, voiced, stamp, program);
            if (kind.layer > 0) {                 // pianos have one voice per key: the layer is a second hammer
                const int other = note + (kind.layerRatio > 1.5f ? 12 : 0);
                if (other != note && other < 128) {
                    makeRoom();
                    slot(piano).start(ch, other, std::max(1, (int)(struck * .6f)), voiced, stamp + 1, program);
                }
            }
            return;
        }
        for (auto& v : spec) if (v.active && v.channel == ch && v.note == note) { v.held = v.sustained = false; }
        Variation vary = kind.voice;
        // playing legato: a note that starts while another is held does not begin again with its attack
        const bool line = (program >= 40 && program <= 44) || (program >= 56 && program <= 79);
        if (line)
            for (const auto& v : spec)
                if (v.active && v.held && v.channel == ch && v.note != note && std::abs(v.note - note) <= 9) { vary.skip = .07f; vary.attack = .035f; break; }
        // a hammer-on or pull-off: a quick neighbouring note on a guitar is not picked
        if (program >= 24 && program <= 31 && since < (long long)(.22 * rate) && std::abs(note - before) >= 1 && std::abs(note - before) <= 4) {
            vary.skip = .025f; vary.gain *= .62f;
        }
        startVoice(ch, note, struck, program, vary, kind.articulation);
        if (kind.layer > 0) {
            Variation extra = vary;
            extra.pitch = kind.layerRatio; extra.pan = kind.layerPan; extra.gain = kind.layer;
            ++stamp;
            startVoice(ch, note, struck, program, extra, kind.articulation);
        }
    }

    void noteOff(int ch, int note) {
        if (ch == 9) return;
        for (auto& v : piano)
            if (v.active && v.held && v.channel == ch && v.note == note) { v.sustained = parts[ch].pedal; v.release(); }
        bool released = false;
        for (auto& v : spec)
            if (v.active && v.held && v.channel == ch && v.note == note) {
                v.sustained = parts[ch].pedal; v.release(); released = v.level > .004f;
            }
        parts[ch].quiet = clock;
        // the finger leaving a string, the jack falling back onto it
        const int program = parts[ch].program;
        const SpecPatch* noise = program >= 24 && program <= 31 ? &kGuitarRelease
                               : program >= 32 && program <= 37 ? &kBassRelease
                               : program == 6 || program == 7 ? &kKeyRelease : nullptr;
        if (noise && released && !parts[ch].pedal) playNoise(ch, *noise, parts[ch].velocity[(size_t)note]);
    }

    void programChange(int ch, int program) { parts[ch].program = program & 127; }
    int program(int ch) const { return parts[ch].program; }
    void pitchWheel(int ch, int value) { parts[ch].wheel = (value - 8192) / 8192.0; updateBend(ch); }

    int activeVoices() const {
        int n = 0;
        for (const auto& v : piano) n += v.active && !v.dying;
        for (const auto& v : drums) n += v.active && !v.dying;
        for (const auto& v : spec) n += v.active && !v.dying;
        return n;
    }

    void controller(int ch, int cc, int value) {
        auto& p = parts[ch];
        const float x = value / 127.f;
        switch (cc) {
        case 0: p.bank = value; break;
        case 1: p.mod = x; break;
        case 7: p.volume = x; break;
        case 10: p.pan = x; break;
        case 11: p.expression = x; break;
        case 91: p.reverb = x; break;
        case 93: p.chorus = x; break;
        case 6: if (p.rpnMsb == 0 && p.rpnLsb == 0) { p.range = value; updateBend(ch); } break;
        case 98: case 99: p.rpnMsb = p.rpnLsb = 127; break;
        case 100: p.rpnLsb = value; break;
        case 101: p.rpnMsb = value; break;
        case 64:
            p.pedal = value >= 64;
            if (!p.pedal) {
                for (auto& v : piano) if (v.channel == ch) v.sustained = false;
                for (auto& v : spec) if (v.channel == ch) v.sustained = false;
            }
            break;
        case 120:
            for (auto& v : spec) if (v.channel == ch) v.kill();
            if (ch == 9) for (auto& d : drums) d.kill();
            else {
                for (auto& v : piano) if (v.channel == ch) v.kill();
                prepareSympathetic();
            }
            break;
        case 121: p.mod = 0; p.expression = 1; p.wheel = 0; p.rpnMsb = p.rpnLsb = 127; updateBend(ch); controller(ch, 64, 0); break;
        case 123:
            for (auto& v : piano) if (v.channel == ch) { v.held = false; v.sustained = false; }
            for (auto& v : spec) if (v.channel == ch) { v.held = false; v.sustained = false; }
            break;
        default: break;
        }
    }

    float userTone = 0, userAttack = 0, userRelease = 1;   // editing knobs: dB per octave, seconds, factor
    float master = 1;                                    // output volume, 0..1.25
    std::array<std::atomic<float>, 16> meter {};         // recent peak of each part, for the display

    int bankOf(int ch) const { return parts[(size_t)ch].bank; }
    int volumeOf(int ch) const { return (int)std::lround(parts[(size_t)ch].volume * 127); }

    void render(float* left, float* right, int count) {
        while (count > 0) {
            const int n = std::min(count, kChunk);
            chunk(left, right, n);
            left += n; right += n; count -= n;
        }
    }

private:
    struct Part {
        int program = 0, range = 2, rpnMsb = 127, rpnLsb = 127;
        bool pedal = false;
        int bank = 0, last = -100;               // bank select; the key played before, for the sliding hand
        long long struck = -1, quiet = -1;       // sample times of the latest note on and note off
        std::array<uint8_t, 128> velocity {};
        double wheel = 0, bend = 1;
        float mod = 0, volume = 100 / 127.f, expression = 1, pan = .5f, reverb = 0, chorus = 0;
    };

    void drumOn(int note, int velocity) {
        // kits (program change on channel 10): 8 room, 16 power, 32 jazz, 48 orchestra
        if (note == 42 || note == 44 || note == 46) {        // hi-hat choke group
            for (auto& d : drums) if (d.active && d.note == 46) d.stop();
            for (auto& v : spec) if (v.active && v.channel == 9 && v.note == 46) v.kill();
        }
        if (const SpecPatch* sample = spectralDrum(note)) {
            Variation kit;
            const int program = parts[9].program;
            const bool low = note == 35 || note == 36 || note == 38 || note == 40 || (note >= 41 && note <= 50 && note % 2 == 1) || note == 48 || note == 50;
            if (program >= 16 && program < 24 && low) { kit.gain = 1.25f; kit.pitch = .92f; kit.decay = .75f; }
            else if (program >= 32 && program < 40) { kit.tilt = -1.5f; kit.gain = .85f; if (low) kit.pitch = 1.07f; }
            else if (program >= 48 && program < 56 && low) { kit.pitch = .9f; kit.decay = .65f; }
            makeRoom();
            auto& voice = slot(spec);
            voice.start(9, note, velocity, *sample, -1, stamp, kit, nextRound[(size_t)note]++);
        } else if (note >= 35 && note <= 81) {
            makeRoom();
            slot(drums).start(note, velocity, stamp);
        }
    }

    void startVoice(int ch, int note, int velocity, int program, Variation variation, bool articulation = false) {
        // the editing knobs of the display apply to every sound but the pianos
        variation.tilt += userTone; variation.attack = std::max(variation.attack, userAttack); variation.release *= userRelease;
        if (const Design* design = designFor(program)) {
            makeRoom();
            slot(spec).startDesign(ch, note, velocity, *design, program, stamp, variation);
        } else if (const SpecPatch* patch = (articulation ? spectralPatch(program + 200) : nullptr) ? spectralPatch(program + 200) : spectralPatch(program)) {
            makeRoom();
            slot(spec).start(ch, note, velocity, *patch, program, stamp, variation);
        }
    }

    // A very short extra voice without a key of its own.
    void playNoise(int ch, const SpecPatch& noise, int velocity) {
        makeRoom();
        ++stamp;
        auto& v = slot(spec);
        v.start(ch, 60, std::max(20, velocity), noise, -1, stamp, {}, noiseRound++);
        v.note = -1; v.held = false;
    }

    // Guitar and bass: moving the hand to another position sometimes squeaks along the wound strings.
    void slide(int ch, int program, int note) {
        auto& p = parts[ch];
        const bool guitar = program >= 24 && program <= 28, bass = program >= 33 && program <= 35;
        const int jump = std::abs(note - p.last);
        const bool apart = p.struck >= 0 && clock - p.struck > (long long)(.12 * rate);     // not inside a chord
        const bool soon = p.quiet >= 0 && clock - p.quiet < (long long)(.6 * rate);
        if ((guitar || bass) && apart && soon && jump >= 3 && jump <= 14 && (stamp * 2654435761u >> 16) % 5 == 0)
            playNoise(ch, guitar ? kGuitarSlide : kBassSlide, 70);
        p.last = note;
        p.struck = clock;
    }

    void chunk(float* left, float* right, int n) {
        float l[kChunk] = {}, r[kChunk] = {}, cs[kChunk] = {}, rs[kChunk] = {}, mono[kChunk];
        float gainL[16], gainR[16], peaks[16] = {};
        for (int ch = 0; ch < 16; ++ch) {
            const auto& p = parts[ch];
            const float g = p.volume * p.volume * p.expression * p.expression;
            gainL[ch] = g * std::cos(p.pan * 1.5707963f); gainR[ch] = g * std::sin(p.pan * 1.5707963f);
        }
        auto mix = [&](int ch, float level, float patchChorus, float patchReverb) {
            const float c = std::min(1.f, patchChorus + parts[ch].chorus), v = std::min(1.f, patchReverb + parts[ch].reverb);
            const float a = gainL[ch] * level, b = gainR[ch] * level;
            for (int k = 0; k < n; ++k) {
                const float s = mono[k];
                l[k] += s * a; r[k] += s * b;
                peaks[ch] = std::max(peaks[ch], std::fabs(s) * std::max(a, b));
                const float send = s * (a + b) * .5f;
                cs[k] += send * c; rs[k] += send * v;
            }
        };
        for (auto& d : drums) if (d.active) {
            for (int k = 0; k < n; ++k) mono[k] = d.active ? d.render() : 0.f;
            mix(9, 1.f, 0, .12f);
        }

        for (auto& v : spec) if (v.active) {
            float a[kChunk] = {}, b[kChunk] = {};
            const auto& p = parts[v.channel];
            v.render(a, b, n, p.bend, p.mod);
            const float g = p.volume * p.volume * p.expression * p.expression;
            const float gl = g * std::min(1.f, 2 - 2 * p.pan), gr = g * std::min(1.f, 2 * p.pan);
            const Kind& kind = kindOf(v.channel == 9 ? 0 : p.bank);
            const float room = std::min(1.f, (v.channel == 9 ? (p.program >= 8 && p.program < 16 ? .32f : .10f) : .16f) + p.reverb + kind.reverb);
            const float ch = std::min(1.f, p.chorus + kind.chorus);
            for (int k = 0; k < n; ++k) {
                const float x = a[k] * gl, y = b[k] * gr;
                l[k] += x; r[k] += y;
                peaks[v.channel] = std::max(peaks[v.channel], std::max(std::fabs(x), std::fabs(y)));
                rs[k] += (x + y) * .5f * room; cs[k] += (x + y) * .5f * ch;
            }
        }

        clock += n;
        for (int ch = 0; ch < 16; ++ch) {
            const float old = meter[(size_t)ch].load(std::memory_order_relaxed);
            meter[(size_t)ch].store(std::max(peaks[ch], old * std::pow(.93f, n / 128.f)), std::memory_order_relaxed);
        }
        if (tick++ % 4 == 0) updateDampers();
        // piano buses: 0 concert, 1 bright (own strings and room send), 2 CP80 (dry stage piano)
        float pl[3][kChunk] = {}, pr[3][kChunk] = {}, send[3] = {0, 0, 0}, hs[kChunk] = {}, chorusSend = 0;
        for (auto& v : piano) if (v.active) {
            float a[kChunk] = {}, b[kChunk] = {};
            v.render(a, b, n);
            const auto& p = parts[v.channel];
            const int bus = v.voicing;
            if (bus == 2) chorusSend = std::max(chorusSend, p.chorus);
            const float g = p.volume * p.volume * p.expression * p.expression * .55f;
            const float gl = g * std::min(1.f, 2 - 2 * p.pan), gr = g * std::min(1.f, 2 * p.pan);
            for (int k = 0; k < n; ++k) {
                pl[bus][k] += a[k] * gl; pr[bus][k] += b[k] * gr;
                peaks[v.channel] = std::max(peaks[v.channel], std::max(std::fabs(a[k] * gl), std::fabs(b[k] * gr)));
            }
            send[bus] = std::max(send[bus], p.reverb);
        }
        sympathetic[0].process(tone.resonance * 3.6f, pl[0], pr[0], n);
        sympathetic[1].process(tone.resonance * 1.6f, pl[1], pr[1], n);
        for (int k = 0; k < n; ++k) {
            l[k] += pl[0][k] + pl[1][k] + pl[2][k]; r[k] += pr[0][k] + pr[1][k] + pr[2][k];
            const float cp = (pl[2][k] + pr[2][k]) * .5f;
            cs[k] += cp * chorusSend;
            hs[k] = (pl[0][k] + pr[0][k]) * .5f * (.2f + .75f * tone.space + send[0]);
            rs[k] += (pl[1][k] + pr[1][k]) * .5f * (.05f + .5f * tone.space + send[1]) + cp * (.22f * tone.space + send[2]);
            hall.process(hs[k], l[k], r[k]);
            chorus.process(cs[k], l[k], r[k]);
            reverb.process(rs[k], l[k], r[k]);
            l[k] *= master; r[k] *= master;
            // peak limiter: loud passages are turned down instead of being distorted
            const float peak = std::max(std::fabs(l[k]), std::fabs(r[k]));
            limit = std::max(peak, limit * release);
            const float g = limit > .9f ? .9f / limit : 1.f;
            left[k] = l[k] * g; right[k] = r[k] * g;
        }
    }

    // Before a new note: keep at most kPolyphony sounding voices by fading the least audible one.
    void makeRoom() {
        if (activeVoices() < kPolyphony) return;
        float best = 1e30f;
        PianoVoice* p = nullptr; DrumVoice* d = nullptr; SpecVoice* q = nullptr;
        auto score = [this](float level, uint64_t age, bool ringing) {
            return (level + 1e-5f) * (ringing ? 4.f : 1.f) / (1.f + .002f * (float)(stamp - age));
        };
        for (auto& x : piano) if (x.active && !x.dying) { const float s = score(x.level, x.age, x.held); if (s < best) { best = s; p = &x; d = nullptr; } }
        for (auto& x : drums) if (x.active && !x.dying) { const float s = score(x.level, x.age, false); if (s < best) { best = s; d = &x; p = nullptr; } }
        for (auto& x : spec) if (x.active && !x.dying) { const float s = score(x.level, x.age, x.held); if (s < best) { best = s; q = &x; p = nullptr; d = nullptr; } }
        if (q) q->kill(); else if (p) p->kill(); else if (d) d->kill();
    }

    template <class Pool> static typename Pool::value_type& slot(Pool& pool) {
        for (auto& v : pool) if (!v.active) return v;
        auto* best = &pool[0];
        for (auto& v : pool)
            if ((v.dying && !best->dying) || (v.dying == best->dying && v.level < best->level)) best = &v;
        return *best;
    }

    void prepareSympathetic() {
        sympathetic[0].prepare(rate, 1.7);
        sympathetic[1].prepare(rate);
    }

    void updateDampers() {
        for (int bus = 0; bus < 2; ++bus) {
            std::array<bool, 128> up {};
            bool pedal = false;
            for (int ch = 0; ch < 16; ++ch) pedal |= ch != 9 && parts[ch].program == bus && parts[ch].pedal;
            for (const auto& v : piano) if (v.active && v.voicing == bus && (v.held || v.sustained)) up[(size_t)v.note] = true;
            sympathetic[bus].update([&](int n) { return pedal || up[(size_t)n]; });
        }
    }

    void updateBend(int ch) { parts[ch].bend = std::pow(2.0, parts[ch].wheel * parts[ch].range / 12.0); }

    std::array<PianoVoice, kSlots> piano;
    std::array<SpecVoice, kSlots> spec;
    std::array<DrumVoice, kDrumSlots> drums;
    std::array<Part, 16> parts;
    std::array<Sympathetic, 2> sympathetic;
    Chorus chorus;
    Reverb reverb, hall;
    uint64_t stamp = 0;
    long long clock = 0;
    std::array<int, 128> nextRound {};
    int noiseRound = 0;
    unsigned tick = 0;
    float limit = 0, release = .9998f;
    double rate = 48000;
};
} // namespace fmvst
