#include "Editor.h"

FmvstEditor::FmvstEditor(FmvstProcessor& p)
    : AudioProcessorEditor(p), processor(p), lcd(p), keyboard(p.keys, juce::MidiKeyboardComponent::horizontalKeyboard) {
    setLookAndFeel(&look);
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

    static const int kSoundCc[5] = {74, 73, 72, 75, 77};
    const char* soundNames[5] = {"BRI", "ATK", "REL", "DEC", "VIB"};
    const char* soundTips[5] = {"Brightness (CC 74)", "Attack time (CC 73)", "Release time (CC 72)", "Decay time (CC 75)", "Vibrato depth (CC 77)"};
    for (size_t i = 0; i < 5; ++i) {
        sound[i].setSliderStyle(juce::Slider::LinearHorizontal);
        sound[i].setTextBoxStyle(juce::Slider::NoTextBox, true, 0, 0);
        sound[i].setRange(0, 127, 1);
        sound[i].setDoubleClickReturnValue(true, 64);
        sound[i].setTooltip(soundTips[i]);
        sound[i].onValueChange = [this, i] {
            if (sound[i].isMouseButtonDown() || sound[i].hasKeyboardFocus(false))
                processor.post(FmvstProcessor::kController, lcd.part(), kSoundCc[i], (int)sound[i].getValue());
        };
        soundLabels[i].setText(soundNames[i], juce::dontSendNotification);
        addAndMakeVisible(sound[i]);
        addAndMakeVisible(soundLabels[i]);
    }
    const char* fxNames[3] = {"REVERB", "CHORUS", "DELAY"};
    const char* fxItems[3][8] = {
        {"Room 1", "Room 2", "Room 3", "Hall 1", "Hall 2", "Plate", "Delay", "Panning delay"},
        {"Chorus 1", "Chorus 2", "Chorus 3", "Chorus 4", "Feedback chorus", "Flanger", "Short delay", "Short delay FB"},
        {"Delay 200 ms", "Delay 350 ms", "Delay 500 ms", "Delay 250/375", "Pan 170/340", "Pan 250/500", "Pan 350/700", "Pan 400/800"}};
    for (size_t i = 0; i < 3; ++i) {
        for (int k = 0; k < 8; ++k) fxBox[i].addItem(fxItems[i][k], k + 1);
        fxBox[i].onChange = [this, i] { if (fxBox[i].getSelectedId() > 0) processor.post(FmvstProcessor::kEffect, 0, (int)i, fxBox[i].getSelectedId() - 1); };
        fxLabels[i].setText(fxNames[i], juce::dontSendNotification);
        addAndMakeVisible(fxBox[i]);
        addAndMakeVisible(fxLabels[i]);
    }
    {
        const char* names[2] = {"LOW", "HIGH"};
        static const int ccs[2] = {102, 103};
        for (size_t i = 0; i < 2; ++i) {
            peq[i].setSliderStyle(juce::Slider::LinearHorizontal);
            peq[i].setTextBoxStyle(juce::Slider::NoTextBox, true, 0, 0);
            peq[i].setRange(0, 127, 1);
            peq[i].setDoubleClickReturnValue(true, 64);
            peq[i].setTooltip(i == 0 ? "Low shelf of this part, +-12 dB (CC 102)" : "High shelf of this part, +-12 dB (CC 103)");
            peq[i].onValueChange = [this, i] {
                if (peq[i].isMouseButtonDown() || peq[i].hasKeyboardFocus(false))
                    processor.post(FmvstProcessor::kController, lcd.part(), ccs[i], (int)peq[i].getValue());
            };
            peqLabels[i].setText(names[i], juce::dontSendNotification);
            addAndMakeVisible(peq[i]);
            addAndMakeVisible(peqLabels[i]);
        }
        peqTitle.setText("PART EQ", juce::dontSendNotification);
        peqTitle.setColour(juce::Label::textColourId, juce::Colour(0xffff9d1e));
        addAndMakeVisible(peqTitle);
    }
    const char* outNames[5] = {"EQ LO", "EQ HI", "DRIVE", "COMP", "NOISE"};
    for (size_t i = 0; i < 5; ++i) {
        outBox[i].setSliderStyle(juce::Slider::LinearHorizontal);
        outBox[i].setTextBoxStyle(juce::Slider::NoTextBox, true, 0, 0);
        outLinks[i] = std::make_unique<juce::SliderParameterAttachment>(i < 4 ? *p.outStage[i] : *p.noise, outBox[i]);
        outBox[i].setDoubleClickReturnValue(true, i == 4 ? 1 : 0);
        if (i == 4) outBox[i].setTooltip("Noise of pitched sounds: 1 as analysed from the recordings, 0 none (drums keep theirs)");
        outLabels[i].setText(outNames[i], juce::dontSendNotification);
        addAndMakeVisible(outBox[i]);
        addAndMakeVisible(outLabels[i]);
    }
    openSong.onClick = [this] {
        chooser = std::make_unique<juce::FileChooser>("Open MIDI file", juce::File::getSpecialLocation(juce::File::userDocumentsDirectory), "*.mid;*.midi;*.kar");
        chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                             [this](const juce::FileChooser& c) {
                                 auto f = c.getResult();
                                 if (!f.existsAsFile()) return;
                                 if (!processor.loadMidiFile(f)) songLabel.setText("Cannot read " + f.getFileName(), juce::dontSendNotification);
                             });
    };
    playSong.onClick = [this] { if (processor.playing.load()) processor.pause(); else processor.play(); };
    stopSong.onClick = [this] { processor.stopSong(); };
    loopSong.setClickingTogglesState(true);
    loopSong.onClick = [this] { processor.loopSong = loopSong.getToggleState(); };
    songLabel.setText("No MIDI file", juce::dontSendNotification);
    for (auto* b : {&openSong, &playSong, &stopSong, &loopSong}) addAndMakeVisible(*b);
    addAndMakeVisible(songLabel);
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
    setSize(720, 640);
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
    {   // sound controllers of the part
        auto row2 = area.removeFromTop(28);
        row2.removeFromLeft(64);
        row2.removeFromRight(112);
        for (size_t i = 0; i < 5; ++i) {
            auto cell = row2.removeFromLeft(row2.getWidth() / int(5 - i));
            soundLabels[i].setBounds(cell.removeFromLeft(34));
            sound[i].setBounds(cell.reduced(2, 0));
        }
    }
    area.removeFromTop(2);
    {   // effect types
        auto row3 = area.removeFromTop(28);
        for (size_t i = 0; i < 3; ++i) {
            auto cell = row3.removeFromLeft(row3.getWidth() / int(3 - i));
            fxLabels[i].setBounds(cell.removeFromLeft(58));
            fxBox[i].setBounds(cell.reduced(2, 1));
        }
    }
    area.removeFromTop(2);
    {   // output stage
        auto row4 = area.removeFromTop(28);
        for (size_t i = 0; i < 5; ++i) {
            auto cell = row4.removeFromLeft(row4.getWidth() / int(5 - i));
            outLabels[i].setBounds(cell.removeFromLeft(48));
            outBox[i].setBounds(cell.reduced(2, 0));
        }
    }
    area.removeFromTop(2);
    {   // equaliser of the part
        auto row6 = area.removeFromTop(28);
        peqTitle.setBounds(row6.removeFromLeft(64));
        for (size_t i = 0; i < 2; ++i) {
            auto cell = row6.removeFromLeft(row6.getWidth() / int(2 - i));
            peqLabels[i].setBounds(cell.removeFromLeft(42));
            peq[i].setBounds(cell.reduced(2, 0));
        }
    }
    area.removeFromTop(2);
    {   // MIDI file player
        auto row5 = area.removeFromTop(28);
        openSong.setBounds(row5.removeFromLeft(92)); row5.removeFromLeft(4);
        playSong.setBounds(row5.removeFromLeft(60)); row5.removeFromLeft(4);
        stopSong.setBounds(row5.removeFromLeft(60)); row5.removeFromLeft(4);
        loopSong.setBounds(row5.removeFromLeft(60)); row5.removeFromLeft(8);
        songLabel.setBounds(row5);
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
    {
        const size_t part = (size_t)lcd.part();
        for (size_t i = 0; i < 5; ++i)
            if (!sound[i].isMouseButtonDown()) sound[i].setValue(processor.partSound[part][i], juce::dontSendNotification);
        for (size_t i = 0; i < 2; ++i)
            if (!peq[i].isMouseButtonDown()) peq[i].setValue(i == 0 ? processor.partEqLow[part] : processor.partEqHigh[part], juce::dontSendNotification);
        for (size_t i = 0; i < 3; ++i) fxBox[i].setSelectedId(processor.fxType[i] + 1, juce::dontSendNotification);
        playSong.setButtonText(processor.playing.load() ? "PAUSE" : "PLAY");
        if (processor.hasSong.load()) {
            const int s = (int)processor.songSeconds.load(), len = (int)processor.songLength.load();
            songLabel.setText(juce::String::formatted("%s  %d:%02d / %d:%02d", processor.songName().toRawUTF8(), s / 60, s % 60, len / 60, len % 60), juce::dontSendNotification);
        }
    }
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
