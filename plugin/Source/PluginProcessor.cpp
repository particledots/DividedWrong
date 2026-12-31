#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <dividedwrong/Presets.h>

DwProcessor::DwProcessor()
    : AudioProcessor (BusesProperties()),   // a MIDI effect: no audio buses
      apvts (*this, nullptr, "DividedWrong", DwParams::createLayout())
{
    events.reserve (4096);
    messages.reserve (4096);
    out.ensureSize (65536);
    presetSeen = presetNow();
    apvts.addParameterListener (DwParams::preset, this);
}

DwProcessor::~DwProcessor()
{
    apvts.removeParameterListener (DwParams::preset, this);
    cancelPendingUpdate();
}

void DwProcessor::parameterChanged (const juce::String&, float value)
{
    const int now = juce::roundToInt (value);
    if (opening.load() || presetSeen.exchange (now) == now) return;
    if (juce::MessageManager::existsAndIsCurrentThread()) loadPreset();
    else triggerAsyncUpdate();                               // automation: the controls are moved from the message thread
}

void DwProcessor::loadPreset() { DwParams::moveTo (apvts, dw::presets::apply (presetNow(), reader.read())); }

int DwProcessor::registerNow() const
{
    const int bits = display.bits.load();
    return bits >= 0 ? bits : reader.read().rules.start;
}

void DwProcessor::keepPattern()
{
    if (auto* p = apvts.getParameter (DwParams::startPattern))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 ((float) registerNow()));
        p->endChangeGesture();
    }
}

bool DwProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    return layouts.getMainOutputChannelSet().isDisabled() && layouts.getMainInputChannelSet().isDisabled();
}

// Logic may call these when it stops, resets or rebuilds the plugin. A MIDI effect cannot send MIDI from here, so the
// next block starts by ending every note the plugin has on.
void DwProcessor::prepareToPlay (double sampleRate, int)
{
    rate = sampleRate > 0.0 ? sampleRate : 48000.0;
    engine.prepare (rate);
    out.ensureSize (65536);
}
void DwProcessor::releaseResources() { pendingReset = true; }
void DwProcessor::reset()            { pendingReset = true; }

void DwProcessor::processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer& m)          { process (m, b.getNumSamples(), false); }
void DwProcessor::processBlock (juce::AudioBuffer<double>& b, juce::MidiBuffer& m)         { process (m, b.getNumSamples(), false); }
void DwProcessor::processBlockBypassed (juce::AudioBuffer<float>& b, juce::MidiBuffer& m)  { process (m, b.getNumSamples(), true); }
void DwProcessor::processBlockBypassed (juce::AudioBuffer<double>& b, juce::MidiBuffer& m) { process (m, b.getNumSamples(), true); }

namespace
{
    struct BufferSink final : dw::Sink
    {
        juce::MidiBuffer& out;
        const std::vector<juce::MidiMessageMetadata>& messages;
        const std::vector<dw::InputEvent>& events;
        const int last;
        BufferSink (juce::MidiBuffer& o, const std::vector<juce::MidiMessageMetadata>& m, const std::vector<dw::InputEvent>& e, int l)
            : out (o), messages (m), events (e), last (l) {}
        void cc (int offset, int channel, int number, int value) override
        {
            out.addEvent (juce::MidiMessage::controllerEvent (channel, number, value), juce::jlimit (0, last, offset));
        }
        void note (int offset, int channel, int number, int velocity) override
        {
            out.addEvent (velocity > 0 ? juce::MidiMessage::noteOn (channel, number, (juce::uint8) velocity)
                                       : juce::MidiMessage::noteOff (channel, number), juce::jlimit (0, last, offset));
        }
        void pass (int i) override { const auto& m = messages[(size_t) i]; out.addEvent (m.data, m.numBytes, events[(size_t) i].offset); }
    };
}

