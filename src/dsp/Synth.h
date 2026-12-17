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
#include <cstdint>

namespace fmvst {
class Synth {
public:
    static constexpr int kPolyphony = 256;
    static constexpr int kSlots = kPolyphony + 32;       // spare slots let stolen voices fade out
    static constexpr int kDrumSlots = 64;

    PianoTone tone;                  // piano voicing, may change between blocks
    std::atomic<int> polyLimit {kPolyphony};   // the most voices that may sound; the host side lowers it when the CPU is short of time

    Synth() { parts[9].drum = true; }

    // Keeps programs and controllers, so a host restarting audio does not change the sounds.
    void prepare(double newRate) {
        rate = newRate;
        for (auto& v : piano) v.prepare(rate);
        for (auto& d : drums) d.prepare(rate);
        for (auto& v : spec) v.prepare(rate);
        prepareSympathetic();
        chorus.prepare(rate); reverb.prepare(rate); echo.prepare(rate); mfx.prepare(rate); mfxOn = false;
        pedalDown.prepare(rate); pedalUp.prepare(rate);
        for (int i = 0; i < 16; ++i) { partEq[(size_t)i].prepare(rate); applyPartEq(i); }
        hall.prepare(rate, 4.2, 3200);             // long, dark tail for the concert piano
        applyEffects();
        limit = 0; tick = 0; clock = 0;
        for (int i = 0; i < 16; ++i) parts[(size_t)i].struck = parts[(size_t)i].quiet = -1;
        release = (float)std::exp(-1.0 / (.12 * rate));
    }

    void reset() {                   // GM system on
        for (int ch = 0; ch < 16; ++ch) parts[ch] = {};
        parts[9].drum = true;
        sysVolume = 1; masterFine = 0; masterCoarse = 0; transpose = 0;
        fx = {}; mpeMembers = 0;
        prepare(rate);
    }

    void noteOn(int ch, int note, int velocity) {
        if ((unsigned)ch > 15u || (unsigned)note > 127u) return;
        if (velocity <= 0) { noteOff(ch, note); return; }
        velocity = std::min(velocity, 127);
        ++stamp;
        auto& part = parts[ch];
        if (part.drum) { drumOn(ch, note, velocity); return; }
        const int program = part.program;
        const Kind& kind = kindOf(part.bank);
        const long long since = part.struck < 0 ? (1LL << 40) : clock - part.struck;
        const int before = part.last;
        slide(ch, program, note);
        const int struck = std::clamp((int)std::lround(velocity * kind.velocity * (part.soft ? .8f : 1.f)), 1, 127);
        part.velocity[(size_t)note] = (uint8_t)struck;
        part.poly[(size_t)note] = 0;
        if (part.sostenuto) part.sost[(size_t)note] = false;       // a key struck after the pedal went down is not caught by it
        const double detune = noteDetune(ch, note);
        // portamento: from the key set by CC 84 (once), otherwise from the note played before
        double glideRatio = 1, glideSeconds = 0;
        {
            const int from = part.portaFrom >= 0 ? part.portaFrom : part.portaLast;
            if (part.portaOn && from >= 0 && from != note) {
                glideRatio = std::pow(2.0, (from - note) / 12.0);
                glideSeconds = .012 + std::pow(part.portaTime / 127.0, 2.0) * 2.4;
            }
            part.portaFrom = -1; part.portaLast = note;
        }
        if (program <= 2) {
            for (auto& v : piano) if (v.active && v.channel == ch && v.note == note) v.retrigger();
            PianoTone voiced = tone;              // the piano takes a variation through its voicing
            voiced.brightness = std::clamp(voiced.brightness + .13f * kind.voice.tilt + (part.brightness - 64) / 127.f * .5f - (part.soft ? .06f : 0.f), 0.f, 1.f);
            voiced.warmth = std::clamp(voiced.warmth - .08f * kind.voice.tilt, 0.f, 1.f);
            voiced.space = std::clamp(voiced.space + kind.reverb, 0.f, 1.f);
            if (kind.voice.release > 1) voiced.resonance = std::min(1.f, voiced.resonance + .3f);
            makeRoom();
            auto& first = slot(piano);
            first.start(ch, note, struck, voiced, stamp, program);
            first.detune = detune; first.glide = glideRatio; first.glideTime = glideSeconds;
            if (kind.layer > 0) {                 // pianos have one voice per key: the layer is a second hammer
                const int other = note + (kind.layerRatio > 1.5f ? 12 : 0);
                if (other != note && other < 128) {
                    makeRoom();
                    auto& second = slot(piano);
                    second.start(ch, other, std::max(1, (int)(struck * .6f)), voiced, stamp + 1, program);
                    second.detune = noteDetune(ch, other); second.glide = glideRatio; second.glideTime = glideSeconds;
                }
            }
            return;
        }
        for (auto& v : spec) if (v.active && v.channel == ch && v.note == note) { v.held = v.sustained = false; }
        Variation vary = kind.voice;
        vary.pitch *= (float)detune;
        vary.glide = (float)glideRatio; vary.glideTime = (float)glideSeconds;
        // sound controllers: brightness (74), release (72), attack (73), decay (75)
        vary.tilt += (part.brightness - 64) / 64.f * 3.f - (part.soft ? .8f : 0.f);
        vary.release *= std::pow(2.f, (part.releaseTime - 64) / 32.f);
        vary.decay *= std::pow(2.f, (64 - part.decayTime) / 48.f);
        if (part.attackTime > 64) vary.attack = std::max(vary.attack, (part.attackTime - 64) / 63.f * .5f);
        // playing legato: a note that starts while another is held does not begin again with its attack
        const bool line = (program >= 40 && program <= 44) || (program >= 56 && program <= 79);
        if (line)
            for (const auto& v : spec)
                if (v.active && v.held && v.channel == ch && v.note != note && std::abs(v.note - note) <= 9) { vary.skip = .07f; vary.attack = std::max(vary.attack, .035f); break; }
        // a hammer-on or pull-off: a quick neighbouring note on a guitar is not picked
        if (program >= 24 && program <= 31 && since < (long long)(.22 * rate) && std::abs(note - before) >= 1 && std::abs(note - before) <= 4) {
            vary.skip = .025f; vary.gain *= .62f;
        }
        startVoice(ch, note, struck, program, vary, kind.articulation);
        if (kind.layer > 0) {
            Variation extra = vary;
            extra.pitch *= kind.layerRatio; extra.pan = kind.layerPan; extra.gain = kind.layer;
            ++stamp;
            startVoice(ch, note, struck, program, extra, kind.articulation);
        }
    }

