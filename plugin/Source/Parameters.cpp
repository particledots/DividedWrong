#include "Parameters.h"
#include <functional>
#include <type_traits>
#include <dividedwrong/Presets.h>
#include <dividedwrong/Scales.h>

namespace DwParams
{
const char* const sendIds[8] = { "sendClock", "send2", "send3", "send4", "send5", "send6", "send7", "send8" };
const char* const onIds[dw::kNumGateNotes]   = { "on2", "on3", "on4", "on5", "on6", "on7", "on8", "onBus1", "onBus2", "on1Bit" };
const char* const noteIds[dw::kNumGateNotes] = { "note2", "note3", "note4", "note5", "note6", "note7", "note8", "noteBus1", "noteBus2", "note1Bit" };
const VoiceIds voiceIds[dw::kNumVoices] = { { "v3On", "v3PlaysOn", "v3Lasts", "v3Lowest", "v3Range", "v3Velocity", "v3Channel" },
                                            { "v8On", "v8PlaysOn", "v8Lasts", "v8Lowest", "v8Range", "v8Velocity", "v8Channel" } };
const char* const ccIds[2] = { "cc3Bit", "cc8Bit" };

const juce::StringArray stepNames     { "4 bars", "2 bars", "1 bar", "1/2", "1/2T", "1/4", "1/4T", "1/8", "1/8T", "1/16", "1/16T", "1/32" };
const juce::StringArray restartNames  { "At Play", "1 bar", "2 bars", "4 bars", "8 bars", "16 bars", "32 bars" };
const juce::StringArray resetByNames  { "Off", "2 clocks", "3 clocks", "4 clocks", "5 clocks", "6 clocks", "7 clocks", "8 clocks", "9 clocks", "10 clocks", "11 clocks",
                                        "12 clocks", "13 clocks", "14 clocks", "15 clocks", "16 clocks", "1-Bit" };
const juce::StringArray feedbackNames { "Off", "3-Bit", "8-Bit" };
const juce::StringArray timingNames   { "Free", "In time" };
const juce::StringArray busNames      { "Off", "Bus 1", "Bus 2" };
const juce::StringArray lengthNames   { "2", "3", "4", "5", "6", "7", "8", "16" };
const juce::StringArray directionNames { "Forward", "Reverse" };
const juce::StringArray flipByNames   { "Off", "/2", "/3", "/4", "/5", "/6", "/7", "/8", "Bus 2", "1-Bit" };
const juce::StringArray writeNames    { "Off", "High", "Low" };
const juce::StringArray dataNames     { "Noise", "/2", "/3", "/4", "/5", "/6", "/7", "/8", "Mod" };
const juce::StringArray playsOnNames  { "Change", "Bus 1", "Bus 2", "1-Bit" };
const juce::StringArray lastsNames    { "Pulse", "To next" };
const juce::StringArray rangeNames    { "1 octave", "2 octaves", "3 octaves", "4 octaves" };
const juce::StringArray keyNames      { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
const juce::StringArray presetNames   (dw::presets::kNames, dw::presets::kNum);

juce::StringArray scaleNames()
{
    juce::StringArray a;
    for (const auto& s : dw::scales::kScales) a.add (s.name);
    return a;
}
juce::StringArray lowestNames (int k)
{
    juce::StringArray a;
    for (int o = 0; o <= 6; ++o) a.add (noteName (24 + 12 * o + k));
    return a;
}
juce::String noteName (int pitch) { return juce::MidiMessage::getMidiNoteName (pitch, true, true, 3); }
juce::String chanceText (int c) { return c <= 0 ? "all new" : (c >= 100 ? "locked" : juce::String (100 - c) + "% new"); }

using Layout = juce::AudioProcessorValueTreeState::ParameterLayout;

static void addChoice (Layout& l, const juce::String& id, const juce::String& name, const juce::StringArray& items, int def)
{
    l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { id, 1 }, name, items, def));
}
static void addBool (Layout& l, const juce::String& id, const juce::String& name, bool def)
{
    l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { id, 1 }, name, def));
}
static void addInt (Layout& l, const juce::String& id, const juce::String& name, int lo, int hi, int def, const juce::String& unit = {})
{
    l.add (std::make_unique<juce::AudioParameterInt> (juce::ParameterID { id, 1 }, name, lo, hi, def, juce::AudioParameterIntAttributes().withLabel (unit)));
}
// A number shown as words in Logic's automation too.
static void addWords (Layout& l, const juce::String& id, const juce::String& name, int lo, int hi, int def, juce::String (*say) (int))
{
    auto toText = [say] (int v, int) { return say (v); };
    auto toValue = [say, lo, hi] (const juce::String& t)
    {
        for (int i = lo; i <= hi; ++i) if (say (i).equalsIgnoreCase (t.trim())) return i;
        return juce::jlimit (lo, hi, t.getIntValue());
    };
    l.add (std::make_unique<juce::AudioParameterInt> (juce::ParameterID { id, 1 }, name, lo, hi, def,
                                                      juce::AudioParameterIntAttributes().withStringFromValueFunction (toText).withValueFromStringFunction (toValue)));
}

