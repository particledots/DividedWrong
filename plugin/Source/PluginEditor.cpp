#include "PluginEditor.h"

using namespace DwStyle;
using namespace DwDraw;

// ------------------------------------------------------------------------------------------------ the layout (units)

namespace
{
    constexpr auto kLeft = juce::Justification::centredLeft, kMid = juce::Justification::centred, kRight = juce::Justification::centredRight;

    struct Frame { float x, y, w, h; const char* title; };
    constexpr Frame kFrames[] = { { 14.5f, 52.5f, 200, 278, "CLOCK" }, { 228.5f, 52.5f, 797, 278, "DIVISIONS AND BUSES" }, { 14.5f, 348.5f, 1011, 158, "REGISTER" },
                                  { 14.5f, 524.5f, 200, 156, "FEEDBACK" }, { 228.5f, 524.5f, 391, 156, "8-BIT" }, { 634.5f, 524.5f, 391, 156, "3-BIT" },
                                  { 14.5f, 694.5f, 1011, 40, "SCALE AND CHANNELS" } };
    constexpr int kMenuH = 20, kRowH = 18, kStripX = 485;
    // The rows: the clock, /2 to /8, then Bus 1, Bus 2, 1-Bit.
    constexpr int rowY (int signal) { return signal < 8 ? 92 + 21 * signal : 268 + 22 * (signal - 8); }
    const char* const kRowNames[dw::kNumSignals] = { "CLOCK", "/2", "/3", "/4", "/5", "/6", "/7", "/8", "BUS 1", "BUS 2", "1-BIT" };
    constexpr int kVoiceX[dw::kNumVoices] = { 634, 228 };                 // 3-Bit on the right, 8-Bit in the middle

    juce::String whole (float v) { return juce::String (juce::roundToInt (v)); }
}

// ------------------------------------------------------------------------------------------------ building the panel

juce::RangedAudioParameter& DwPanel::param (const juce::String& id)
{
    auto* p = proc.getValueTreeState().getParameter (id);
    jassert (p != nullptr);
    return *p;
}

template <typename T> T& DwPanel::own (T* c, const juce::String& id, juce::Rectangle<int> r)
{
    parts.emplace_back (c);
    c->setBounds (r);
    c->setComponentID (id);
    c->setName (id);
    addAndMakeVisible (*c);
    if (auto* l = dynamic_cast<Live*> (c)) live.push_back (l);
    return *c;
}

DwKnob& DwPanel::knob (const juce::String& id, int cx, int cy)
{
    return own (new DwKnob (proc.getValueTreeState(), id), id, juce::Rectangle<int> (66, 66).withCentre ({ cx, cy }));
}
DwMenu& DwPanel::menu (const juce::String& id, const juce::StringArray& items, int x, int cy, int w)
{
    return own (new DwMenu (param (id), items), id, { x, cy - kMenuH / 2, w, kMenuH });
}
DwNumber& DwPanel::number (const juce::String& id, int x, int cy, int w, std::function<juce::String (float)> say, float perStep)
{
    return own (new DwNumber (param (id), perStep, say ? std::move (say) : std::function<juce::String (float)> (whole)), id, { x, cy - kRowH / 2, w, kRowH });
}
DwRound& DwPanel::round (const juce::String& id, const juce::String& w, int cx, int cy, float level, bool held, const juce::String& part)
{
    return own (new DwRound (param (id), w, level, held), id + part, { cx - 20, cy - 17, 46 + (int) std::ceil (widthOf (w, labelFont())), 34 });
}
DwWord& DwPanel::word (const juce::String& s, float x, float baseline, const juce::Font& f, juce::Colour c, juce::Justification j)
{
    const int w = (int) std::ceil (widthOf (s, f)) + 4, ix = juce::roundToInt (x), b = juce::roundToInt (baseline);
    return own (new DwWord (s, f, c, j), "word " + s, { j == kLeft ? ix : (j == kRight ? ix - w : ix - w / 2), b - 12, w, 16 });
}
DwText& DwPanel::text (std::function<juce::String()> source, int x, int baseline, int w, const juce::Font& f, juce::Colour c, juce::Justification j, const juce::String& name)
{
    return own (new DwText (std::move (source), f, c, j), "text " + name, { j == kLeft ? x : (j == kRight ? x - w : x - w / 2), baseline - 12, w, 16 });
}