    void noteOff(int ch, int note) {
        if ((unsigned)ch > 15u || (unsigned)note > 127u) return;
        auto& part = parts[ch];
        if (part.drum) return;
        const bool hold = part.pedal || (part.sostenuto && part.sost[(size_t)note]);
        for (auto& v : piano)
            if (v.active && v.held && v.channel == ch && v.note == note) { v.sustained = hold; v.release(); }
        bool released = false;
        for (auto& v : spec)
            if (v.active && v.held && v.channel == ch && v.note == note) {
                v.sustained = hold; v.release(); released = v.level > .004f;
            }
        part.quiet = clock;
        // the finger leaving a string, the jack falling back onto it
        const int program = part.program;
        const SpecPatch* noise = program >= 24 && program <= 31 ? &kGuitarRelease
                               : program >= 32 && program <= 37 ? &kBassRelease
                               : program == 6 || program == 7 ? &kKeyRelease : nullptr;
        if (noise && released && !hold) playNoise(ch, *noise, part.velocity[(size_t)note]);
    }

    void programChange(int ch, int program) {
        if ((unsigned)ch > 15u) return;
        auto& p = parts[ch];
        p.program = program & 127;
        if (mpeMembers > 0 && ch == 0) for (int m = 1; m <= mpeMembers; ++m) programChange(m, program);
        // bank 120 (GM2) and 127 (XG) select percussion, any other bank gives the channel back
        if (p.bank == 120 || p.bank == 127) { p.drum = true; p.bankDrum = true; }
        else if (p.bankDrum) { p.drum = ch == 9; p.bankDrum = false; }
        updateBend(ch);
    }
    int program(int ch) const { return parts[(size_t)ch].program; }
    bool isDrum(int ch) const { return parts[(size_t)ch].drum; }
    void pitchWheel(int ch, int value) {
        if ((unsigned)ch > 15u) return;
        parts[ch].wheel = (std::clamp(value, 0, 16383) - 8192) / 8192.0; updateBend(ch);
        if (mpeMembers > 0 && ch == 0) for (int m = 1; m <= mpeMembers; ++m) updateBend(m);     // the master channel bends every note
    }
    void channelPressure(int ch, int value) { if ((unsigned)ch <= 15u) parts[ch].pressure = std::clamp(value, 0, 127) / 127.f; }
    // Polyphonic pressure: it opens the vibrato of that one key, as channel pressure does for the whole part.
    void polyPressure(int ch, int note, int value) {
        if ((unsigned)ch > 15u || (unsigned)note > 127u) return;
        parts[ch].poly[(size_t)note] = std::clamp(value, 0, 127) / 127.f;
    }

    int activeVoices() const {
        int n = 0;
        for (const auto& v : piano) n += v.active && !v.dying;
        for (const auto& v : drums) n += v.active && !v.dying;
        for (const auto& v : spec) n += v.active && !v.dying;
        return n;
    }

    void controller(int ch, int cc, int value) {
        if ((unsigned)ch > 15u || (unsigned)cc > 127u) return;
        value = std::clamp(value, 0, 127);
        auto& p = parts[ch];
        const float x = value / 127.f;
        if (mpeMembers > 0 && ch == 0 && mpeShared(cc)) for (int m = 1; m <= mpeMembers; ++m) controller(m, cc, value);
        switch (cc) {
        case 0: p.bank = value; break;
        case 32: p.bankLsb = value; break;
        case 1: p.mod = x; break;
        case 102: p.eqLow = value; applyPartEq(ch); break;
        case 103: p.eqHigh = value; applyPartEq(ch); break;
        case 5: p.portaTime = value; break;
        case 65: p.portaOn = value >= 64; break;
        case 84: p.portaFrom = value; break;               // portamento control: the next note slides from this key
        case 94: p.delay = x; break;
        case 7: p.volume = x; break;
        case 10: p.pan = x; break;
        case 11: p.expression = x; break;
        case 91: p.reverb = x; break;
        case 93: p.chorus = x; break;
        case 71: break;                                     // resonance: no filter to apply it to
        case 72: p.releaseTime = value; break;
        case 73: p.attackTime = value; break;
        case 74: p.brightness = value; break;
        case 75: p.decayTime = value; break;
        case 77: p.vibratoDepth = value; break;
        case 6: p.dataMsb = value; dataEntry(ch); break;
        case 38: p.dataLsb = value; dataEntry(ch); break;
        case 96: case 97: dataStep(ch, cc == 96 ? 1 : -1); break;
        case 98: p.mode = 2; p.nrpnLsb = value; p.dataMsb = p.dataLsb = 0; break;
        case 99: p.mode = 2; p.nrpnMsb = value; p.dataMsb = p.dataLsb = 0; break;
        case 100: p.mode = 1; p.rpnLsb = value; p.dataMsb = p.dataLsb = 0; break;
        case 101: p.mode = 1; p.rpnMsb = value; p.dataMsb = p.dataLsb = 0; break;
        case 64: {
            const bool was = p.pedal;
            p.pedal = value >= 64;
            if (!was && p.pedal && !p.drum && p.program <= 2) pedalDown.fire(.05f * p.volume * p.volume, 160, .09);
            if (was && !p.pedal && !p.drum && p.program <= 2) {
                bool ringing = false;
                for (const auto& v : piano) if (v.active && v.channel == ch && !v.held && v.sustained) ringing = true;
                if (ringing) pedalUp.fire(.03f * p.volume * p.volume, 2600, .06);
            }
            if (!p.pedal) refreshSustain(ch);
            break;
        }
        case 66:
            if (value >= 64 && !p.sostenuto) {              // catches the notes that sound now
                p.sostenuto = true; p.sost.fill(false);
                for (const auto& v : piano) if (v.active && v.channel == ch && (v.held || v.sustained)) p.sost[(size_t)v.note & 127] = true;
                for (const auto& v : spec) if (v.active && v.channel == ch && v.note >= 0 && (v.held || v.sustained)) p.sost[(size_t)v.note & 127] = true;
            } else if (value < 64 && p.sostenuto) {
                p.sostenuto = false; p.sost.fill(false); refreshSustain(ch);
            }
            break;
        case 67: p.soft = value >= 64; break;
        case 120:
            for (auto& v : spec) if (v.channel == ch) v.kill();
            if (p.drum) for (auto& d : drums) d.kill();
            for (auto& v : piano) if (v.channel == ch) v.kill();
            if (!p.drum) prepareSympathetic();
            break;
        case 121:                                           // reset all controllers: tuning and range stay as they are
            p.mod = 0; p.pressure = 0; p.poly.fill(0.f); p.expression = 1; p.wheel = 0; p.mode = 1; p.rpnMsb = p.rpnLsb = 127;
            p.soft = false; p.sostenuto = false; p.sost.fill(false); p.pedal = false;
            updateBend(ch); refreshSustain(ch);
            break;
        case 123: case 124: case 125: case 126: case 127:   // all notes off, and the mode messages that imply it
            for (auto& v : piano) if (v.channel == ch && v.held) { v.sustained = p.pedal; v.release(); }
            for (auto& v : spec) if (v.channel == ch && v.held) { v.sustained = p.pedal; v.release(); }
            break;
        default: break;
        }
    }

