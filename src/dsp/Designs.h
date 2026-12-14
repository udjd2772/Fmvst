// GM 81-104: synth leads, pads and effects, designed as synth sounds (not fitted to recordings).
#pragma once
#include "../spectral/Spectral.h"

namespace fmvst {
constexpr int kFirstDesign = 80, kDesigns = 24;     // zero based programs
using W = Wave;
//  wave, bright, dark, res, fdec,  att, dec, sus, rel,  detune, n, width,  interval, level, sub,  noise, Hz, decay,  vib Hz, cents,  sweep, depth,  echo
constexpr Design kDesign[kDesigns] = {
 {W::Square,   6000, 3200, .3f, .4f,   .004f, .5f, .8f, .12f,   7, 2, .2f,   1, 0, 0,          0, 0, 0,             5.5f, 8,  0, 0,  0},   // square lead
 {W::Saw,      9000, 4000, .4f, .35f,  .004f, .6f, .75f, .15f, 12, 3, .45f,  1, 0, 0,          0, 0, 0,             5.5f, 7,  0, 0,  0},   // saw lead
 {W::Triangle, 8000, 5000, 0, .3f,     .03f, .4f, .85f, .12f,   6, 2, .3f,   2, .25f, 0,       .10f, 3500, 0,       5.8f, 10, 0, 0,  0},   // calliope
 {W::Square,   7000, 2600, .4f, .15f,  .006f, .4f, .75f, .12f,  8, 2, .25f,  1, 0, 0,          .55f, 4500, .07f,    5.5f, 7,  0, 0,  0},   // chiff
 {W::Pulse,    7500, 1800, .9f, .25f,  .003f, 1.2f, .65f, .1f,  9, 3, .35f,  2, .2f, 0,        .08f, 5000, .03f,    5.5f, 6,  0, 0,  0},   // charang
 {W::Voice,    5000, 3500, 0, .5f,     .05f, .5f, .85f, .2f,   10, 3, .45f,  1, 0, 0,          .04f, 2500, 0,       5.2f, 16, 0, 0,  0},   // voice lead
 {W::Saw,      6000, 3000, .3f, .5f,   .005f, .6f, .75f, .15f,  8, 2, .4f,   1.4983f, .8f, 0,  0, 0, 0,             5.3f, 6,  0, 0,  0},   // fifths
 {W::Saw,      5500, 1800, .5f, .3f,   .004f, .7f, .7f, .12f,  10, 2, .3f,   1, 0, .8f,        0, 0, 0,             5.3f, 5,  0, 0,  0},   // bass and lead
 {W::Glass,    7000, 2500, 0, 1.2f,    .008f, 3.0f, .35f, 1.3f, 12, 4, .8f,  2, .3f, .25f,     0, 0, 0,             4.5f, 6,  .15f, .3f, 0}, // new age
 {W::Saw,      1500, 1000, .1f, 2,     .6f, 2, .85f, 1.2f,     16, 4, .85f,  1, 0, .25f,       0, 0, 0,             4.5f, 4,  .09f, .25f, 0},// warm
 {W::Saw,      6500, 1400, .5f, 1.1f,  .01f, 2.5f, .55f, .5f,  18, 4, .7f,   1, 0, .3f,        0, 0, 0,             5,    4,  0, 0,  0},    // polysynth
 {W::Voice,    3500, 2200, 0, 2,       .5f, 1.5f, .9f, 1.2f,   18, 4, .85f,  2, .15f, 0,       .05f, 2000, 0,       4.8f, 12, .1f, .3f, 0},  // choir pad
 {W::Glass,    4500, 2500, .2f, 3,     .7f, 2, .85f, 1.4f,     10, 3, .8f,   2, .35f, 0,       .06f, 4000, 0,       4.5f, 7,  .12f, .4f, 0}, // bowed glass
 {W::Bell,     6000, 2500, .3f, 3,     .4f, 2.5f, .7f, 1.2f,   14, 3, .8f,   1.4142f, .35f, 0, 0, 0, 0,             4,    5,  .2f, .4f, 0},  // metallic
 {W::Voice,    4000, 1800, .3f, 3,     .8f, 2, .9f, 1.8f,      16, 4, .9f,   2, .5f, 0,        .03f, 5000, 0,       4.2f, 9,  .08f, .5f, 0}, // halo
 {W::Saw,      5000, 350, .9f, 6,      1.0f, 3, .8f, 1.5f,     16, 4, .85f,  1, 0, .3f,        0, 0, 0,             4,    3,  .12f, .75f, 0},// sweep
 {W::Bell,     9000, 3000, 0, .5f,     .002f, 1.8f, 0, 1.0f,    9, 2, .8f,   2.756f, .4f, 0,   .07f, 6000, 0,       0, 0,     0, 0,  .33f},  // rain
 {W::Saw,      3000, 900, .3f, 3,      .9f, 3, .75f, 1.5f,     14, 3, .8f,   1.4983f, .7f, .4f,0, 0, 0,             4.5f, 6,  .1f, .35f, 0}, // soundtrack
 {W::Bell,     12000, 5000, 0, .8f,    .002f, 2.8f, 0, 1.0f,    6, 2, .7f,   3.01f, .35f, 0,   0, 0, 0,             5,    3,  0, 0,  0},     // crystal
 {W::Pulse,    6000, 1200, .3f, .7f,   .004f, 3.5f, .35f, 1.2f, 12, 3, .7f,  2, .2f, .2f,      .04f, 3000, 0,       4.5f, 6,  .1f, .2f, 0},  // atmosphere
 {W::Saw,      11000, 2500, .3f, 1.5f, .01f, 3.5f, .4f, 1.0f,  14, 3, .75f,  2, .4f, 0,        0, 0, 0,             5,    5,  0, 0,  0},     // brightness
 {W::Glass,    4000, 700, .8f, 2,      .9f, 3, .7f, 1.5f,      25, 3, .85f,  1.0595f, .4f, 0,  0, 0, 0,             .8f,  35, .3f, .8f, 0},  // goblins
 {W::Triangle, 7000, 2500, .3f, .8f,   .008f, 2.0f, .2f, 1.5f,  9, 2, .8f,   2, .35f, 0,       0, 0, 0,             4.5f, 5,  0, 0,  .3f},   // echoes
 {W::Pulse,    5000, 900, .9f, 1.5f,   .2f, 2.5f, .7f, 1.0f,   12, 3, .7f,   1.732f, .4f, 0,   0, 0, 0,             6.5f, 28, .5f, .7f, 0},  // sci-fi
};
inline const Design* designFor(int program) {
    return program >= kFirstDesign && program < kFirstDesign + kDesigns ? &kDesign[program - kFirstDesign] : nullptr;
}
} // namespace fmvst
