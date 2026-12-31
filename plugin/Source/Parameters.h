// Every control of Divided Wrong, as Logic sees it.
//
// IMPORTANT: these ids, their order, ranges and menu lists were fixed in the first build (0.1.0) and must never change. Saved
// projects and automation refer to them. If something must be added one day, add it at the END with ParameterID version 2.

#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <dividedwrong/Engine.h>

namespace DwParams
{
    inline constexpr const char* step           = "step";
    inline constexpr const char* width          = "width";
    inline constexpr const char* restart        = "restart";
    inline constexpr const char* seed           = "seed";
    inline constexpr const char* reset          = "reset";              // a button
    inline constexpr const char* resetBy        = "resetBy";
    inline constexpr const char* feedbackFrom   = "feedbackFrom";
    inline constexpr const char* feedbackAmount = "feedbackAmount";
    inline constexpr const char* feedbackTiming = "feedbackTiming";
    extern const char* const sendIds[8];                                // sendClock, send2 .. send8
    inline constexpr const char* length         = "length";
    inline constexpr const char* direction      = "direction";
    inline constexpr const char* flipBy         = "flipBy";
    inline constexpr const char* chance         = "chance";
    inline constexpr const char* writeSwitch    = "write";              // Off, High, Low: two buttons
    inline constexpr const char* data           = "data";
    inline constexpr const char* startPattern   = "startPattern";       // bit 0 = register bit 1
    extern const char* const onIds[dw::kNumGateNotes];                  // on2 .. on8, onBus1, onBus2, on1Bit
    extern const char* const noteIds[dw::kNumGateNotes];                // note2 ..
    inline constexpr const char* velocity       = "velocity";
    inline constexpr const char* channel        = "channel";
    struct VoiceIds { const char *on, *playsOn, *lasts, *lowest, *range, *velocity, *channel; };
    extern const VoiceIds voiceIds[dw::kNumVoices];                     // 3-Bit, 8-Bit
    inline constexpr const char* scale          = "scale";
    inline constexpr const char* key            = "key";
    extern const char* const ccIds[2];                                  // cc3Bit, cc8Bit
    inline constexpr const char* ccChannel      = "ccChannel";
    inline constexpr const char* preset         = "preset";
    // for the link with Kayak Ummulator
    inline constexpr const char* modRatio       = "modRatio";
    inline constexpr const char* gateCc         = "gateCc";

    inline constexpr int kNumControls = 68;

    extern const juce::StringArray stepNames, restartNames, resetByNames, feedbackNames, timingNames, busNames, lengthNames, directionNames, flipByNames,
                                   writeNames, dataNames, playsOnNames, lastsNames, rangeNames, keyNames, presetNames;
    juce::StringArray scaleNames();
    juce::StringArray lowestNames (int key);                            // "C0" .. "C6"

    juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    // Reads every control, without looking anything up by name while audio runs.
    class Reader
    {
    public:
        explicit Reader (juce::AudioProcessorValueTreeState&);
        dw::Settings read() const;
    private:
        std::vector<std::atomic<float>*> v;
    };

    // Moves the controls to these settings (a preset). A control that already has its value is not touched; the buttons never are.
    void moveTo (juce::AudioProcessorValueTreeState&, const dw::Settings&);

    juce::String noteName (int pitch);      // "C2" = 48, as Logic writes it
    juce::String chanceText (int chance);   // "all new", "35% new", "locked"
}
