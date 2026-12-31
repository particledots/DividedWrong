// DividedWrongCheck: runs the plugin layer without a host. The build workflow runs it on every push and fails if any check fails.
// Built like 8-Bit Cyfucked's check.
//
//   1. The control list is exactly what each version shipped (golden/layout-<version>.txt).
//   2. Projects saved by each version load unchanged; a button saved as pressed is let go.
//   3. It is a MIDI effect: no audio buses, MIDI in and out, no latency, no tail, 68 controls, the engine's defaults.
//   4. The MIDI path: silent until Play, then notes at once; everything that comes in goes on byte for byte; every control is heard;
//      the presets load what they should, leave the rest alone, and never load when a project is opened.
//   5. Heavy automation of every control with stops, jumps, resets, bypass and pauses: no note is left on.
//   6. The panel at five zooms: the title inside its ornaments (in the drawn pixels), every text fits and none touches another or
//      a control, no controls overlap, every menu entry fits, every control moves only its own parameter, what does nothing is
//      dimmed, the buttons and Keep.
//   7. The panel shows what the plugin does.
//   8. The fixed artwork is a stored picture; the live update is much lighter than drawing the whole panel; nothing is redrawn when
//      nothing changed.
//   --write-golden writes this version's golden files; --snapshot <folder> writes pictures of the panel.

#include "PluginEditor.h"
#include "PluginProcessor.h"
#include "Parameters.h"
#include <dividedwrong/Presets.h>
#include <dividedwrong/Scales.h>

#include <chrono>
#include <cstdio>
#include <functional>
#include <map>
#include <random>
#include <set>
#include <vector>

static int checks = 0, failures = 0;
#define CHECK(cond, ...)                                                   \
    do {                                                                   \
        ++checks;                                                          \
        if (! (cond)) {                                                    \
            std::printf ("FAIL line %d: %s   ", __LINE__, #cond);          \
            std::printf (__VA_ARGS__);                                     \
            std::printf ("\n");                                            \
            ++failures;                                                    \
        }                                                                  \
    } while (0)

using namespace DwParams;
static const char* const kVersions[] = { "0.1.0" };           // every version that shipped a golden list and state

static std::vector<juce::RangedAudioParameter*> allParams (DwProcessor& proc)
{
    std::vector<juce::RangedAudioParameter*> v;
    for (auto* base : proc.getParameters())
        if (auto* p = dynamic_cast<juce::RangedAudioParameter*> (base)) v.push_back (p);
    return v;
}
static juce::RangedAudioParameter* P (DwProcessor& proc, const juce::String& id) { return proc.getValueTreeState().getParameter (id); }
static float realOf (DwProcessor& proc, const juce::String& id) { return P (proc, id)->convertFrom0to1 (P (proc, id)->getValue()); }
static void setReal (DwProcessor& proc, const juce::String& id, float v) { P (proc, id)->setValueNotifyingHost (P (proc, id)->convertTo0to1 (v)); }
static bool isButton (const juce::String& id) { return id == reset || id == DwParams::writeSwitch; }

struct Out { int pos; juce::MidiMessage m; };

// The plugin with a play head we can start, stop and move.
struct Runner final : juce::AudioPlayHead
{
    DwProcessor proc;
    bool playing = false, looping = false;
    double ppq = 0.0, bpm = 120.0, sr = 48000.0, now = 0.0, loopStart = 0.0, loopEnd = 4.0;
    int beats = 4, unit = 4;
    std::map<std::pair<int, int>, bool> on;                     // what a synth has on
    std::vector<Out> last;

    Runner()
    {
        proc.clock = [this] { return now; };
        proc.setPlayHead (this);
        proc.setRateAndBufferSizeDetails (sr, 512);
        proc.prepareToPlay (sr, 512);
    }
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo i;
        i.setIsPlaying (playing);
        i.setPpqPosition (ppq);
        i.setBpm (bpm);
        i.setTimeSignature (TimeSignature { beats, unit });
        i.setIsLooping (looping);
        i.setLoopPoints (LoopPoints { loopStart, loopEnd });
        return i;
    }
    std::vector<Out>& block (juce::MidiBuffer midi = {}, int n = 512, bool bypassed = false)
    {
        juce::AudioBuffer<float> audio (0, n);
        if (bypassed) proc.processBlockBypassed (audio, midi); else proc.processBlock (audio, midi);
        last.clear();
        for (const auto meta : midi)
        {
            const auto m = meta.getMessage();
            last.push_back ({ meta.samplePosition, m });
            if (m.isNoteOn()) on[{ m.getChannel(), m.getNoteNumber() }] = true;
            if (m.isNoteOff()) on[{ m.getChannel(), m.getNoteNumber() }] = false;
            if (m.isAllNotesOff()) for (auto& k : on) if (k.first.first == m.getChannel()) k.second = false;
        }
        now += 1000.0 * n / sr;
        if (playing) { ppq += n * bpm / 60.0 / sr; if (looping && ppq >= loopEnd) ppq -= loopEnd - loopStart; }
        return last;
    }
    int notesOn() const { int n = 0; for (auto& k : on) n += k.second ? 1 : 0; return n; }
    void playTo (double q) { playing = true; while (ppq < q) block(); }
};

// ------------------------------------------------------------------------------------------------ 1, 2. control list, saved projects

static juce::StringArray dumpLayout (DwProcessor& proc)
{
    juce::StringArray lines;
    int i = 0;
    for (auto* p : allParams (proc))
    {
        const auto& r = p->getNormalisableRange();
        juce::String line;
        line << i++ << " " << p->paramID << " v" << p->getVersionHint() << " | " << p->getName (100)
             << " | range " << juce::String (r.start, 3) << ".." << juce::String (r.end, 3) << " step " << juce::String (r.interval, 3) << " skew " << juce::String (r.skew, 3)
             << " | default " << juce::String (p->convertFrom0to1 (p->getDefaultValue()), 3);
        if (auto* c = dynamic_cast<juce::AudioParameterChoice*> (p)) line << " | choices " << c->choices.joinIntoString (";");
        if (dynamic_cast<juce::AudioParameterBool*> (p) != nullptr) line << " | switch";
        lines.add (line);
    }
    return lines;
}

// The value every control gets in a golden project: away from its default. Never change this for a shipped version.
static float goldenValue (juce::RangedAudioParameter* p, int i)
{
    const int n = juce::jmin (p->getNumSteps(), 1000), k = (i * 7 + 3) % n;
    float v = (float) k / (float) (n - 1);
    if (std::abs (v - p->getDefaultValue()) < 1.0e-3f) v = (float) ((k + 1) % n) / (float) (n - 1);
    return p->convertTo0to1 (p->convertFrom0to1 (v));
}