void DwPanel::buildVoice (int v, int x)
{
    using namespace DwParams;
    const auto& ids = voiceIds[v];
    const auto& d = proc.getDisplay();
    auto& group = voiceParts[v];
    const juce::String n = v == dw::voice3Bit ? "3" : "8";
    levels[v] = &own (new DwLevels (proc, v), "levels " + n, { x + 16, 541, 151, 63 });
    levelTexts[v] = &text ([this, v]() -> juce::String { const float l = levels[v]->newest(); return l < 0.0f ? juce::String() : juce::String (juce::roundToInt (l * 100.0f)) + "%"; },
                           x + 18, 620, 60, valueFont(), muted(), kLeft, "level " + n);
    noteTexts[v] = &text ([&d, v]() -> juce::String { const int m = d.note[v].load(); return m < 0 ? juce::String ("-") : noteName (m); }, x + 164, 620, 60, valueFont(), lampText(), kRight, "note " + n);
    own (new DwLamp (param (ids.on), -1, "PLAYS NOTES"), ids.on, { x + 12, 632, 118, kRowH });
    own (new DwLamp (param (ccIds[v]), -1, v == dw::voice3Bit ? "SENDS CC 20" : "SENDS CC 21"), ccIds[v], { x + 12, 653, 118, kRowH });
    const juce::String titles[4] = { "PLAYS ON", "LASTS", "LOWEST", "RANGE" };
    const char* const which[4] = { ids.playsOn, ids.lasts, ids.lowest, ids.range };
    const juce::StringArray items[4] = { playsOnNames, lastsNames, lowestNames (0), rangeNames };
    for (int i = 0; i < 4; ++i)
    {
        const int y = 551 + 25 * i;
        group.push_back (&word (titles[i], (float) x + 186.0f, (float) y + 4.0f, titleRowFont(), goldText()));
        auto& m = menu (which[i], items[i], x + 262, y, 116);
        group.push_back (&m);
        if (i == 2) lowestMenus[v] = &m;
    }
    group.push_back (&word ("VEL", (float) x + 186.0f, 655.0f, titleRowFont(), goldText()));
    group.push_back (&number (ids.velocity, x + 222, 651, 50));
    group.push_back (&word ("CHAN", (float) x + 288.0f, 655.0f, titleRowFont(), goldText()));
    group.push_back (&number (ids.channel, x + 334, 651, 44));
}

