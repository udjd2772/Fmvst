#include "Processor.h"
#include "Editor.h"

FmvstProcessor::FmvstProcessor()
    : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)) {
    const char* ids[4] = {"brightness", "warmth", "resonance", "space"};
    const char* names[4] = {"Piano Brightness", "Piano Warmth", "Piano Resonance", "Piano Space"};
    const float defaults[4] = {.5f, .6f, .5f, .5f};
    addParameter(volume = new juce::AudioParameterFloat(juce::ParameterID{"volume", 1}, "Volume", 0.f, 1.25f, 1.f));
    addParameter(edit[0] = new juce::AudioParameterFloat(juce::ParameterID{"tone", 1}, "Tone", -3.f, 3.f, 0.f));
    addParameter(edit[1] = new juce::AudioParameterFloat(juce::ParameterID{"attack", 1}, "Attack", 0.f, 1.f, 0.f));
    addParameter(edit[2] = new juce::AudioParameterFloat(juce::ParameterID{"release", 1}, "Release", .3f, 3.f, 1.f));
    addParameter(noise = new juce::AudioParameterFloat(juce::ParameterID{"noise", 1}, "Noise", 0.f, 1.f, 1.f));
    addParameter(outStage[0] = new juce::AudioParameterFloat(juce::ParameterID{"eqlow", 1}, "EQ Low", -12.f, 12.f, 0.f));
    addParameter(outStage[1] = new juce::AudioParameterFloat(juce::ParameterID{"eqhigh", 1}, "EQ High", -12.f, 12.f, 0.f));
    addParameter(outStage[2] = new juce::AudioParameterFloat(juce::ParameterID{"drive", 1}, "Drive", 0.f, 1.f, 0.f));
    addParameter(outStage[3] = new juce::AudioParameterFloat(juce::ParameterID{"comp", 1}, "Compressor", 0.f, 1.f, 0.f));
    for (int i = 0; i < 4; ++i)
        addParameter(piano[(size_t)i] = new juce::AudioParameterFloat(juce::ParameterID{ids[i], 1}, names[i], 0.f, 1.f, defaults[i]));
    fxType[0] = 3; fxType[1] = 1; fxType[2] = 3;
    for (size_t i = 0; i < 16; ++i) partEqLow[i] = partEqHigh[i] = 64;
    for (size_t i = 0; i < 16; ++i) for (size_t k = 0; k < 5; ++k) partSound[i][k] = k == 4 ? 64 : 64;
    for (size_t i = 0; i < 16; ++i) { partVolume[i] = 100; partPan[i] = 64; partDrum[i] = i == 9; }     // what a GM reset gives, until the audio thread reports
}

void FmvstProcessor::prepareToPlay(double rate, int) { sampleRate = rate; governor.reset(); synth.polyLimit = fmvst::Synth::kPolyphony; synth.prepare(rate); keys.reset(); pending = true; }

