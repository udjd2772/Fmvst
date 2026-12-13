// Patch data model. Sounds are pure data so the bank can grow without touching DSP code.
#pragma once
#include <array>

namespace fmvst {
enum class Type { Off, FM, Additive, VA, String, Modal, Noise };

struct Layer {
    Type type = Type::Off;
    float level = 0, ratio = 1;                 // ratio: frequency multiplier
    float a = .002f, d = 1, s = 0, r = .2f;     // envelope: seconds, sustain 0..1
    float p1 = 0, p2 = 0, p3 = 0;               // see Voice.h
};

struct Patch {
    const char* name = "";
    std::array<Layer, 4> layers {};
    float cutoff = 9000, vibrato = 0, chorus = 0, reverb = .2f;
};

const Patch& gmPatch(int program);              // 0..127
} // namespace fmvst
