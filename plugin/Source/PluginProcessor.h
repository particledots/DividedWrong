// What Logic sees: a MIDI effect (AU type aumi) with no audio. The dividers and the register follow Logic's song position; their
// notes and CC are added to the MIDI stream at their exact samples. Everything that comes in passes through unchanged. Adapted
// from 8-Bit Cyfucked 0.4.0.

#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <dividedwrong/Engine.h>
#include "Parameters.h"

#include <atomic>
#include <functional>
#include <vector>

// What the panel shows (written by the audio thread after every block, read by the panel).
struct DwDisplay
{
    std::atomic<bool> running { false }, reverse { false };
    std::atomic<int> bits { -1 };                                    // the register; -1: nothing played yet
    std::atomic<unsigned> sounding { 0 };                            // bits 0-9 the gate notes, 10 and 11 the melodies
    std::atomic<int> note[dw::kNumVoices] { { -1 }, { -1 } };        // the melodies' notes now
    // The last clocks: a ring, the newest at count - 1. As dw::Engine::clockAt.
    static constexpr int kHistory = 32;
    std::atomic<std::uint32_t> history[kHistory] {};
    std::atomic<unsigned> count { 0 };
};

class DwProcessor final : public juce::AudioProcessor, private juce::AudioProcessorValueTreeState::Listener, private juce::AsyncUpdater
{
public:
    DwProcessor();
    ~DwProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    void reset() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;

    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlock (juce::AudioBuffer<double>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<double>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override  { return true; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return true; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState& getValueTreeState() { return apvts; }
    const DwDisplay& getDisplay() const { return display; }
    const DwParams::Reader& getReader() const { return reader; }

    // Loads the preset the Preset control names. Also happens by itself whenever that control changes (on the panel or by
    // automation), but never when a project is opened: then the saved settings count.
    void loadPreset();
    // The register as it is now becomes the start pattern.
    void keepPattern();
    int registerNow() const;                               // the start pattern until something has played
    // The panel's buttons: a press counts even if it is over before the next audio block.
    void pressReset() { resetPressed = true; }
    void pressWrite (int level) { writePressed = level; }

    // The panel's zoom (saved with the project). Index into kZooms.
    static constexpr int kNumZooms = 5;
    static constexpr float kZooms[kNumZooms] = { 0.75f, 1.0f, 1.25f, 1.5f, 2.0f };
    static constexpr int kDefaultZoom = 1;
    int getZoom() const { return zoom.load(); }
    void setZoom (int z) { zoom = juce::jlimit (0, kNumZooms - 1, z); }

    // If Logic stops calling the plugin for this long and then calls again, it starts afresh. Replaceable for the checks.
    static constexpr double kGapMs = 1000.0;
    std::function<double()> clock = [] { return juce::Time::getMillisecondCounterHiRes(); };

private:
    void process (juce::MidiBuffer& midi, int numSamples, bool bypassed);
    void publish (const dw::Settings&);
    void parameterChanged (const juce::String&, float) override;
    void handleAsyncUpdate() override { loadPreset(); }
    int presetNow() const { return juce::roundToInt (apvts.getRawParameterValue (DwParams::preset)->load()); }

    juce::AudioProcessorValueTreeState apvts;
    DwParams::Reader reader { apvts };
    dw::Engine engine;            // used by the audio thread only
    std::vector<dw::InputEvent> events;
    std::vector<juce::MidiMessageMetadata> messages;
    juce::MidiBuffer out;
    std::atomic<bool> pendingReset { false }, opening { false }, resetPressed { false };
    std::atomic<int> writePressed { 0 };
    std::atomic<int> presetSeen { 0 };     // the same value once more is not a change
    std::atomic<int> zoom { kDefaultZoom };
    double rate = 48000.0, lastBpm = 120.0, lastCall = -1.0;
    unsigned clocksSeen = 0;
    DwDisplay display;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DwProcessor)
};