static void testControlList (const juce::File& dir, bool write)
{
    DwProcessor proc;
    const auto now = dumpLayout (proc);
    if (write)
    {   // writes the golden files of THIS version only, and never overwrites a version that already shipped
        const juce::String version (JucePlugin_VersionString);
        const auto golden = dir.getChildFile ("layout-" + version + ".txt"), state = dir.getChildFile ("state-" + version + ".xml");
        if (golden.existsAsFile() || state.existsAsFile()) { std::printf ("golden files for %s already exist: not touched\n", version.toRawUTF8()); return; }
        golden.replaceWithText (now.joinIntoString ("\n") + "\n", false, false, "\n");
        auto params = allParams (proc);
        // the preset first: it moves other controls, which then get their own values
        P (proc, preset)->setValueNotifyingHost (goldenValue (P (proc, preset), 65));
        for (int i = 0; i < (int) params.size(); ++i) if (params[(size_t) i]->paramID != preset) params[(size_t) i]->setValueNotifyingHost (goldenValue (params[(size_t) i], i));
        proc.setZoom (3);
        juce::MemoryBlock mb;
        proc.getStateInformation (mb);
        state.replaceWithText (juce::AudioProcessor::getXmlFromBinary (mb.getData(), (int) mb.getSize())->toString(), false, false, "\n");
        std::printf ("wrote %s (%d controls) and %s\n", golden.getFileName().toRawUTF8(), now.size(), state.getFileName().toRawUTF8());
        return;
    }
    for (const char* version : kVersions)
    {
        juce::StringArray old;
        old.addLines (dir.getChildFile (juce::String ("layout-") + version + ".txt").loadFileAsString());
        old.removeEmptyStrings();
        CHECK (old.size() >= kNumControls && now.size() >= old.size(), "%s shipped %d controls, now %d", version, old.size(), now.size());
        int same = 0;
        for (int i = 0; i < old.size() && i < now.size(); ++i)
        {
            if (old[i] == now[i]) ++same;
            else std::printf ("control %d differs from %s:\n   shipped: %s\n   now:     %s\n", i, version, old[i].toRawUTF8(), now[i].toRawUTF8());
        }
        CHECK (same == old.size(), "%d of %d controls identical to %s", same, old.size(), version);
        std::printf ("control list: %d controls, first %d identical to %s\n", now.size(), same, version);
    }
    for (int i = kNumControls; i < now.size(); ++i) CHECK (now[i].contains (" v2 "), "a control added after 0.1.0 must be version 2: %s", now[i].toRawUTF8());
}

static void testOldProjects (const juce::File& dir)
{
    for (const char* version : kVersions)
    {
        const auto xml = juce::parseXML (dir.getChildFile (juce::String ("state-") + version + ".xml"));
        CHECK (xml != nullptr, "golden state %s readable", version);
        if (xml == nullptr) continue;
        CHECK (xml->getStringAttribute ("pluginVersion") == version, "golden state is from %s", version);
        juce::MemoryBlock mb;
        juce::AudioProcessor::copyXmlToBinary (*xml, mb);
        Runner r;
        r.proc.setStateInformation (mb.getData(), (int) mb.getSize());
        auto params = allParams (r.proc);
        int same = 0;
        for (int i = 0; i < kNumControls; ++i)
        {
            auto* p = params[(size_t) i];
            const float want = isButton (p->paramID) ? p->getDefaultValue() : goldenValue (p, i);
            if (std::abs (p->convertFrom0to1 (p->getValue()) - p->convertFrom0to1 (want)) < 0.005f) ++same;
            else std::printf ("  %s: %f, saved %f\n", p->paramID.toRawUTF8(), p->getValue(), want);
        }
        CHECK (same == kNumControls, "project saved by %s: %d of %d controls restored", version, same, kNumControls);
        CHECK (r.proc.getZoom() == 3, "its zoom too (%d)", r.proc.getZoom());
        juce::MemoryBlock again;
        r.proc.getStateInformation (again);
        DwProcessor second;
        second.setStateInformation (again.getData(), (int) again.getSize());
        auto p2 = allParams (second);
        int same2 = 0;
        for (int i = 0; i < kNumControls; ++i) same2 += juce::approximatelyEqual (p2[(size_t) i]->getValue(), params[(size_t) i]->getValue()) ? 1 : 0;
        CHECK (same2 == kNumControls, "save and reopen: %d of %d", same2, kNumControls);
        r.playTo (32.0); r.playing = false; r.block();
        CHECK (r.notesOn() == 0, "it plays and stops with nothing left on");
        std::printf ("saved projects: %s restored (%d controls)\n", version, same);
    }
    DwProcessor proc;
    const char junk[] = "not a saved state";
    proc.setStateInformation (junk, (int) sizeof (junk));
    for (auto* p : allParams (proc)) CHECK (juce::approximatelyEqual (p->getValue(), p->getDefaultValue()), "a junk state is ignored (%s)", p->paramID.toRawUTF8());
    // Every start pattern, note, seed and ratio survives Logic's 0 to 1 values and saving.
    int wrong = 0;
    for (int x = 0; x < 1600; ++x)
    {
        DwProcessor a, b;
        setReal (a, startPattern, (float) (x % 256)); setReal (a, noteIds[3], (float) (x % 128)); setReal (a, seed, (float) (1 + x % 999)); setReal (a, modRatio, (float) (x + 1) / 100.0f);
        juce::MemoryBlock mb; a.getStateInformation (mb); b.setStateInformation (mb.getData(), (int) mb.getSize());
        const auto s = b.getReader().read();
        wrong += s.rules.start != x % 256 || s.note[3] != x % 128 || (int) s.rules.seed != 1 + x % 999 || s.rules.modRatio != x + 1 ? 1 : 0;
    }
    CHECK (wrong == 0, "every start pattern, note, seed and ratio survives saving (%d wrong)", wrong);
}

// ------------------------------------------------------------------------------------------------ 3. flags

static bool sameSettings (const dw::Settings& a, const dw::Settings& b)
{
    bool same = a.step == b.step && a.width == b.width && a.restart == b.restart && a.feedbackFrom == b.feedbackFrom && a.feedbackAmount == b.feedbackAmount && a.feedbackTiming == b.feedbackTiming
                && a.rules.resetBy == b.rules.resetBy && a.rules.length == b.rules.length && a.rules.flipBy == b.rules.flipBy && a.rules.chance == b.rules.chance && a.rules.data == b.rules.data
                && a.rules.modRatio == b.rules.modRatio && a.rules.reverse == b.rules.reverse && a.rules.start == b.rules.start && a.rules.seed == b.rules.seed
                && a.velocity == b.velocity && a.channel == b.channel && a.scale == b.scale && a.key == b.key && a.ccOn[0] == b.ccOn[0] && a.ccOn[1] == b.ccOn[1] && a.gateCc == b.gateCc && a.ccChannel == b.ccChannel;
    for (int i = 0; i < 8; ++i) same = same && a.rules.sentTo[i] == b.rules.sentTo[i];
    for (int i = 0; i < dw::kNumGateNotes; ++i) same = same && a.note[i] == b.note[i] && a.noteOn[i] == b.noteOn[i];
    for (int v = 0; v < dw::kNumVoices; ++v)
    {
        const auto &x = a.voice[v], &y = b.voice[v];
        same = same && x.on == y.on && x.playsOn == y.playsOn && x.lasts == y.lasts && x.lowest == y.lowest && x.range == y.range && x.velocity == y.velocity && x.channel == y.channel;
    }
    return same;
}

