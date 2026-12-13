// GM percussion (notes 35..81), synthesised from a tone part plus a filtered noise part.
#pragma once
#include "Voice.h"

namespace fmvst {
struct Drum {
    float tone, toneDecay, sweep, toneLevel;   // Hz, s, pitch-drop amount, level
    float noiseHz, noiseQ, noiseDecay, noiseLevel;
    float metal;                               // FM index for metallic sounds
};

inline const Drum& gmDrum(int note) {
    static const Drum k[47] = {
     {50,.35f,2.2f,1, 3000,.7f,.02f,.2f,0},  {55,.28f,2.6f,1, 4000,.7f,.02f,.3f,0},       // kicks
     {1700,.03f,0,.6f, 2500,2,.04f,.4f,0},   {190,.09f,.3f,.6f, 4500,.6f,.18f,.8f,0},      // side stick, snare
     {1100,.01f,0,0, 1200,1.5f,.14f,1.2f,0}, {220,.08f,.3f,.5f, 5500,.6f,.16f,.9f,0},      // clap, snare 2
     {80,.35f,.6f,.9f, 1500,.7f,.06f,.2f,0}, {3000,.01f,0,0, 8500,1.2f,.04f,.8f,0},        // tom, closed hat
     {95,.33f,.6f,.9f, 1800,.7f,.06f,.2f,0}, {3000,.01f,0,0, 8000,1.2f,.07f,.7f,0},        // tom, pedal hat
     {115,.3f,.6f,.9f, 2000,.7f,.06f,.2f,0}, {3000,.01f,0,0, 8500,1,.4f,.6f,0},            // tom, open hat
     {140,.28f,.6f,.9f, 2300,.7f,.05f,.2f,0},{165,.26f,.6f,.9f, 2600,.7f,.05f,.2f,0},      // toms
     {3200,.9f,0,.25f, 6500,.5f,1.2f,.7f,4}, {200,.22f,.6f,.9f, 3000,.7f,.05f,.2f,0},      // crash, tom
     {2900,.8f,0,.35f, 8000,.8f,.6f,.25f,2}, {2500,.7f,0,.3f, 5000,.5f,.8f,.6f,5},         // ride, china
     {1800,.7f,0,.6f, 8000,1,.2f,.1f,1.5f},  {3000,.01f,0,0, 7000,2,.2f,.8f,0},            // bell, tambourine
     {3500,.5f,0,.2f, 8000,.6f,.5f,.6f,3},   {560,.2f,0,.7f, 800,2,.02f,.1f,1.2f},         // splash, cowbell
     {3000,1,0,.3f, 6000,.5f,1.4f,.7f,4},    {100,.5f,0,.2f, 3000,3,.4f,.5f,6},            // crash 2, vibraslap
     {2600,.8f,0,.35f, 7500,.8f,.7f,.25f,2.3f},                                            // ride 2
     {390,.12f,.15f,.9f, 2000,1,.01f,.2f,0}, {260,.15f,.15f,.9f, 1500,1,.01f,.2f,0},       // bongos
     {310,.05f,.1f,.9f, 2000,1,.01f,.3f,0},  {300,.2f,.15f,.9f, 1800,1,.01f,.2f,0},        // congas
     {210,.22f,.15f,.9f, 1500,1,.01f,.2f,0},                                               // low conga
     {330,.2f,.2f,.8f, 4000,1,.08f,.3f,.7f}, {230,.22f,.2f,.8f, 3000,1,.08f,.3f,.7f},      // timbales
     {900,.18f,0,.8f, 3000,1,.01f,.1f,.8f},  {660,.2f,0,.8f, 2500,1,.01f,.1f,.8f},         // agogos
     {3000,.01f,0,0, 6000,1.5f,.09f,.7f,0},  {3000,.01f,0,0, 9000,2,.04f,.8f,0},           // cabasa, maracas
     {2300,.15f,0,.7f, 2300,8,.1f,.2f,0},    {2100,.4f,0,.7f, 2100,8,.35f,.2f,0},          // whistles
     {3000,.01f,0,0, 3500,4,.07f,.9f,0},     {3000,.01f,0,0, 2800,4,.25f,.9f,0},           // guiros
     {2500,.05f,0,.8f, 2500,3,.01f,.2f,0},   {1200,.07f,0,.8f, 1800,2,.01f,.2f,0},         // claves, wood block
     {850,.07f,0,.8f, 1400,2,.01f,.2f,0},    {420,.1f,-.3f,.8f, 900,3,.05f,.2f,0},         // wood block, cuica
     {330,.3f,-.25f,.8f, 700,3,.2f,.2f,0},   {4200,.1f,0,.5f, 8000,2,.02f,.1f,1},          // cuica, triangle
     {4200,1.2f,0,.5f, 8000,2,.02f,.1f,1},                                                 // open triangle
    };
    return k[std::clamp(note, 35, 81) - 35];
}

class DrumVoice {
public:
    bool active = false, dying = false;
    float level = 0;
    int note = 0;
    uint64_t age = 0;

    void prepare(double rate) { sr = rate; active = false; }
    void start(int n, int velocity, uint64_t stamp) {
        note = n; age = stamp; active = true; choke = 1; choking = dying = false; level = 1;
        t = ph = mph = low = band = 0;
        vel = std::pow(velocity / 127.0, 1.5);
        rng.seed((uint32_t)stamp);
    }
    void stop() { choking = true; }
    void kill() { dying = choking = true; }

    float render() {
        const Drum& d = gmDrum(note);
        const double f = d.tone * (1 + d.sweep * std::exp(-t * 35));
        mph += f * 1.414 / sr; mph -= std::floor(mph);
        ph += f / sr; ph -= std::floor(ph);
        const double envT = std::exp(-t * 5 / d.toneDecay), envN = std::exp(-t * 5 / d.noiseDecay);
        const double tone = std::sin(kTau * ph + d.metal * std::sin(kTau * mph)) * d.toneLevel * envT;
        const double c = 2 * std::sin(kTau * std::min((double)d.noiseHz, sr / 6.5) / sr / 2), damp = 1.0 / std::max(.7f, d.noiseQ);
        low += c * band;
        const double high = rng.next() - low - damp * band;
        band += c * high;
        const double noise = (d.noiseHz > 6000 ? high : band) * d.noiseLevel * envN * .6;
        if (choking) choke *= std::exp(-1.0 / (.008 * sr));
        t += 1.0 / sr;
        if (std::max(envT, envN) < 1e-3 || choke < 1e-3) active = false;
        const float out = (float)((tone + noise) * vel * choke * .3);
        level = std::max(std::fabs(out), level * .999f);
        return out;
    }

private:
    double sr = 48000, t = 0, ph = 0, mph = 0, low = 0, band = 0, vel = 1, choke = 1;
    bool choking = false;
    Rng rng;
};
} // namespace fmvst
