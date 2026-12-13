// 16-part multitimbral synth. Call order per audio block: MIDI events, then render().
#pragma once
#include "Drums.h"
#include "Effects.h"
#include "../piano/Piano.h"
#include <array>

namespace fmvst {
class Synth {
public:
    static constexpr int kVoices = 64, kDrumVoices = 24, kPianoVoices = 40;

    PianoTone tone;                  // piano voicing, may change between blocks

    void prepare(double newRate) {
        rate = newRate;
        for (auto& v : voices) v.prepare(rate);
        for (auto& d : drums) d.prepare(rate);
        for (auto& v : piano) v.prepare(rate);
        sympathetic.prepare(rate);
        chorus.prepare(rate); reverb.prepare(rate);
        tick = 0;
        parts = {};
    }

    void noteOn(int ch, int note, int velocity) {
        if (velocity <= 0) { noteOff(ch, note); return; }
        ++stamp;
        if (ch == 9) {
            if (note < 35 || note > 81) return;
            if (note == 42 || note == 44 || note == 46)          // hi-hat choke group
                for (auto& d : drums) if (d.active && d.note == 46) d.stop();
            allocate(drums).start(note, velocity, stamp);
        } else if (parts[ch].program == 0) {
            for (auto& v : piano) if (v.active && v.channel == ch && v.note == note) v.retrigger();
            allocate(piano).start(ch, note, velocity, tone, stamp);
        } else
            allocate(voices).start(ch, note, velocity, gmPatch(parts[ch].program), stamp);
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
            if (ch == 9) for (auto& d : drums) d.active = false;
            else {
                for (auto& v : voices) if (v.channel == ch) v.active = false;
                for (auto& v : piano) if (v.channel == ch) v.active = false;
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
        for (int i = 0; i < count; ++i) {
            float l = 0, r = 0, cs = 0, rs = 0;
            auto mix = [&](float s, int ch, float patchChorus, float patchReverb) {
                const auto& p = parts[ch];
                s *= p.volume * p.volume * p.expression * p.expression;
                l += s * std::cos(p.pan * 1.5707963f); r += s * std::sin(p.pan * 1.5707963f);
                cs += s * std::min(1.f, patchChorus + p.chorus);
                rs += s * std::min(1.f, patchReverb + p.reverb);
            };
            for (auto& v : voices) if (v.active) {
                const auto& p = parts[v.channel];
                const float s = v.render(p.bend, p.mod);
                mix(s, v.channel, v.patch->chorus, v.patch->reverb);
            }
            for (auto& d : drums) if (d.active) mix(d.render(), 9, 0, .12f);
            if ((tick++ & 63) == 0) updateDampers();
            float pl = 0, pr = 0, send = 0;
            for (auto& v : piano) if (v.active) {
                const auto& p = parts[v.channel];
                float a, b; v.render(a, b);
                const float g = p.volume * p.volume * p.expression * p.expression * .6f;
                a *= g * std::min(1.f, 2 - 2 * p.pan); b *= g * std::min(1.f, 2 * p.pan);
                pl += a; pr += b;
                send += (a + b) * .5f * p.reverb;
            }
            sympathetic.process((pl + pr) * .5f, tone.resonance * 1.6f, pl, pr);
            l += pl; r += pr;
            rs += send + (pl + pr) * .5f * (.05f + .5f * tone.space);
            chorus.process(cs, l, r);
            reverb.process(rs, l, r);
            left[i] = std::tanh(l); right[i] = std::tanh(r);
        }
    }

private:
    struct Part {
        int program = 0, range = 2, rpnMsb = 127, rpnLsb = 127;
        bool pedal = false;
        double wheel = 0, bend = 1;
        float mod = 0, volume = 100 / 127.f, expression = 1, pan = .5f, reverb = 0, chorus = 0;
    };

    void updateDampers() {
        std::array<bool, 128> up {};
        bool pedal = false;
        for (int ch = 0; ch < 16; ++ch) pedal |= ch != 9 && parts[ch].program == 0 && parts[ch].pedal;
        for (const auto& v : piano) if (v.active && (v.held || v.sustained)) up[(size_t)v.note] = true;
        sympathetic.update([&](int n) { return pedal || up[(size_t)n]; });
    }

    template <class Pool> static typename Pool::value_type& allocate(Pool& pool) {
        for (auto& v : pool) if (!v.active) return v;
        return *std::min_element(pool.begin(), pool.end(), [](const auto& a, const auto& b) { return a.age < b.age; });
    }
    void updateBend(int ch) { parts[ch].bend = std::pow(2.0, parts[ch].wheel * parts[ch].range / 12.0); }

    std::array<Voice, kVoices> voices;
    std::array<DrumVoice, kDrumVoices> drums;
    std::array<Part, 16> parts;
    std::array<PianoVoice, kPianoVoices> piano;
    Sympathetic sympathetic;
    Chorus chorus;
    Reverb reverb;
    uint64_t stamp = 0;
    unsigned tick = 0;
    double rate = 48000;
};
} // namespace fmvst
