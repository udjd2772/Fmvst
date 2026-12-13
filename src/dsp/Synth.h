// 16-part multitimbral synth, 256-voice polyphony. Call order per audio block: MIDI events, then render().
#pragma once
#include "Drums.h"
#include "Effects.h"
#include "../piano/Piano.h"
#include "../bank/Loudness.h"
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
        for (auto& v : voices) v.prepare(rate);
        for (auto& v : piano) v.prepare(rate);
        for (auto& d : drums) d.prepare(rate);
        sympathetic.prepare(rate);
        chorus.prepare(rate); reverb.prepare(rate);
        limit = 0; tick = 0;
        release = (float)std::exp(-1.0 / (.12 * rate));
    }

    void reset() {                   // GM system on
        for (int ch = 0; ch < 16; ++ch) parts[ch] = {};
        prepare(rate);
    }

    void noteOn(int ch, int note, int velocity) {
        if (velocity <= 0) { noteOff(ch, note); return; }
        ++stamp;
        if (ch == 9) {
            if (note < 35 || note > 81) return;
            if (note == 42 || note == 44 || note == 46)          // hi-hat choke group
                for (auto& d : drums) if (d.active && d.note == 46) d.stop();
            makeRoom();
            slot(drums).start(note, velocity, stamp);
        } else if (parts[ch].program == 0) {
            for (auto& v : piano) if (v.active && v.channel == ch && v.note == note) v.retrigger();
            makeRoom();
            slot(piano).start(ch, note, velocity, tone, stamp);
        } else {
            for (auto& v : voices) if (v.active && v.channel == ch && v.note == note) { v.held = v.sustained = false; }
            makeRoom();
            slot(voices).start(ch, note, velocity, gmPatch(parts[ch].program), stamp);
        }
    }

    void noteOff(int ch, int note) {
        if (ch == 9) return;
        for (auto& v : voices)
            if (v.active && v.held && v.channel == ch && v.note == note) { v.sustained = parts[ch].pedal; v.release(); }
        for (auto& v : piano)
            if (v.active && v.held && v.channel == ch && v.note == note) { v.sustained = parts[ch].pedal; v.release(); }
    }

    void programChange(int ch, int program) { parts[ch].program = program & 127; }
    int program(int ch) const { return parts[ch].program; }
    void pitchWheel(int ch, int value) { parts[ch].wheel = (value - 8192) / 8192.0; updateBend(ch); }

    int activeVoices() const {
        int n = 0;
        for (const auto& v : voices) n += v.active && !v.dying;
        for (const auto& v : piano) n += v.active && !v.dying;
        for (const auto& v : drums) n += v.active && !v.dying;
        return n;
    }

    void controller(int ch, int cc, int value) {
        auto& p = parts[ch];
        const float x = value / 127.f;
        switch (cc) {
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
                for (auto& v : voices) if (v.channel == ch) v.sustained = false;
                for (auto& v : piano) if (v.channel == ch) v.sustained = false;
            }
            break;
        case 120:
            if (ch == 9) for (auto& d : drums) d.kill();
            else {
                for (auto& v : voices) if (v.channel == ch) v.kill();
                for (auto& v : piano) if (v.channel == ch) v.kill();
                sympathetic.prepare(rate);
            }
            break;
        case 121: p.mod = 0; p.expression = 1; p.wheel = 0; p.rpnMsb = p.rpnLsb = 127; updateBend(ch); controller(ch, 64, 0); break;
        case 123:
            for (auto& v : voices) if (v.channel == ch) { v.held = false; v.sustained = false; }
            for (auto& v : piano) if (v.channel == ch) { v.held = false; v.sustained = false; }
            break;
        default: break;
        }
    }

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
        double wheel = 0, bend = 1;
        float mod = 0, volume = 100 / 127.f, expression = 1, pan = .5f, reverb = 0, chorus = 0;
    };

    void chunk(float* left, float* right, int n) {
        float l[kChunk] = {}, r[kChunk] = {}, cs[kChunk] = {}, rs[kChunk] = {}, pl[kChunk] = {}, pr[kChunk] = {}, mono[kChunk];
        float gainL[16], gainR[16];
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
                const float send = s * (a + b) * .5f;
                cs[k] += send * c; rs[k] += send * v;
            }
        };
        for (auto& v : voices) if (v.active) {
            const auto& p = parts[v.channel];
            const int program = (int)(v.patch - &gmPatch(0));
            v.render(mono, n, p.bend, p.mod);
            mix(v.channel, kProgramGain[program], v.patch->chorus, v.patch->reverb);
        }
        for (auto& d : drums) if (d.active) {
            for (int k = 0; k < n; ++k) mono[k] = d.active ? d.render() : 0.f;
            mix(9, 1.f, 0, .12f);
        }

        if (tick++ % 4 == 0) updateDampers();
        float send = 0;
        for (auto& v : piano) if (v.active) {
            float a[kChunk] = {}, b[kChunk] = {};
            v.render(a, b, n);
            const auto& p = parts[v.channel];
            const float g = p.volume * p.volume * p.expression * p.expression * .55f;
            const float gl = g * std::min(1.f, 2 - 2 * p.pan), gr = g * std::min(1.f, 2 * p.pan);
            for (int k = 0; k < n; ++k) { pl[k] += a[k] * gl; pr[k] += b[k] * gr; }
            send = std::max(send, p.reverb);
        }
        sympathetic.process(tone.resonance * 1.6f, pl, pr, n);
        for (int k = 0; k < n; ++k) {
            l[k] += pl[k]; r[k] += pr[k];
            rs[k] += (pl[k] + pr[k]) * .5f * (.05f + .5f * tone.space + send);
            chorus.process(cs[k], l[k], r[k]);
            reverb.process(rs[k], l[k], r[k]);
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
        PianoVoice* p = nullptr; Voice* v = nullptr; DrumVoice* d = nullptr;
        auto score = [this](float level, uint64_t age, bool ringing) {
            return (level + 1e-5f) * (ringing ? 4.f : 1.f) / (1.f + .002f * (float)(stamp - age));
        };
        for (auto& x : piano) if (x.active && !x.dying) { const float s = score(x.level, x.age, x.held); if (s < best) { best = s; p = &x; v = nullptr; d = nullptr; } }
        for (auto& x : voices) if (x.active && !x.dying) { const float s = score(x.level, x.age, x.held); if (s < best) { best = s; v = &x; p = nullptr; d = nullptr; } }
        for (auto& x : drums) if (x.active && !x.dying) { const float s = score(x.level, x.age, false); if (s < best) { best = s; d = &x; p = nullptr; v = nullptr; } }
        if (p) p->kill(); else if (v) v->kill(); else if (d) d->kill();
    }

    template <class Pool> static typename Pool::value_type& slot(Pool& pool) {
        for (auto& v : pool) if (!v.active) return v;
        auto* best = &pool[0];
        for (auto& v : pool)
            if ((v.dying && !best->dying) || (v.dying == best->dying && v.level < best->level)) best = &v;
        return *best;
    }

    void updateDampers() {
        std::array<bool, 128> up {};
        bool pedal = false;
        for (int ch = 0; ch < 16; ++ch) pedal |= ch != 9 && parts[ch].program == 0 && parts[ch].pedal;
        for (const auto& v : piano) if (v.active && (v.held || v.sustained)) up[(size_t)v.note] = true;
        sympathetic.update([&](int n) { return pedal || up[(size_t)n]; });
    }

    void updateBend(int ch) { parts[ch].bend = std::pow(2.0, parts[ch].wheel * parts[ch].range / 12.0); }

    std::array<Voice, kSlots> voices;
    std::array<PianoVoice, kSlots> piano;
    std::array<DrumVoice, kDrumSlots> drums;
    std::array<Part, 16> parts;
    Sympathetic sympathetic;
    Chorus chorus;
    Reverb reverb;
    uint64_t stamp = 0;
    unsigned tick = 0;
    float limit = 0, release = .9998f;
    double rate = 48000;
};
} // namespace fmvst
