#include "Editor.h"

FmvstEditor::FmvstEditor(FmvstProcessor& p)
    : AudioProcessorEditor(p), processor(p), keyboard(p.keys, juce::MidiKeyboardComponent::horizontalKeyboard) {
    for (int i = 0; i < 128; ++i)
        sounds.addItem(juce::String(i + 1) + "  " + processor.getProgramName(i), i + 1);
    sounds.onChange = [this] { processor.setCurrentProgram(sounds.getSelectedId() - 1); };
    addAndMakeVisible(sounds);
    addAndMakeVisible(keyboard);
    setSize(720, 170);
    timerCallback();
    startTimerHz(10);
}

void FmvstEditor::paint(juce::Graphics& g) { g.fillAll(juce::Colour(0xff1c1f26)); }

void FmvstEditor::resized() {
    auto area = getLocalBounds().reduced(10);
    sounds.setBounds(area.removeFromTop(30).removeFromLeft(280));
    area.removeFromTop(10);
    keyboard.setBounds(area);
}

void FmvstEditor::timerCallback() {
    sounds.setSelectedId(processor.getCurrentProgram() + 1, juce::dontSendNotification);
}
