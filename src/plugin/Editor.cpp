#include "Editor.h"

FmvstEditor::FmvstEditor(FmvstProcessor& p)
    : AudioProcessorEditor(p), processor(p), lcd(p), keyboard(p.keys, juce::MidiKeyboardComponent::horizontalKeyboard) {
    for (int i = 0; i < 128; ++i)
        sounds.addItem(juce::String(i + 1) + "  " + processor.getProgramName(i), i + 1);
    sounds.onChange = [this] { processor.setCurrentProgram(sounds.getSelectedId() - 1); };
    addAndMakeVisible(sounds);
    for (int i = 0; i < fmvst::kKindCount; ++i)
        variations.addItem(juce::String(fmvst::kKinds[i].bank) + "  " + fmvst::kKinds[i].name, i + 1);
    variations.onChange = [this] { processor.setBank(fmvst::kKinds[juce::jmax(0, variations.getSelectedId() - 1)].bank); };
    addAndMakeVisible(variations);
    addAndMakeVisible(lcd);
    volume.setSliderStyle(juce::Slider::LinearHorizontal);
    volume.setTextBoxStyle(juce::Slider::NoTextBox, true, 0, 0);
    volumeLink = std::make_unique<juce::SliderParameterAttachment>(*p.volume, volume);
    volumeLabel.setText("Volume", juce::dontSendNotification);
    addAndMakeVisible(volume);
    addAndMakeVisible(volumeLabel);
    reset.setTooltip("All notes off and GM reset");
    reset.onClick = [this] { processor.requestReset(); };
    addAndMakeVisible(reset);
    addAndMakeVisible(keyboard);
    const char* names[7] = {"Brightness", "Warmth", "Resonance", "Space", "Tone", "Attack", "Release"};
    for (size_t i = 0; i < 7; ++i) {
        knobs[i].setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        knobs[i].setTextBoxStyle(juce::Slider::NoTextBox, true, 0, 0);
        links[i] = std::make_unique<juce::SliderParameterAttachment>(i < 4 ? *p.piano[i] : *p.edit[i - 4], knobs[i]);
        labels[i].setText(names[i], juce::dontSendNotification);
        labels[i].setJustificationType(juce::Justification::centred);
        addAndMakeVisible(knobs[i]);
        addAndMakeVisible(labels[i]);
    }
    setSize(720, 410);
    timerCallback();
    startTimerHz(20);
}

void FmvstEditor::paint(juce::Graphics& g) { g.fillAll(juce::Colour(0xff1c1f26)); }

void FmvstEditor::resized() {
    auto area = getLocalBounds().reduced(10);
    lcd.setBounds(area.removeFromTop(150));
    area.removeFromTop(8);
    auto top = area.removeFromTop(30);
    sounds.setBounds(top.removeFromLeft(280));
    top.removeFromLeft(8);
    variations.setBounds(top.removeFromLeft(150));
    top.removeFromLeft(10);
    reset.setBounds(top.removeFromRight(110));
    top.removeFromRight(10);
    volumeLabel.setBounds(top.removeFromLeft(52));
    volume.setBounds(top);
    area.removeFromTop(6);
    auto row = area.removeFromTop(90);
    for (size_t i = 0; i < 7; ++i) {   // 1-4 piano voicing, 5-7 for all other sounds; applied from the next note
        if (i == 4) row.removeFromLeft(20);
        auto cell = row.removeFromLeft(96);
        labels[i].setBounds(cell.removeFromBottom(20));
        knobs[i].setBounds(cell);
    }
    area.removeFromTop(6);
    keyboard.setBounds(area);
}

void FmvstEditor::timerCallback() {
    lcd.update();
    sounds.setSelectedId(processor.getCurrentProgram() + 1, juce::dontSendNotification);
    variations.setSelectedId((int)(&fmvst::kindOf(processor.getBank()) - fmvst::kKinds) + 1, juce::dontSendNotification);
}