    // System exclusive without the F0 and F7 bytes. Returns 1 for a reset to GM, 2 for a GS reset, 3 for XG, 0 otherwise.
    int sysex(const uint8_t* d, int size) {
        if (!d || size < 3) return 0;
        for (int i = 0; i < size; ++i) if (d[i] > 127) return 0;      // not valid data
        // universal non-real-time: GM on / off, GM2 on
        if (d[0] == 0x7e && size >= 4 && d[2] == 0x09 && (d[3] == 1 || d[3] == 2 || d[3] == 3)) { reset(); return 1; }
        // universal real-time: master volume and tuning, octave tuning tables
        if (d[0] == 0x7f && size >= 6 && d[2] == 0x04) {
            const int value = d[4] | d[5] << 7;
            if (d[3] == 1) { sysVolume = value / 16383.f; return 0; }
            if (d[3] == 3) { masterFine = (value - 8192) / 8192.0 * 100; retuneAll(); return 0; }
            if (d[3] == 4) { masterCoarse = d[5] - 64; retuneAll(); return 0; }
        }
        // GM2 global parameter control: 7f dev 04 05 sw pw vw slotMsb slotLsb (param value)..  (reverb slot 01 01, chorus slot 01 02)
        if (d[0] == 0x7f && size >= 11 && d[2] == 0x04 && d[3] == 0x05 && d[4] == 1 && d[5] == 1 && d[6] == 1 && d[7] == 1) {
            for (int i = 9; i + 1 < size; i += 2) {
                const int id = d[i], v = d[i + 1];
                if (d[8] == 1) {
                    if (id == 0) { static const int map[6] = {0, 1, 2, 3, 4, 5}; fx.reverbType = map[std::min(v, 5)]; fx.reverbTime = 64; fx.reverbSeconds = -1; }
                    else if (id == 1) fx.reverbSeconds = std::exp((v - 40) * .025);      // GM2: 0.2 .. 4.5 s
                } else if (d[8] == 2) {
                    if (id == 0) { fx.chorusType = std::min(v, 5); fx.chorusRate = fx.chorusDepth = fx.chorusDelay = fx.chorusFeedback = -1; }
                    else if (id == 1) fx.chorusRate = v;
                    else if (id == 2) fx.chorusDepth = v;
                    else if (id == 4) fx.chorusFeedback = v;
                }
            }
            applyEffects();
            return 0;
        }
        if ((d[0] == 0x7f || d[0] == 0x7e) && size >= 8 && d[2] == 0x08 && (d[3] == 8 || d[3] == 9)) {   // scale / octave tuning
            const int bytes = d[3] == 8 ? 1 : 2;
            if (size < 4 + 3 + 12 * bytes) return 0;
            const unsigned mask = d[6] | d[5] << 7 | (d[4] & 3) << 14;
            for (int ch = 0; ch < 16; ++ch) {
                if (!(mask >> ch & 1)) continue;
                for (int k = 0; k < 12; ++k) {
                    const uint8_t* t = d + 7 + k * bytes;
                    parts[ch].scale[(size_t)k] = bytes == 1 ? float(t[0] - 64) : ((t[0] << 7 | t[1]) - 8192) / 8192.f * 100.f;
                }
            }
            return 0;
        }
        // Roland GS: 41 dev 42 12 aa aa aa dd.. sum
        if (d[0] == 0x41 && size >= 9 && d[2] == 0x42 && d[3] == 0x12) {
            int sum = 0;
            for (int i = 4; i < size - 1; ++i) sum += d[i];
            if (((128 - sum % 128) % 128) != d[size - 1]) return 0;      // damaged message
            const int a1 = d[4], a2 = d[5], a3 = d[6], v = d[7];
            if (a1 == 0x40 && a2 == 0 && a3 == 0x7f && v == 0) { reset(); return 2; }
            if (a1 == 0x40 && a2 == 0 && a3 == 4) { sysVolume = v / 127.f; return 0; }
            if (a1 == 0x40 && a2 == 0 && a3 == 5) { transpose = v - 64; return 0; }
            if (a1 == 0x40 && a2 == 0 && a3 == 0 && size >= 12) {        // master tune, four nibbles of 1/10 cent, 0x400 = 0
                const int n = (d[7] & 15) << 12 | (d[8] & 15) << 8 | (d[9] & 15) << 4 | (d[10] & 15);
                masterFine = (n - 1024) / 10.0; retuneAll(); return 0;
            }
            if (a1 == 0x40 && a2 == 0x01) {                           // GS effects: reverb 30.., chorus 38.., delay 50..
                const int x = a3;
                if (x == 0x30 || x == 0x31) { fx.reverbType = v & 7; fx.reverbTime = 64; fx.reverbSeconds = -1; }
                else if (x == 0x32) fx.reverbPre = std::min(v, 7);
                else if (x == 0x33) fx.reverbLevel = v;
                else if (x == 0x34) fx.reverbTime = v;
                else if (x == 0x38) { fx.chorusType = v & 7; fx.chorusRate = fx.chorusDepth = fx.chorusDelay = fx.chorusFeedback = -1; }
                else if (x == 0x3a) fx.chorusLevel = v;
                else if (x == 0x3b) fx.chorusFeedback = v;
                else if (x == 0x3c) fx.chorusDelay = v;
                else if (x == 0x3d) fx.chorusRate = v;
                else if (x == 0x3e) fx.chorusDepth = v;
                else if (x == 0x50) { fx.delayType = v & 7; fx.delayTime = -1; fx.delayFeedback = -1; }
                else if (x == 0x52) fx.delayTime = v;
                else if (x == 0x58) fx.delayLevel = v;
                else if (x == 0x59) fx.delayFeedback = v;
                else return 0;
                applyEffects();
                return 0;
            }
            if (a1 == 0x40 && (a2 & 0xf0) == 0x10) {                    // part block: 0x10 is part 10, 0x11..0x19 parts 1..9, 0x1a.. parts 11..
                const int blk = a2 & 15, ch = blk == 0 ? 9 : blk <= 9 ? blk - 1 : blk;
                if (a3 == 0x15) { auto& p = parts[ch]; p.drum = v != 0; p.bankDrum = false; updateBend(ch); }   // use for rhythm part
                else if (a3 == 0x08) parts[ch].keyShift = v - 64;       // part key shift
            }
            return 0;
        }
        // Yamaha XG system on: 43 1n 4c 00 00 7e 00
        if (d[0] == 0x43 && size >= 6 && (d[1] & 0xf0) == 0x10 && d[2] == 0x4c && d[3] == 0 && d[4] == 0 && d[5] == 0x7e) { reset(); return 3; }
        return 0;
    }