static void testFlags()
{
    DwProcessor proc;
    CHECK (proc.isMidiEffect() && proc.acceptsMidi() && proc.producesMidi(), "MIDI effect, MIDI in and out");
    CHECK (proc.getBusCount (true) == 0 && proc.getBusCount (false) == 0, "no audio buses");
    CHECK (proc.getLatencySamples() == 0 && proc.getTailLengthSeconds() <= 0.0, "no latency, no tail");
    CHECK (proc.getName() == "Divided Wrong", "name: %s", proc.getName().toRawUTF8());
    CHECK ((int) allParams (proc).size() == kNumControls, "%d controls", (int) allParams (proc).size());
    std::map<juce::String, int> names;
    for (auto* p : allParams (proc)) { ++names[p->getName (100)]; CHECK (! p->paramID.containsAnyOf ("- ."), "plain id %s", p->paramID.toRawUTF8()); }
    CHECK ((int) names.size() == kNumControls, "every control has its own name");
    // Apple's validator fails a plugin whose control moves others without saying so ("meta"). Try every control.
    for (auto* p : allParams (proc))
    {
        DwProcessor fresh;
        auto* own = P (fresh, p->paramID);
        int others = 0;
        for (float v : { 1.0f, 0.0f, 0.5f })
        {
            std::vector<float> before; for (auto* q : allParams (fresh)) before.push_back (q->getValue());
            own->setValueNotifyingHost (v);
            size_t i = 0; for (auto* q : allParams (fresh)) { others += q != own && ! juce::approximatelyEqual (q->getValue(), before[i]) ? 1 : 0; ++i; }
        }
        CHECK ((others > 0) == (p->paramID == preset) && own->isMetaParameter() == (p->paramID == preset), "%s moves %d other controls", p->paramID.toRawUTF8(), others);
    }
    CHECK (sameSettings (proc.getReader().read(), dw::Settings()), "the controls' defaults are the engine's");
    CHECK (sameSettings (proc.getReader().read(), dw::presets::make (0)), "and they are Init");
    auto* n1 = P (proc, noteIds[0]);
    int texts = 0;
    for (int i = 0; i < 128; ++i) texts += n1->getText (n1->convertTo0to1 ((float) i), 0) == noteName (i) && juce::roundToInt (n1->convertFrom0to1 (n1->getValueForText (noteName (i)))) == i ? 1 : 0;
    CHECK (texts == 128, "notes are shown and read by name (%d of 128)", texts);
    CHECK (noteName (48) == "C2" && noteName (60) == "C3" && noteName (42) == "F#1", "Logic's note names");
    CHECK (scaleNames().size() == dw::scales::kNumScales && scaleNames()[17] == "Minor Pentatonic", "the scales");
}

// ------------------------------------------------------------------------------------------------ 4. the MIDI path

static void testMidiPath()
{
    {   // first load, stopped: silent. Play: notes at once.
        Runner r;
        int n = 0;
        for (int i = 0; i < 50; ++i) n += (int) r.block().size();
        CHECK (n == 0, "nothing is sent before Play (%d)", n);
        r.playing = true;
        r.block();
        CHECK (r.last.size() == 2 && r.last[0].m.isNoteOn() && r.last[1].m.isNoteOn() && r.last[0].pos == 0, "first load: Play makes both melodies' first notes at once (%d)", (int) r.last.size());
        int ons = 0, wrong = 0;
        while (r.ppq < 64.0) for (auto& o : r.block()) { ons += o.m.isNoteOn() ? 1 : 0; wrong += ! o.m.isNoteOnOrOff() || (o.m.getChannel() != 2 && o.m.getChannel() != 3) ? 1 : 0; }
        CHECK (ons > 150 && wrong == 0, "and goes on: %d notes in 16 bars, on channels 2 and 3, no CC (%d wrong)", ons, wrong);
        r.playing = false; r.block();
        CHECK (r.notesOn() == 0, "Stop ends every note");
        std::printf ("first load: %d notes in 16 bars\n", ons);
    }
    for (int playing = 0; playing < 2; ++playing) for (int bypassed = 0; bypassed < 2; ++bypassed)
    {
        Runner r;
        for (auto& v : voiceIds) setReal (r.proc, v.on, 0.0f);
        r.playing = playing != 0;
        r.block();
        const juce::uint8 sys[] = { 0x43, 1, 2, 3, 4, 5, 6, 7, 8, 9 };
        juce::MidiBuffer in;
        in.addEvent (juce::MidiMessage::noteOn (3, 60, (juce::uint8) 77), 5);
        in.addEvent (juce::MidiMessage::controllerEvent (1, 1, 64), 5);
        in.addEvent (juce::MidiMessage::pitchWheel (2, 9000), 6);
        in.addEvent (juce::MidiMessage::createSysExMessage (sys, 10), 7);
        in.addEvent (juce::MidiMessage::channelPressureChange (1, 40), 8);
        in.addEvent (juce::MidiMessage::aftertouchChange (1, 60, 40), 8);
        in.addEvent (juce::MidiMessage::controllerEvent (4, 20, 3), 9);
        in.addEvent (juce::MidiMessage::programChange (1, 4), 400);
        in.addEvent (juce::MidiMessage::noteOff (3, 60, (juce::uint8) 33), 500);
        std::vector<Out> want;
        for (const auto meta : in) want.push_back ({ meta.samplePosition, meta.getMessage() });
        const auto got = r.block (in, 512, bypassed != 0);
        bool same = got.size() == want.size();
        for (size_t i = 0; same && i < got.size(); ++i)
            same = got[i].pos == want[i].pos && got[i].m.getRawDataSize() == want[i].m.getRawDataSize() && std::memcmp (got[i].m.getRawData(), want[i].m.getRawData(), (size_t) want[i].m.getRawDataSize()) == 0;
        CHECK (same, "playing %d, bypassed %d: messages pass byte for byte, at their place and in order (%d of %d)", playing, bypassed, (int) got.size(), (int) want.size());
    }
    // every control is heard (from settings where it can be)
    int silent = 0;
    DwProcessor names;
    for (auto* np : allParams (names))
    {
        const auto id = np->paramID;
        Runner a, b;
        for (auto* r : { &a, &b })
        {
            for (auto* o : onIds) setReal (r->proc, o, 1.0f);
            for (auto* o : ccIds) setReal (r->proc, o, 1.0f);
            setReal (r->proc, gateCc, 1.0f); setReal (r->proc, feedbackFrom, 2.0f); setReal (r->proc, chance, 40.0f);
            if (id == modRatio) setReal (r->proc, data, 8.0f);
            for (auto& v : voiceIds) setReal (r->proc, v.range, 1.0f);
        }
        auto* p = P (b.proc, id);
        p->setValueNotifyingHost (p->getValue() < 0.5f ? 1.0f : 0.0f);
        if (id == restart) setReal (b.proc, id, 1.0f);                                 // every bar, inside the 6 bars played
        if (id == reset || id == DwParams::writeSwitch) setReal (b.proc, id, 0.0f);          // pressed on the way
        a.playing = b.playing = true;
        bool same = true;
        for (int i = 0; i < 1100 && same; ++i)
        {
            if (i == 60 && isButton (id)) setReal (b.proc, id, 1.0f);
            if (i == 200 && isButton (id)) setReal (b.proc, id, 0.0f);
            a.block(); b.block();
            same = a.last.size() == b.last.size();
            for (size_t k = 0; same && k < a.last.size(); ++k) same = a.last[k].pos == b.last[k].pos && a.last[k].m.getDescription() == b.last[k].m.getDescription();
        }
        silent += same ? 1 : 0; CHECK (! same, "%s is heard", id.toRawUTF8());
    }
    std::printf ("controls: %d of %d heard\n", kNumControls - silent, kNumControls);
}

