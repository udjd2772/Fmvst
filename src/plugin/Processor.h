#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "../dsp/Synth.h"
#include "../dsp/Governor.h"
#include "../bank/Variations.h"

class FmvstProcessor : public juce::AudioProcessor {
public:
    FmvstProcessor();
    void prepareToPlay(double rate, int blockSize) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout&) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    // Host programs select the sound on MIDI channel 1.
    int getNumPrograms() override { return 128; }
    int getCurrentProgram() override { return current; }
    void setCurrentProgram(int index) override;
    const juce::String getProgramName(int index) override;
    void changeProgramName(int, const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock&) override;
    void setStateInformation(const void*, int) override;

    const juce::String getName() const override { return "Fmvst"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 4.0; }
    bool hasEditor() const override { return true; }
    juce::AudioProcessorEditor* createEditor() override;

    juce::MidiKeyboardState keys;
    // Variation (bank select) of channel 1, also followed when a song sends controller 0.
    int getBank() const { return bank; }
    void setBank(int value) { bank = value; pending = true; }
    std::array<juce::AudioParameterFloat*, 4> piano {};   // brightness, warmth, resonance, space
    juce::AudioParameterFloat* volume = nullptr;          // master volume
    std::array<juce::AudioParameterFloat*, 3> edit {};    // tone, attack, release for every sound but the pianos

    void requestReset() { resetRequested = true; }

    // Commands from the display to any part, applied on the audio thread (one writer, the editor).
    enum Command { kProgram = 1, kBank = 2, kController = 3 };
    void post(int kind, int ch, int a, int b = 0) {
        const int h = cmdHead.load();
        cmds[(size_t)(h % kCmds)].store((uint32_t)(kind << 24 | ch << 16 | a << 8 | b));
        cmdHead.store(h + 1);
    }
    std::atomic<uint32_t> muteMask { 0 };                 // bit per part
    std::atomic<int> solo { -1 };                         // part heard alone, or -1        // all notes off and GM reset, done on the audio thread

    // What the display shows. Written on the audio thread, read by the editor; a stale value is harmless.
    struct Event { uint8_t kind = 0, ch = 0, a = 0, b = 0; };   // 1 note, 2 program, 3 cc, 4 bend, 5 reset
    static constexpr int kLog = 6;
    Event eventAt(int back) const { const uint32_t v = eventLog[(size_t)((logHead - 1 - back + 64 * kLog) % kLog)]; return {(uint8_t)(v >> 24), (uint8_t)(v >> 16), (uint8_t)(v >> 8), (uint8_t)v}; }
    unsigned eventCount() const { return (unsigned)logHead; }
    std::array<std::atomic<float>, 16> level {};
    std::array<std::atomic<int>, 16> partProgram {}, partBank {};
    std::array<std::atomic<bool>, 16> partDrum {};
    std::atomic<int> voices { 0 };
    std::array<std::atomic<int>, 16> partVolume {}, partPan {}, partReverb {}, partChorus {}, partDelay {};   // controller values 0..127
    std::atomic<float> cpuLoad { 0 };          // share of the real-time budget the last blocks used
    std::atomic<int> voiceCap { 256 };         // voice limit set by the CPU safety valve
    std::atomic<float> outPeak { 0 };
private:
    void note(int kind, int ch, int a, int b) { eventLog[(size_t)(logHead % kLog)] = (uint32_t)(kind << 24 | ch << 16 | a << 8 | b); ++logHead; }
    std::array<std::atomic<uint32_t>, kLog> eventLog {};
    std::atomic<int> logHead { 0 };
    std::atomic<bool> resetRequested { false };
    static constexpr int kCmds = 512;
    std::array<std::atomic<uint32_t>, kCmds> cmds {};
    std::atomic<int> cmdHead { 0 };
    int cmdTail = 0;
    void handle(const juce::MidiMessage&);
    fmvst::Synth synth;
    fmvst::Governor governor;
    double sampleRate = 48000;
    std::atomic<int> current { 0 }, bank { 0 };
    std::atomic<bool> pending { true };   // apply `current` on the audio thread
};
