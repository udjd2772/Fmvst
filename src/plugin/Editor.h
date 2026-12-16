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
    void fillSounds(bool drums);
    void stepSound(int d);
    void stepVariation(int d);
    void stepPart(int d);
    void syncMixer();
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
    std::array<juce::TextButton, 10> pad;     // PAGE, FOLLOW, PART -/+, SOUND -/+, VARIATION -/+, MUTE, SOLO
    bool soundsAreKits = false;
    // mixer strip for the part on the display: volume, pan and the three effect sends
    std::array<juce::Slider, 5> mix;
    std::array<juce::Label, 5> mixLabels;
    juce::Label mixPart;
    juce::TextButton save { "SAVE" }, load { "LOAD" };
    std::unique_ptr<juce::FileChooser> chooser;
    juce::MidiKeyboardComponent keyboard;
};