    // output stage: shelves in dB, drive and compressor 0..1
    void setMasterFx(float lowDb, float highDb, float drive, float comp) { mfx.set(lowDb, highDb, drive, comp); mfxOn = mfx.active(); }
    // effect types as in the GS macro lists (reverb 0-7, chorus 0-7, delay 0-7); which: 0 reverb, 1 chorus, 2 delay
    void setEffectType(int which, int type) {
        type &= 7;
        if (which == 0) { fx.reverbType = type; fx.reverbTime = 64; fx.reverbSeconds = -1; }
        else if (which == 1) { fx.chorusType = type; fx.chorusRate = fx.chorusDepth = fx.chorusDelay = fx.chorusFeedback = -1; }
        else if (which == 2) { fx.delayType = type; fx.delayTime = fx.delayFeedback = -1; }
        else return;
        applyEffects();
    }
    int effectType(int which) const { return which == 0 ? fx.reverbType : which == 1 ? fx.chorusType : fx.delayType; }
    int soundValue(int ch, int cc) const {                 // current value of a sound controller, 0..127
        const auto& p = parts[(size_t)ch & 15];
        return cc == 74 ? p.brightness : cc == 73 ? p.attackTime : cc == 72 ? p.releaseTime : cc == 75 ? p.decayTime : p.vibratoDepth;
    }
    int mpeZone() const { return mpeMembers; }

    float userNoise = 1;                                    // NOISE knob: 0 removes the analysed noise of pitched sounds, 1 keeps it
    float userTone = 0, userAttack = 0, userRelease = 1;   // editing knobs: dB per octave, seconds, factor
    float master = 1;                                    // output volume, 0..1.25
    std::array<std::atomic<float>, 16> meter {};         // recent peak of each part, for the display
    std::array<std::atomic<bool>, 16> muted {};          // set by the display: a muted part fades out and stays silent

    int bankOf(int ch) const { return parts[(size_t)ch].bank; }
    int volumeOf(int ch) const { return (int)std::lround(parts[(size_t)ch].volume * 127); }
    int eqLowOf(int ch) const { return parts[(size_t)ch].eqLow; }
    int eqHighOf(int ch) const { return parts[(size_t)ch].eqHigh; }
    int panOf(int ch) const { return (int)std::lround(parts[(size_t)ch].pan * 127); }
    int reverbOf(int ch) const { return (int)std::lround(parts[(size_t)ch].reverb * 127); }
    int chorusOf(int ch) const { return (int)std::lround(parts[(size_t)ch].chorus * 127); }
    int delayOf(int ch) const { return (int)std::lround(parts[(size_t)ch].delay * 127); }