bool FmvstProcessor::isBusesLayoutSupported(const BusesLayout& l) const {
    return l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void FmvstProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) {
    juce::ScopedNoDenormals noDenormals;
    const auto started = juce::Time::getHighResolutionTicks();
    const int total = buffer.getNumSamples();
    if (resetRequested.exchange(false)) {
        synth.reset(); current = 0; bank = 0; pending = true; keys.reset();
        note(5, 0, 0, 0);
    }
    synth.master = *volume;
    synth.userNoise = *noise;
    synth.userTone = *edit[0]; synth.userAttack = *edit[1]; synth.userRelease = *edit[2];
    if (pending.exchange(false)) { synth.controller(0, 0, bank); synth.programChange(0, current); }
    if (cmdHead.load() - cmdTail > kCmds) cmdTail = cmdHead.load() - kCmds;     // the display ran ahead of the audio thread: keep the newest
    while (cmdTail != cmdHead.load()) {                  // what the display asked for
        const uint32_t v = cmds[(size_t)(cmdTail % kCmds)].load();
        ++cmdTail;
        const int kind = (int)(v >> 24), ch = (int)(v >> 16 & 15), a = (int)(v >> 8 & 255), b = (int)(v & 255);
        if (kind == kProgram) {
            synth.programChange(ch, a); note(2, ch, a & 127, 0);
            if (ch == 0) current = a & 127;
        } else if (kind == kBank) {
            synth.controller(ch, 0, a); synth.programChange(ch, synth.program(ch)); note(3, ch, 0, a);
            if (ch == 0) bank = a;
        } else if (kind == kController) { synth.controller(ch, a, b); note(3, ch, a, b); }
        else if (kind == kEffect) synth.setEffectType(a, b);
    }
    for (int i = 0; i < 16; ++i)
        synth.muted[(size_t)i] = (muteMask.load() >> i & 1) != 0 || (solo.load() >= 0 && solo.load() != i);
    synth.tone = {*piano[0], *piano[1], *piano[2], *piano[3]};
    synth.setMasterFx(*outStage[0], *outStage[1], *outStage[2], *outStage[3]);
    feedSong(midi, total);
    keys.processNextMidiBuffer(midi, 0, total, true);   // merge the on-screen keyboard
    auto* l = buffer.getWritePointer(0);
    auto* r = buffer.getWritePointer(1);
    int done = 0;
    for (const auto event : midi) {
        const int pos = juce::jlimit(done, total, event.samplePosition);
        synth.render(l + done, r + done, pos - done);
        done = pos;
        handle(event.getMessage());
    }
    synth.render(l + done, r + done, total - done);
    for (int i = 0; i < 16; ++i) {
        level[(size_t)i] = synth.meter[(size_t)i].load();
        partProgram[(size_t)i] = synth.program(i); partBank[(size_t)i] = synth.bankOf(i); partDrum[(size_t)i] = synth.isDrum(i);
        partVolume[(size_t)i] = synth.volumeOf(i); partPan[(size_t)i] = synth.panOf(i);
        { static const int ccs[5] = {74, 73, 72, 75, 77}; for (size_t k = 0; k < 5; ++k) partSound[(size_t)i][k] = synth.soundValue(i, ccs[k]); }
        partEqLow[(size_t)i] = synth.eqLowOf(i); partEqHigh[(size_t)i] = synth.eqHighOf(i);
        partReverb[(size_t)i] = synth.reverbOf(i); partChorus[(size_t)i] = synth.chorusOf(i); partDelay[(size_t)i] = synth.delayOf(i);
    }
    // safety valve: when rendering keeps coming close to the deadline, fewer voices are allowed until there is room again
    const double busy = juce::Time::highResolutionTicksToSeconds(juce::Time::getHighResolutionTicks() - started);
    synth.polyLimit = governor.update(busy, total / sampleRate);
    cpuLoad = (float)governor.loadNow(); voiceCap = governor.limit();
    for (int k = 0; k < 3; ++k) fxType[(size_t)k] = synth.effectType(k);
    voices = synth.activeVoices();
    float peak = 0;
    for (int c = 0; c < 2; ++c) peak = std::max(peak, buffer.getMagnitude(c, 0, total));
    outPeak = std::max(peak, outPeak.load() * .85f);
}

