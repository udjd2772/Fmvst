#pragma once
#include "Processor.h"

class FmvstEditor : public juce::AudioProcessorEditor, private juce::Timer {
public:
    explicit FmvstEditor(FmvstProcessor&);
    void paint(juce::Graphics&) override;
    void resized() override;
private:
    void timerCallback() override;
    FmvstProcessor& processor;
    juce::ComboBox sounds;
    juce::MidiKeyboardComponent keyboard;
};
