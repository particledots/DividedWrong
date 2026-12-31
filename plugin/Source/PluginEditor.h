// The Divided Wrong panel. Laid out at 1040 x 746 units like the picture approved on 2026-12-30 and scaled to the window by the
// Zoom menu (75% to 200%).
//
// Drawing is split so the panel stays light to draw: the fixed artwork (frames, titles, labels, flow lines) is a child component
// drawn once into a stored picture; 30 times a second the live parts look at the plugin, and each redraws itself only if what
// it shows has changed.

#pragma once

#include "PluginProcessor.h"
#include "Controls.h"

class DwPanel : public juce::Component, private juce::Timer
{
public:
    explicit DwPanel (DwProcessor&);
    ~DwPanel() override;

    std::function<void (int)> onZoomChosen;
    juce::ComboBox& getZoomMenu() { return zoomMenu; }

    // For the check program.
    juce::Component& getBackdrop() { return backdrop; }
    DwStrip& getStrip (int signal) { return *strips[(size_t) signal]; }
    DwIndicator& getLamp (int signal) { return *lamps[(size_t) signal]; }
    DwRegister& getRegister() { return *registerView; }
    DwLevels& getLevels (int voice) { return *levels[(size_t) voice]; }
    juce::String busText (int bus) const { return busTexts[(size_t) (bus - 1)]->shown(); }
    juce::String noteText (int voice) const { return noteTexts[(size_t) voice]->shown(); }
    juce::String levelText (int voice) const { return levelTexts[(size_t) voice]->shown(); }
    DwFeedbackLine& getFeedbackLine() { return *feedbackLine; }
    juce::Array<juce::Rectangle<int>> liveAreas() const;       // everything that can change by itself
    int tick();                                                // what the timer does; returns how many parts were redrawn

private:
    struct Backdrop : public juce::Component
    {
        explicit Backdrop (DwPanel& p) : owner (p) { setName ("artwork"); }
        void paint (juce::Graphics& g) override { owner.paintBackdrop (g); }
        DwPanel& owner;
    };
    using Group = std::vector<juce::Component*>;

    void timerCallback() override { tick(); }
    juce::RangedAudioParameter& param (const juce::String& id);
    template <typename T> T& own (T* c, const juce::String& id, juce::Rectangle<int> r);
    DwKnob& knob (const juce::String& id, int cx, int cy);
    DwMenu& menu (const juce::String& id, const juce::StringArray& items, int x, int cy, int w);
    DwNumber& number (const juce::String& id, int x, int cy, int w, std::function<juce::String (float)> say = {}, float perStep = 1.0f);
    DwRound& round (const juce::String& id, const juce::String& word, int cx, int cy, float level, bool held, const juce::String& part = {});
    DwWord& word (const juce::String&, float x, float baseline, const juce::Font&, juce::Colour, juce::Justification = juce::Justification::centredLeft);
    DwText& text (std::function<juce::String()>, int x, int baseline, int w, const juce::Font&, juce::Colour, juce::Justification, const juce::String& name);
    void buildVoice (int voice, int x);
    void updateDims();
    void paintBackdrop (juce::Graphics&);

    DwProcessor& proc;
    DwLookAndFeel lnf;
    Backdrop backdrop { *this };
    std::vector<std::unique_ptr<juce::Component>> parts;
    std::vector<Live*> live;
    juce::ComboBox zoomMenu;
    std::vector<DwStrip*> strips;
    std::vector<DwIndicator*> lamps;
    DwRegister* registerView = nullptr;
    DwFeedbackLine* feedbackLine = nullptr;
    std::vector<DwText*> busTexts;
    DwLevels* levels[dw::kNumVoices] {};
    DwText* noteTexts[dw::kNumVoices] {};
    DwText* levelTexts[dw::kNumVoices] {};
    DwMenu* lowestMenus[dw::kNumVoices] {};
    std::vector<DwNumber*> gateNotes;
    Group feedbackParts, dataParts, ratioParts, seedParts, gateParts, voiceParts[dw::kNumVoices], scaleParts, ccParts;
    int shownKey = -1;
};

class DwEditor : public juce::AudioProcessorEditor
{
public:
    explicit DwEditor (DwProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;
    DwPanel& getPanel() { return panel; }
    void applyZoom (int zoomIndex);

private:
    DwProcessor& proc;
    DwPanel panel;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DwEditor)
};