    void render(float* left, float* right, int count) {
        while (count > 0) {
            const int n = std::min(count, kChunk);
            chunk(left, right, n);
            left += n; right += n; count -= n;
        }
    }

private:
    struct Part {
        int program = 0;
        double range = 2;                        // pitch bend range in semitones
        int mode = 1, rpnMsb = 127, rpnLsb = 127, nrpnMsb = 127, nrpnLsb = 127, dataMsb = 0, dataLsb = 0;   // mode 1 RPN, 2 NRPN
        bool pedal = false, sostenuto = false, soft = false, drum = false, bankDrum = false;
        int bank = 0, bankLsb = 0, last = -100;  // bank select; the key played before, for the sliding hand
        long long struck = -1, quiet = -1;       // sample times of the latest note on and note off
        std::array<uint8_t, 128> velocity {};
        std::array<bool, 128> sost {};           // notes caught by the sostenuto pedal
        std::array<float, 12> scale {};          // octave tuning table, cents
        std::array<float, 128> drumLevel = ones(), drumPitch = ones();
        double wheel = 0, bend = 1, bendS = 1, fine = 0;   // bend factor (target, smoothed); fine tuning in cents
        int coarse = 0, keyShift = 0;
        int brightness = 64, releaseTime = 64, attackTime = 64, decayTime = 64, vibratoDepth = 64;
        int eqLow = 64, eqHigh = 64;             // CC 102 / 103: 64 flat, +-12 dB
        bool portaOn = false;
        int portaTime = 0, portaFrom = -1, portaLast = -1;
        std::array<float, 128> poly {};          // polyphonic key pressure
        float delay = 0;                         // CC 94 send
        float mod = 0, pressure = 0, volume = 100 / 127.f, expression = 1, pan = .5f, reverb = 0, chorus = 0;
        float volS = 100 / 127.f, expS = 1, panS = .5f;      // the same, smoothed so that controller steps do not click
        static std::array<float, 128> ones() { std::array<float, 128> a; a.fill(1.f); return a; }
    };

    // Effect settings by GS / GM2 system exclusive. Types follow Roland's macro lists (reverb: room 1-3, hall 1-2, plate, delay, panning delay;
    // chorus: chorus 1-4, feedback chorus, flanger, short delay, short delay with feedback); what each type sounds like is this synth's own.
    struct Fx {
        int reverbType = 3, reverbTime = 64, reverbPre = 0, reverbLevel = 64;
        double reverbSeconds = -1;
        int chorusType = 1, chorusRate = -1, chorusDepth = -1, chorusDelay = -1, chorusFeedback = -1, chorusLevel = 64;
        int delayType = 3, delayTime = -1, delayFeedback = -1, delayLevel = 64;
    };
    void applyEffects() {
        static const double room[8][2] = {{.8, 7000}, {1.3, 6000}, {1.8, 5000}, {2.4, 4500}, {3.2, 4000}, {2.0, 9000}, {1.2, 6000}, {1.2, 6000}};
        const auto& r = room[fx.reverbType & 7];
        reverb.tune(fx.reverbSeconds > 0 ? fx.reverbSeconds : r[0] * std::pow(2.0, (fx.reverbTime - 64) / 40.0), r[1] * std::pow(2.0, -fx.reverbPre * .45));
        static const double cho[8][4] = {                    // rate Hz, depth s, delay s, feedback
            {.4, .0025, .012, .08}, {.8, .004, .012, 0}, {1.2, .003, .010, .2}, {.25, .006, .014, .1},
            {.5, .003, .012, .45}, {.2, .0015, .003, .65}, {.1, 0, .030, 0}, {.1, 0, .035, .5}};
        const auto& c = cho[fx.chorusType & 7];
        chorus.set(fx.chorusRate >= 0 ? .1 + fx.chorusRate / 127.0 * 5 : c[0],
                   fx.chorusDepth >= 0 ? fx.chorusDepth / 127.0 * .008 : c[1],
                   fx.chorusDelay >= 0 ? .002 + fx.chorusDelay / 127.0 * .04 : c[2],
                   fx.chorusFeedback >= 0 ? fx.chorusFeedback / 127.0 * .8 : c[3]);
        static const double dly[8][3] = {{.2, .2, .3}, {.35, .35, .3}, {.5, .5, .3}, {.25, .375, .35}, {.17, .34, .4}, {.25, .5, .4}, {.35, .7, .35}, {.4, .8, .3}};
        const auto& d = dly[fx.delayType & 7];
        const double scale = fx.delayTime >= 0 ? (.03 + fx.delayTime / 127.0 * 1.2) / d[0] : 1.0;
        echo.set(d[0] * scale, d[1] * scale, fx.delayFeedback >= 0 ? fx.delayFeedback / 127.0 * .85 : d[2]);
        reverbGain = fx.reverbLevel / 64.f; chorusGain = fx.chorusLevel / 64.f; echoGain = fx.delayLevel / 64.f;
    }

    // Per-note tuning that does not move while the note sounds: octave tuning table, key shift, master transpose.
    double noteDetune(int ch, int note) const {
        const auto& p = parts[(size_t)ch];
        return std::pow(2.0, (p.scale[(size_t)note % 12] + 100.0 * (p.keyShift + transpose)) / 1200.0);
    }

    // The sustain pedal or the sostenuto pedal went up: let go of notes nothing holds any more.
    void refreshSustain(int ch) {
        const auto& p = parts[(size_t)ch];
        for (auto& v : piano) if (v.channel == ch && !v.held && v.sustained && !(p.pedal || (p.sostenuto && p.sost[(size_t)v.note & 127]))) v.sustained = false;
        for (auto& v : spec) if (v.channel == ch && !v.held && v.sustained && !(p.pedal || (v.note >= 0 && p.sostenuto && p.sost[(size_t)v.note & 127]))) v.sustained = false;
    }

    void dataEntry(int ch) {
        auto& p = parts[(size_t)ch];
        if (p.mode == 1) {
            const int key = p.rpnMsb << 7 | p.rpnLsb;
            if (key == 0) p.range = std::min(24, p.dataMsb) + p.dataLsb / 100.0;               // pitch bend sensitivity
            else if (key == 1) p.fine = ((p.dataMsb << 7 | p.dataLsb) - 8192) / 8192.0 * 100;   // fine tuning
            else if (key == 2) p.coarse = p.dataMsb - 64;                                       // coarse tuning
            else if (key == 6) { if (ch == 0) setMpe(p.dataMsb); return; }                    // MPE configuration: member channels of the lower zone
            else return;
            updateBend(ch);
        } else if (p.mode == 2) {
            nrpn(ch);
        }
    }

