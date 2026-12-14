#include "Processor.h"
#include "Editor.h"

FmvstProcessor::FmvstProcessor()
    : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)) {
    const char* ids[4] = {"brightness", "warmth", "resonance", "space"};
    const char* names[4] = {"Piano Brightness", "Piano Warmth", "Piano Resonance", "Piano Space"};
    const float defaults[4] = {.5f, .6f, .5f, .5f};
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
    if (pending.exchange(false)) { synth.controller(0, 0, bank); synth.programChange(0, current); }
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
}

void FmvstProcessor::handle(const juce::MidiMessage& m) {
    if (m.isSysEx()) {                                   // GM or GS reset
        const auto* d = m.getSysExData();
        const int size = m.getSysExDataSize();
        const bool gm = size >= 4 && d[0] == 0x7e && d[2] == 0x09 && d[3] == 0x01;
        const bool gs = size >= 8 && d[0] == 0x41 && d[2] == 0x42 && d[4] == 0x40 && d[5] == 0x00 && d[6] == 0x7f;
        if (gm || gs) { synth.reset(); current = 0; bank = 0; }
        return;
    }
    const int ch = m.getChannel() - 1;
    if (ch < 0) return;
    if (m.isNoteOn()) synth.noteOn(ch, m.getNoteNumber(), m.getVelocity());
    else if (m.isNoteOff()) synth.noteOff(ch, m.getNoteNumber());
    else if (m.isProgramChange()) {
        synth.programChange(ch, m.getProgramChangeNumber());
        if (ch == 0) current = m.getProgramChangeNumber();
    }
    else if (m.isPitchWheel()) synth.pitchWheel(ch, m.getPitchWheelValue());
    else if (m.isController()) {
        synth.controller(ch, m.getControllerNumber(), m.getControllerValue());
        if (ch == 0 && m.getControllerNumber() == 0) bank = m.getControllerValue();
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
}

void FmvstProcessor::setStateInformation(const void* data, int size) {
    if (size < 4) return;
    juce::MemoryInputStream in(data, (size_t)size, false);
    setCurrentProgram(in.readInt());
    for (auto* p : piano) if (in.getNumBytesRemaining() >= 4) *p = in.readFloat();
    if (in.getNumBytesRemaining() >= 4) setBank(in.readInt());
}

juce::AudioProcessorEditor* FmvstProcessor::createEditor() { return new FmvstEditor(*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new FmvstProcessor(); }