static void testPresets()
{
    namespace presets = dw::presets;
    CHECK (presetNames.size() == presets::kNum, "%d presets", presetNames.size());
    const juce::StringArray kept { scale, key, channel, voiceIds[0].channel, voiceIds[1].channel, ccChannel, reset, DwParams::writeSwitch };
    std::vector<std::vector<float>> all;
    for (int i = 0; i < presets::kNum; ++i)
    {
        CHECK (presetNames[i] == presets::kNames[i], "preset %d is %s", i, presets::kNames[i]);
        DwProcessor proc;
        proc.setZoom (3);
        std::map<juce::String, float> own;
        setReal (proc, preset, i == 0 ? 1.0f : 0.0f);
        for (auto* p : allParams (proc)) if (p->paramID != preset && ! isButton (p->paramID)) { p->setValueNotifyingHost (goldenValue (p, 5)); own[p->paramID] = p->getValue(); }
        const auto mine = proc.getReader().read();
        setReal (proc, preset, (float) i);
        std::vector<float> v;
        for (auto* p : allParams (proc))
        {
            const bool cc = p->paramID == ccIds[0] || p->paramID == ccIds[1] || p->paramID == gateCc;
            if (isButton (p->paramID)) CHECK (p->getValue() <= 0.0f, "no button is pressed");
            else if (kept.contains (p->paramID) || (cc && i != presets::kayakLink)) CHECK (juce::approximatelyEqual (p->getValue(), own[p->paramID]), "%s leaves %s alone", presets::kNames[i], p->paramID.toRawUTF8());
            else if (p->paramID != preset) v.push_back (p->getValue());
        }
        all.push_back (v);
        CHECK (juce::roundToInt (realOf (proc, preset)) == i && proc.getZoom() == 3, "the menu names it, the zoom stays");
        CHECK (sameSettings (proc.getReader().read(), presets::apply (i, mine)), "%s sets every control to exactly what the engine's preset says", presets::kNames[i]);
        // A change after loading survives saving and reopening: opening never loads the preset, in a fresh plugin or over another preset.
        setReal (proc, velocity, 11.0f); setReal (proc, noteIds[2], 99.0f);
        juce::MemoryBlock mb; proc.getStateInformation (mb);
        for (int other = -1; other < presets::kNum; other += 6)
        {
            DwProcessor reopened;
            if (other >= 0) setReal (reopened, preset, (float) other);
            reopened.setStateInformation (mb.getData(), (int) mb.getSize());
            CHECK (sameSettings (reopened.getReader().read(), proc.getReader().read()) && juce::roundToInt (realOf (reopened, preset)) == i, "%s: a changed sound reopens as saved", presets::kNames[i]);
            setReal (reopened, preset, (float) i);                       // a host repeating the value it already has
            CHECK (juce::roundToInt (realOf (reopened, velocity)) == 11, "the same value once more loads nothing");
            setReal (reopened, preset, (float) ((i + 1) % presets::kNum));
            CHECK (juce::roundToInt (realOf (reopened, noteIds[2])) == presets::make ((i + 1) % presets::kNum).note[2], "and the menu still works after opening");
        }
        proc.loadPreset();
        CHECK (juce::roundToInt (realOf (proc, velocity)) == presets::make (i).velocity, "loading it again brings it back");
    }
    for (size_t i = 0; i < all.size(); ++i) for (size_t k = i + 1; k < all.size(); ++k) CHECK (all[i] != all[k], "presets %d and %d differ", (int) i, (int) k);
    {   // changed while playing, one after another: nothing left on
        Runner r; r.playing = true;
        for (int i = 0; i < 40; ++i) { setReal (r.proc, preset, (float) ((i * 5) % presets::kNum)); r.playTo (r.ppq + 1.3); }
        r.playing = false; r.block(); CHECK (r.notesOn() == 0, "changing presets while playing leaves nothing on (%d)", r.notesOn());
    }
    std::printf ("presets: %d, each loads, leaves Scale, Key and the channels alone, and never loads when a project is opened\n", presets::kNum);
}

// ------------------------------------------------------------------------------------------------ 5. rough treatment

static void testAutomation()
{
    std::mt19937 g (11);
    int messages = 0, blocks = 0, stuck = 0, bypassLeft = 0;
    for (int round = 0; round < 24; ++round)
    {
        Runner r;
        auto params = allParams (r.proc);
        r.playing = true;
        std::map<int, bool> down;
        for (int i = 0; i < 1500; ++i)
        {
            for (auto* p : params) if (g() % 6 == 0) p->setValueNotifyingHost ((float) (g() % 1001) / 1000.0f);        // every control moving all the time
            if (g() % 30 == 0) r.proc.pressReset();
            if (g() % 30 == 0) r.proc.pressWrite (1 + (int) (g() % 2));
            if (g() % 200 == 0) r.proc.keepPattern();
            juce::MidiBuffer in;
            if (g() % 5 == 0) { const int k = 36 + (int) (g() % 48); in.addEvent (down[k] ? juce::MidiMessage::noteOff (1, k) : juce::MidiMessage::noteOn (1, k, (juce::uint8) 80), 0); down[k] = ! down[k]; }
            if (g() % 60 == 0) r.playing = ! r.playing;
            if (g() % 60 == 0) r.ppq = (double) (g() % 4000) / 10.0;
            if (g() % 80 == 0) { r.looping = ! r.looping; r.loopStart = std::floor (r.ppq); r.loopEnd = r.loopStart + 1.0 + (double) (g() % 8); }
            if (g() % 80 == 0) r.proc.reset();
            if (g() % 150 == 0) { r.proc.releaseResources(); r.proc.prepareToPlay (r.sr, 512); }
            if (g() % 100 == 0) r.now += 5000.0;
            const bool bypass = g() % 50 == 0;
            messages += (int) r.block (in, g() % 20 == 0 ? (int) (g() % 3) : 512, bypass).size();
            ++blocks;
            if (bypass) bypassLeft += r.proc.getDisplay().sounding.load() != 0 ? 1 : 0;
        }
        juce::MidiBuffer in;
        for (auto& k : down) if (k.second) in.addEvent (juce::MidiMessage::noteOff (1, k.first), 0);
        r.playing = false;
        r.block (in); r.block();
        stuck += r.notesOn();
    }
    CHECK (stuck == 0 && bypassLeft == 0, "every control automated in %d blocks, with stops, jumps, cycles, resets and bypass: %d notes left on", blocks, stuck);
    std::printf ("automation: %d blocks with every control moving, %d messages, %d notes left on\n", blocks, messages, stuck);
}