DwPanel::DwPanel (DwProcessor& p) : proc (p)
{
    setLookAndFeel (&lnf);
    using namespace DwParams;
    const auto& d = proc.getDisplay();

    // The fixed artwork, drawn once into a stored picture
    backdrop.setBounds (0, 0, panelW, panelH);
    backdrop.setInterceptsMouseClicks (false, false);
    backdrop.setBufferedToImage (true);
    addAndMakeVisible (backdrop);

    // ---- header
    for (int i = 0; i < DwProcessor::kNumZooms; ++i)
        zoomMenu.addItem ("Zoom " + juce::String (juce::roundToInt (DwProcessor::kZooms[i] * 100.0f)) + "%", i + 1);
    zoomMenu.setSelectedId (proc.getZoom() + 1, juce::dontSendNotification);
    zoomMenu.setBounds (916, 14, 110, 22);
    zoomMenu.setName ("zoom");
    zoomMenu.setComponentID ("zoom");
    zoomMenu.onChange = [this]
    {
        const int z = zoomMenu.getSelectedId() - 1;
        if (z >= 0 && onZoomChosen) onZoomChosen (z);
    };
    addAndMakeVisible (zoomMenu);
    own (new DwPresetMenu (param (preset), presetNames), preset, { 732, 14, 176, 22 }).onSameAgain = [this] { proc.loadPreset(); };

    // ---- clock
    menu (step, stepNames, 98, 84, 106);
    menu (restart, restartNames, 98, 112, 106);
    menu (resetBy, resetByNames, 98, 140, 106);
    knob (width, 72, 198);
    auto real = [this] (const char* id) { auto* q = &param (id); return [q] { return juce::roundToInt (q->convertFrom0to1 (q->getValue())); }; };
    text ([w = real (width)] { return juce::String (w()) + "% of a step"; }, 72, 260, 110, valueFont(), muted(), kMid, "width");
    seedParts.push_back (&word ("SEED", 140.0f, 188.0f, titleRowFont(), goldText()));
    seedParts.push_back (&number (seed, 140, 208, 56));
    round (reset, "RESET", 46, 300, 1.0f, true).onPress = [this] { proc.pressReset(); };

    // ---- the rows
    for (int s = 0; s < dw::kNumSignals; ++s)
    {
        const int y = rowY (s);
        lamps.push_back (&own (new DwIndicator ([&d, s]
        {
            const unsigned n = d.count.load();
            return d.running.load() && n > 0 && ((d.history[(n - 1) % DwDisplay::kHistory].load() >> s) & 1u) != 0;
        }), "live " + juce::String (kRowNames[s]), juce::Rectangle<int> (16, 16).withCentre ({ 302, y })));
        strips.push_back (&own (new DwStrip (proc, s), "strip " + juce::String (kRowNames[s]), { kStripX, y - 8, 423, 16 }));
        if (s < 8) own (new DwChoice (param (sendIds[s]), { "1", "OFF", "2" }, { 1, 0, 2 }, DwChoice::Pill), sendIds[s], { 316, y - 9, 150, 18 });
        if (s == 0) continue;
        own (new DwLamp (param (onIds[s - 1]), -1, {}), onIds[s - 1], juce::Rectangle<int> (18, 18).withCentre ({ 922, y }));
        gateNotes.push_back (&number (noteIds[s - 1], 938, y, 70, [] (float v) { return noteName (juce::roundToInt (v)); }));
    }
    for (int bus = 1; bus <= 2; ++bus)
        busTexts.push_back (&text ([this, bus]() -> juce::String
        {
            const auto s = proc.getReader().read();
            if (s.rules.sentTo[0] == bus) return "EVERY CLOCK";
            juce::StringArray a;
            for (int i = 1; i < 8; ++i) if (s.rules.sentTo[i] == bus) a.add ("/" + juce::String (i + 1));
            return a.isEmpty() ? juce::String ("NOTHING") : (a.size() > 4 ? juce::String (a.size()) + " DIVISIONS" : a.joinIntoString (" + "));
        }, 391, rowY (7 + bus) + 4, 150, menuFont(), muted(), kMid, "bus " + juce::String (bus)));

    // ---- register
    dataParts.push_back (&word ("DATA", 30.0f, 389.0f, titleRowFont(), goldText()));
    dataParts.push_back (&menu (data, dataNames, 28, 410, 104));
    ratioParts.push_back (&word ("RATIO", 30.0f, 446.0f, titleRowFont(), goldText()));
    ratioParts.push_back (&number (modRatio, 78, 442, 54, [] (float v) { return juce::String (v, 2); }, 0.05f));
    knob (chance, 190, 410);
    text ([c = real (chance)] { return chanceText (c()); }, 190, 472, 90, valueFont(), muted(), kMid, "chance");
    registerView = &own (new DwRegister (proc), "live register", { 270, 352, 480, 92 });
    own (new DwAction ("KEEP"), "keep", { 274, 479, 52, kRowH }).onPress = [this] { proc.keepPattern(); };
    for (int i = 0; i < 8; ++i)
        own (new DwLamp (param (startPattern), i, {}), startPattern + juce::String (":") + juce::String (i),
             juce::Rectangle<int> (18, 18).withCentre ({ 345 + 52 * i, 488 }));
    own (new DwChoice (param (length), lengthNames, { 0, 1, 2, 3, 4, 5, 6, 7 }, DwChoice::Pill), length, { 766, 390, 246, 20 });
    round (direction, "REVERSE", 780, 435, 1.0f, false);
    menu (flipBy, flipByNames, 936, 435, 76);
    round (writeSwitch, "HIGH", 833, 476, 1.0f, true, ":high").onPress = [this] { proc.pressWrite (dw::writeHigh); };
    round (writeSwitch, "LOW", 926, 476, 2.0f, true, ":low").onPress = [this] { proc.pressWrite (dw::writeLow); };

    // ---- feedback
    own (new DwChoice (param (feedbackFrom), { "OFF", "3-BIT", "8-BIT" }, { 0, 1, 2 }, DwChoice::List), feedbackFrom, { 23, 545, 80, 66 });
    feedbackParts.push_back (&knob (feedbackAmount, 160, 572));
    feedbackParts.push_back (&word ("AMOUNT", 160.0f, 619.0f, sectionFont(), DwStyle::text(), kMid));
    feedbackParts.push_back (&text ([a = real (feedbackAmount)] { const int v = a(); return (v > 0 ? "+" : "") + juce::String (v) + "%"; }, 160, 634, 60, valueFont(), muted(), kMid, "amount"));
    feedbackParts.push_back (&own (new DwChoice (param (feedbackTiming), { "FREE", "IN TIME" }, { 0, 1 }, DwChoice::Pill), feedbackTiming, { 28, 650, 174, 20 }));
    feedbackLine = &own (new DwFeedbackLine (proc), "live feedback", { 3, 189, 11, 414 });

    // ---- the melodies
    buildVoice (dw::voice8Bit, kVoiceX[dw::voice8Bit]);
    buildVoice (dw::voice3Bit, kVoiceX[dw::voice3Bit]);

    // ---- scale and channels
    scaleParts.push_back (&word ("SCALE", 32.0f, 720.0f, titleRowFont(), goldText()));
    scaleParts.push_back (&menu (scale, scaleNames(), 80, 716, 178));
    scaleParts.push_back (&word ("KEY", 274.0f, 720.0f, titleRowFont(), goldText()));
    scaleParts.push_back (&menu (key, keyNames, 306, 716, 62));
    gateParts.push_back (&word ("GATE NOTES:", 392.0f, 720.0f, menuFont(), muted()));
    gateParts.push_back (&word ("VEL", 482.0f, 720.0f, titleRowFont(), goldText()));
    gateParts.push_back (&number (velocity, 514, 716, 48));
    gateParts.push_back (&word ("CHAN", 578.0f, 720.0f, titleRowFont(), goldText()));
    gateParts.push_back (&number (channel, 622, 716, 44));
    own (new DwLamp (param (gateCc), -1, "GATES + CLOCK AS CC"), gateCc, { 690, 707, 172, kRowH });
    ccParts.push_back (&word ("CC CHANNEL", 876.0f, 720.0f, titleRowFont(), goldText()));
    ccParts.push_back (&number (ccChannel, 970, 716, 44));

    updateDims();
    startTimerHz (30);
}

