#pragma once
#include "Processor.h"
#include "Lcd.h"

class FmvstEditor : public juce::AudioProcessorEditor, private juce::Timer {
public:
    explicit FmvstEditor(FmvstProcessor&);
    void paint(juce::Graphics&) override;
    void resized() override;
private:
    void timerCallback() override;
    FmvstProcessor& processor;
    juce::ComboBox sounds, variations;
    std::array<juce::Slider, 7> knobs;
    std::array<juce::Label, 7> labels;
    std::array<std::unique_ptr<juce::SliderParameterAttachment>, 7> links;
    Lcd lcd;
    juce::Slider volume;
    std::unique_ptr<juce::SliderParameterAttachment> volumeLink;
    juce::Label volumeLabel;
    juce::TextButton reset { "MIDI RESET" };
    juce::MidiKeyboardComponent keyboard;
};
