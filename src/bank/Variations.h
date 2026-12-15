// GS style variations: controller 0 (bank select MSB) picks a changed version of the program.
#pragma once
#include "../spectral/Spectral.h"

namespace fmvst {
struct Kind {
    int bank;                 // the value of controller 0
    const char* name;
    Variation voice;          // how the main voice changes
    float layer, layerRatio, layerPan;      // a second voice: level (0 = none), frequency factor, place
    float reverb, chorus;     // added sends
    float velocity;           // factor on the velocity
    bool articulation = false; // play the other recording of the instrument (spiccato, muted, ...) where there is one
};

constexpr Kind kKinds[] = {
 {0,  "Standard", {},                              0, 1, 0,          0, 0,     1},
 {1,  "Bright",   {1, 1, 0, 0, 1, 1, 2.5f},        0, 1, 0,          0, 0,     1},
 {2,  "Mellow",   {1, 1.05f, 0, 0, 1, 1, -3.f},    0, 1, 0,          0, 0,     1},
 {8,  "Wide",     {.99654f, .8f, -.5f, 0, 1, 1, 0}, .8f, 1.00347f, .6f, 0, .1f, 1},
 {9,  "Octave",   {1, .9f, 0, 0, 1, 1, 0},          .4f, 2, .2f,       0, 0,     1},
 {16, "Soft",     {1, 1, 0, .09f, 1.3f, 1, -1.5f},  0, 1, 0,          .05f, 0,  .8f},
 {24, "Long",     {1, 1, 0, 0, 4.f, .55f, 0},       0, 1, 0,          .15f, 0,  1},
 {32, "Ambient",  {1, .95f, 0, 0, 2.f, 1, -.7f},    0, 1, 0,          .45f, .25f, 1},
 {3,  "Articulation", {},                         0, 1, 0,          0, 0,     1, true},
};
constexpr int kKindCount = (int)(sizeof(kKinds) / sizeof(kKinds[0]));

// An unknown bank plays the plain sound, as GS modules do.
inline const Kind& kindOf(int bank) {
    for (const auto& k : kKinds) if (k.bank == bank) return k;
    return kKinds[0];
}
} // namespace fmvst