void FmvstProcessor::handle(const juce::MidiMessage& m) {
    if (m.isSysEx()) {                                   // GM, GS and XG resets, master volume and tuning
        const int kind = synth.sysex(m.getSysExData(), m.getSysExDataSize());
        if (kind) { current = 0; bank = 0; note(5, 0, kind == 2, 0); }
        return;
    }
    const auto* raw = m.getRawData();
    if (m.getRawDataSize() == 1 && raw[0] == 0xff) {      // system reset
        synth.reset(); current = 0; bank = 0; note(5, 0, 0, 0);
        return;
    }
    const int ch = m.getChannel() - 1;
    if (ch < 0) return;
    if (m.isNoteOn()) { synth.noteOn(ch, m.getNoteNumber(), m.getVelocity()); note(1, ch, m.getNoteNumber(), m.getVelocity()); }
    else if (m.isNoteOff()) synth.noteOff(ch, m.getNoteNumber());
    else if (m.isProgramChange()) {
        synth.programChange(ch, m.getProgramChangeNumber());
        note(2, ch, m.getProgramChangeNumber(), 0);
        if (ch == 0) current = m.getProgramChangeNumber();
    }
    else if (m.isChannelPressure()) synth.channelPressure(ch, m.getChannelPressureValue());
    else if (m.isAftertouch()) synth.polyPressure(ch, m.getNoteNumber(), m.getAfterTouchValue());
    else if (m.isPitchWheel()) { synth.pitchWheel(ch, m.getPitchWheelValue()); note(4, ch, m.getPitchWheelValue() >> 7, 0); }
    else if (m.isController()) {
        synth.controller(ch, m.getControllerNumber(), m.getControllerValue());
        if (ch == 0 && m.getControllerNumber() == 0) bank = m.getControllerValue();
        note(3, ch, m.getControllerNumber(), m.getControllerValue());
    }
}

void FmvstProcessor::setCurrentProgram(int index) {
    if (index < 0 || index > 127) return;
    current = index; pending = true;
}

const juce::String FmvstProcessor::getProgramName(int index) {
    return index >= 0 && index < 128 ? fmvst::gmPatch(index).name : "";
}

bool FmvstProcessor::loadMidiFile(const juce::File& file) {
    juce::FileInputStream in(file);
    juce::MidiFile mf;
    if (!in.openedOk() || !mf.readFrom(in)) return false;
    mf.convertTimestampTicksToSeconds();
    juce::MidiMessageSequence all;
    for (int i = 0; i < mf.getNumTracks(); ++i) all.addSequence(*mf.getTrack(i), 0.0);
    all.sort();
    std::vector<juce::MidiMessage> messages;
    std::vector<double> times;
    for (int i = 0; i < all.getNumEvents(); ++i) {
        const auto& m = all.getEventPointer(i)->message;
        if (m.isMetaEvent()) continue;
        messages.push_back(m); times.push_back(all.getEventTime(i));
    }
    if (messages.empty()) return false;
    playing = false;
    {
        const juce::SpinLock::ScopedLockType lock(songLock);
        songMessages = std::move(messages);
        scheduler.load(std::move(times));
        atStart = true; panic = true;
    }
    { const juce::ScopedLock l(nameLock); name = file.getFileNameWithoutExtension(); }
    songLength = scheduler.length(); songSeconds = 0; hasSong = true;
    return true;
}

// Adds the events of the song that fall inside this block, at their sample positions.
void FmvstProcessor::feedSong(juce::MidiBuffer& midi, int total) {
    if (panic.exchange(false))
        for (int ch = 1; ch <= 16; ++ch) { midi.addEvent(juce::MidiMessage::controllerEvent(ch, 64, 0), 0); midi.addEvent(juce::MidiMessage::allNotesOff(ch), 0); }
    const juce::SpinLock::ScopedTryLockType lock(songLock);
    if (!lock.isLocked()) return;
    if (rewindRequested.exchange(false)) { scheduler.rewind(); atStart = true; songSeconds = 0; }
    if (!playing.load()) return;
    atStart = false;
    const bool more = scheduler.advance(total, sampleRate, [&](size_t index, int offset) { midi.addEvent(songMessages[index], offset); });
    songSeconds = scheduler.seconds(sampleRate);
    if (!more) {                                                    // the end: let the tails ring out, then stop or start again
        panic = true; scheduler.rewind(); atStart = true; songSeconds = 0;
        if (loopSong.load()) resetRequested = true; else playing = false;
    }
}

// State: the original fields first (older versions read only those), then a marker and all 16 parts.
// FMV3: per part 8 ints. FMV4: per part 13 ints (adds the five sound controllers), then effect types and the output stage.
static constexpr int kStateV3 = 0x464d5633, kStateV4 = 0x464d5634, kStateV5 = 0x464d5635;      // V5 adds the part equaliser