// ------------------------------------------------------------------------------------------------ 6. the panel

static juce::Component* findById (juce::Component& c, const juce::String& id)
{
    if (c.getComponentID() == id) return &c;
    for (auto* child : c.getChildren())
        if (auto* f = findById (*child, id)) return f;
    return nullptr;
}
static std::unique_ptr<DwEditor> open (DwProcessor& proc) { return std::unique_ptr<DwEditor> (dynamic_cast<DwEditor*> (proc.createEditor())); }
static juce::MouseEvent mouse (juce::Component& c, float x, float y, juce::Point<float> from)
{
    const auto t = juce::Time::getCurrentTime();
    return { juce::Desktop::getInstance().getMainMouseSource(), { x, y }, juce::ModifierKeys::leftButtonModifier, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, &c, &c, t, from, t, 1, false };
}
static void click (juce::Component& c, float x, float y) { const auto e = mouse (c, x, y, { x, y }); c.mouseDown (e); c.mouseUp (e); }

static void testTexts (DwProcessor& proc, const char* what)
{
    auto ed = open (proc);
    auto& panel = ed->getPanel();
    std::vector<DwDraw::Drawn> texts;
    panel.getBackdrop().setBufferedToImage (false);
    DwDraw::recorder = &texts;
    ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
    DwDraw::recorder = nullptr;
    CHECK (texts.size() > 100, "%s: %d texts drawn", what, (int) texts.size());
    int bad = 0;
    auto say = [&] (const char* why, const juce::String& a, const juce::String& b) { if (++bad <= 14) std::printf ("   %s: %s: \"%s\" / \"%s\"\n", what, why, a.toRawUTF8(), b.toRawUTF8()); };
    const juce::Rectangle<float> all (8.0f, 6.0f, DwStyle::panelW - 16.0f, DwStyle::panelH - 12.0f);
    for (size_t i = 0; i < texts.size(); ++i)
    {
        if (! all.contains (texts[i].area)) say ("outside the panel", texts[i].text, {});
        for (size_t k = i + 1; k < texts.size(); ++k)
            if (texts[i].area.expanded (2.0f, 0.0f).intersects (texts[k].area.expanded (2.0f, 0.0f))) say ("two texts touch", texts[i].text, texts[k].text);
        for (auto* c : panel.getChildren())
        {
            if (c == &panel.getBackdrop() || dynamic_cast<DwText*> (c) != nullptr || dynamic_cast<DwWord*> (c) != nullptr) continue;
            auto area = c->getBounds().toFloat();
            if (dynamic_cast<DwKnob*> (c)) area = area.withTrimmedBottom (8.0f);            // the ring is open at the bottom
            if (c->getName() == texts[i].where)
            {
                if (dynamic_cast<juce::ComboBox*> (c)) area = area.withTrimmedLeft (7.0f).withTrimmedRight (18.0f);
                if (dynamic_cast<DwNumber*> (c)) area = area.reduced (4.0f, 0.0f);
                if (! area.contains (texts[i].area)) say ("does not fit its control", texts[i].text, c->getName());
            }
            else if (area.intersects (texts[i].area)) say ("text on a control", texts[i].text, c->getName());
        }
    }
    CHECK (bad == 0, "%s: every text fits and none touches another or a control (%d problems)", what, bad);
}

