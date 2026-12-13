#include "Processor.h"
#include "Editor.h"

FmvstProcessor::FmvstProcessor()
    : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)) {}

void FmvstProcessor::prepareToPlay(double rate, int) { synth.prepare(rate); keys.reset(); pending = true; }

bool FmvstProcessor::isBusesLayoutSupported(const BusesLayout& l) const {
    return l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void FmvstProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) {
    juce::ScopedNoDenormals noDenormals;
    const int total = buffer.getNumSamples();
    if (pending.exchange(false)) synth.programChange(0, current);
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
    const int ch = m.getChannel() - 1;
    if (ch < 0) return;
    if (m.isNoteOn()) synth.noteOn(ch, m.getNoteNumber(), m.getVelocity());
    else if (m.isNoteOff()) synth.noteOff(ch, m.getNoteNumber());
    else if (m.isProgramChange()) {
        synth.programChange(ch, m.getProgramChangeNumber());
        if (ch == 0) current = m.getProgramChangeNumber();
    }
    else if (m.isPitchWheel()) synth.pitchWheel(ch, m.getPitchWheelValue());
    else if (m.isController()) synth.controller(ch, m.getControllerNumber(), m.getControllerValue());
}

void FmvstProcessor::setCurrentProgram(int index) {
    if (index < 0 || index > 127) return;
    current = index; pending = true;
}

const juce::String FmvstProcessor::getProgramName(int index) {
    return index >= 0 && index < 128 ? fmvst::gmPatch(index).name : "";
}

void FmvstProcessor::getStateInformation(juce::MemoryBlock& data) {
    juce::MemoryOutputStream(data, false).writeInt(current);
}

void FmvstProcessor::setStateInformation(const void* data, int size) {
    if (size >= 4) setCurrentProgram(juce::MemoryInputStream(data, (size_t)size, false).readInt());
}

juce::AudioProcessorEditor* FmvstProcessor::createEditor() { return new FmvstEditor(*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new FmvstProcessor(); }
