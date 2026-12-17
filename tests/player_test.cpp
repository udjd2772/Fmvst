// Runs the real FmvstProcessor (JUCE) headless: plays a generated MIDI file through processBlock with
// host-like block sizes and checks that no event is lost, doubled or late, and that every note is audible.
#include <juce_audio_utils/juce_audio_utils.h>
#include "../src/plugin/Processor.h"
#include <random>
#include <memory>
#include <cmath>
#include <cstdio>

static int failures = 0;
#define CHECK(c, ...) do { if (!(c)) { ++failures; std::printf("FAIL %s:%d  ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

struct Expect { double t; int ch, note; };

static std::vector<Expect> buildFile(const juce::File& f, double seconds) {
    juce::MidiMessageSequence seq;
    std::vector<Expect> exp;
    const double tps = 960.0;                       // 480 ticks per quarter at 120 bpm
    seq.addEvent(juce::MidiMessage::tempoMetaEvent(500000), 0);
    int k = 0;
    for (double t = 0.5; t < seconds; t += 0.2, ++k) {                 // a melody on channel 1: one note every 0.2 s
        const int n = 60 + (k * 7) % 24;
        seq.addEvent(juce::MidiMessage::noteOn(1, n, (juce::uint8)100), std::round(t * tps));
        seq.addEvent(juce::MidiMessage::noteOff(1, n), std::round((t + .15) * tps));
        exp.push_back({std::round(t * tps) / tps, 0, n});
    }
    for (double t = 1.0; t < seconds; t += 0.5, ++k)                   // chords on channels 2..5
        for (int ch = 2; ch <= 5; ++ch) for (int j = 0; j < 4; ++j) {
            const int n = 36 + ch * 5 + j * 4;
            seq.addEvent(juce::MidiMessage::noteOn(ch, n, (juce::uint8)80), std::round(t * tps));
            seq.addEvent(juce::MidiMessage::noteOff(ch, n), std::round((t + .4) * tps));
            exp.push_back({std::round(t * tps) / tps, ch - 1, n});
        }
    seq.sort(); seq.updateMatchedPairs();
    juce::MidiFile mf; mf.setTicksPerQuarterNote(480); mf.addTrack(seq);
    f.deleteFile();
    juce::FileOutputStream out(f);
    mf.writeTo(out);
    return exp;
}

struct Run { std::vector<std::pair<double, std::pair<int,int>>> ons; std::vector<float> audio; };

static Run play(FmvstProcessor& p, double rate, double seconds, int maxBlock, std::mt19937& rng, bool fixedBlock) {
    Run r;
    long pos = 0;
    const long total = (long)(seconds * rate);
    while (pos < total) {
        const int n = fixedBlock ? maxBlock : 1 + (int)(rng() % (unsigned)maxBlock);
        if (pos % (long)rate < n) std::printf("  t=%ld s block=%d\n", pos / (long)rate, n);
        juce::AudioBuffer<float> buf(2, n);
        buf.clear();
        juce::MidiBuffer midi;
        p.processBlock(buf, midi);
        for (const auto e : midi) {
            const auto m = e.getMessage();
            if (m.isNoteOn()) r.ons.push_back({(double)(pos + e.samplePosition) / rate, {m.getChannel() - 1, m.getNoteNumber()}});
        }
        for (int i = 0; i < n; ++i) r.audio.push_back(.5f * (buf.getSample(0, i) + buf.getSample(1, i)));
        pos += n;
    }
    return r;
}

