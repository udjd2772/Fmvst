// Orange dot matrix style display in the manner of a Sound Canvas: part, sound, variation, voices, 16 part meters, latest MIDI events.
#pragma once
#include "Processor.h"
#include <functional>

class Lcd : public juce::Component {
public:
    explicit Lcd(FmvstProcessor& p) : processor(p) {}

    // The part on show stays where it was put, unless following is on.
    int part() const { return shown; }
    void selectPart(int p) { shown = juce::jlimit(0, 15, p); repaint(); }
    bool following = false;
    int page = 0;                                   // 0 main, 1 all parts, 2 event list
    static constexpr int kPages = 3;
    std::function<void(int)> onPartChosen;

    void mouseDown(const juce::MouseEvent& e) override {
        const auto glass = getLocalBounds().toFloat().reduced(5.f);
        int chosen = -1;
        if (page == 0) {
            const float x0 = glass.getX() + 12, w = (glass.getWidth() - 150) / 16.f;
            if (e.y > glass.getY() + 28 && e.y < glass.getY() + 100 && e.x >= x0 && e.x < x0 + 16 * w) chosen = (int)((e.x - x0) / w);
        } else if (page == 1) {
            const float colW = glass.getWidth() / 2;
            const int row = (int)((e.y - glass.getY() - 4) / 17.f), col = e.x >= glass.getX() + colW ? 1 : 0;
            if (row >= 0 && row < 8) chosen = col * 8 + row;
        }
        if (chosen >= 0 && chosen < 16) { shown = chosen; following = false; if (onPartChosen) onPartChosen(chosen); repaint(); }
    }

    void update() {
        const unsigned count = processor.eventCount();
        if (count != seen) {
            seen = count;
            const auto e = processor.eventAt(0);
            if (following && e.kind >= 1 && e.kind <= 4) shown = e.ch;      // only when asked to
            idle = 0;
        } else
            ++idle;
        for (int i = 0; i < 16; ++i) {
            const float v = processor.level[(size_t)i].load();
            const float db = 20.f * std::log10(std::max(v, 1e-4f));
            const float target = juce::jlimit(0.f, 1.f, (db + 54.f) / 54.f);
            bars[(size_t)i] = std::max(target, bars[(size_t)i] - .06f);
        }
        const float peak = processor.outPeak.load();
        out = std::max(juce::jlimit(0.f, 1.f, (20.f * std::log10(std::max(peak, 1e-4f)) + 54.f) / 54.f), out - .05f);
        repaint();
    }