static void testControls()
{
    DwProcessor proc;
    auto ed = open (proc);
    auto& panel = ed->getPanel();
    std::vector<juce::Component*> controls;
    for (auto* c : panel.getChildren())
        if (c->getComponentID().isNotEmpty() && ! c->getComponentID().startsWith ("word ") && ! c->getComponentID().startsWith ("text ")) controls.push_back (c);
    int overlaps = 0;
    for (size_t i = 0; i < controls.size(); ++i)
    {
        CHECK (panel.getLocalBounds().contains (controls[i]->getBounds()), "%s is inside the panel", controls[i]->getName().toRawUTF8());
        for (size_t k = i + 1; k < controls.size(); ++k)
            if (controls[i]->getBounds().intersects (controls[k]->getBounds())) { ++overlaps; std::printf ("   overlap: %s / %s\n", controls[i]->getName().toRawUTF8(), controls[k]->getName().toRawUTF8()); }
    }
    CHECK (overlaps == 0, "no controls overlap (%d of %d)", overlaps, (int) controls.size());

    // Every control on the panel moves its own parameter and no other.
    const auto params = allParams (proc);
    auto snapshot = [&] { std::vector<float> v; for (auto* p : params) v.push_back (p->getValue()); return v; };
    std::map<juce::String, int> moved;
    for (auto* c : controls)
    {
        const auto id = c->getComponentID().upToFirstOccurrenceOf (":", false, false);
        if (id == "zoom" || id == "keep" || id.startsWith ("live ") || id.startsWith ("strip ") || id.startsWith ("levels ")) continue;
        if (id == preset) { moved[id] = 1; continue; }                 // checked in testPresets and below
        setReal (proc, feedbackFrom, 1.0f); setReal (proc, data, id == seed ? 0.0f : 8.0f); setReal (proc, chance, 50.0f); setReal (proc, ccIds[0], 1.0f); setReal (proc, onIds[0], 1.0f);        // all live
        for (auto& v : voiceIds) setReal (proc, v.on, 1.0f);
        panel.tick();
        CHECK (c->isEnabled(), "%s is live", id.toRawUTF8());
        const auto before = snapshot();
        std::vector<float> after;
        if (auto* m = dynamic_cast<DwMenu*> (c)) { m->setSelectedItemIndex (m->getSelectedItemIndex() == 0 ? 1 : 0, juce::sendNotificationSync); after = snapshot(); }
        else if (auto* k = dynamic_cast<DwKnob*> (c)) { k->setValue (k->getValue() > k->getMinimum() ? k->getMinimum() : k->getMaximum(), juce::sendNotificationSync); after = snapshot(); }
        else if (auto* n = dynamic_cast<DwNumber*> (c))
        {
            const float was = realOf (proc, id), step3 = id == modRatio ? 0.15f : (was > 13.0f && id.containsIgnoreCase ("channel") ? 0.0f : 3.0f);
            n->mouseDown (mouse (*c, 9, 40, { 9, 40 })); n->mouseDrag (mouse (*c, 9, 40 - DwNumber::pixelsPerStep * 3, { 9, 40 })); after = snapshot(); n->mouseUp (mouse (*c, 9, 28, { 9, 40 }));
            CHECK (std::abs (realOf (proc, id) - was - step3) < 0.004f, "%s: a drag of three steps up (%f to %f)", id.toRawUTF8(), was, realOf (proc, id));
        }
        else if (auto* h = dynamic_cast<DwChoice*> (c))
        {
            const int to = h->chosenPlace() == 0 ? 1 : 0;
            const bool list = id == feedbackFrom;
            click (*c, list ? 9.0f : (float) c->getWidth() * ((float) to + 0.5f) / (float) h->places(), list ? (float) c->getHeight() * ((float) to + 0.5f) / (float) h->places() : 9.0f);
            after = snapshot(); CHECK (h->chosenPlace() == to, "%s chooses what is clicked", id.toRawUTF8());
        }
        else if (auto* l = dynamic_cast<DwLamp*> (c)) { const bool was = l->isLit(); click (*c, 9.0f, 9.0f); after = snapshot(); CHECK (l->isLit() != was, "%s changes over", c->getComponentID().toRawUTF8()); }
        else if (auto* b = dynamic_cast<DwRound*> (c))
        {
            const auto e = mouse (*c, 20, 17, { 20, 17 }); b->mouseDown (e); after = snapshot(); CHECK (b->isLit(), "%s lights while it is down", c->getComponentID().toRawUTF8()); b->mouseUp (e);
            CHECK (b->isLit() == (id == direction), "%s: let go", c->getComponentID().toRawUTF8());
        }
        else { CHECK (false, "unknown control %s", id.toRawUTF8()); continue; }
        int own = 0, others = 0;
        for (size_t i = 0; i < params.size(); ++i) if (! juce::approximatelyEqual (before[i], after[i])) (params[i]->paramID == id ? own : others)++;
        CHECK (own == 1 && others == 0, "%s moves its own parameter only (%d, %d others)", c->getComponentID().toRawUTF8(), own, others);
        moved[id] += own;
        if (auto* n = dynamic_cast<DwNumber*> (c)) { n->mouseDoubleClick (mouse (*c, 9, 9, { 9, 9 })); CHECK (std::abs (P (proc, id)->getValue() - P (proc, id)->getDefaultValue()) < 1.0e-5f, "%s: a double-click brings back its default", id.toRawUTF8()); }
    }
    CHECK (proc.getReader().read().rules.start == (0x01 ^ 0xFF), "the start pattern's eight lamps are its eight bits (%02x)", proc.getReader().read().rules.start);
    int missing = 0;
    for (auto* p : params) if (moved[p->paramID] == 0) { ++missing; std::printf ("   not on the panel: %s\n", p->paramID.toRawUTF8()); }
    CHECK (missing == 0, "all 68 controls are on the panel (%d missing)", missing);
    std::printf ("panel: %d parts, none overlapping, all %d controls on it\n", (int) controls.size(), kNumControls);
}

