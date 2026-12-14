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
    juce::ComboBox sounds, variations;
    std::array<juce::Slider, 4> knobs;
    std::array<juce::Label, 4> labels;
    std::array<std::unique_ptr<juce::SliderParameterAttachment>, 4> links;
    juce::MidiKeyboardComponent keyboard;
};