DwPanel::~DwPanel()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

// A control that does nothing at the moment is dimmed.
void DwPanel::updateDims()
{
    const auto s = proc.getReader().read();
    auto set = [] (Group& group, bool on) { for (auto* c : group) c->setEnabled (on); };      // a disabled control draws itself dimmed
    set (feedbackParts, s.feedbackFrom != dw::feedbackOff);
    set (dataParts, s.rules.chance < 100);
    set (ratioParts, s.rules.chance < 100 && s.rules.data == dw::dataMod);
    set (seedParts, s.rules.chance < 100 && (s.rules.data == dw::dataNoise || s.rules.chance > 0));
    bool gates = false;
    for (int i = 0; i < dw::kNumGateNotes; ++i)
    {
        gates = gates || s.noteOn[i];
        gateNotes[(size_t) i]->setQuiet (! s.noteOn[i]);
    }
    set (gateParts, gates);
    for (int v = 0; v < dw::kNumVoices; ++v) set (voiceParts[v], s.voice[v].on);
    set (scaleParts, s.voice[0].on || s.voice[1].on);
    set (ccParts, s.ccOn[0] || s.ccOn[1] || s.gateCc);
    for (int i = 0; i < 8; ++i) strips[(size_t) i]->setQuiet (s.rules.sentTo[i] == dw::busOff);
    if (s.key != shownKey)
    {
        shownKey = s.key;
        for (auto* m : lowestMenus) m->rename (DwParams::lowestNames (s.key));
    }
}

int DwPanel::tick()
{
    updateDims();
    int n = 0;
    for (auto* l : live) n += l->look() ? 1 : 0;
    return n;
}

juce::Array<juce::Rectangle<int>> DwPanel::liveAreas() const
{
    juce::Array<juce::Rectangle<int>> a;
    for (auto* l : live) a.add (dynamic_cast<juce::Component*> (l)->getBounds());
    return a;
}

// ------------------------------------------------------------------------------------------------ fixed artwork