    void dataStep(int ch, int d) {
        auto& p = parts[(size_t)ch];
        if (p.mode != 1) return;
        const int key = p.rpnMsb << 7 | p.rpnLsb;
        if (key == 1) { const int v = std::clamp((p.dataMsb << 7 | p.dataLsb) + d, 0, 16383); p.dataMsb = v >> 7; p.dataLsb = v & 127; }
        else if (key == 0 || key == 2) p.dataMsb = std::clamp(p.dataMsb + d, 0, 127);
        else return;
        dataEntry(ch);
    }

    // Roland GS NRPNs: vibrato depth, cutoff, envelope times and, on a drum part, a note's pitch and level.
    void nrpn(int ch) {
        auto& p = parts[(size_t)ch];
        const int v = p.dataMsb;
        if (p.nrpnMsb == 1) {
            if (p.nrpnLsb == 0x09) p.vibratoDepth = std::clamp(64 + (v - 64) * 2, 0, 127);
            else if (p.nrpnLsb == 0x20) p.brightness = std::clamp(64 + (v - 64) * 64 / 50, 0, 127);
            else if (p.nrpnLsb == 0x63) p.attackTime = std::clamp(64 + (v - 64) * 64 / 50, 0, 127);
            else if (p.nrpnLsb == 0x64) p.decayTime = std::clamp(64 + (v - 64) * 64 / 50, 0, 127);
            else if (p.nrpnLsb == 0x66) p.releaseTime = std::clamp(64 + (v - 64) * 64 / 50, 0, 127);
        } else if (p.nrpnMsb == 0x18) p.drumPitch[(size_t)p.nrpnLsb] = (float)std::pow(2.0, (v - 64) / 12.0);
        else if (p.nrpnMsb == 0x1a) p.drumLevel[(size_t)p.nrpnLsb] = v / 127.f;
    }

    void applyPartEq(int ch) {
        const auto& p = parts[(size_t)ch];
        eqOn[(size_t)ch] = p.eqLow != 64 || p.eqHigh != 64;
        partEq[(size_t)ch].set((p.eqLow - 64) * (12.f / 64), (p.eqHigh - 64) * (12.f / 64), 0, 0);
    }

    // MPE, lower zone: channel 1 is the master, channels 2..n+1 carry one note each with their own bend (+-48), pressure and CC 74.
    static bool mpeShared(int cc) {
        switch (cc) { case 0: case 32: case 1: case 5: case 7: case 10: case 11: case 64: case 65: case 66: case 67:
                      case 71: case 72: case 73: case 75: case 77: case 91: case 93: case 94: case 102: case 103: return true; default: return false; }
    }
    void setMpe(int members) {
        members = std::clamp(members, 0, 15);
        for (int m = 1; m <= std::max(members, mpeMembers); ++m) {       // members that leave the zone get the ordinary range back
            parts[(size_t)m].range = m <= members ? 48 : 2;
            if (m > members) parts[(size_t)m].wheel = 0;
        }
        const int old = mpeMembers;
        mpeMembers = members;
        for (int m = 1; m <= std::max(members, old); ++m) {
            if (m <= members) {                                           // start from what the master channel has
                programChange(m, parts[0].program);
                for (int cc : {0, 32, 1, 7, 10, 11, 91, 93, 94}) {
                    const auto& p0 = parts[0];
                    const int v = cc == 0 ? p0.bank : cc == 32 ? p0.bankLsb : cc == 1 ? (int)std::lround(p0.mod * 127) : cc == 7 ? volumeOf(0) : cc == 10 ? panOf(0)
                                : cc == 11 ? (int)std::lround(p0.expression * 127) : cc == 91 ? reverbOf(0) : cc == 93 ? chorusOf(0) : delayOf(0);
                    controller(m, cc, v);
                }
            }
            updateBend(m);
        }
    }

    void retuneAll() { for (int ch = 0; ch < 16; ++ch) updateBend(ch); }

    void drumOn(int ch, int note, int velocity) {
        // kits (program change on channel 10): 8 room, 16 power, 32 jazz, 48 orchestra
        if (note == 42 || note == 44 || note == 46) {        // hi-hat choke group
            for (auto& d : drums) if (d.active && d.note == 46) d.stop();
            for (auto& v : spec) if (v.active && parts[(size_t)v.channel].drum && v.note == 46) v.kill();
        }
        if (const SpecPatch* sample = spectralDrum(note)) {
            Variation kit;
            const int program = parts[ch].program;
            const bool low = note == 35 || note == 36 || note == 38 || note == 40 || (note >= 41 && note <= 50 && note % 2 == 1) || note == 48 || note == 50;
            if (program >= 16 && program < 24 && low) { kit.gain = 1.25f; kit.pitch = .92f; kit.decay = .75f; }
            else if (program >= 32 && program < 40) { kit.tilt = -1.5f; kit.gain = .85f; if (low) kit.pitch = 1.07f; }
            else if (program >= 48 && program < 56 && low) { kit.pitch = .9f; kit.decay = .65f; }
            if (note == 51 || note == 53 || note == 59) kit.metal = .85f;                                       // rides and bells ring the most
            else if (note == 49 || note == 52 || note == 55 || note == 57) kit.metal = .8f;                     // crashes, china, splash
            else if (note == 42 || note == 44 || note == 46) kit.metal = .6f;
            else if (note == 54 || note == 58) kit.metal = .5f;                                                 // tambourine, vibraslap                                   // hi-hats
            kit.gain *= parts[ch].drumLevel[(size_t)note]; kit.pitch *= parts[ch].drumPitch[(size_t)note];
            makeRoom();
            auto& voice = slot(spec);
            voice.start(ch, note, velocity, *sample, -1, stamp, kit, nextRound[(size_t)note]++);
        } else if (note >= 35 && note <= 81) {
            makeRoom();
            slot(drums).start(note, velocity, stamp);
        }
    }