Layout createLayout()
{
    const dw::Settings d;
    Layout l;
    addChoice (l, step, "Step", stepNames, d.step);
    addInt (l, width, "Width", 5, 95, d.width, "%");
    addChoice (l, restart, "Restart", restartNames, d.restart);
    addInt (l, seed, "Seed", 1, 999, (int) d.rules.seed);
    addBool (l, reset, "Reset", false);
    addChoice (l, resetBy, "Reset by", resetByNames, d.rules.resetBy);
    addChoice (l, feedbackFrom, "Feedback from", feedbackNames, d.feedbackFrom);
    addInt (l, feedbackAmount, "Feedback amount", -100, 100, d.feedbackAmount, "%");
    addChoice (l, feedbackTiming, "Feedback timing", timingNames, d.feedbackTiming);
    for (int i = 0; i < 8; ++i) addChoice (l, sendIds[i], (i == 0 ? juce::String ("Clock") : "/" + juce::String (i + 1)) + " to", busNames, d.rules.sentTo[i]);
    addChoice (l, length, "Length", lengthNames, 6);
    addChoice (l, direction, "Direction", directionNames, 0);
    addChoice (l, flipBy, "Flip by", flipByNames, d.rules.flipBy);
    addWords (l, chance, "Chance", 0, 100, d.rules.chance, chanceText);
    addChoice (l, writeSwitch, "Write", writeNames, 0);
    addChoice (l, data, "Data", dataNames, d.rules.data);
    addInt (l, startPattern, "Start pattern", 0, 255, d.rules.start);
    const juce::StringArray signals { "/2", "/3", "/4", "/5", "/6", "/7", "/8", "Bus 1", "Bus 2", "1-Bit" };
    for (int i = 0; i < dw::kNumGateNotes; ++i) addBool (l, onIds[i], signals[i] + " plays", d.noteOn[i]);
    for (int i = 0; i < dw::kNumGateNotes; ++i) addWords (l, noteIds[i], signals[i] + " note", 0, 127, d.note[i], noteName);
    addInt (l, velocity, "Velocity", 1, 127, d.velocity);
    addInt (l, channel, "Channel", 1, 16, d.channel);
    for (int v = 0; v < dw::kNumVoices; ++v)
    {
        const juce::String n = v == dw::voice3Bit ? "3-Bit " : "8-Bit ";
        const auto& s = d.voice[v];
        addBool (l, voiceIds[v].on, n + "plays notes", s.on);
        addChoice (l, voiceIds[v].playsOn, n + "plays on", playsOnNames, s.playsOn);
        addChoice (l, voiceIds[v].lasts, n + "lasts", lastsNames, s.lasts);
        addInt (l, voiceIds[v].lowest, n + "lowest octave", 0, 6, s.lowest);
        addChoice (l, voiceIds[v].range, n + "range", rangeNames, s.range - 1);
        addInt (l, voiceIds[v].velocity, n + "velocity", 1, 127, s.velocity);
        addInt (l, voiceIds[v].channel, n + "channel", 1, 16, s.channel);
    }
    addChoice (l, scale, "Scale", scaleNames(), d.scale);
    addChoice (l, key, "Key", keyNames, d.key);
    addBool (l, ccIds[0], "3-Bit sends CC", d.ccOn[0]);
    addBool (l, ccIds[1], "8-Bit sends CC", d.ccOn[1]);
    addInt (l, ccChannel, "CC channel", 1, 16, d.ccChannel);
    // "Meta": it moves other controls. Apple's validator insists that such a control says so.
    l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { preset, 1 }, "Preset", presetNames, 0, juce::AudioParameterChoiceAttributes().withMeta (true)));
    {
        juce::NormalisableRange<float> r (0.01f, 16.0f, 0.01f);
        r.setSkewForCentre (1.0f);
        l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { modRatio, 1 }, "Mod ratio", r, (float) d.rules.modRatio / 100.0f,
                                                            juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float x, int) { return juce::String (x, 2); })));
    }
    addBool (l, gateCc, "Gates and clock as CC", d.gateCc);
    return l;
}

