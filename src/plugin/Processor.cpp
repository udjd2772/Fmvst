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
    for (int i = 0; i < 4; ++i)
        addParameter(piano[(size_t)i] = new juce::AudioParameterFloat(juce::ParameterID{ids[i], 1}, names[i], 0.f, 1.f, defaults[i]));
}

void FmvstProcessor::prepareToPlay(double rate, int) { synth.prepare(rate); keys.reset(); pending = true; }

bool FmvstProcessor::isBusesLayoutSupported(const BusesLayout& l) const {
    return l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void FmvstProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) {
    juce::ScopedNoDenormals noDenormals;
    const int total = buffer.getNumSamples();
    if (resetRequested.exchange(false)) {
        synth.reset(); current = 0; bank = 0; pending = true; keys.reset();
        note(5, 0, 0, 0);
    }
    synth.master = *volume;
    synth.userTone = *edit[0]; synth.userAttack = *edit[1]; synth.userRelease = *edit[2];
    if (pending.exchange(false)) { synth.controller(0, 0, bank); synth.programChange(0, current); }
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
    }
    for (int i = 0; i < 16; ++i)
        synth.muted[(size_t)i] = (muteMask.load() >> i & 1) != 0 || (solo.load() >= 0 && solo.load() != i);
    synth.tone = {*piano[0], *piano[1], *piano[2], *piano[3]};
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
    }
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

void FmvstProcessor::getStateInformation(juce::MemoryBlock& data) {
    juce::MemoryOutputStream out(data, false);
    out.writeInt(current);
    for (auto* p : piano) out.writeFloat(*p);
    out.writeInt(bank);
    out.writeFloat(*volume);
    for (auto* p : edit) out.writeFloat(*p);
}

void FmvstProcessor::setStateInformation(const void* data, int size) {
    if (size < 4) return;
    juce::MemoryInputStream in(data, (size_t)size, false);
    setCurrentProgram(in.readInt());
    for (auto* p : piano) if (in.getNumBytesRemaining() >= 4) *p = in.readFloat();
    if (in.getNumBytesRemaining() >= 4) setBank(in.readInt());
    if (in.getNumBytesRemaining() >= 4) *volume = in.readFloat();
    for (auto* p : edit) if (in.getNumBytesRemaining() >= 4) *p = in.readFloat();
}

juce::AudioProcessorEditor* FmvstProcessor::createEditor() { return new FmvstEditor(*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new FmvstProcessor(); }
