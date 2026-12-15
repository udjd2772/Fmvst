// Orange dot matrix style display in the manner of a Sound Canvas: part, sound, variation, voices, 16 part meters, latest MIDI events.
#pragma once
#include "Processor.h"

class Lcd : public juce::Component {
public:
    explicit Lcd(FmvstProcessor& p) : processor(p) {}

    void update() {
        const unsigned count = processor.eventCount();
        if (count != seen) {                       // follow the part that played last
            seen = count;
            const auto e = processor.eventAt(0);
            if (e.kind >= 1 && e.kind <= 4) shown = e.ch;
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
        const int program = processor.partProgram[(size_t)part].load();
        const int bank = processor.partBank[(size_t)part].load();
        const juce::String sound = part == 9 ? drumKit(program) : juce::String(fmvst::gmPatch(program).name);
        const juce::String kind = part == 9 ? juce::String() : juce::String(fmvst::kindOf(bank).name);

        auto text = [&](juce::String s, int x, int y, bool lit = true) {
            g.setColour(lit ? bright : dim);
            g.drawText(s, glass.getX() + x, glass.getY() + y, 600, 18, juce::Justification::left, false);
        };
        text(juce::String::formatted("PART %02d", part + 1), 8, 4);
        text(juce::String::formatted("%03d", program + 1), 90, 4);
        text(sound.toUpperCase().substring(0, 24), 130, 4);
        text(kind.toUpperCase(), 340, 4, bank != 0);
        text(juce::String::formatted("VOICES %03d/256", processor.voices.load()), glass.getWidth() - 160, 4);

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

        // the latest events, newest first
        for (int i = 0; i < 3; ++i)
            text(describe(processor.eventAt(i), idle > 120 && i == 0 ? 0 : 1), 8, 100 + i * 16, i == 0 && idle < 40);
    }

private:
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