static void testPanel()
{
    using namespace DwStyle;
    const float w = titleWidth();
    CHECK (w > 60.0f && w <= titleRight - titleLeft, "title width %.1f fits the title area (%.0f)", w, titleRight - titleLeft);
    for (int z = 0; z < DwProcessor::kNumZooms; ++z)
    {
        DwProcessor proc;
        proc.setZoom (z);
        auto ed = open (proc);
        const float s = DwProcessor::kZooms[z];
        CHECK (ed != nullptr && ed->getWidth() == juce::roundToInt (panelW * s) && ed->getHeight() == juce::roundToInt (panelH * s), "zoom %.0f%%: window %d x %d", s * 100.0f, ed->getWidth(), ed->getHeight());
        const auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
        // in the drawn pixels: the title inside its area, nothing in the gaps between it and the ornament lines
        int spill = 0, inside = 0, first = 100000, final = 0;
        for (int y = (int) (10 * s); y < (int) (40 * s); ++y)
        {
            for (int x = (int) std::ceil (titleLeft * s); x < (int) (titleRight * s); ++x)
                if (img.getPixelAt (x, y).getBrightness() > 0.6f) { ++inside; first = juce::jmin (first, x); final = juce::jmax (final, x); }
            for (int x = (int) std::ceil ((ornamentLeftEnd + 1.5f) * s); x < (int) ((titleLeft - 0.5f) * s); ++x) spill += img.getPixelAt (x, y).getBrightness() > 0.3f ? 1 : 0;
            for (int x = (int) std::ceil ((titleRight + 0.5f) * s); x < (int) ((ornamentRightStart - 1.5f) * s); ++x) spill += img.getPixelAt (x, y).getBrightness() > 0.3f ? 1 : 0;
        }
        CHECK (inside > 60 && spill == 0, "zoom %.0f%%: title drawn inside its area (%d lit pixels inside, %d outside)", s * 100.0f, inside, spill);
        std::printf ("title at zoom %.0f%%: from %.1f to %.1f, between the ornaments at %.0f and %.0f\n", s * 100.0f, first / s, final / s, ornamentLeftEnd, ornamentRightStart);
    }
    {   // the texts: first load, playing, every preset, reverse, and the widest values
        DwProcessor first; testTexts (first, "first load");
        for (int i = 0; i < dw::presets::kNum; ++i) { Runner r; setReal (r.proc, preset, (float) i); r.playTo (13.2); testTexts (r.proc, dw::presets::kNames[i]); }
        for (int wide : { 25, 126 }) for (int buses = 0; buses < 3; ++buses)
        {
            Runner r;
            setReal (r.proc, preset, 1.0f);                            // first: it moves the others
            setReal (r.proc, step, 10.0f); setReal (r.proc, width, 88.0f); setReal (r.proc, restart, 6.0f); setReal (r.proc, seed, 888.0f); setReal (r.proc, resetBy, 15.0f); setReal (r.proc, feedbackFrom, 2.0f); setReal (r.proc, feedbackAmount, -100.0f);
            setReal (r.proc, direction, 1.0f); setReal (r.proc, flipBy, 8.0f); setReal (r.proc, chance, 12.0f); setReal (r.proc, data, 8.0f); setReal (r.proc, modRatio, 15.88f);
            for (int i = 0; i < 8; ++i) setReal (r.proc, sendIds[i], buses == 0 ? (i == 0 ? 2.0f : 1.0f) : (buses == 1 ? (i > 0 && i < 5 ? 1.0f : (i == 0 ? 0.0f : 2.0f)) : 0.0f));
            for (int i = 0; i < dw::kNumGateNotes; ++i) { setReal (r.proc, noteIds[i], (float) wide); setReal (r.proc, onIds[i], 1.0f); }
            setReal (r.proc, velocity, 127.0f); setReal (r.proc, channel, 16.0f); setReal (r.proc, ccChannel, 16.0f); setReal (r.proc, scale, 12.0f); setReal (r.proc, key, 6.0f); setReal (r.proc, gateCc, 1.0f);
            for (auto& v : voiceIds) { setReal (r.proc, v.velocity, 127.0f); setReal (r.proc, v.channel, 16.0f); setReal (r.proc, v.range, 3.0f); setReal (r.proc, v.playsOn, 0.0f); setReal (r.proc, v.lowest, 6.0f); }
            r.playTo (9.0); testTexts (r.proc, "widest values");
        }
    }
    testControls();

    DwProcessor proc;
    auto ed = open (proc);
    auto& panel = ed->getPanel();
    // Every menu entry fits its menu, for every key.
    int menus = 0, tooWide = 0;
    for (int k = 0; k < 12; ++k)
    {
        setReal (proc, key, (float) k);
        panel.tick();
        for (auto* c : panel.getChildren())
            if (auto* m = dynamic_cast<juce::ComboBox*> (c))
            {
                ++menus;
                for (int i = 0; i < m->getNumItems(); ++i)
                    if (widthOf (DwMenu::shortName (m->getItemText (i)), DwDraw::menuFont()) > DwMenu::textRoom ((float) m->getWidth()))
                    { if (k == 0) std::printf ("   too wide for its menu (%s): %s\n", m->getName().toRawUTF8(), m->getItemText (i).toRawUTF8()); ++tooWide; }
            }
    }
    setReal (proc, key, 0.0f);
    CHECK (tooWide == 0 && menus > 12 * 10, "every entry of the %d menus fits (%d do not)", menus / 12, tooWide);

    // Dimming: a control is live exactly when it does something.
    auto live = [&] (const juce::String& id) { panel.tick(); return findById (panel, id)->isEnabled(); };
    for (int f = 0; f < 3; ++f) { setReal (proc, feedbackFrom, (float) f); CHECK (live (feedbackAmount) == (f > 0) && live (feedbackTiming) == (f > 0), "feedback %d", f); }
    for (int c : { 0, 50, 100 }) for (int s = 0; s < 9; ++s)
    {
        setReal (proc, chance, (float) c); setReal (proc, data, (float) s);
        CHECK (live (data) == (c < 100) && live (modRatio) == (c < 100 && s == 8) && live (seed) == (c < 100 && (s == 0 || c > 0)), "Chance %d, Data %d", c, s);
    }
    CHECK (! live (velocity) && ! live (channel) && ! live (ccChannel), "nothing plays gate notes or sends CC");
    setReal (proc, onIds[9], 1.0f); CHECK (live (velocity) && live (channel), "a gate note"); setReal (proc, gateCc, 1.0f); CHECK (live (ccChannel), "gates as CC");
    for (int v = 0; v < 2; ++v) { setReal (proc, voiceIds[v].on, 0.0f); for (auto* id : { voiceIds[v].playsOn, voiceIds[v].lasts, voiceIds[v].lowest, voiceIds[v].range, voiceIds[v].velocity, voiceIds[v].channel }) CHECK (! live (id), "%s", id); CHECK (live (voiceIds[v].on) && live (scale) == (v == 0), "Scale while a melody plays"); }

    {   // the Preset menu: another entry loads it, the same entry again brings it back
        auto* m = dynamic_cast<DwPresetMenu*> (findById (panel, preset));
        m->chosen (6);
        CHECK (proc.getReader().read().rules.resetBy == 6 && m->getSelectedItemIndex() == 6, "choosing Seven Count loads it");
        setReal (proc, resetBy, 3.0f); m->chosen (6);
        CHECK (proc.getReader().read().rules.resetBy == 6, "choosing it again brings back what was changed");
    }
    {   // Reset and Write: a press shorter than a block still counts; Keep takes the register
        Runner r; setReal (r.proc, chance, 100.0f); setReal (r.proc, sendIds[0], 1.0f); setReal (r.proc, startPattern, 0.0f);
        auto e2 = open (r.proc); auto& p2 = e2->getPanel();
        r.playTo (2.1); CHECK (r.proc.registerNow() == 0, "an empty, locked register");
        click (*findById (p2, juce::String (DwParams::writeSwitch) + ":high"), 20, 17); r.playTo (3.1);
        const int bits = r.proc.registerNow(); CHECK (bits != 0 && (bits & (bits - 1)) == 0, "one quick press of High writes one bit (%02x)", bits);
        click (*findById (p2, "keep"), 9, 9); CHECK (r.proc.getReader().read().rules.start == bits, "Keep makes the register the start pattern (%02x)", r.proc.getReader().read().rules.start);
        r.playing = false; r.block(); CHECK (r.proc.registerNow() == bits, "the pattern stays on the panel after Stop, so Keep works then too");
        r.ppq = 0.0; r.playing = true; r.block(); CHECK (r.proc.registerNow() == bits, "and the next Play begins with it");
        Runner q; for (auto& v : voiceIds) setReal (q.proc, v.on, 0.0f); setReal (q.proc, onIds[6], 1.0f); auto e3 = open (q.proc); q.playTo (0.8); click (*findById (e3->getPanel(), reset), 20, 17);
        int ons = 0; while (q.ppq < 1.4) for (auto& o : q.block()) ons += o.m.isNoteOn() ? 1 : 0; CHECK (ons == 1, "one quick press of Reset: every division on the next clock (%d)", ons);
    }
    auto& zoom = panel.getZoomMenu();
    zoom.setSelectedId (4, juce::sendNotificationSync);
    CHECK (zoom.getNumItems() == 5 && proc.getZoom() == 3 && ed->getWidth() == juce::roundToInt (panelW * 1.5f), "choosing Zoom 150%% resizes the window (%d)", ed->getWidth());
}

// ------------------------------------------------------------------------------------------------ 7. the panel shows what happens