void FmvstProcessor::getStateInformation(juce::MemoryBlock& data) {
    juce::MemoryOutputStream stream(data, false);
    stream.writeInt(current);
    for (auto* p : piano) stream.writeFloat(*p);
    stream.writeInt(bank);
    stream.writeFloat(*volume);
    for (auto* p : edit) stream.writeFloat(*p);
    stream.writeInt(kStateV5);
    stream.writeInt((int)muteMask.load());
    for (size_t i = 0; i < 16; ++i) {
        stream.writeInt(partProgram[i]); stream.writeInt(partBank[i]); stream.writeInt(partDrum[i] ? 1 : 0);
        stream.writeInt(partVolume[i]); stream.writeInt(partPan[i]);
        stream.writeInt(partReverb[i]); stream.writeInt(partChorus[i]); stream.writeInt(partDelay[i]);
        for (size_t k = 0; k < 5; ++k) stream.writeInt(partSound[i][k]);
        stream.writeInt(partEqLow[i]); stream.writeInt(partEqHigh[i]);
    }
    for (size_t k = 0; k < 3; ++k) stream.writeInt(fxType[k]);
    for (auto* p : outStage) stream.writeFloat(*p);
    stream.writeFloat(*noise);
}

void FmvstProcessor::setStateInformation(const void* data, int size) {
    if (size < 4) return;
    juce::MemoryInputStream in(data, (size_t)size, false);
    setCurrentProgram(in.readInt());
    for (auto* p : piano) if (in.getNumBytesRemaining() >= 4) *p = in.readFloat();
    if (in.getNumBytesRemaining() >= 4) setBank(in.readInt());
    if (in.getNumBytesRemaining() >= 4) *volume = in.readFloat();
    for (auto* p : edit) if (in.getNumBytesRemaining() >= 4) *p = in.readFloat();
    if (in.getNumBytesRemaining() < 8) return;                                                    // an older state: part 1 only
    const int marker = in.readInt();
    const bool v5 = marker == kStateV5, v4 = marker == kStateV4 || v5;
    const int perPart = v5 ? 15 : v4 ? 13 : 8;
    if ((marker != kStateV3 && !v4) || in.getNumBytesRemaining() < 4 + 16 * perPart * 4) return;
    muteMask = (uint32_t)in.readInt();
    for (int ch = 0; ch < 16; ++ch) {
        const int program = in.readInt(), b = in.readInt(), drum = in.readInt();
        const int vals[5] = {in.readInt(), in.readInt(), in.readInt(), in.readInt(), in.readInt()};
        const int ccs[5] = {7, 10, 91, 93, 94};
        if (!drum) post(kBank, ch, juce::jlimit(0, 127, b));
        post(kProgram, ch, juce::jlimit(0, 127, program));
        for (int k = 0; k < 5; ++k) post(kController, ch, ccs[k], juce::jlimit(0, 127, vals[k]));
        if (v4) {
            static const int sound[5] = {74, 73, 72, 75, 77};
            for (int k = 0; k < 5; ++k) post(kController, ch, sound[k], juce::jlimit(0, 127, in.readInt()));
        }
        if (v5) { post(kController, ch, 102, juce::jlimit(0, 127, in.readInt())); post(kController, ch, 103, juce::jlimit(0, 127, in.readInt())); }
    }
    if (v4 && in.getNumBytesRemaining() >= 3 * 4 + 4 * 4) {
        for (int k = 0; k < 3; ++k) post(kEffect, 0, k, juce::jlimit(0, 7, in.readInt()));
        for (auto* p : outStage) *p = in.readFloat();
        if (in.getNumBytesRemaining() >= 4) *noise = in.readFloat();
    }
}

juce::AudioProcessorEditor* FmvstProcessor::createEditor() { return new FmvstEditor(*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new FmvstProcessor(); }