void DwPanel::paintBackdrop (juce::Graphics& g)
{
    const auto& c = backdrop;
    auto gold1 = [&] (const juce::String& s, float x, float y, juce::Justification j = kLeft) { put (c, g, s, titleRowFont(), x, y, goldText(), j); };

    g.setColour (panel());
    g.fillRoundedRectangle (backdrop.getLocalBounds().toFloat(), 12.0f);

    // ---- header
    put (c, g, juce::String (JucePlugin_Name).toUpperCase(), titleFont(), 520.0f, titleBaseline, goldText(), kMid);
    static const juce::Font maker = font (11.0f, false, 2.5f);
    put (c, g, "PARTICLEDOTS", maker, 22.0f, 29.0f, muted());
    g.setColour (gold());
    g.fillRect (134.0f, 24.6f, ornamentLeftEnd - 134.0f, 0.8f);
    g.fillRect (ornamentRightStart, 24.6f, 722.0f - ornamentRightStart, 0.8f);
    g.fillEllipse (132.2f, 23.2f, 3.6f, 3.6f);
    g.fillEllipse (720.2f, 23.2f, 3.6f, 3.6f);

    // ---- section frames, each with its title set into the top line
    for (const auto& f : kFrames)
    {
        g.setColour (gold());
        g.drawRoundedRectangle (f.x, f.y, f.w, f.h, 10.0f, 0.9f);
        g.setColour (panel());
        g.fillRect (f.x + 12.0f, f.y - 5.0f, widthOf (f.title, sectionFont()) + 12.0f, 10.0f);
        put (c, g, f.title, sectionFont(), f.x + 18.0f, f.y + 4.0f, goldText());
    }

    // ---- flow lines: the clock into the rows; Bus 1 clocks the register; bit 1 is 1-Bit; the data through Chance to the XOR;
    // the bits into 8-Bit and 3-Bit; 8-Bit's and 3-Bit's values to the feedback.
    line (g, { { 214.5f, 92.0f }, { 228.5f, 92.0f } });
    line (g, { { 1025.5f, 268.0f }, { 1033.0f, 268.0f }, { 1033.0f, 339.0f }, { 750.0f, 339.0f }, { 750.0f, 410.0f }, { 735.0f, 410.0f } });
    line (g, { { 345.0f, 352.0f }, { 345.0f, 330.5f } });
    line (g, { { 132.0f, 410.0f }, { 159.0f, 410.0f } });
    line (g, { { 221.0f, 410.0f }, { 275.0f, 410.0f } });
    line (g, { { 345.0f, 445.0f }, { 345.0f, 457.0f }, { 709.0f, 457.0f }, { 709.0f, 453.0f } });
    line (g, { { 423.0f, 457.0f }, { 423.0f, 524.5f } });
    line (g, { { 605.0f, 445.0f }, { 605.0f, 450.0f }, { 742.0f, 450.0f }, { 742.0f, 524.5f } });
    line (g, { { 228.5f, 600.0f }, { 214.5f, 600.0f } }, true);
    for (auto q : std::initializer_list<juce::Point<float>> { { 214.5f, 92.0f }, { 228.5f, 92.0f }, { 1025.5f, 268.0f }, { 750.0f, 348.5f }, { 345.0f, 348.5f }, { 345.0f, 330.5f }, { 742.0f, 506.5f },
                                                              { 742.0f, 524.5f }, { 423.0f, 506.5f }, { 423.0f, 524.5f }, { 14.5f, 192.0f }, { 14.5f, 600.0f }, { 214.5f, 600.0f }, { 228.5f, 600.0f } })
        node (g, q.x, q.y);

    // ---- clock
    gold1 ("STEP", 28, 88);
    gold1 ("RESTART", 28, 116);
    gold1 ("RESET BY", 28, 144);
    put (c, g, "WIDTH", sectionFont(), 72.0f, 245.0f, DwStyle::text(), kMid);

    // ---- the rows
    gold1 ("SENT TO BUS", 391, 76, kMid);
    gold1 ("THE LAST 24 CLOCKS", 696, 76, kMid);
    gold1 ("PLAYS NOTE", 1008, 76, kRight);
    for (int s = 0; s < dw::kNumSignals; ++s)
        put (c, g, kRowNames[s], labelFont(), 246.0f, (float) rowY (s) + 4.0f, s < 8 ? DwStyle::text() : goldText());
    g.setColour (gold().withAlpha (0.6f));
    g.fillRect (246.0f, 253.5f, 762.0f, 0.6f);
    put (c, g, "BIT 1 ON BUS 1", menuFont(), 391.0f, (float) rowY (dw::sig1Bit) + 4.0f, muted(), kMid);

    // ---- register
    put (c, g, "CHANCE", sectionFont(), 190.0f, 457.0f, DwStyle::text(), kMid);
    gold1 ("START", 220, 492);
    gold1 ("LENGTH", 766, 382);
    gold1 ("FLIP BY", 878, 439);
    gold1 ("WRITE", 766, 480);
}

// ================================================================================================ editor

DwEditor::DwEditor (DwProcessor& p) : juce::AudioProcessorEditor (p), proc (p), panel (p)
{
    addAndMakeVisible (panel);
    panel.setBounds (0, 0, panelW, panelH);
    panel.onZoomChosen = [this] (int z) { applyZoom (z); };
    setResizable (false, false);
    applyZoom (proc.getZoom());
}

void DwEditor::applyZoom (int z)
{
    proc.setZoom (z);
    const float s = DwProcessor::kZooms[proc.getZoom()];
    setSize (juce::roundToInt ((float) panelW * s), juce::roundToInt ((float) panelH * s));
}

void DwEditor::paint (juce::Graphics& g) { g.fillAll (window()); }

void DwEditor::resized()
{
    panel.setTransform (juce::AffineTransform::scale ((float) getWidth() / (float) panelW));
}