void DwProcessor::process (juce::MidiBuffer& midi, int numSamples, bool bypassed)
{
    const double now = clock();
    if (lastCall >= 0.0 && now - lastCall > kGapMs) pendingReset = true;
    lastCall = now;
    if (pendingReset.exchange (false)) engine.requestReset();

    out.clear();
    events.clear();
    messages.clear();
    const int last = juce::jmax (0, numSamples - 1);
    for (const auto meta : midi)
    {
        dw::InputEvent e;
        e.offset = juce::jlimit (0, last, meta.samplePosition);
        messages.push_back (meta);                             // the bytes stay in `midi` until this block is done
        if (meta.numBytes > 3) { events.push_back (e); continue; }                 // sysex: only passes through
        const auto m = meta.getMessage();
        e.channel = (std::uint8_t) juce::jlimit (0, 15, m.getChannel() - 1);
        if (m.isNoteOn())                                   { e.type = dw::InputEvent::noteOn;  e.note = (std::uint8_t) m.getNoteNumber(); }
        else if (m.isNoteOff())                             { e.type = dw::InputEvent::noteOff; e.note = (std::uint8_t) m.getNoteNumber(); }   // includes velocity 0
        else if (m.isAllNotesOff() || m.isAllSoundOff())    e.type = dw::InputEvent::allNotesOff;
        events.push_back (e);
    }

    BufferSink sink (out, messages, events, last);
    dw::Block b;
    b.numSamples = numSamples;
    b.sampleRate = rate;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            b.playing = pos->getIsPlaying();
            if (auto bpm = pos->getBpm()) lastBpm = *bpm;
            if (auto ppq = pos->getPpqPosition()) { b.ppq = *ppq; b.havePosition = true; }
            if (auto sig = pos->getTimeSignature()) { b.beats = sig->numerator; b.beatUnit = sig->denominator; }
            if (auto loop = pos->getLoopPoints())
            {
                b.looping = pos->getIsLooping();
                b.loopStart = loop->ppqStart;
                b.loopEnd = loop->ppqEnd;
            }
        }
    b.bpm = lastBpm;

    auto settings = reader.read();
    if (resetPressed.exchange (false)) settings.reset = true;
    if (const int w = writePressed.exchange (0)) settings.write = w;
    if (bypassed) engine.bypass (events.data(), (int) events.size(), sink);
    else          engine.process (settings, b, events.data(), (int) events.size(), sink);
    midi.swapWith (out);
    publish (settings);
}

void DwProcessor::publish (const dw::Settings& s)
{
    const unsigned n = engine.clocksPlayed();
    unsigned k = n - clocksSeen > (unsigned) DwDisplay::kHistory ? n - (unsigned) DwDisplay::kHistory : clocksSeen;
    for (; k != n; ++k) display.history[k % DwDisplay::kHistory].store (engine.clockAt (k));
    clocksSeen = n;
    display.count.store (n);
    if (n > 0) display.bits.store (engine.machine().bits);
    display.reverse.store (engine.running() ? engine.machine().goesReverse (s.rules) : s.rules.reverse);
    display.sounding.store (engine.sounding());
    for (int v = 0; v < dw::kNumVoices; ++v) display.note[v].store (engine.voiceNote (v));
    display.running.store (engine.running());
}

void DwProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("zoom", zoom.load(), nullptr);
    if (auto xml = state.createXml())
    {
        xml->setAttribute ("pluginVersion", JucePlugin_VersionString);
        copyXmlToBinary (*xml, destData);
    }
}

void DwProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto tree = juce::ValueTree::fromXml (*xml);
            if (tree.hasProperty ("zoom")) setZoom ((int) tree["zoom"]);
            cancelPendingUpdate();
            opening = true;                                  // the saved settings, not the preset they once came from
            apvts.replaceState (tree);
            for (auto* id : { DwParams::reset, DwParams::writeSwitch })                     // a button saved as pressed is not a press
                if (auto* p = apvts.getParameter (id)) p->setValueNotifyingHost (0.0f);
            presetSeen = presetNow();
            opening = false;
        }
}

juce::AudioProcessorEditor* DwProcessor::createEditor() { return new DwEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new DwProcessor(); }