// One list for reading and for writing, so the two can never differ. `f` gets every control the engine uses with a way to
// read it from the settings and to put it there.
template <typename Fn> static void eachControl (Fn&& f)
{
    using S = dw::Settings;
    auto plain = [&f] (const char* id, auto member) { f (juce::String (id), [member] (const S& s) { return (double) (s.*member); }, [member] (S& s, double x) { s.*member = (std::decay_t<decltype (s.*member)>) juce::roundToInt (x); }); };
    auto rule = [&f] (const char* id, auto member) { f (juce::String (id), [member] (const S& s) { return (double) (s.rules.*member); }, [member] (S& s, double x) { s.rules.*member = (std::decay_t<decltype (s.rules.*member)>) juce::roundToInt (x); }); };
    plain (step, &S::step); plain (width, &S::width); plain (restart, &S::restart); rule (seed, &dw::Rules::seed);
    f (juce::String (reset), [] (const S&) { return -1.0; }, [] (S& s, double x) { s.reset = x >= 0.5; });
    rule (resetBy, &dw::Rules::resetBy);
    plain (feedbackFrom, &S::feedbackFrom); plain (feedbackAmount, &S::feedbackAmount); plain (feedbackTiming, &S::feedbackTiming);
    for (int i = 0; i < 8; ++i) f (juce::String (sendIds[i]), [i] (const S& s) { return (double) s.rules.sentTo[i]; }, [i] (S& s, double x) { s.rules.sentTo[i] = (std::uint8_t) juce::roundToInt (x); });
    f (juce::String (length), [] (const S& s) { for (int i = 0; i < dw::kNumLengths; ++i) if (dw::kLengths[i] == s.rules.length) return (double) i; return 6.0; },
       [] (S& s, double x) { s.rules.length = dw::kLengths[juce::jlimit (0, dw::kNumLengths - 1, juce::roundToInt (x))]; });
    f (juce::String (direction), [] (const S& s) { return s.rules.reverse ? 1.0 : 0.0; }, [] (S& s, double x) { s.rules.reverse = x >= 0.5; });
    rule (flipBy, &dw::Rules::flipBy); rule (chance, &dw::Rules::chance);
    f (juce::String (writeSwitch), [] (const S&) { return -1.0; }, [] (S& s, double x) { s.write = juce::roundToInt (x); });
    rule (data, &dw::Rules::data); rule (startPattern, &dw::Rules::start);
    for (int i = 0; i < dw::kNumGateNotes; ++i) f (juce::String (onIds[i]), [i] (const S& s) { return s.noteOn[i] ? 1.0 : 0.0; }, [i] (S& s, double x) { s.noteOn[i] = x >= 0.5; });
    for (int i = 0; i < dw::kNumGateNotes; ++i) f (juce::String (noteIds[i]), [i] (const S& s) { return (double) s.note[i]; }, [i] (S& s, double x) { s.note[i] = juce::roundToInt (x); });
    plain (velocity, &S::velocity); plain (channel, &S::channel);
    for (int v = 0; v < dw::kNumVoices; ++v)
    {
        using V = dw::VoiceSettings;
        auto voice = [&f, v] (const char* id, int V::* member, int add = 0)
        { f (juce::String (id), [v, member, add] (const S& s) { return (double) (s.voice[v].*member - add); }, [v, member, add] (S& s, double x) { s.voice[v].*member = juce::roundToInt (x) + add; }); };
        f (juce::String (voiceIds[v].on), [v] (const S& s) { return s.voice[v].on ? 1.0 : 0.0; }, [v] (S& s, double x) { s.voice[v].on = x >= 0.5; });
        voice (voiceIds[v].playsOn, &V::playsOn); voice (voiceIds[v].lasts, &V::lasts); voice (voiceIds[v].lowest, &V::lowest); voice (voiceIds[v].range, &V::range, 1);
        voice (voiceIds[v].velocity, &V::velocity); voice (voiceIds[v].channel, &V::channel);
    }
    plain (scale, &S::scale); plain (key, &S::key);
    for (int i = 0; i < 2; ++i) f (juce::String (ccIds[i]), [i] (const S& s) { return s.ccOn[i] ? 1.0 : 0.0; }, [i] (S& s, double x) { s.ccOn[i] = x >= 0.5; });
    plain (ccChannel, &S::ccChannel);
    f (juce::String (modRatio), [] (const S& s) { return (double) s.rules.modRatio / 100.0; }, [] (S& s, double x) { s.rules.modRatio = juce::roundToInt (x * 100.0); });
    f (juce::String (gateCc), [] (const S& s) { return s.gateCc ? 1.0 : 0.0; }, [] (S& s, double x) { s.gateCc = x >= 0.5; });
}

Reader::Reader (juce::AudioProcessorValueTreeState& a)
{
    eachControl ([&] (const juce::String& id, auto, auto) { v.push_back (a.getRawParameterValue (id)); jassert (v.back() != nullptr); });
    read();                                          // makes the list of setters here, not on the audio thread
}

dw::Settings Reader::read() const
{
    dw::Settings s;
    size_t i = 0;
    // (the audio thread must not make strings: the setters are kept once)
    static const std::vector<std::function<void (dw::Settings&, double)>> put = [] { std::vector<std::function<void (dw::Settings&, double)>> p; eachControl ([&p] (const juce::String&, auto, auto set) { p.push_back (set); }); return p; }();
    for (const auto& set : put) set (s, (double) v[i++]->load());
    return s;
}

void moveTo (juce::AudioProcessorValueTreeState& a, const dw::Settings& s)
{
    eachControl ([&] (const juce::String& id, auto get, auto)
    {
        if (id == reset || id == writeSwitch) return;
        auto* p = a.getParameter (id);
        const double value = get (s);
        if (p == nullptr || std::abs ((double) p->convertFrom0to1 (p->getValue()) - value) < 0.004) return;
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 ((float) value));
        p->endChangeGesture();
    });
}
}
