// 16-part multitimbral synth. Call order per audio block: MIDI events, then render().
#pragma once
#include "Drums.h"
#include "Effects.h"
#include <array>

namespace fmvst {
class Synth {
public:
    static constexpr int kVoices = 64, kDrumVoices = 24;

    void prepare(double rate) {
        for (auto& v : voices) v.prepare(rate);
        for (auto& d : drums) d.prepare(rate);
        chorus.prepare(rate); reverb.prepare(rate);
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
        } else
            allocate(voices).start(ch, note, velocity, gmPatch(parts[ch].program), stamp);
    }

    void noteOff(int ch, int note) {
        if (ch == 9) return;
        for (auto& v : voices)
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
            if (!p.pedal) for (auto& v : voices) if (v.channel == ch) v.sustained = false;
            break;
        case 120:
            if (ch == 9) for (auto& d : drums) d.active = false;
            else for (auto& v : voices) if (v.channel == ch) v.active = false;
            break;
        case 121: p.mod = 0; p.expression = 1; p.wheel = 0; p.rpnMsb = p.rpnLsb = 127; updateBend(ch); controller(ch, 64, 0); break;
        case 123: for (auto& v : voices) if (v.channel == ch) { v.held = false; v.sustained = false; } break;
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

    template <class Pool> static typename Pool::value_type& allocate(Pool& pool) {
        for (auto& v : pool) if (!v.active) return v;
        return *std::min_element(pool.begin(), pool.end(), [](const auto& a, const auto& b) { return a.age < b.age; });
    }
    void updateBend(int ch) { parts[ch].bend = std::pow(2.0, parts[ch].wheel * parts[ch].range / 12.0); }

    std::array<Voice, kVoices> voices;
    std::array<DrumVoice, kDrumVoices> drums;
    std::array<Part, 16> parts;
    Chorus chorus;
    Reverb reverb;
    uint64_t stamp = 0;
};
} // namespace fmvst
