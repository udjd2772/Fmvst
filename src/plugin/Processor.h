#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "../dsp/Synth.h"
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
private:
    void handle(const juce::MidiMessage&);
    fmvst::Synth synth;
    std::atomic<int> current { 0 }, bank { 0 };
    std::atomic<bool> pending { true };   // apply `current` on the audio thread
};