static void verify(const Run& r, const std::vector<Expect>& exp, double rate, double upTo, const char* label) {
    std::vector<Expect> want;
    for (const auto& e : exp) if (e.t < upTo - 0.3) want.push_back(e);
    std::vector<std::pair<double, std::pair<int,int>>> got;
    for (const auto& o : r.ons) if (o.first < upTo - 0.3) got.push_back(o);
    CHECK(got.size() == want.size(), "%s: %zu note-ons delivered, %zu expected", label, got.size(), want.size());
    // each expected note must appear once, within 2 samples
    std::vector<char> used(got.size(), 0);
    int missing = 0, late = 0;
    for (const auto& e : want) {
        bool found = false;
        for (size_t i = 0; i < got.size() && !found; ++i)
            if (!used[i] && got[i].second.first == e.ch && got[i].second.second == e.note && std::fabs(got[i].first - e.t) < 2.5 / rate) { used[i] = 1; found = true; }
        if (!found) ++missing;
    }
    (void)late;
    CHECK(missing == 0, "%s: %d notes missing or out of time", label, missing);
    // every melody note has to be audible
    int silent = 0, checked = 0;
    for (const auto& e : want) {
        if (e.ch != 0) continue;
        const long a = (long)((e.t + .03) * rate), b = (long)((e.t + .12) * rate);
        if (b >= (long)r.audio.size()) continue;
        double s = 0; for (long i = a; i < b; ++i) s += (double)r.audio[(size_t)i] * r.audio[(size_t)i];
        ++checked;
        if (std::sqrt(s / (double)(b - a)) < 1e-4) { if (silent++ < 5) std::printf("  silent melody note at %.2f s (note %d)\n", e.t, e.note); }
    }
    CHECK(silent == 0, "%s: %d of %d melody notes are silent", label, silent, checked);
    for (float v : r.audio) if (!std::isfinite(v)) { CHECK(false, "%s: non-finite sample", label); break; }
}

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    juce::ScopedJuceInitialiser_GUI init;
    const double seconds = 40;
    const auto file = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("fmvst_player_test.mid");
    const auto exp = buildFile(file, seconds);
    std::printf("%zu expected note-ons\n", exp.size());
    std::mt19937 rng(7);

    struct Cfg { double rate; int block; bool fixed; const char* name; } cfgs[] = {
        {48000, 512, true, "48k fixed 512"}, {44100, 128, true, "44.1k fixed 128"}, {48000, 2048, false, "48k random <=2048"},
        {96000, 1024, false, "96k random <=1024"}, {48000, 64, false, "48k random <=64"}};
    for (const auto& c : cfgs) {
        auto up = std::make_unique<FmvstProcessor>(); auto& p = *up;      // the real plugin lives on the heap; the synth is far larger than a Windows stack
        p.setPlayConfigDetails(0, 2, c.rate, c.block);
        p.prepareToPlay(c.rate, c.block);
        CHECK(p.loadMidiFile(file), "%s: load failed", c.name);
        p.play();
        const auto r = play(p, c.rate, seconds - 2, c.block, rng, c.fixed);
        verify(r, exp, c.rate, seconds - 2, c.name);
        std::printf("%s: %zu note-ons, play position %.2f s\n", c.name, r.ons.size(), p.songSeconds.load());
    }

    {   // pause and resume in the middle, then stop and play again from the top
        auto up = std::make_unique<FmvstProcessor>(); auto& p = *up;      // the real plugin lives on the heap; the synth is far larger than a Windows stack
        p.setPlayConfigDetails(0, 2, 48000, 512);
        p.prepareToPlay(48000, 512);
        p.loadMidiFile(file); p.play();
        const auto a = play(p, 48000, 5, 512, rng, true);
        p.pause();
        play(p, 48000, 1, 512, rng, true);
        const double at = p.songSeconds.load();
        p.play();
        const auto b = play(p, 48000, 5, 512, rng, true);
        CHECK(std::fabs(p.songSeconds.load() - (at + 5)) < .05, "resume position %.3f, wanted %.3f", p.songSeconds.load(), at + 5);
        size_t expected = 0; for (const auto& e : exp) if (e.t < at + 5 - 0.01) ++expected;
        CHECK(a.ons.size() + b.ons.size() >= expected - 2 && a.ons.size() + b.ons.size() <= expected + 2, "pause/resume delivered %zu, expected about %zu", a.ons.size() + b.ons.size(), expected);
        p.stopSong();
        play(p, 48000, 1, 512, rng, true);
        CHECK(p.songSeconds.load() < .05, "stop did not rewind (%f)", p.songSeconds.load());
        p.play();
        const auto c = play(p, 48000, 3, 512, rng, true);
        size_t first = 0; for (const auto& e : exp) if (e.t < 3 - 0.01) ++first;
        CHECK(c.ons.size() + 2 >= first && c.ons.size() <= first + 2, "restart delivered %zu, expected about %zu", c.ons.size(), first);
    }
    file.deleteFile();
    std::printf("%d failure(s)\n", failures);
    return failures ? 1 : 0;
}
