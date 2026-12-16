#include "Editor.h"

FmvstEditor::FmvstEditor(FmvstProcessor& p)
    : AudioProcessorEditor(p), processor(p), lcd(p), keyboard(p.keys, juce::MidiKeyboardComponent::horizontalKeyboard) {
    fillSounds(false);
    sounds.onChange = [this] { if (sounds.getSelectedId() > 0) processor.post(FmvstProcessor::kProgram, lcd.part(), sounds.getSelectedId() - 1); };
    addAndMakeVisible(sounds);
    for (int i = 0; i < fmvst::kKindCount; ++i)
        variations.addItem(juce::String(fmvst::kKinds[i].bank) + "  " + fmvst::kKinds[i].name, i + 1);
    variations.onChange = [this] { if (!processor.partDrum[(size_t)lcd.part()].load()) processor.post(FmvstProcessor::kBank, lcd.part(), fmvst::kKinds[juce::jmax(0, variations.getSelectedId() - 1)].bank); };
    addAndMakeVisible(variations);
    addAndMakeVisible(lcd);
    const char* padNames[10] = {"PAGE", "FOLLOW", "PART -", "PART +", "SND -", "SND +", "VAR -", "VAR +", "MUTE", "SOLO"};
    const char* padTips[10] = {"Display page: main, all parts, events", "Display follows the part that plays", "Previous part", "Next part",
                               "Previous sound of this part", "Next sound of this part", "Previous variation", "Next variation",
                               "Mute this part", "Hear only this part"};
    for (size_t i = 0; i < pad.size(); ++i) {
        pad[i].setButtonText(padNames[i]);
        pad[i].setTooltip(padTips[i]);
        pad[i].setColour(juce::TextButton::buttonColourId, juce::Colour(0xff2b2118));
        pad[i].setColour(juce::TextButton::buttonOnColourId, juce::Colour(0xffff9d1e));
        pad[i].setColour(juce::TextButton::textColourOffId, juce::Colour(0xffff9d1e));
        pad[i].setColour(juce::TextButton::textColourOnId, juce::Colour(0xff130a02));
        addAndMakeVisible(pad[i]);
    }
    pad[0].onClick = [this] { lcd.page = (lcd.page + 1) % Lcd::kPages; lcd.repaint(); };
    pad[1].setClickingTogglesState(true);
    pad[1].onClick = [this] { lcd.following = pad[1].getToggleState(); };
    pad[2].onClick = [this] { stepPart(-1); };
    pad[3].onClick = [this] { stepPart(1); };
    pad[4].onClick = [this] { stepSound(-1); };
    pad[5].onClick = [this] { stepSound(1); };
    pad[6].onClick = [this] { stepVariation(-1); };
    pad[7].onClick = [this] { stepVariation(1); };
    pad[8].onClick = [this] { processor.muteMask ^= (1u << lcd.part()); };
    pad[9].onClick = [this] { processor.solo = processor.solo.load() == lcd.part() ? -1 : lcd.part(); };
    lcd.onPartChosen = [this](int) { pad[1].setToggleState(false, juce::dontSendNotification); };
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
    static const int kControllers[5] = {7, 10, 91, 93, 94};
    const char* mixNames[5] = {"VOL", "PAN", "REV", "CHO", "DLY"};
    for (size_t i = 0; i < 5; ++i) {
        mix[i].setSliderStyle(juce::Slider::LinearHorizontal);
        mix[i].setTextBoxStyle(juce::Slider::NoTextBox, true, 0, 0);
        mix[i].setRange(0, 127, 1);
        mix[i].setDoubleClickReturnValue(true, i == 0 ? 100 : i == 1 ? 64 : 0);
        mix[i].setTooltip(i == 0 ? "Volume of this part (CC 7)" : i == 1 ? "Pan of this part (CC 10)" : i == 2 ? "Reverb send (CC 91)" : i == 3 ? "Chorus send (CC 93)" : "Delay send (CC 94)");
        mix[i].onValueChange = [this, i] {
            if (mix[i].isMouseButtonDown() || mix[i].hasKeyboardFocus(false))
                processor.post(FmvstProcessor::kController, lcd.part(), kControllers[i], (int)mix[i].getValue());
        };
        mixLabels[i].setText(mixNames[i], juce::dontSendNotification);
        addAndMakeVisible(mix[i]);
        addAndMakeVisible(mixLabels[i]);
    }
    mixPart.setColour(juce::Label::textColourId, juce::Colour(0xffff9d1e));
    addAndMakeVisible(mixPart);
    save.setTooltip("Save all 16 parts and the knobs to a file");
    load.setTooltip("Load a saved setup");
    save.onClick = [this] {
        chooser = std::make_unique<juce::FileChooser>("Save setup", juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getChildFile("Fmvst setup.fmvst"), "*.fmvst");
        chooser->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
                             [this](const juce::FileChooser& c) {
                                 auto f = c.getResult();
                                 if (f == juce::File()) return;
                                 juce::MemoryBlock block; processor.getStateInformation(block);
                                 f.withFileExtension("fmvst").replaceWithData(block.getData(), block.getSize());
                             });
    };
    load.onClick = [this] {
        chooser = std::make_unique<juce::FileChooser>("Load setup", juce::File::getSpecialLocation(juce::File::userDocumentsDirectory), "*.fmvst");
        chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                             [this](const juce::FileChooser& c) {
                                 auto f = c.getResult();
                                 if (!f.existsAsFile()) return;
                                 juce::MemoryBlock block;
                                 if (f.loadFileAsData(block) && block.getSize() > 0) processor.setStateInformation(block.getData(), (int)block.getSize());
                             });
    };
    addAndMakeVisible(save);
    addAndMakeVisible(load);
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
    setSize(720, 450);
    timerCallback();
    startTimerHz(20);
}