    void paint(juce::Graphics& g) override {
        const auto bright = juce::Colour(0xffff9d1e), dim = juce::Colour(0xff3b2308), back = juce::Colour(0xff130a02);
        auto area = getLocalBounds().toFloat();
        g.setColour(juce::Colour(0xff050505)); g.fillRoundedRectangle(area, 6.f);
        auto glass = area.reduced(5.f);
        g.setColour(back); g.fillRect(glass);
        const auto mono = juce::Font(juce::FontOptions(juce::Font::getDefaultMonospacedFontName(), 15.f, juce::Font::bold));
        g.setFont(mono);

        const int part = juce::jlimit(0, 15, shown);
        if (page == 1) { paintParts(g, glass, bright, dim); return; }
        if (page == 2) { paintEvents(g, glass, bright, dim); return; }
        const int program = processor.partProgram[(size_t)part].load();
        const int bank = processor.partBank[(size_t)part].load();
        const bool drumPart = processor.partDrum[(size_t)part].load();
        const juce::String sound = drumPart ? drumKit(program) : juce::String(fmvst::gmPatch(program).name);
        const juce::String kind = drumPart ? juce::String() : juce::String(fmvst::kindOf(bank).name);

        auto text = [&](juce::String s, int x, int y, bool lit = true) {
            g.setColour(lit ? bright : dim);
            g.drawText(s, glass.getX() + x, glass.getY() + y, 600, 18, juce::Justification::left, false);
        };
        text(juce::String::formatted("PART %02d", part + 1), 8, 4);
        if (following) text("F", 76, 4);
        text(juce::String::formatted("%03d", program + 1), 90, 4);
        text(sound.toUpperCase().substring(0, 24), 130, 4);
        text(kind.toUpperCase(), 340, 4, bank != 0);
        text(juce::String::formatted("VOICES %03d/%03d", processor.voices.load(), processor.voiceCap.load()), glass.getWidth() - 170, 4);

        // 16 part meters, ten segments each
        const float x0 = glass.getX() + 12, top = glass.getY() + 30, w = (glass.getWidth() - 150) / 16.f;
        for (int i = 0; i < 16; ++i) {
            const int lit = (int)std::round(bars[(size_t)i] * 10);
            for (int s = 0; s < 10; ++s) {
                g.setColour(s < lit ? bright : dim);
                g.fillRect(x0 + i * w, top + (9 - s) * 6.f, w - 5.f, 4.f);
            }
            g.setColour(i == part ? bright : dim);
            g.drawText(juce::String(i + 1), (int)(x0 + i * w - 4), (int)top + 62, (int)w + 3, 14, juce::Justification::centred, false);
        }
        // output level
        const float ox = glass.getRight() - 120;
        text("OUTPUT", (int)(ox - glass.getX()), 26);
        for (int s = 0; s < 20; ++s) {
            g.setColour(s < (int)std::round(out * 20) ? (s > 17 ? juce::Colour(0xffff4a1a) : bright) : dim);
            g.fillRect(ox + s * 5.f, glass.getY() + 48.f, 3.f, 12.f);
        }
        text(juce::String::formatted("VOL %3d%%", (int)std::round(*processor.volume * 100)), (int)(ox - glass.getX()), 64);
        text(juce::String::formatted("CPU %3d%%", (int)std::round(processor.cpuLoad.load() * 100)), (int)(ox - glass.getX()), 82, processor.voiceCap.load() >= fmvst::Synth::kPolyphony);
        const bool muted = (processor.muteMask.load() >> part & 1) != 0, soloed = processor.solo.load() == part;
        if (muted || soloed) text(muted ? "MUTE" : "SOLO", (int)(ox - glass.getX()) + 80, 64);

        // the latest events, newest first
        for (int i = 0; i < 3; ++i)
            text(describe(processor.eventAt(i), idle > 120 && i == 0 ? 0 : 1), 8, 100 + i * 16, i == 0 && idle < 40);
    }

private:
    void paintParts(juce::Graphics& g, juce::Rectangle<float> glass, juce::Colour bright, juce::Colour dim) {
        g.setFont(juce::Font(juce::FontOptions(juce::Font::getDefaultMonospacedFontName(), 13.f, juce::Font::bold)));
        const float colW = glass.getWidth() / 2;
        for (int i = 0; i < 16; ++i) {
            const float x = glass.getX() + 8 + (i / 8) * colW, y = glass.getY() + 4 + (i % 8) * 17.f;
            const int program = processor.partProgram[(size_t)i].load(), bank = processor.partBank[(size_t)i].load();
            const bool drum = processor.partDrum[(size_t)i].load();
            const juce::String name = drum ? drumKit(program) : juce::String(fmvst::gmPatch(program).name);
            const juce::String tag = drum || bank == 0 ? juce::String() : juce::String(fmvst::kindOf(bank).name).substring(0, 4);
            const bool on = i == shown;
            if (on) { g.setColour(juce::Colour(0xff3b2308)); g.fillRect(x - 4, y - 1, colW - 8, 16.f); }
            g.setColour(on || bars[(size_t)i] > .05f ? bright : dim);
            g.drawText(juce::String::formatted("%02d %03d ", i + 1, program + 1) + name.toUpperCase().substring(0, 20) + " " + tag.toUpperCase(),
                       (int)x, (int)y, (int)colW - 8, 16, juce::Justification::left, false);
        }
    }
    void paintEvents(juce::Graphics& g, juce::Rectangle<float> glass, juce::Colour bright, juce::Colour dim) {
        g.setFont(juce::Font(juce::FontOptions(juce::Font::getDefaultMonospacedFontName(), 14.f, juce::Font::bold)));
        for (int i = 0; i < FmvstProcessor::kLog; ++i) {
            g.setColour(i == 0 ? bright : dim.brighter(.35f));
            g.drawText(describe(processor.eventAt(i), 1), (int)glass.getX() + 8, (int)glass.getY() + 6 + i * 21, (int)glass.getWidth() - 16, 18, juce::Justification::left, false);
        }
    }
    static juce::String drumKit(int program) {
        switch (program & 0x78) {
        case 8: return "Room Set"; case 16: return "Power Set"; case 24: return "Electronic Set";
        case 32: return "Jazz Set"; case 48: return "Orchestra Set"; default: return "Standard Set";
        }
    }
    static juce::String describe(const FmvstProcessor::Event& e, int) {
        static const char* names[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
        const auto ch = juce::String::formatted("CH%02d", e.ch + 1);
        switch (e.kind) {
        case 1: return "NOTE ON   " + ch + " " + juce::String(names[e.a % 12]) + juce::String(e.a / 12 - 1).paddedRight(' ', 3) + " VEL " + juce::String(e.b);
        case 2: return "PROGRAM   " + ch + " " + juce::String::formatted("%03d ", e.a + 1) + juce::String(fmvst::gmPatch(e.a).name).toUpperCase().substring(0, 20);
        case 3: return "CONTROL   " + ch + " CC" + juce::String(e.a) + " = " + juce::String(e.b);
        case 4: return "PITCHBEND " + ch + " " + juce::String(e.a - 64);
        case 5: return e.b ? "GS RESET" : "RESET";
        default: return "";
        }
    }

    FmvstProcessor& processor;
    std::array<float, 16> bars {};
    float out = 0;
    int shown = 0, idle = 0;
    unsigned seen = 0;
};
