#include "Editor.h"

FmvstEditor::FmvstEditor(FmvstProcessor& p)
    : AudioProcessorEditor(p), processor(p), keyboard(p.keys, juce::MidiKeyboardComponent::horizontalKeyboard) {
    for (int i = 0; i < 128; ++i)
        sounds.addItem(juce::String(i + 1) + "  " + processor.getProgramName(i), i + 1);
    sounds.onChange = [this] { processor.setCurrentProgram(sounds.getSelectedId() - 1); };
    addAndMakeVisible(sounds);
    for (int i = 0; i < fmvst::kKindCount; ++i)
        variations.addItem(juce::String(fmvst::kKinds[i].bank) + "  " + fmvst::kKinds[i].name, i + 1);
    variations.onChange = [this] { processor.setBank(fmvst::kKinds[juce::jmax(0, variations.getSelectedId() - 1)].bank); };
    addAndMakeVisible(variations);
    addAndMakeVisible(keyboard);
    const char* names[4] = {"Brightness", "Warmth", "Resonance", "Space"};
    for (size_t i = 0; i < 4; ++i) {
        knobs[i].setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        knobs[i].setTextBoxStyle(juce::Slider::NoTextBox, true, 0, 0);
        links[i] = std::make_unique<juce::SliderParameterAttachment>(*p.piano[i], knobs[i]);
        labels[i].setText(names[i], juce::dontSendNotification);
        labels[i].setJustificationType(juce::Justification::centred);
        addAndMakeVisible(knobs[i]);
        addAndMakeVisible(labels[i]);
    }
    setSize(720, 260);
    timerCallback();
    startTimerHz(10);
}

void FmvstEditor::paint(juce::Graphics& g) { g.fillAll(juce::Colour(0xff1c1f26)); }

void FmvstEditor::resized() {
    auto area = getLocalBounds().reduced(10);
    auto top = area.removeFromTop(30);
    sounds.setBounds(top.removeFromLeft(280));
    top.removeFromLeft(8);
    variations.setBounds(top.removeFromLeft(160));
    area.removeFromTop(6);
    auto row = area.removeFromTop(90);
    for (size_t i = 0; i < 4; ++i) {   // piano controls, applied from the next note
        auto cell = row.removeFromLeft(110);
        labels[i].setBounds(cell.removeFromBottom(20));
        knobs[i].setBounds(cell);
    }
    area.removeFromTop(6);
    keyboard.setBounds(area);
}

void FmvstEditor::timerCallback() {
    sounds.setSelectedId(processor.getCurrentProgram() + 1, juce::dontSendNotification);
    variations.setSelectedId((int)(&fmvst::kindOf(processor.getBank()) - fmvst::kKinds) + 1, juce::dontSendNotification);
}