void FmvstEditor::paint(juce::Graphics& g) { g.fillAll(juce::Colour(0xff1c1f26)); }

void FmvstEditor::resized() {
    auto area = getLocalBounds().reduced(10);
    auto display = area.removeFromTop(150);
    auto pads = display.removeFromRight(92);
    display.removeFromRight(6);
    lcd.setBounds(display);
    const int rowH = pads.getHeight() / 5;
    for (int r = 0; r < 5; ++r) {
        auto row = pads.removeFromTop(rowH).reduced(0, 2);
        pad[(size_t)r * 2].setBounds(row.removeFromLeft(row.getWidth() / 2 - 1));
        row.removeFromLeft(2);
        pad[(size_t)r * 2 + 1].setBounds(row);
    }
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
    area.removeFromTop(4);
    auto strip = area.removeFromTop(28);
    mixPart.setBounds(strip.removeFromLeft(64));
    load.setBounds(strip.removeFromRight(52)); strip.removeFromRight(4);
    save.setBounds(strip.removeFromRight(52)); strip.removeFromRight(6);
    for (size_t i = 0; i < 5; ++i) {
        auto cell = strip.removeFromLeft(strip.getWidth() / int(5 - i));
        mixLabels[i].setBounds(cell.removeFromLeft(34));
        mix[i].setBounds(cell.reduced(2, 0));
    }
    area.removeFromTop(4);
    keyboard.setBounds(area);
}

static const int kKits[6] = {0, 8, 16, 24, 32, 48};
static const char* kKitNames[6] = {"Standard Set", "Room Set", "Power Set", "Electronic Set", "Jazz Set", "Orchestra Set"};

void FmvstEditor::fillSounds(bool drums) {
    soundsAreKits = drums;
    sounds.clear(juce::dontSendNotification);
    if (drums) for (int i = 0; i < 6; ++i) sounds.addItem(juce::String(kKits[i] + 1) + "  " + kKitNames[i], kKits[i] + 1);
    else for (int i = 0; i < 128; ++i) sounds.addItem(juce::String(i + 1) + "  " + processor.getProgramName(i), i + 1);
}

void FmvstEditor::stepPart(int d) {
    lcd.selectPart((lcd.part() + d + 16) % 16);
    lcd.following = false;
    pad[1].setToggleState(false, juce::dontSendNotification);
}

void FmvstEditor::stepSound(int d) {
    const int part = lcd.part(), program = processor.partProgram[(size_t)part].load();
    int next = (program + d) & 127;
    if (processor.partDrum[(size_t)part].load()) {            // drum parts step through the kits
        int index = 0;
        for (int i = 0; i < 6; ++i) if (kKits[i] <= program) index = i;
        next = kKits[(index + d + 6) % 6];
    }
    processor.post(FmvstProcessor::kProgram, part, next);
}

void FmvstEditor::stepVariation(int d) {
    const int part = lcd.part();
    if (processor.partDrum[(size_t)part].load()) return;
    const int index = (int)(&fmvst::kindOf(processor.partBank[(size_t)part].load()) - fmvst::kKinds);
    processor.post(FmvstProcessor::kBank, part, fmvst::kKinds[(index + d + fmvst::kKindCount) % fmvst::kKindCount].bank);
}

void FmvstEditor::syncMixer() {
    const size_t part = (size_t)lcd.part();
    const int values[5] = {processor.partVolume[part], processor.partPan[part], processor.partReverb[part], processor.partChorus[part], processor.partDelay[part]};
    for (size_t i = 0; i < 5; ++i)
        if (!mix[i].isMouseButtonDown()) mix[i].setValue(values[i], juce::dontSendNotification);
    mixPart.setText(juce::String::formatted("PART %02d", (int)part + 1), juce::dontSendNotification);
}

void FmvstEditor::timerCallback() {
    lcd.update();
    syncMixer();
    const int part = lcd.part();
    const bool drum = processor.partDrum[(size_t)part].load();
    if (drum != soundsAreKits) fillSounds(drum);
    sounds.setSelectedId(processor.partProgram[(size_t)part].load() + 1, juce::dontSendNotification);
    variations.setSelectedId((int)(&fmvst::kindOf(processor.partBank[(size_t)part].load()) - fmvst::kKinds) + 1, juce::dontSendNotification);
    variations.setEnabled(!drum);
    pad[8].setToggleState((processor.muteMask.load() >> part & 1) != 0, juce::dontSendNotification);
    pad[9].setToggleState(processor.solo.load() == part, juce::dontSendNotification);
}
