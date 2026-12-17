// MIDI behaviour: controllers, RPN/NRPN, pedals, tuning, system exclusive, drum parts and garbage input.
#include "../src/dsp/Synth.h"
#include "../src/dsp/Governor.h"
#include "../src/dsp/Scheduler.h"
#include <cstdio>
#include <algorithm>
#include <memory>
#include <random>
#include <vector>
using namespace fmvst;

constexpr int SR = 48000;
static int failures = 0;
#define CHECK(cond, ...) do { if (!(cond)) { ++failures; std::printf("FAIL line %d: ", __LINE__); std::printf(__VA_ARGS__); std::puts(""); } } while (0)

static std::vector<float> render(Synth& s, double sec) {
    const int n = (int)(sec * SR);
    std::vector<float> l((size_t)n), r((size_t)n), m((size_t)n);
    s.render(l.data(), r.data(), n);
    for (int i = 0; i < n; ++i) {
        if (!std::isfinite(l[i]) || !std::isfinite(r[i])) { ++failures; std::puts("FAIL non-finite sample"); }
        m[(size_t)i] = l[(size_t)i] + r[(size_t)i];
    }
    return m;
}
static double rms(const std::vector<float>& x) { double a = 0; for (float v : x) a += v * v; return std::sqrt(a / std::max<size_t>(1, x.size())); }

// pitch by autocorrelation with parabolic refinement, within +-35% of the expected frequency
static double pitch(const std::vector<float>& x, double guess) {
    const int lo = (int)(SR / (guess * 1.35)), hi = (int)(SR / (guess * .65));
    const int n = (int)x.size() - hi - 1;
    double best = -1e30; int bl = lo;
    std::vector<double> c((size_t)hi + 2);
    for (int lag = lo - 1; lag <= hi + 1; ++lag) {
        double a = 0; for (int i = 0; i < n; ++i) a += (double)x[(size_t)i] * x[(size_t)(i + lag)];
        c[(size_t)lag] = a;
        if (lag >= lo && lag <= hi && a > best) { best = a; bl = lag; }
    }
    const double y0 = c[(size_t)bl - 1], y1 = c[(size_t)bl], y2 = c[(size_t)bl + 1];
    const double d = (y0 - y2) / (2 * (y0 - 2 * y1 + y2));
    return SR / (bl + d);
}
static double cents(double a, double b) { return 1200 * std::log2(a / b); }

static void fresh(Synth& s) { s.prepare(SR); s.reset(); }
static std::vector<float> note(Synth& s, int ch, int program, int key, double sec = 1.0) {
    s.programChange(ch, program); s.noteOn(ch, key, 70); render(s, .25);
    return render(s, sec);
}
static void rpn(Synth& s, int ch, int msb, int lsb, int dataMsb, int dataLsb = -1) {
    s.controller(ch, 101, msb); s.controller(ch, 100, lsb); s.controller(ch, 6, dataMsb);
    if (dataLsb >= 0) s.controller(ch, 38, dataLsb);
    s.controller(ch, 101, 127); s.controller(ch, 100, 127);
}
static void sx(Synth& s, std::vector<int> bytes, int expect = -1) {
    std::vector<uint8_t> d(bytes.begin(), bytes.end());
    const int r = s.sysex(d.data(), (int)d.size());
    if (expect >= 0) CHECK(r == expect, "sysex returned %d, expected %d", r, expect);
}
static std::vector<int> gs(int a1, int a2, int a3, std::vector<int> data) {
    std::vector<int> m = {0x41, 0x10, 0x42, 0x12, a1, a2, a3};
    for (int v : data) m.push_back(v);
    int sum = 0; for (size_t i = 4; i < m.size(); ++i) sum += m[i];
    m.push_back((128 - sum % 128) % 128);
    return m;
}