static void testLive()
{
    for (int kind = 0; kind < 4; ++kind)
    {
        Runner r;
        setReal (r.proc, preset, kind == 0 ? 0.0f : (kind == 1 ? 5.0f : (kind == 2 ? 7.0f : 10.0f)));          // Init, Palindrome, Burst, Kayak Link
        if (kind == 0) for (auto* id : onIds) setReal (r.proc, id, 1.0f);
        for (int i = 0; i < dw::kNumGateNotes; ++i) setReal (r.proc, noteIds[i], (float) (20 + i));
        auto ed = open (r.proc);
        auto& panel = ed->getPanel();
        panel.tick();
        CHECK (panel.getRegister().shownBits() == r.proc.getReader().read().rules.start && panel.getStrip (0).shownCount() == 0, "before Play it shows the start pattern");
        std::vector<std::vector<int>> heard (dw::kNumSignals); int wrong = 0, reversed = 0, lit = 0; std::map<int, int> held;
        r.playing = true;
        while (r.ppq < 48.0)
        {
            for (const auto& o : r.block())
            {
                if (o.m.isNoteOn()) held[o.m.getChannel()] = o.m.getNoteNumber(); else if (o.m.isNoteOff() && held[o.m.getChannel()] == o.m.getNoteNumber()) held[o.m.getChannel()] = -1;
            }
            panel.tick();
            const auto& d = r.proc.getDisplay(); const unsigned n = d.count.load();
            for (int s = 0; s < dw::kNumSignals; ++s)
            {
                std::uint32_t want = 0; const int h = (int) juce::jmin (n, 24u); for (int i = 0; i < h; ++i) want |= ((d.history[(n - 1 - (unsigned) i) % 32].load() >> s) & 1u) << i;
                wrong += panel.getStrip (s).shownPulses() != want || panel.getLamp (s).isLit() != ((want & 1u) != 0) ? 1 : 0;
                lit += panel.getLamp (s).isLit() ? 1 : 0;
            }
            dw::Machine m; m.bits = (std::uint8_t) panel.getRegister().shownBits();
            wrong += std::abs (panel.getLevels (0).newest() - (float) m.threeBit() / 7.0f) > 1.0e-4f || std::abs (panel.getLevels (1).newest() - (float) m.eightBit() / 255.0f) > 1.0e-4f ? 1 : 0;
            for (int v = 0; v < 2; ++v) { const int ch = v == 0 ? 3 : 2, now = held.count (ch) ? held[ch] : -1; wrong += panel.noteText (v) != (now < 0 ? juce::String ("-") : noteName (now)) ? 1 : 0; }
            reversed += panel.getRegister().shownReverse() ? 1 : 0;
        }
        CHECK (wrong == 0 && lit > 100, "%s: strips, lamps, register, levels and notes show exactly what happens (%d wrong)", dw::presets::kNames[kind == 0 ? 0 : (kind == 1 ? 5 : (kind == 2 ? 7 : 10))], wrong);
        CHECK ((reversed > 100) == (kind == 1), "Palindrome turns round (%d)", reversed);
        CHECK (panel.getFeedbackLine().isOn() == (kind == 2), "the feedback line is full only with feedback");
        CHECK (panel.busText (1) == (kind == 0 ? "/2 + /3" : "EVERY CLOCK") && panel.busText (2) == (kind == 0 ? "/5 + /7" : (kind == 2 ? "/4" : "/3")), "the buses say what they carry (%s, %s)", panel.busText (1).toRawUTF8(), panel.busText (2).toRawUTF8());
        r.playing = false; r.block(); panel.tick();
        int still = 0; for (int s = 0; s < dw::kNumSignals; ++s) still += panel.getLamp (s).isLit() ? 1 : 0;
        CHECK (still == 0 && panel.noteText (0) == "-" && panel.noteText (1) == "-", "stopped: no lamp, no note");
        CHECK (panel.tick() == 0, "nothing is redrawn while nothing changes");
    }
}

// ------------------------------------------------------------------------------------------------ 8. drawing cost

static void testDrawingCost()
{
    Runner r;
    r.playTo (6.2);
    for (int z : { 1, 4 })
    {
        r.proc.setZoom (z);
        auto ed = open (r.proc);
        const float s = DwProcessor::kZooms[z];
        juce::Image img (juce::Image::ARGB, ed->getWidth(), ed->getHeight(), true);
        juce::RectangleList<int> live;
        for (const auto& a : ed->getPanel().liveAreas()) live.add (a.toFloat().transformedBy (juce::AffineTransform::scale (s)).getSmallestIntegerContainer());
        auto timeIt = [&] (bool liveOnly, int n)
        {
            const auto t0 = std::chrono::steady_clock::now();
            for (int i = 0; i < n; ++i) { juce::Graphics g (img); if (liveOnly) g.reduceClipRegion (live); ed->paintEntireComponent (g, true); }
            return std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count() / n;
        };
        auto& backdrop = ed->getPanel().getBackdrop();
        CHECK (backdrop.getCachedComponentImage() != nullptr, "the fixed artwork is stored as a picture");
        backdrop.setBufferedToImage (false); timeIt (false, 3); const double whole = timeIt (false, 20);
        backdrop.setBufferedToImage (true); timeIt (true, 3); const double part = timeIt (true, 40);
        std::printf ("drawing at zoom %.0f%%: a full live update %.2f ms, the whole panel %.2f ms\n", s * 100.0f, part, whole);
        CHECK (part < whole && part < 14.0, "zoom %.0f%%: the live update is lighter (%.2f against %.2f ms)", s * 100.0f, part, whole);
    }
    // while playing: how many parts are redrawn each time
    auto ed = open (r.proc); int ticks = 0, drawn = 0; r.playing = true; const double until = r.ppq + 16.0;
    while (r.ppq < until) { r.block(); r.block(); r.block(); drawn += ed->getPanel().tick(); ++ticks; }
    std::printf ("drawing: %.1f of %d live parts redrawn at each look, on average\n", (double) drawn / ticks, (int) ed->getPanel().liveAreas().size());
}

static void snapshots (const juce::File& dir)
{
    dir.createDirectory();
    auto save = [&] (DwProcessor& proc, const juce::String& name, float scaleBy)
    {
        auto ed = open (proc);
        const auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, scaleBy);
        const auto file = dir.getChildFile (name + ".png"); file.deleteFile();
        juce::FileOutputStream out (file); juce::PNGImageFormat().writeImageToStream (img, out);
    };
    { DwProcessor p; save (p, "1-first-load", 2.0f); }
    { Runner r; r.playTo (13.06); save (r.proc, "2-playing", 2.0f); }
    for (int i : { 2, 5, 7, 8, 10 }) { Runner r; setReal (r.proc, preset, (float) i); r.playTo (i == 5 ? 18.4 : 13.4); save (r.proc, "3-" + juce::String (dw::presets::kNames[i]).replaceCharacter (' ', '-'), 2.0f); }
    for (int z : { 0, 4 }) { Runner r; r.proc.setZoom (z); r.playTo (5.0); save (r.proc, "4-zoom-" + juce::String (juce::roundToInt (DwProcessor::kZooms[z] * 100.0f)), 1.0f); }
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::File golden (DW_GOLDEN_DIR);
    if (argc > 1 && juce::String (argv[1]) == "--write-golden") { testControlList (golden, true); return 0; }
    if (argc > 2 && juce::String (argv[1]) == "--snapshot") { snapshots (juce::File::getCurrentWorkingDirectory().getChildFile (argv[2])); return 0; }
    testControlList (golden, false);
    testOldProjects (golden);
    testFlags();
    testMidiPath();
    testPresets();
    testAutomation();
    testPanel();
    testLive();
    testDrawingCost();
    std::printf ("plugin checks: %d checks, %d failed\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
