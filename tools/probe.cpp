// probe <channel> <program 0..127> <note> <velocity> <seconds> <out.f32>: dry mono render.
#include "../src/dsp/Synth.h"
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <vector>

int main(int argc, char** argv) {
    if (argc < 7) return 2;
    auto s = std::make_unique<fmvst::Synth>();
    s->prepare(48000);
    const int ch = std::atoi(argv[1]), n = (int)(std::atof(argv[5]) * 48000);
    if (argc > 7) s->controller(ch, 0, std::atoi(argv[7]));          // optional bank
    s->programChange(ch, std::atoi(argv[2]));
    s->controller(ch, 91, 0);
    s->noteOn(ch, std::atoi(argv[3]), std::atoi(argv[4]));
    std::vector<float> l(n), r(n);
    s->render(l.data(), r.data(), n);
    FILE* f = std::fopen(argv[6], "wb");
    for (int i = 0; i < n; ++i) { const float m = .5f * (l[i] + r[i]); std::fwrite(&m, 4, 1, f); }
    std::fclose(f);
    return 0;
}
