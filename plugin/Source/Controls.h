// The panel's own controls: knobs, menus, switches, numbers, buttons, and the live pictures; and the look of menus and pop-ups.
// Drawn as in the picture approved on 2026-12-30, in the look of Anamnesis 0.3.1 (whose controls these are built on).

#pragma once

#include "PluginProcessor.h"
#include "Style.h"

#include <functional>
#include <vector>

namespace DwDraw
{
    // Every text on the panel is drawn through here, so the check program can list them and prove that each fits and none
    // touches another. x, y are inside `c`; the list holds panel units.
    struct Drawn { juce::String text; juce::Rectangle<float> area; juce::String where; };
    extern std::vector<Drawn>* recorder;                    // null except in the check program
    void put (const juce::Component& c, juce::Graphics&, const juce::String&, const juce::Font&, float x, float y, juce::Colour,
              juce::Justification = juce::Justification::centredLeft);

    // A disabled control is drawn in dimmed colours (not through a transparency layer, which costs far more to draw).
    inline juce::Colour shade (const juce::Component& c, juce::Colour colour) { return c.isEnabled() ? colour : colour.withMultipliedAlpha (DwStyle::dimAlpha); }
    void lampFor (const juce::Component& c, juce::Graphics&, float cx, float cy, bool lit, float r = 3.2f);
    void node (juce::Graphics&, float x, float y);          // where a flow line meets a frame
    void line (juce::Graphics&, std::initializer_list<juce::Point<float>>, bool dotted = false);

    const juce::Font& sectionFont();    // section titles
    const juce::Font& titleRowFont();   // gold labels
    const juce::Font& labelFont();      // white labels
    const juce::Font& menuFont();       // menus, pills, numbers
    const juce::Font& valueFont();      // values
}

class DwLookAndFeel : public juce::LookAndFeel_V4
{
public:
    DwLookAndFeel();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&) override;
    void drawComboBox (juce::Graphics&, int w, int h, bool down, int bx, int by, int bw, int bh, juce::ComboBox&) override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override { return DwDraw::menuFont(); }
    juce::Font getPopupMenuFont() override { return DwStyle::font (13.0f); }
    juce::Font getSliderPopupFont (juce::Slider&) override { return DwStyle::font (13.0f); }
    juce::Font getLabelFont (juce::Label&) override { return DwDraw::menuFont(); }
    void drawLabel (juce::Graphics&, juce::Label&) override;
};

// Anything that looks at the plugin 30 times a second and redraws itself only when what it shows has changed.
struct Live
{
    virtual ~Live() = default;
    virtual bool look() = 0;            // true: something changed (and it has asked to be redrawn)
};

// A knob bound to one parameter: a cream cap on a black skirt inside its gold range arc (62 x 62 units).
class DwKnob : public juce::Slider
{
public:
    DwKnob (juce::AudioProcessorValueTreeState&, const juce::String& paramId);
private:
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
};

// A menu bound to one parameter: item i is the parameter's lowest value + i.
class DwMenu : public juce::ComboBox
{
public:
    DwMenu (juce::RangedAudioParameter&, const juce::StringArray& items);
    void rename (const juce::StringArray& items);           // the same entries under other names
    static constexpr float textRoom (float width) { return width - 32.0f; }
    // What the closed menu shows: capitals, long scale names in short; the open menu has them in full.
    static juce::String shortName (const juce::String&);
private:
    juce::RangedAudioParameter& param;
    const float lowest;
    juce::ParameterAttachment attachment;
};

// The Preset menu: choosing the entry already shown loads it again (to undo changes).
class DwPresetMenu : public DwMenu
{
public:
    DwPresetMenu (juce::RangedAudioParameter& p, const juce::StringArray& items) : DwMenu (p, items) {}
    std::function<void()> onSameAgain;
    void showPopup() override;
    void chosen (int itemIndex);                            // what picking an entry does
};

// A row of choices, a gold pill (order: which parameter value each place stands for) or a list of lamps.
class DwChoice : public juce::Component
{
public:
    enum Kind { Pill, List };
    DwChoice (juce::RangedAudioParameter&, juce::StringArray labels, std::vector<int> order, Kind);
    void paint (juce::Graphics&) override;
    void enablementChanged() override { repaint(); }
    void mouseDown (const juce::MouseEvent&) override;
    int places() const { return labels.size(); }
    int chosenPlace() const { return place; }
private:
    const juce::StringArray labels;
    const std::vector<int> order;
    const Kind kind;
    int place = -1;
    juce::ParameterAttachment attachment;
};

// An on / off lamp with or without its word, bound to a switch, or to one bit of a number (bit >= 0: the start pattern).
class DwLamp : public juce::Component
{
public:
    DwLamp (juce::RangedAudioParameter&, int bit, juce::String word);
    void paint (juce::Graphics&) override;
    void enablementChanged() override { repaint(); }
    void mouseDown (const juce::MouseEvent&) override;
    bool isLit() const { return lit; }
private:
    juce::RangedAudioParameter& param;
    const int bit;
    const juce::String word;
    bool lit = false;
    juce::ParameterAttachment attachment;
};