    void startVoice(int ch, int note, int velocity, int program, Variation variation, bool articulation = false) {
        // the editing knobs of the display apply to every sound but the pianos
        if (program == 52 || program == 53 || program == 54 || program == 91) variation.hfNoise = .5f;   // choir aahs, voice oohs, synth voice, choir pad
        if (program == 45) {                                                                         // pizzicato: the analysis rings too long and clicks too long
            variation.onsetNoise = .22f;
            variation.decay *= 1.f + std::clamp((note - 58) / 12.f, 0.f, 1.f);                       // the violin range dies away twice as fast
        }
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
        float l[kChunk] = {}, r[kChunk] = {}, cs[kChunk] = {}, rs[kChunk] = {}, ds[kChunk] = {}, mono[kChunk];
        float gainL[16], gainR[16], peaks[16] = {};
        // controllers move in small steps while a part sounds (no zipper noise); a silent part takes them at once
        bool sounding[16] = {};
        for (const auto& v : piano) if (v.active) sounding[v.channel & 15] = true;
        for (const auto& v : spec) if (v.active) sounding[v.channel & 15] = true;
        for (const auto& d : drums) if (d.active) sounding[9] = true;
        for (int ch = 0; ch < 16; ++ch) {
            auto& p = parts[ch];
            const float vt = muted[(size_t)ch].load(std::memory_order_relaxed) ? 0.f : p.volume;
            if (sounding[ch]) {
                p.volS += (vt - p.volS) * .2f; p.expS += (p.expression - p.expS) * .2f; p.panS += (p.pan - p.panS) * .2f;
                p.bendS += (p.bend - p.bendS) * .35;
                if (std::fabs(p.bend - p.bendS) < 1e-7) p.bendS = p.bend;
            } else { p.volS = vt; p.expS = p.expression; p.panS = p.pan; p.bendS = p.bend; }
        }
        for (int ch = 0; ch < 16; ++ch) {
            const auto& p = parts[ch];
            const float g = p.volS * p.volS * p.expS * p.expS;
            gainL[ch] = g * std::cos(p.panS * 1.5707963f); gainR[ch] = g * std::sin(p.panS * 1.5707963f);
        }
        float eqL[16][kChunk], eqR[16][kChunk];            // parts with an equaliser are rendered apart, then added
        bool eqUsed[16] = {};
        int eqBus[16];
        for (int i = 0; i < 16; ++i) eqBus[i] = -1;
        auto outL = [&](int ch) -> float* { if (!eqOn[(size_t)ch]) return l; if (!eqUsed[ch]) { std::fill_n(eqL[ch], kChunk, 0.f); std::fill_n(eqR[ch], kChunk, 0.f); eqUsed[ch] = true; } return eqL[ch]; };
        auto outR = [&](int ch) -> float* { return eqOn[(size_t)ch] ? eqR[ch] : r; };
        auto mix = [&](int ch, float level, float patchChorus, float patchReverb) {
            float* dl = outL(ch); float* dr = outR(ch);
            const float c = std::min(1.f, patchChorus + parts[ch].chorus), v = std::min(1.f, patchReverb + parts[ch].reverb);
            const float a = gainL[ch] * level, b = gainR[ch] * level;
            for (int k = 0; k < n; ++k) {
                const float s = mono[k];
                dl[k] += s * a; dr[k] += s * b;
                peaks[ch] = std::max(peaks[ch], std::fabs(s) * std::max(a, b));
                const float send = s * (a + b) * .5f;
                cs[k] += send * c; rs[k] += send * v; ds[k] += send * parts[ch].delay;
            }
        };
        for (auto& d : drums) if (d.active) {
            for (int k = 0; k < n; ++k) mono[k] = d.active ? d.render() : 0.f;
            mix(9, 1.f, 0, .12f);
        }

        for (auto& v : spec) if (v.active) {
            float a[kChunk] = {}, b[kChunk] = {};
            const auto& p = parts[v.channel];
            const float key = v.note >= 0 ? p.poly[(size_t)v.note & 127] : 0.f;
            v.noiseTrim = p.drum ? 1.f : userNoise;
            v.render(a, b, n, p.bendS, std::min(1.f, p.mod + p.pressure * .7f + key * .7f) * std::min(2.f, p.vibratoDepth / 64.f));
            const float g = p.volS * p.volS * p.expS * p.expS;
            const float gl = g * std::min(1.f, 2 - 2 * p.panS), gr = g * std::min(1.f, 2 * p.panS);
            const Kind& kind = kindOf(p.drum ? 0 : p.bank);
            const float room = std::min(1.f, (p.drum ? (p.program >= 8 && p.program < 16 ? .32f : .10f) : .16f) + p.reverb + kind.reverb);
            const float ch = std::min(1.f, p.chorus + kind.chorus);
            float* dl = outL(v.channel); float* dr = outR(v.channel);
            for (int k = 0; k < n; ++k) {
                const float x = a[k] * gl, y = b[k] * gr;
                dl[k] += x; dr[k] += y;
                peaks[v.channel] = std::max(peaks[v.channel], std::max(std::fabs(x), std::fabs(y)));
                rs[k] += (x + y) * .5f * room; cs[k] += (x + y) * .5f * ch; ds[k] += (x + y) * .5f * p.delay;
            }
        }

        clock += n;
        for (int ch = 0; ch < 16; ++ch) {
            const float old = meter[(size_t)ch].load(std::memory_order_relaxed);
            meter[(size_t)ch].store(std::max(peaks[ch], old * std::pow(.93f, n / 128.f)), std::memory_order_relaxed);
        }
        if (tick++ % 4 == 0) updateDampers();
        const float sysGain = sysVolume * sysVolume;
        // piano buses: 0 concert, 1 bright (own strings and room send), 2 CP80 (dry stage piano)
        float pl[3][kChunk] = {}, pr[3][kChunk] = {}, send[3] = {0, 0, 0}, hs[kChunk] = {}, chorusSend = 0;
        for (auto& v : piano) if (v.active) {
            float a[kChunk] = {}, b[kChunk] = {};
            const auto& p = parts[v.channel];
            double slide = 1;
            if (v.glideTime > 0 && v.glideAge < v.glideTime) { slide = std::pow(v.glide, 1.0 - v.glideAge / v.glideTime); v.glideAge += n / rate; }
            v.retune(p.bendS * v.detune * slide);
            v.render(a, b, n);
            const int bus = v.voicing;
            if (bus == 2) chorusSend = std::max(chorusSend, p.chorus);
            const float g = p.volS * p.volS * p.expS * p.expS * .55f;
            const float gl = g * std::min(1.f, 2 - 2 * p.panS), gr = g * std::min(1.f, 2 * p.panS);
            float* dl = eqOn[(size_t)v.channel] ? outL(v.channel) : pl[bus]; float* dr = eqOn[(size_t)v.channel] ? outR(v.channel) : pr[bus];
            if (eqOn[(size_t)v.channel]) eqBus[v.channel] = bus;
            for (int k = 0; k < n; ++k) {
                dl[k] += a[k] * gl; dr[k] += b[k] * gr;
                ds[k] += (a[k] * gl + b[k] * gr) * .5f * p.delay;
                peaks[v.channel] = std::max(peaks[v.channel], std::max(std::fabs(a[k] * gl), std::fabs(b[k] * gr)));
            }
            send[bus] = std::max(send[bus], p.reverb);
        }
        for (int ch = 0; ch < 16; ++ch) if (eqUsed[ch]) {                // part equalisers
            float* dl = eqBus[ch] >= 0 ? pl[eqBus[ch]] : l; float* dr = eqBus[ch] >= 0 ? pr[eqBus[ch]] : r;
            for (int k = 0; k < n; ++k) { float x = eqL[ch][k], y = eqR[ch][k]; partEq[(size_t)ch].process(x, y); dl[k] += x; dr[k] += y; }
        }
        sympathetic[0].process(tone.resonance * 3.6f, pl[0], pr[0], n);
        sympathetic[1].process(tone.resonance * 1.6f, pl[1], pr[1], n);
        for (int k = 0; k < n; ++k) {
            l[k] += pl[0][k] + pl[1][k] + pl[2][k]; r[k] += pr[0][k] + pr[1][k] + pr[2][k];
            const float cp = (pl[2][k] + pr[2][k]) * .5f;
            cs[k] += cp * chorusSend;
            hs[k] = (pl[0][k] + pr[0][k]) * .5f * (.2f + .75f * tone.space + send[0]);
            rs[k] += (pl[1][k] + pr[1][k]) * .5f * (.05f + .5f * tone.space + send[1]) + cp * (.22f * tone.space + send[2]);
            pedalDown.process(l[k], r[k]); pedalUp.process(l[k], r[k]);
            hall.process(hs[k], l[k], r[k]);
            chorus.process(cs[k] * chorusGain, l[k], r[k]);
            reverb.process(rs[k] * reverbGain, l[k], r[k]);
            echo.process(ds[k] * echoGain, l[k], r[k]);
            l[k] *= master * sysGain; r[k] *= master * sysGain;
            if (mfxOn) mfx.process(l[k], r[k]);
            // peak limiter: loud passages are turned down instead of being distorted
            const float peak = std::max(std::fabs(l[k]), std::fabs(r[k]));
            limit = std::max(peak, limit * release);
            const float g = limit > .9f ? .9f / limit : 1.f;
            left[k] = l[k] * g; right[k] = r[k] * g;
        }
    }