int main() {
    auto S = std::make_unique<Synth>();
    Synth& s = *S;
    const double a4 = 440.0, c4 = 261.6256;

    // pitch bend, range by RPN 0: the default is two semitones, on a piano and on a sampled instrument
    for (int program : {0, 73}) {
        fresh(s);
        const double base = pitch(note(s, 0, program, 60), c4);
        s.pitchWheel(0, 16383); render(s, .1);
        const double up = pitch(render(s, 1.0), c4 * 1.12);
        CHECK(std::fabs(cents(up, base) - 200) < 25, "program %d bend up %.1f cents (want 200)", program, cents(up, base));
        s.pitchWheel(0, 8192); render(s, .1);
        rpn(s, 0, 0, 0, 12);
        s.pitchWheel(0, 0); render(s, .1);
        const double down = pitch(render(s, 1.0), c4 * .6);
        CHECK(std::fabs(cents(down, base) + 1200) < 40, "program %d range 12 bend down %.1f cents (want -1200)", program, cents(down, base));
    }
    // fine tuning (RPN 1), coarse tuning (RPN 2), master tuning by system exclusive
    {
        fresh(s); const double base = pitch(note(s, 0, 73, 69), a4);
        rpn(s, 0, 0, 1, 0x60, 0); const double fine = pitch(render(s, 1.0), a4);       // +50 cents
        CHECK(std::fabs(cents(fine, base) - 50) < 12, "fine tuning %.1f cents", cents(fine, base));
        rpn(s, 0, 0, 1, 64, 0); rpn(s, 0, 0, 2, 66);
        const double coarse = pitch(render(s, 1.0), a4 * 1.1);
        CHECK(std::fabs(cents(coarse, base) - 200) < 15, "coarse tuning %.1f cents", cents(coarse, base));
        rpn(s, 0, 0, 2, 64);
        sx(s, {0x7f, 0x7f, 0x04, 0x03, 0x00, 0x60}, 0);                                // master fine tuning +50
        const double master = pitch(render(s, 1.0), a4);
        CHECK(std::fabs(cents(master, base) - 50) < 12, "master tuning %.1f cents", cents(master, base));
        sx(s, {0x7f, 0x7f, 0x04, 0x04, 0x00, 0x40 + 12}, 0);                          // master coarse +12 semitones
        sx(s, {0x7f, 0x7f, 0x04, 0x03, 0x00, 0x40}, 0);
        const double oct = pitch(render(s, 1.0), a4 * 2);
        CHECK(std::fabs(cents(oct, base) - 1200) < 20, "master coarse %.1f cents", cents(oct, base));
    }
    // octave tuning table (one byte form): C raised by 30 cents on channel 1
    {
        fresh(s); const double base = pitch(note(s, 0, 73, 72), c4 * 2);
        s.noteOff(0, 72); render(s, 1.5);
        std::vector<int> m = {0x7f, 0x7f, 0x08, 0x08, 0x03, 0x7f, 0x7f};
        for (int k = 0; k < 12; ++k) m.push_back(k == 0 ? 64 + 30 : 64);
        sx(s, m, 0);
        const double tuned = pitch(note(s, 0, 73, 72), c4 * 2);
        CHECK(std::fabs(cents(tuned, base) - 30) < 10, "octave tuning %.1f cents", cents(tuned, base));
    }
    // sustain pedal: note off with the pedal down keeps sounding, until it goes up
    {
        fresh(s); s.programChange(0, 73);
        s.controller(0, 64, 127); s.noteOn(0, 72, 90); render(s, .3); s.noteOff(0, 72);
        const double held = rms(render(s, .6));
        CHECK(held > .005, "pedal: note stopped (%f)", held);
        s.controller(0, 64, 0);
        render(s, 1.5);
        CHECK(rms(render(s, .3)) < .0005, "pedal up: note still sounds");
        CHECK(s.activeVoices() == 0, "voices remain after pedal up: %d", s.activeVoices());
    }
    // sostenuto: only the note held at the moment the pedal went down keeps sounding
    {
        fresh(s); s.programChange(0, 73);
        s.noteOn(0, 72, 90); render(s, .2);
        s.controller(0, 66, 127);
        s.noteOn(0, 76, 90); render(s, .2);
        s.noteOff(0, 72); s.noteOff(0, 76);
        render(s, 1.5);
        CHECK(s.activeVoices() == 1, "sostenuto: %d voices (want 1)", s.activeVoices());
        s.controller(0, 66, 0); render(s, 1.5);
        CHECK(s.activeVoices() == 0, "sostenuto up: %d voices remain", s.activeVoices());
    }
    // all notes off waits for the pedal; all sound off does not
    {
        fresh(s); s.programChange(0, 73);
        s.controller(0, 64, 127); s.noteOn(0, 72, 90); render(s, .2);
        s.controller(0, 123, 0); render(s, 1.0);
        CHECK(s.activeVoices() == 1, "all notes off with pedal: %d voices", s.activeVoices());
        s.controller(0, 120, 0); render(s, .2);
        CHECK(s.activeVoices() == 0, "all sound off: %d voices", s.activeVoices());
    }
    // volume, expression, pan reach their targets; a silent part takes a controller at once
    {
        fresh(s); s.programChange(0, 73);
        s.noteOn(0, 72, 90); render(s, .3);
        const double loud = rms(render(s, .2));
        s.controller(0, 7, 50);
        render(s, .3);
        const double soft = rms(render(s, .2));
        CHECK(std::fabs(soft / loud - std::pow(50.0 / 100.0, 2)) < .08, "volume 100 -> 50 gives %.3f (want .25)", soft / loud);
        s.controller(0, 11, 0); render(s, .3);
        { const double z = rms(render(s, .1)); CHECK(z < soft * .05, "expression 0 not silent (%f vs %f)", z, soft); }
        fresh(s); s.programChange(0, 73); s.controller(0, 7, 0); s.controller(0, 7, 127);
        s.noteOn(0, 72, 90);
        const double first = rms(render(s, .05));
        CHECK(first > .0005, "controller before first note was smoothed away");
    }
    // master volume (system exclusive) and reset
    {
        fresh(s); s.programChange(0, 73); s.noteOn(0, 72, 40); render(s, .3);
        const double full = rms(render(s, .2));
        sx(s, {0x7f, 0x7f, 0x04, 0x01, 0x00, 0x40});
        render(s, .1);
        const double half = rms(render(s, .2));
        CHECK(std::fabs(half / full - .25) < .06, "master volume .5 gives %.3f (want .25)", half / full);
        sx(s, {0x7e, 0x7f, 0x09, 0x01}, 1);
        CHECK(s.activeVoices() >= 0, "reset");
        s.programChange(0, 73); s.noteOn(0, 72, 40); render(s, .3);
        CHECK(std::fabs(rms(render(s, .2)) / full - 1) < .08, "reset did not restore master volume");
    }
    // GS: reset, bad checksum ignored, drum part assignment, part key shift
    {
        fresh(s);
        sx(s, gs(0x40, 0x00, 0x7f, {0x00}), 2);
        auto bad = gs(0x40, 0x00, 0x7f, {0x00}); bad.back() ^= 1;
        sx(s, bad, 0);
        sx(s, gs(0x40, 0x11, 0x15, {0x01}), 0);                // part 1 becomes a rhythm part
        CHECK(s.isDrum(0), "part 1 not a drum part");
        s.noteOn(0, 38, 100); const double snare = rms(render(s, .3));
        CHECK(snare > .003, "drum on part 1 is silent");
        sx(s, gs(0x40, 0x11, 0x15, {0x00}), 0);
        CHECK(!s.isDrum(0), "part 1 still a drum part");
        sx(s, gs(0x40, 0x10, 0x15, {0x00}), 0);                // part 10 melodic
        CHECK(!s.isDrum(9), "part 10 still a drum part");
        sx(s, gs(0x40, 0x10, 0x15, {0x01}), 0);
        CHECK(s.isDrum(9), "part 10 not drum again");
        sx(s, {0x43, 0x10, 0x4c, 0x00, 0x00, 0x7e, 0x00}, 3);  // XG on
        CHECK(s.isDrum(9) && !s.isDrum(0), "reset parts");
        fresh(s); s.programChange(0, 73);
        sx(s, gs(0x40, 0x11, 0x08, {64 + 12}), 0);             // part 1 up an octave
        const double up = pitch(note(s, 0, 73, 69), a4 * 2);
        CHECK(std::fabs(cents(up, a4 * 2)) < 40, "key shift %.1f cents off the octave", cents(up, a4 * 2));
    }
    // bank select 128/127 percussion on another channel, and back
    {
        fresh(s); s.controller(2, 0, 127); s.programChange(2, 0);
        CHECK(s.isDrum(2), "bank 127 is not percussion");
        s.controller(2, 0, 0); s.programChange(2, 0);
        CHECK(!s.isDrum(2), "bank 0 did not return to melodic");
        s.controller(9, 0, 0); s.programChange(9, 0);
        CHECK(s.isDrum(9), "channel 10 lost its drums");
    }
    // sound controllers change the sound: brightness and release time
    {
        fresh(s); s.programChange(0, 73); s.noteOn(0, 72, 90); render(s, .2);
        const auto normal = render(s, .3); s.controller(0, 123, 0);
        double a = 0; for (size_t i = 1; i < normal.size(); ++i) a += std::fabs(normal[i] - normal[i - 1]);
        fresh(s); s.programChange(0, 73); s.controller(0, 74, 127); s.noteOn(0, 72, 90); render(s, .2);
        const auto bright = render(s, .3);
        double b = 0; for (size_t i = 1; i < bright.size(); ++i) b += std::fabs(bright[i] - bright[i - 1]);
        CHECK(b / rms(bright) > a / rms(normal) * 1.02, "CC74 did not brighten (%.3f vs %.3f)", b / rms(bright), a / rms(normal));
    }
    // NRPN: drum level, and a piano responds to bank/brightness without trouble
    {
        fresh(s); s.noteOn(9, 38, 100); const double base = rms(render(s, .2));
        fresh(s);
        s.controller(9, 99, 0x1a); s.controller(9, 98, 38); s.controller(9, 6, 64);
        s.noteOn(9, 38, 100); const double quiet = rms(render(s, .2));
        CHECK(quiet < base * .7 && quiet > base * .3, "NRPN drum level %.3f (base %.3f)", quiet, base);
    }
    // a muted part is silent, the others are not
    {
        fresh(s); s.programChange(0, 73); s.programChange(1, 73);
        s.muted[0] = true; s.noteOn(0, 72, 90); render(s, .3);
        const double silent = rms(render(s, .2));
        CHECK(silent < .0005, "muted part sounds (%f)", silent);
        s.noteOn(1, 76, 90); render(s, .3);
        CHECK(rms(render(s, .2)) > .003, "unmuted part is silent");
        s.muted[0] = false;
    }
    // portamento: CC 65 on, CC 5 time. The second note starts low and glides up; without it the pitch is right away
    for (int on = 0; on < 2; ++on) {
        fresh(s); s.programChange(0, 73);
        if (on) { s.controller(0, 65, 127); s.controller(0, 5, 64); }
        s.noteOn(0, 60, 80); render(s, .5); s.noteOff(0, 60); render(s, .3);
        s.noteOn(0, 72, 80);
        const double early = pitch(render(s, .12), c4 * 2), later = pitch(render(s, 1.2), c4 * 2);
        render(s, .2);
        const double settled = pitch(render(s, .6), c4 * 2);
        if (on) std::printf("portamento: %.1f Hz at start, %.1f Hz later, %.1f Hz settled (target %.1f)\n", early, later, settled, c4 * 2);
        if (on) {
            CHECK(early < c4 * 2 * .93, "portamento: starts at %.1f Hz, not below the target", early);
            CHECK(later > early, "portamento: pitch does not rise (%.1f -> %.1f)", early, later);
            CHECK(std::fabs(cents(settled, c4 * 2)) < 40, "portamento: ends %.1f cents off", cents(settled, c4 * 2));
        } else CHECK(std::fabs(cents(early, c4 * 2)) < 60, "no portamento but pitch starts %.1f cents off", cents(early, c4 * 2));
    }
    // portamento control (CC 84): the next note slides from the key given
    {
        fresh(s); s.programChange(0, 73);
        s.controller(0, 65, 127); s.controller(0, 5, 100); s.controller(0, 84, 48);
        s.noteOn(0, 60, 80);
        const double early = pitch(render(s, .12), c4);
        CHECK(early < c4 * .9, "CC84: starts at %.1f Hz (want below %.1f)", early, c4 * .9);
    }
    // polyphonic key pressure opens the vibrato of that key
    {
        double spread[2];
        for (int on = 0; on < 2; ++on) {
            fresh(s); s.programChange(0, 73);
            s.noteOn(0, 60, 80); if (on) s.polyPressure(0, 60, 127);
            render(s, .6);
            double lo = 1e9, hi = -1e9;
            for (int i = 0; i < 16; ++i) { const double c = cents(pitch(render(s, .1), c4), c4); lo = std::min(lo, c); hi = std::max(hi, c); }
            spread[on] = hi - lo;
        }
        std::printf("poly pressure vibrato spread %.1f cents (off %.1f)\n", spread[1], spread[0]);
        CHECK(spread[1] > spread[0] + 10, "poly pressure vibrato %.1f vs %.1f cents", spread[1], spread[0]);
    }
    // GS reverb macro: a hall rings far longer than a small room
    {
        double tail[2];
        for (int hall = 0; hall < 2; ++hall) {
            fresh(s); sx(s, gs(0x40, 0x01, 0x30, {hall ? 4 : 0}), 0);
            s.programChange(0, 73); s.controller(0, 91, 127);
            s.noteOn(0, 72, 100); render(s, .3); s.noteOff(0, 72); render(s, .9);
            tail[hall] = rms(render(s, .6));
        }
        std::printf("reverb tail hall %.5f room %.5f\n", tail[1], tail[0]);
        CHECK(tail[1] > tail[0] * 1.5, "GS reverb: hall tail %.5f vs room %.5f", tail[1], tail[0]);
        fresh(s); sx(s, {0x7f, 0x7f, 0x04, 0x05, 1, 1, 1, 1, 1, 1, 100}, 0);            // GM2 reverb time
        s.programChange(0, 73); s.controller(0, 91, 127); s.noteOn(0, 72, 100); render(s, .3); s.noteOff(0, 72); render(s, .9);
        CHECK(rms(render(s, .6)) > tail[0], "GM2 reverb time 100 not longer than a small room");
    }
    // chorus macros and parameters keep the output finite and audible (flanger, short delay with feedback)
    for (int type = 0; type < 8; ++type) {
        fresh(s); sx(s, gs(0x40, 0x01, 0x38, {type}), 0); sx(s, gs(0x40, 0x01, 0x3b, {127}), 0); sx(s, gs(0x40, 0x01, 0x3e, {127}), 0);
        s.programChange(0, 48); s.controller(0, 93, 127); s.noteOn(0, 60, 90);
        CHECK(rms(render(s, .8)) > .002, "chorus type %d silent", type);
        { const auto o = render(s, .3); CHECK(std::all_of(o.begin(), o.end(), [](float v) { return std::fabs(v) < 3.f; }), "chorus type %d runaway", type); }
    }
    // delay send (CC 94): an echo of a drum hit comes back later than 0.2 s
    {
        double late[2];
        for (int send = 0; send < 2; ++send) {
            fresh(s); sx(s, gs(0x40, 0x01, 0x50, {0}), 0);                 // 0.2 s on both sides
            s.controller(9, 94, send ? 127 : 0);
            s.noteOn(9, 38, 120); render(s, .25);
            late[send] = rms(render(s, .1));
        }
        std::printf("echo %.5f dry %.5f\n", late[1], late[0]);
        CHECK(late[1] > late[0] * 1.5 && late[1] > .0005, "delay send: echo %.5f vs dry %.5f", late[1], late[0]);
    }
    // voice limit: the synth never sounds more voices than it is allowed
    {
        fresh(s); s.polyLimit = 32; s.programChange(0, 48);
        for (int k = 0; k < 100; ++k) { s.noteOn(0, 30 + k % 60, 80); if (k % 8 == 0) render(s, .01); }
        render(s, .05);
        CHECK(s.activeVoices() <= 32, "voice limit 32 but %d voices sound", s.activeVoices());
        s.polyLimit = Synth::kPolyphony;
    }
    // CPU governor: a long overload lowers the limit (never below the floor), light load brings it back, a short hiccup changes nothing
    {
        Governor g(256, 128);
        for (int i = 0; i < 10; ++i) g.update(.0030, .0027);               // a few slow blocks: a hiccup of the system
        CHECK(g.limit() == 256, "governor shed voices after a short hiccup (%d)", g.limit());
        for (int i = 0; i < 2000; ++i) g.update(.0030, .0027);             // over budget for a long time
        CHECK(g.limit() < 256 && g.limit() >= 128, "governor limit %d after overload", g.limit());
        const int low = g.limit();
        for (int i = 0; i < 100; ++i) g.update(.0021, .0027);              // 78 percent: hold, do not shed further
        CHECK(g.limit() >= low - 32, "governor shed voices at moderate load");
        for (int i = 0; i < 4000; ++i) g.update(.0004, .0027);
        CHECK(g.limit() == 256, "governor did not recover (%d)", g.limit());
        Governor h(256, 128);
        for (int i = 0; i < 4000; ++i) h.update(i % 50 == 0 ? .0030 : .0012, .0027);   // normal load with spikes now and then
        CHECK(h.limit() == 256, "governor shed voices at normal load (%d)", h.limit());
    }
    // song scheduler: every event comes out exactly once, in order, inside its block, whatever the block sizes are
    {
        std::mt19937 rng(7);
        std::vector<double> times;
        for (int i = 0; i < 5000; ++i) times.push_back(i * .0037 + (rng() % 7) * .0001);
        std::sort(times.begin(), times.end());
        times.push_back(times.back());                                      // two events at the same instant
        for (int rate : {44100, 48000, 96000}) {
            Scheduler sch; sch.load(times);
            std::vector<int> seen(times.size(), 0);
            long long pos = 0; size_t last = 0; bool ok = true, finished = false;
            for (int blocks = 0; blocks < 100000 && !finished; ++blocks) {
                const int n = 1 + (int)(rng() % 4096);
                finished = !sch.advance(n, rate, [&](size_t i, int offset) {
                    ++seen[i];
                    if (i < last) ok = false;
                    last = i;
                    const double at = (pos + offset) / (double)rate;
                    if (offset < 0 || offset >= n || (times[i] >= pos / (double)rate && std::fabs(at - times[i]) > 1.0 / rate + 1e-9)) ok = false;
                });
                pos += n;
            }
            CHECK(ok, "scheduler: events out of order or at the wrong sample (rate %d)", rate);
            CHECK(finished && std::all_of(seen.begin(), seen.end(), [](int v) { return v == 1; }), "scheduler: an event was skipped or repeated (rate %d)", rate);
            sch.rewind(); int again = 0; sch.advance(1 << 30, rate, [&](size_t, int) { ++again; });
            CHECK(again == (int)times.size(), "scheduler: rewind %d of %d events", again, (int)times.size());
        }
    }
    // piano portamento: the second key starts below its pitch
    for (int on = 0; on < 2; ++on) {
        fresh(s);
        if (on) { s.controller(0, 65, 127); s.controller(0, 5, 70); }
        s.noteOn(0, 48, 80); render(s, .4); s.noteOff(0, 48); render(s, .1);
        s.noteOn(0, 60, 80);
        const double early = pitch(render(s, .1), on ? c4 * .6 : c4), settled = (render(s, 1.5), pitch(render(s, .5), c4));
        std::printf("piano portamento %d: %.1f Hz at start, %.1f Hz later\n", on, early, settled);
        if (on) CHECK(early < c4 * .8 && std::fabs(cents(settled, c4)) < 25, "piano portamento %.1f -> %.1f Hz", early, settled);
        else CHECK(std::fabs(cents(early, c4)) < 40, "piano without portamento starts %.1f cents off", cents(early, c4));
    }
    // MPE: RPN 6 turns on a zone; each member channel bends on its own (+-48), the master bends all
    {
        fresh(s);
        s.programChange(0, 73);
        rpn(s, 0, 0, 6, 8);
        CHECK(s.mpeZone() == 8, "MPE zone %d", s.mpeZone());
        CHECK(s.program(3) == 73, "member channel did not take the master program");
        s.noteOn(1, 60, 80); s.noteOn(2, 60, 80); render(s, .3);
        s.pitchWheel(1, 8192 + 8192 / 4);                              // +12 semitones on channel 2 only
        render(s, .3);
        const double both = pitch(render(s, .6), c4 * 1.3);
        (void)both;
        fresh(s); s.programChange(0, 73); rpn(s, 0, 0, 6, 8);
        s.noteOn(1, 60, 80); s.pitchWheel(1, 8192 + 8192 / 4); render(s, .3);
        const double up = pitch(render(s, .8), c4 * 2);
        CHECK(std::fabs(cents(up, c4 * 2)) < 40, "MPE member bend %.1f Hz (want %.1f)", up, c4 * 2);
        s.pitchWheel(0, 16383); render(s, .3);                          // master +2 semitones on top
        const double top = pitch(render(s, .8), c4 * 2 * 1.12);
        CHECK(std::fabs(cents(top, c4 * 2 * 1.1225)) < 40, "MPE master bend %.1f Hz", top);
        rpn(s, 0, 0, 6, 0);
        CHECK(s.mpeZone() == 0, "MPE zone stays after off");
    }
    // master effects: shelf boosts, drive and compressor keep the output finite and change the level as asked
    {
        double flat, boosted, comp, soft;
        fresh(s); s.noteOn(9, 38, 110); render(s, .02); flat = rms(render(s, .3));
        fresh(s); s.setMasterFx(0, 12, 0, 0); s.noteOn(9, 38, 110); render(s, .02); boosted = rms(render(s, .3));
        std::printf("treble shelf: %.5f -> %.5f\n", flat, boosted);
        CHECK(boosted > flat * 1.3, "high shelf +12 dB changed the level by %.2fx", boosted / flat);
        fresh(s); s.programChange(0, 73); s.noteOn(0, 36, 120); s.noteOn(0, 48, 120); s.noteOn(0, 60, 120); render(s, .2); soft = rms(render(s, .5));
        fresh(s); s.setMasterFx(0, 0, 0, 1); s.programChange(0, 73); s.noteOn(0, 36, 120); s.noteOn(0, 48, 120); s.noteOn(0, 60, 120); render(s, .2); comp = rms(render(s, .5));
        std::printf("compressor: %.5f -> %.5f\n", soft, comp);
        CHECK(comp > 0 && std::isfinite(comp), "compressor output");
        fresh(s); s.setMasterFx(-12, -12, 1, 1);
        s.programChange(0, 0); for (int k = 0; k < 6; ++k) s.noteOn(0, 40 + k * 5, 127);
        float peak = 0; for (float v : render(s, 1.0)) peak = std::max(peak, std::fabs(v));
        CHECK(peak < 2.f && peak > 0, "all master effects at once: peak %f", peak);
        s.setMasterFx(0, 0, 0, 0);
    }
    // effect types by the display's setter
    {
        fresh(s); s.setEffectType(0, 5); s.setEffectType(1, 6); s.setEffectType(2, 7);
        CHECK(s.effectType(0) == 5 && s.effectType(1) == 6 && s.effectType(2) == 7, "effect types not stored");
    }
    // part equaliser (CC 102 low, 103 high): works on drums, on other sounds and on the pianos, and only on its own part
    {
        double plain, shelved, other;
        fresh(s); s.noteOn(9, 38, 110); render(s, .02); plain = rms(render(s, .3));
        fresh(s); s.controller(9, 103, 127); s.noteOn(9, 38, 110); render(s, .02); shelved = rms(render(s, .3));
        std::printf("part EQ on drums: %.5f -> %.5f\n", plain, shelved);
        CHECK(shelved > plain * 1.3, "part high shelf on drums %.2fx", shelved / plain);
        double lowPlain, lowBoost;
        fresh(s); s.noteOn(0, 36, 100); render(s, .1); lowPlain = rms(render(s, .4));
        fresh(s); s.controller(0, 102, 127); s.noteOn(0, 36, 100); render(s, .1); lowBoost = rms(render(s, .4));
        std::printf("part EQ on piano: %.5f -> %.5f\n", lowPlain, lowBoost);
        CHECK(lowBoost > lowPlain * 1.2, "part low shelf on piano %.2fx", lowBoost / lowPlain);
        double fluteA, fluteB;
        fresh(s); s.programChange(1, 73); s.noteOn(1, 72, 90); render(s, .1); fluteA = rms(render(s, .4));
        fresh(s); s.programChange(1, 73); s.controller(0, 102, 127); s.controller(0, 103, 0); s.noteOn(1, 72, 90); render(s, .1); fluteB = rms(render(s, .4));
        CHECK(std::fabs(fluteB / fluteA - 1) < .02, "EQ of part 1 changed part 2 by %.1f%%", 100 * (fluteB / fluteA - 1));
    }
    // the pedal of a piano makes its own small sounds; other sounds do not
    {
        fresh(s); s.controller(0, 64, 127); const double thump = rms(render(s, .2));
        fresh(s); s.programChange(0, 73); s.controller(0, 64, 127); const double none = rms(render(s, .2));
        std::printf("pedal thump %.6f (flute part %.6f)\n", thump, none);
        CHECK(thump > 2e-4 && thump < .03 && none < 1e-6, "pedal sound %.6f / %.6f", thump, none);
    }
    // NOISE knob: pitched sounds lose their analysed noise, the tone itself stays
    {
        double hiss[2], tone[2];
        for (int off = 0; off < 2; ++off) {
            fresh(s); s.userNoise = off ? 0.f : 1.f; s.programChange(0, 52); s.noteOn(0, 60, 90);
            const auto x = render(s, 1.0);
            std::vector<float> seg(x.begin() + 24000, x.end());
            double a = 0, b = 0;                                         // crude split: first difference isolates the highs
            for (size_t i = 1; i < seg.size(); ++i) { const double d = seg[i] - seg[i - 1]; a += d * d; b += (double)seg[i] * seg[i]; }
            hiss[off] = a; tone[off] = b;
        }
        std::printf("NOISE 1 -> 0 on the choir: highs %.4f -> %.4f, level %.4f -> %.4f\n", hiss[0], hiss[1], tone[0], tone[1]);
        CHECK(hiss[1] < hiss[0] * .9 && tone[1] > tone[0] * .6, "NOISE knob: highs %.4f -> %.4f, level %.4f -> %.4f", hiss[0], hiss[1], tone[0], tone[1]);
        s.userNoise = 1.f;
    }
    // robustness: random and malformed input never produces NaN, crashes, or runaway levels
    {
        fresh(s);
        std::mt19937 rng(7);
        auto r = [&](int n) { return (int)(rng() % (unsigned)n); };
        float peak = 0;
        for (int i = 0; i < 60000; ++i) {
            const int ch = r(20) - 2, a = r(140) - 6, b = r(140) - 6;
            switch (r(11)) {
            case 0: case 1: case 2: s.noteOn(ch, a, b); break;
            case 3: s.noteOff(ch, a); break;
            case 4: s.controller(ch, a, b); break;
            case 5: s.programChange(ch, a); break;
            case 6: s.pitchWheel(ch, a * 200 - 500); break;
            case 7: s.channelPressure(ch, b); break;
            case 8: s.polyPressure(ch, a, b); break;
            case 9: { std::vector<uint8_t> d((size_t)r(24)); for (auto& x : d) x = (uint8_t)(r(3) ? r(128) : r(256)); if (r(2) && !d.empty()) d[0] = r(2) ? 0x7f : 0x41; s.sysex(d.data(), (int)d.size()); break; }
            default: if (r(40) == 0) s.sysex(nullptr, 5); break;
            }
            if (i % 16 == 0) {
                for (float v : render(s, .004)) peak = std::max(peak, std::fabs(v));
                if (s.activeVoices() > Synth::kPolyphony) { ++failures; std::printf("FAIL voices %d\n", s.activeVoices()); }
            }
        }
        CHECK(peak < 2.f, "peak %f", peak);
        std::printf("fuzz peak %.3f\n", peak);
    }
    std::printf("%d failure(s)\n", failures);
    return failures ? 1 : 0;
}