// A number to drag up or down (double-click: its default), in a small pill. `say` turns it into words (a note's name).
class DwNumber : public juce::Component
{
public:
    DwNumber (juce::RangedAudioParameter&, float perStep, std::function<juce::String (float)> say);
    void paint (juce::Graphics&) override;
    void enablementChanged() override { repaint(); }
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void setQuiet (bool q) { if (q != quiet) { quiet = q; repaint(); } }      // quieter while its lamp is off
    static constexpr float pixelsPerStep = 4.0f;
private:
    juce::RangedAudioParameter& param;
    const float perStep;
    std::function<juce::String (float)> say;
    float value = 0.0f, dragFrom = 0.0f;
    bool dragging = false, quiet = false;
    juce::ParameterAttachment attachment;
};

// A round button with its word. Held: the parameter has `level` while it is down (Reset, Write). Otherwise it switches (Reverse).
class DwRound : public juce::Component
{
public:
    DwRound (juce::RangedAudioParameter&, juce::String word, float level, bool held);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    std::function<void()> onPress;
    bool isLit() const { return lit; }
private:
    const juce::String word;
    const float level;
    const bool held;
    bool lit = false, down = false;
    juce::ParameterAttachment attachment;
};

// A small pill that does something: Keep.
class DwAction : public juce::Component
{
public:
    explicit DwAction (juce::String w) : word (std::move (w)) {}
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override { down = true; repaint(); if (onPress) onPress(); }
    void mouseUp (const juce::MouseEvent&) override { down = false; repaint(); }
    std::function<void()> onPress;
private:
    const juce::String word;
    bool down = false;
};

// A lamp that shows something of the plugin.
class DwIndicator : public juce::Component, public Live
{
public:
    explicit DwIndicator (std::function<bool()>);
    void paint (juce::Graphics&) override;
    bool look() override;
    bool isLit() const { return lit; }
private:
    std::function<bool()> source;
    bool lit = false;
};

// The last 24 clocks of one signal, drawn as pulses; the newest is blue while it plays.
class DwStrip : public juce::Component, public Live
{
public:
    DwStrip (DwProcessor&, int signal);
    void paint (juce::Graphics&) override;
    bool look() override;
    void setQuiet (bool q) { if (q != quiet) { quiet = q; repaint(); } }
    static constexpr int kClocks = 24;
    static constexpr float kClockW = 17.5f;
    std::uint32_t shownPulses() const { return pulses; }
    int shownCount() const { return have; }
private:
    DwProcessor& proc;
    const int signal;
    std::uint32_t pulses = 0;                                 // bit 0 = the newest
    int have = 0;
    bool running = false, quiet = false;
};

// The register: its eight lamps, which way it goes, the loop line from the loop point through the XOR, and where the results
// come from.
class DwRegister : public juce::Component, public Live
{
public:
    explicit DwRegister (DwProcessor&);
    void paint (juce::Graphics&) override;
    bool look() override;
    int shownBits() const { return bits; }
    bool shownReverse() const { return reverse; }
    int shownLength() const { return length; }
    static constexpr float kFirstX = 345.0f, kStepX = 52.0f, kY = 410.0f;     // panel units
private:
    DwProcessor& proc;
    int bits = -1, length = 0;
    bool reverse = false;
};

// 3-Bit or 8-Bit over the last 24 clocks.
class DwLevels : public juce::Component, public Live
{
public:
    DwLevels (DwProcessor&, int voice);
    void paint (juce::Graphics&) override;
    bool look() override;
    float newest() const { return levels.empty() ? -1.0f : levels.back(); }
private:
    DwProcessor& proc;
    const int voice;
    unsigned seen = ~0u;
    bool running = false;
    std::vector<float> levels;
};

// A fixed word that dims together with its control.
class DwWord : public juce::Component
{
public:
    DwWord (juce::String, const juce::Font&, juce::Colour, juce::Justification);
    void paint (juce::Graphics&) override;
    void enablementChanged() override { repaint(); }
private:
    const juce::String text;
    const juce::Font font;
    const juce::Colour colour;
    const juce::Justification just;
};

// A text that follows the plugin (knob values, note names, what a bus carries).
class DwText : public juce::Component, public Live
{
public:
    DwText (std::function<juce::String()>, const juce::Font&, juce::Colour, juce::Justification);
    void paint (juce::Graphics&) override;
    void enablementChanged() override { repaint(); }
    bool look() override;
    const juce::String& shown() const { return text; }
private:
    std::function<juce::String()> source;
    const juce::Font font;
    const juce::Colour colour;
    const juce::Justification just;
    juce::String text;
};

// The feedback's way to the clock: a full line while it works, dotted while it is off.
class DwFeedbackLine : public juce::Component, public Live
{
public:
    explicit DwFeedbackLine (DwProcessor&);
    void paint (juce::Graphics&) override;
    bool look() override;
    bool isOn() const { return on; }
private:
    DwProcessor& proc;
    bool on = false;
};