    // Before a new note: keep at most kPolyphony sounding voices by fading the least audible one.
    void makeRoom() {
        const int cap = std::clamp(polyLimit.load(std::memory_order_relaxed), 8, kPolyphony);
        for (int guard = 0; guard < kPolyphony && activeVoices() >= cap; ++guard) stealOne();
    }

    void stealOne() {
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
            for (int ch = 0; ch < 16; ++ch) pedal |= !parts[ch].drum && parts[ch].program == bus && parts[ch].pedal;
            for (const auto& v : piano) if (v.active && v.voicing == bus && (v.held || v.sustained)) up[(size_t)v.note] = true;
            sympathetic[bus].update([&](int n) { return pedal || up[(size_t)n]; });
        }
    }

    // wheel and range, and for pitched parts the tuning of the whole instrument and of the channel
    void updateBend(int ch) {
        auto& p = parts[(size_t)ch];
        const double tuning = p.drum ? 0 : masterFine + p.fine + 100.0 * (masterCoarse + p.coarse);
        double semis = p.wheel * p.range;
        if (mpeMembers > 0 && ch >= 1 && ch <= mpeMembers) semis += parts[0].wheel * parts[0].range;   // master bend adds to each note's own
        p.bend = std::pow(2.0, semis / 12.0 + tuning / 1200.0);
    }

    std::array<PianoVoice, kSlots> piano;
    std::array<SpecVoice, kSlots> spec;
    std::array<DrumVoice, kDrumSlots> drums;
    std::array<Part, 16> parts;
    std::array<Sympathetic, 2> sympathetic;
    Chorus chorus;
    Echo echo;
    MasterFx mfx;
    bool mfxOn = false;
    Pulse pedalDown, pedalUp;             // mechanical sounds of the piano pedal
    std::array<MasterFx, 16> partEq;      // per-part shelves (used as plain equalisers)
    std::array<bool, 16> eqOn {};
    Reverb reverb, hall;
    Fx fx;
    float reverbGain = 1, chorusGain = 1, echoGain = 1;
    uint64_t stamp = 0;
    long long clock = 0;
    std::array<int, 128> nextRound {};
    int noiseRound = 0;
    int mpeMembers = 0;                  // 0: off
    unsigned tick = 0;
    float limit = 0, release = .9998f;
    double rate = 48000;
    float sysVolume = 1;                 // master volume by system exclusive
    double masterFine = 0;               // cents
    int masterCoarse = 0, transpose = 0; // semitones
};
} // namespace fmvst
