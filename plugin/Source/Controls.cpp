#include "Controls.h"
#include <DwFontData.h>

using namespace DwStyle;

// ------------------------------------------------------------------------------------------------ fonts (as Anamnesis)

namespace
{
    constexpr auto kLeft = juce::Justification::centredLeft, kMid = juce::Justification::centred;

    juce::Typeface::Ptr load (const char* data, int size)
    {
        return juce::Typeface::createSystemTypefaceFor (data, (size_t) size);
    }
    struct Faces
    {
        juce::Typeface::Ptr regular = load (DwFontData::SpaceGroteskRegular_ttf, DwFontData::SpaceGroteskRegular_ttfSize);
        juce::Typeface::Ptr medium  = load (DwFontData::SpaceGroteskMedium_ttf, DwFontData::SpaceGroteskMedium_ttfSize);
        juce::Typeface::Ptr title   = load (DwFontData::MarcellusRegular_ttf, DwFontData::MarcellusRegular_ttfSize);
    };
    Faces& faces() { static Faces f; return f; }

    juce::Font make (juce::Typeface::Ptr face, float size, float spacing)
    {
        // If a font could not be read for any reason, fall back to the system font rather than draw nothing.
        juce::FontOptions o = face != nullptr ? juce::FontOptions (face) : juce::FontOptions();
        juce::Font f (o.withPointHeight (size));
        if (spacing > 0.0f)
            f = f.withExtraKerningFactor (spacing / f.getHeight());
        return f;
    }
    juce::Rectangle<float> pill (const juce::Component& c) { return c.getLocalBounds().toFloat().reduced (0.5f); }
}

juce::Font DwStyle::font (float size, bool medium, float spacing) { return make (medium ? faces().medium : faces().regular, size, spacing); }
juce::Font DwStyle::titleFont() { return make (faces().title, titleSize, 8.0f); }

namespace DwDraw
{
    std::vector<Drawn>* recorder = nullptr;

    void put (const juce::Component& c, juce::Graphics& g, const juce::String& s, const juce::Font& f, float x, float y, juce::Colour colour, juce::Justification just)
    {
        textIn (g, s, f, x, y, colour, just);
        if (recorder == nullptr || s.isEmpty()) return;
        const float w = widthOf (s, f);
        const float left = just == kLeft ? x : (just == juce::Justification::centredRight ? x - w : x - w * 0.5f);
        const float cap = f.getHeight() * 0.56f;                  // the height of the capitals
        juce::Rectangle<float> r (left, y - cap, w, cap + 1.0f);
        if (c.getParentComponent() != nullptr) r = r.translated ((float) c.getX(), (float) c.getY());
        recorder->push_back ({ s, r, c.getName() });
    }

    void lampFor (const juce::Component& c, juce::Graphics& g, float cx, float cy, bool lit, float r)
    {
        if (c.isEnabled()) { drawLamp (g, cx, cy, lit, r); return; }
        if (lit)
        {
            g.setColour (shade (c, lamp().withAlpha (0.22f)));
            g.fillEllipse (cx - r * 2.2f, cy - r * 2.2f, r * 4.4f, r * 4.4f);
            g.setColour (shade (c, lamp()));
            g.fillEllipse (cx - r, cy - r, r * 2.0f, r * 2.0f);
        }
        else
        {
            g.setColour (shade (c, muted()));
            g.drawEllipse (cx - r + 0.3f, cy - r + 0.3f, r * 2.0f - 0.6f, r * 2.0f - 0.6f, 0.9f);
        }
    }

    void node (juce::Graphics& g, float x, float y)
    {
        g.setColour (panel());
        g.fillEllipse (x - 2.6f, y - 2.6f, 5.2f, 5.2f);
        g.setColour (gold());
        g.drawEllipse (x - 2.6f, y - 2.6f, 5.2f, 5.2f, 0.9f);
    }

    void line (juce::Graphics& g, std::initializer_list<juce::Point<float>> pts, bool dotted)
    {
        juce::Path p;
        bool first = true;
        for (auto q : pts) { if (first) p.startNewSubPath (q); else p.lineTo (q); first = false; }
        p = p.createPathWithRoundedCorners (4.0f);
        g.setColour (gold());
        const juce::PathStrokeType s (0.9f);
        if (! dotted) { g.strokePath (p, s); return; }
        juce::Path d;
        const float dash[2] = { 2.0f, 2.5f };
        s.createDashedStroke (d, p, dash, 2);
        g.fillPath (d);
    }

    const juce::Font& sectionFont()  { static const juce::Font f = font (11.0f, false, 2.0f); return f; }
    const juce::Font& titleRowFont() { static const juce::Font f = font (11.0f, false, 1.5f); return f; }
    const juce::Font& labelFont()    { static const juce::Font f = font (11.0f, false, 1.6f); return f; }
    const juce::Font& menuFont()     { static const juce::Font f = font (11.0f, false, 1.0f); return f; }
    const juce::Font& valueFont()    { static const juce::Font f = font (11.0f); return f; }
}
using namespace DwDraw;

// ------------------------------------------------------------------------------------------------ look

DwLookAndFeel::DwLookAndFeel()
{
    setColour (juce::PopupMenu::backgroundColourId, menu());
    setColour (juce::PopupMenu::textColourId, text());
    setColour (juce::PopupMenu::highlightedBackgroundColourId, lampFill());
    setColour (juce::PopupMenu::highlightedTextColourId, text());
    setColour (juce::ComboBox::textColourId, text());
    setColour (juce::ComboBox::backgroundColourId, panel());
    setColour (juce::ComboBox::outlineColourId, gold());
    setColour (juce::ComboBox::arrowColourId, gold());
    setColour (juce::BubbleComponent::backgroundColourId, menu());
    setColour (juce::BubbleComponent::outlineColourId, gold());
    setColour (juce::TooltipWindow::textColourId, text());
    setColour (juce::Label::textColourId, text());
}

void DwLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float start, float end, juce::Slider& s)
{
    const auto r = juce::Rectangle<int> (x, y, w, h).toFloat();
    const float u = juce::jmin (r.getWidth(), r.getHeight()) / 66.0f;     // one panel unit (the arc's radius is 31)
    const auto c = r.getCentre();
    juce::Path arc;
    arc.addCentredArc (c.x, c.y, 31.0f * u, 31.0f * u, 0.0f, start, end, true);
    g.setColour (shade (s, gold()));
    g.strokePath (arc, juce::PathStrokeType (0.9f * u));
    const float d = 31.0f * u * 0.70710678f;
    for (float side : { -1.0f, 1.0f }) g.fillEllipse (c.x + side * d - 1.8f * u, c.y + d - 1.8f * u, 3.6f * u, 3.6f * u);
    auto disc = [&] (float radius, juce::Colour fill, juce::Colour outline, float lw)
    {
        g.setColour (shade (s, fill));
        g.fillEllipse (c.x - radius, c.y - radius, radius * 2.0f, radius * 2.0f);
        g.setColour (shade (s, outline));
        g.drawEllipse (c.x - radius, c.y - radius, radius * 2.0f, radius * 2.0f, lw);
    };
    disc (22.0f * u, skirt(), skirtLine(), 1.2f * u);
    disc (16.0f * u, cap(), capLine(), 0.8f * u);
    const float a = start + pos * (end - start), sx = std::sin (a), sy = -std::cos (a);
    juce::Path p;
    p.startNewSubPath (c.x + 5.0f * u * sx, c.y + 5.0f * u * sy);
    p.lineTo (c.x + 15.0f * u * sx, c.y + 15.0f * u * sy);
    g.setColour (shade (s, pointer()));
    g.strokePath (p, juce::PathStrokeType (2.0f * u, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

void DwLookAndFeel::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box)
{
    const auto r = juce::Rectangle<float> (0.0f, 0.0f, (float) w, (float) h).reduced (0.5f);
    g.setColour (shade (box, gold()));
    g.drawRoundedRectangle (r, r.getHeight() * 0.5f, 0.8f);
    juce::Path chevron;
    const float cx = (float) w - 13.0f, cy = (float) h * 0.5f;
    chevron.startNewSubPath (cx - 4.0f, cy - 2.5f);
    chevron.lineTo (cx, cy + 2.5f);
    chevron.lineTo (cx + 4.0f, cy - 2.5f);
    g.strokePath (chevron, juce::PathStrokeType (0.9f));
}

void DwLookAndFeel::positionComboBoxText (juce::ComboBox& box, juce::Label& label)
{
    label.setBorderSize (juce::BorderSize<int> (0));
    label.setBounds (0, 0, box.getWidth() - 14, box.getHeight());
    label.setFont (menuFont());
}

void DwLookAndFeel::drawLabel (juce::Graphics& g, juce::Label& label)
{
    auto* box = dynamic_cast<juce::ComboBox*> (label.getParentComponent());
    if (box == nullptr) { LookAndFeel_V4::drawLabel (g, label); return; }
    put (*box, g, DwMenu::shortName (label.getText()), menuFont(), (float) label.getWidth() * 0.5f, (float) label.getHeight() * 0.5f + 4.0f, shade (*box, text()), kMid);
}

// ------------------------------------------------------------------------------------------------ knob, menus

DwKnob::DwKnob (juce::AudioProcessorValueTreeState& state, const juce::String& paramId)
    : juce::Slider (juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox)
{
    setRotaryParameters (juce::degreesToRadians (-135.0f), juce::degreesToRadians (135.0f), true);
    setPopupDisplayEnabled (true, true, nullptr);
    setVelocityModeParameters (0.6, 1, 0.0, true, juce::ModifierKeys::shiftModifier);   // hold Shift for fine moves
    attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (state, paramId, *this);
    if (auto* p = state.getParameter (paramId))
        setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue()));     // double-click: back to default
}

DwMenu::DwMenu (juce::RangedAudioParameter& p, const juce::StringArray& items)
    : param (p), lowest (p.getNormalisableRange().start),
      attachment (p, [this] (float v) { setSelectedItemIndex (juce::roundToInt (v - lowest), juce::dontSendNotification); }, nullptr)
{
    addItemList (items, 1);
    onChange = [this] { if (getSelectedItemIndex() >= 0) attachment.setValueAsCompleteGesture (lowest + (float) getSelectedItemIndex()); };
    attachment.sendInitialUpdate();
}

juce::String DwMenu::shortName (const juce::String& s)
{
    if (s.startsWith ("Octatonic")) return s.contains ("Whole-Half") ? "OCTATONIC W-H" : "OCTATONIC H-W";
    return s.upToFirstOccurrenceOf (" (", false, false).toUpperCase();
}

void DwMenu::rename (const juce::StringArray& items)
{
    const int now = getSelectedItemIndex();
    for (int i = 0; i < items.size(); ++i) changeItemText (i + 1, items[i]);
    setSelectedItemIndex (-1, juce::dontSendNotification);
    setSelectedItemIndex (now, juce::dontSendNotification);
}

void DwPresetMenu::showPopup()
{
    juce::PopupMenu m;
    for (int i = 0; i < getNumItems(); ++i) m.addItem (i + 1, getItemText (i), true, i == getSelectedItemIndex());
    m.setLookAndFeel (&getLookAndFeel());
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withItemThatMustBeVisible (getSelectedId())
                         .withInitiallySelectedItem (getSelectedId()).withMinimumWidth (getWidth()).withMaximumNumColumns (1),
                     [safe = juce::Component::SafePointer<DwPresetMenu> (this)] (int result)
                     {
                         if (safe == nullptr) return;
                         safe->hidePopup();
                         if (result > 0) safe->chosen (result - 1);
                     });
}

void DwPresetMenu::chosen (int i)
{
    if (i != getSelectedItemIndex()) setSelectedItemIndex (i, juce::sendNotificationSync);
    else if (onSameAgain) onSameAgain();
}

// ------------------------------------------------------------------------------------------------ switches

DwChoice::DwChoice (juce::RangedAudioParameter& p, juce::StringArray l, std::vector<int> o, Kind k)
    : labels (std::move (l)), order (std::move (o)), kind (k),
      attachment (p, [this] (float v) { for (size_t i = 0; i < order.size(); ++i) if (order[i] == juce::roundToInt (v)) place = (int) i; repaint(); }, nullptr)
{
    attachment.sendInitialUpdate();
}

void DwChoice::paint (juce::Graphics& g)
{
    const int n = labels.size();
    if (kind == List)
    {
        const float rowH = (float) getHeight() / (float) n;
        for (int i = 0; i < n; ++i)
        {
            const float cy = rowH * ((float) i + 0.5f);
            lampFor (*this, g, 9.0f, cy, i == place);
            put (*this, g, labels[i], menuFont(), 19.0f, cy + 4.0f, shade (*this, i == place ? text() : muted()));
        }
        return;
    }
    const auto r = pill (*this);
    g.setColour (shade (*this, gold()));
    g.drawRoundedRectangle (r, r.getHeight() * 0.5f, 0.7f);
    const float cw = r.getWidth() / (float) n;
    for (int i = 1; i < n; ++i) g.fillRect (r.getX() + cw * (float) i - 0.35f, r.getY() + 0.5f, 0.7f, r.getHeight() - 1.0f);
    for (int i = 0; i < n; ++i)
    {
        const bool on = i == place;
        const float cx = r.getX() + cw * ((float) i + 0.5f) + (on ? 4.0f : 0.0f), cy = r.getCentreY();
        put (*this, g, labels[i], menuFont(), cx, cy + 4.0f, shade (*this, on ? text() : muted()), kMid);
        if (on) lampFor (*this, g, cx - widthOf (labels[i], menuFont()) * 0.5f - 5.5f, cy, true, 2.2f);
    }
}

void DwChoice::mouseDown (const juce::MouseEvent& e)
{
    if (! isEnabled()) return;
    const int n = labels.size();
    const int i = juce::jlimit (0, n - 1, kind == List ? (int) (e.position.y / (float) getHeight() * (float) n) : (int) (e.position.x / (float) getWidth() * (float) n));
    attachment.setValueAsCompleteGesture ((float) order[(size_t) i]);
}

DwLamp::DwLamp (juce::RangedAudioParameter& p, int b, juce::String w)
    : param (p), bit (b), word (std::move (w)),
      attachment (p, [this] (float x)
      {
          const bool on = bit < 0 ? x >= 0.5f : ((juce::roundToInt (x) >> bit) & 1) != 0;
          if (on != lit) { lit = on; repaint(); }
      }, nullptr)
{
    attachment.sendInitialUpdate();
}

void DwLamp::paint (juce::Graphics& g)
{
    const float cy = (float) getHeight() * 0.5f;
    lampFor (*this, g, word.isEmpty() ? (float) getWidth() * 0.5f : 9.0f, cy, lit);
    put (*this, g, word, menuFont(), 19.0f, cy + 4.0f, shade (*this, lit ? text() : soft()));
}

void DwLamp::mouseDown (const juce::MouseEvent&)
{
    if (! isEnabled()) return;
    if (bit < 0) attachment.setValueAsCompleteGesture (lit ? 0.0f : 1.0f);
    else         attachment.setValueAsCompleteGesture ((float) (juce::roundToInt (param.convertFrom0to1 (param.getValue())) ^ (1 << bit)));
}

DwNumber::DwNumber (juce::RangedAudioParameter& p, float step, std::function<juce::String (float)> s)
    : param (p), perStep (step), say (std::move (s)), attachment (p, [this] (float v) { value = v; repaint(); }, nullptr)
{
    setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
    attachment.sendInitialUpdate();
}
void DwNumber::paint (juce::Graphics& g)
{
    const auto r = pill (*this);
    g.setColour (shade (*this, gold()));
    g.drawRoundedRectangle (r, r.getHeight() * 0.5f, 0.6f);
    put (*this, g, say (value), menuFont(), r.getCentreX(), r.getCentreY() + 4.0f, shade (*this, quiet ? muted() : text()), kMid);
}
void DwNumber::mouseDown (const juce::MouseEvent&)
{
    if (! isEnabled()) return;
    dragging = true;
    dragFrom = value;
    attachment.beginGesture();
}
void DwNumber::mouseDrag (const juce::MouseEvent& e)
{
    if (! dragging) return;
    const auto& r = param.getNormalisableRange();
    const float steps = (float) juce::roundToInt ((e.mouseDownPosition.y - e.position.y) / pixelsPerStep) * (e.mods.isShiftDown() || perStep <= r.interval ? 1.0f : perStep / r.interval);
    const float to = r.snapToLegalValue (juce::jlimit (r.start, r.end, dragFrom + steps * r.interval));
    if (std::abs (to - value) > r.interval * 0.5f) attachment.setValueAsPartOfGesture (to);
}
void DwNumber::mouseUp (const juce::MouseEvent&)
{
    if (! dragging) return;
    dragging = false;
    attachment.endGesture();
}
void DwNumber::mouseDoubleClick (const juce::MouseEvent&)
{
    if (isEnabled()) attachment.setValueAsCompleteGesture (param.convertFrom0to1 (param.getDefaultValue()));
}

// ------------------------------------------------------------------------------------------------ buttons

DwRound::DwRound (juce::RangedAudioParameter& p, juce::String w, float l, bool h)
    : word (std::move (w)), level (l), held (h),
      attachment (p, [this] (float v) { const bool on = std::abs (v - level) < 0.5f; if (on != lit) { lit = on; repaint(); } }, nullptr)
{
    attachment.sendInitialUpdate();
}
void DwRound::paint (juce::Graphics& g)
{
    const float cx = 20.0f, cy = (float) getHeight() * 0.5f, r = 13.0f;
    if (lit) { g.setColour (lamp().withAlpha (0.18f)); g.fillEllipse (cx - 19.0f, cy - 19.0f, 38.0f, 38.0f); }
    g.setColour (lit ? lampFill() : skirt());
    g.fillEllipse (cx - r, cy - r, r * 2.0f, r * 2.0f);
    g.setColour (lit ? lamp() : gold());
    g.drawEllipse (cx - r, cy - r, r * 2.0f, r * 2.0f, lit ? 1.4f : 1.1f);
    put (*this, g, word, labelFont(), cx + r + 9.0f, cy + 4.0f, text());
}
void DwRound::mouseDown (const juce::MouseEvent&)
{
    if (! held) { attachment.setValueAsCompleteGesture (lit ? 0.0f : level); return; }
    down = true;
    if (onPress) onPress();
    attachment.beginGesture();
    attachment.setValueAsPartOfGesture (level);
}
void DwRound::mouseUp (const juce::MouseEvent&)
{
    if (! down) return;
    down = false;
    attachment.setValueAsPartOfGesture (0.0f);
    attachment.endGesture();
}

void DwAction::paint (juce::Graphics& g)
{
    const auto r = pill (*this);
    if (down) { g.setColour (lampFill()); g.fillRoundedRectangle (r, r.getHeight() * 0.5f); }
    g.setColour (down ? lamp() : gold());
    g.drawRoundedRectangle (r, r.getHeight() * 0.5f, down ? 1.1f : 0.7f);
    put (*this, g, word, menuFont(), r.getCentreX(), r.getCentreY() + 4.0f, text(), kMid);
}

// ------------------------------------------------------------------------------------------------ live parts

DwIndicator::DwIndicator (std::function<bool()> s) : source (std::move (s))
{
    setInterceptsMouseClicks (false, false);
    look();
}
bool DwIndicator::look()
{
    const bool now = source();
    if (now == lit) return false;
    lit = now;
    repaint();
    return true;
}
void DwIndicator::paint (juce::Graphics& g) { drawLamp (g, (float) getWidth() * 0.5f, (float) getHeight() * 0.5f, lit, lit ? 3.2f : 3.0f); }

DwStrip::DwStrip (DwProcessor& p, int s) : proc (p), signal (s) { setInterceptsMouseClicks (false, false); look(); }
bool DwStrip::look()
{
    const auto& d = proc.getDisplay();
    const unsigned n = d.count.load();
    const int h = (int) juce::jmin (n, (unsigned) kClocks);
    std::uint32_t now = 0;
    for (int i = 0; i < h; ++i) now |= ((d.history[(n - 1 - (unsigned) i) % DwDisplay::kHistory].load() >> signal) & 1u) << i;
    const bool run = d.running.load();
    if (now == pulses && h == have && run == running) return false;
    pulses = now; have = h; running = run;
    repaint();
    return true;
}
void DwStrip::paint (juce::Graphics& g)
{
    const float low = (float) getHeight() * 0.5f + 5.5f, high = low - 11.0f, end = 1.0f + kClockW * (float) kClocks;
    juce::Path p;
    p.startNewSubPath (1.0f, low);
    for (int i = have; --i >= 0;)
        if (((pulses >> i) & 1u) != 0)
        {
            const float x = 1.0f + kClockW * (float) (kClocks - 1 - i);
            p.lineTo (x, low); p.lineTo (x, high); p.lineTo (x + kClockW * 0.5f, high); p.lineTo (x + kClockW * 0.5f, low);
        }
    p.lineTo (end, low);
    g.setColour (quiet ? faint() : text());
    g.strokePath (p, juce::PathStrokeType (1.0f));
    if (running && (pulses & 1u) != 0)
    {
        g.setColour (lamp());
        g.fillRect (1.0f + kClockW * (float) (kClocks - 1), high, kClockW * 0.5f, low - high);
    }
}

DwRegister::DwRegister (DwProcessor& p) : proc (p) { setInterceptsMouseClicks (false, false); look(); }
bool DwRegister::look()
{
    const int b = proc.registerNow(), l = proc.getReader().read().rules.length;
    const bool r = proc.getDisplay().reverse.load();
    if (b == bits && r == reverse && l == length) return false;
    bits = b; reverse = r; length = l;
    repaint();
    return true;
}
void DwRegister::paint (juce::Graphics& g)
{
    const juce::Point<float> at (-(float) getX(), -(float) getY());
    g.addTransform (juce::AffineTransform::translation (at));                // from here on in panel units
    const juce::Point<float> inside = juce::Point<float>() - at;             // `put` wants places inside this component
    auto say = [&] (const juce::String& s, float x, float y, juce::Colour c) { juce::Graphics::ScopedSaveState keep (g); g.addTransform (juce::AffineTransform::translation (inside)); put (*this, g, s, valueFont(), x - inside.x, y - inside.y, c, kMid); };

    constexpr float boxL = 319.0f, boxR = 735.0f, boxT = 392.0f, boxB = 428.0f, loopY = 374.0f, inY = 383.0f, xorX = 285.0f;
    const int l = length == 16 ? 8 : length;
    const float tap = kFirstX + kStepX * (float) ((reverse ? 9 - l : l) - 1);

    // a line that crosses another one leaves a small gap in it
    auto cross = [&] (float x, float y) { g.setColour (panel()); g.fillRect (x - 3.0f, y - 1.2f, 6.0f, 2.4f); };

    line (g, { { tap, boxT }, { tap, loopY }, { xorX, loopY }, { xorX, 400.0f } });
    if (reverse)
    {   // the data goes in at bit 8: over the top to the right-hand end
        const float x8 = 722.0f;
        line (g, { { 295.0f, kY }, { 305.0f, kY }, { 305.0f, inY }, { x8, inY }, { x8, boxT } });
        cross (tap, inY); g.setColour (gold()); g.fillRect (tap - 0.45f, inY - 1.5f, 0.9f, 3.0f);
        cross (kFirstX, inY);
    }
    else line (g, { { 295.0f, kY }, { boxL, kY } });
    if (tap > kFirstX + 0.5f) cross (kFirstX, loopY);
    line (g, { { kFirstX, boxT }, { kFirstX, 351.0f } });                    // bit 1 is the 1-Bit output

    g.setColour (panel());
    g.fillEllipse (xorX - 10.0f, kY - 10.0f, 20.0f, 20.0f);
    g.setColour (gold());
    g.drawEllipse (xorX - 10.0f, kY - 10.0f, 20.0f, 20.0f, 0.9f);
    g.fillRect (xorX - 6.0f, kY - 0.45f, 12.0f, 0.9f);
    g.fillRect (xorX - 0.45f, kY - 6.0f, 0.9f, 12.0f);

    g.setColour (panel());
    g.fillRoundedRectangle (boxL, boxT, boxR - boxL, boxB - boxT, 8.0f);
    g.setColour (gold());
    g.drawRoundedRectangle (boxL, boxT, boxR - boxL, boxB - boxT, 8.0f, 0.9f);
    for (int i = 0; i < 8; ++i)
    {
        const float x = kFirstX + kStepX * (float) i;
        drawLamp (g, x, kY, ((bits >> i) & 1) != 0, 7.0f);
        say (juce::String (i + 1), x, 440.0f, (reverse ? i >= 8 - l : i < l) ? muted() : faint());
        if (i == 7) continue;
        juce::Path a;
        const float mid = x + kStepX * 0.5f, dir = reverse ? -1.0f : 1.0f;
        a.startNewSubPath (mid - 5.0f * dir, kY); a.lineTo (mid + 5.0f * dir, kY);
        a.startNewSubPath (mid + 1.0f * dir, kY - 3.5f); a.lineTo (mid + 5.0f * dir, kY); a.lineTo (mid + 1.0f * dir, kY + 3.5f);
        g.setColour (gold());
        g.strokePath (a, juce::PathStrokeType (0.9f));
    }
}

DwLevels::DwLevels (DwProcessor& p, int v) : proc (p), voice (v) { setInterceptsMouseClicks (false, false); look(); }
bool DwLevels::look()
{
    const auto& d = proc.getDisplay();
    const unsigned n = d.count.load();
    const bool run = d.running.load();
    if (n == seen && run == running) return false;
    seen = n; running = run;
    levels.clear();
    for (int i = (int) juce::jmin (n, (unsigned) DwStrip::kClocks); --i >= 0;)
    {
        dw::Machine m;
        m.bits = (std::uint8_t) (d.history[(n - 1 - (unsigned) i) % DwDisplay::kHistory].load() >> 16);
        levels.push_back (voice == dw::voice3Bit ? (float) m.threeBit() / 7.0f : (float) m.eightBit() / 255.0f);
    }
    repaint();
    return true;
}
void DwLevels::paint (juce::Graphics& g)
{
    const auto r = pill (*this);
    g.setColour (gold().withAlpha (0.7f));
    g.drawRoundedRectangle (r, 5.0f, 0.6f);
    if (levels.empty()) return;
    const float w = (r.getWidth() - 8.0f) / (float) DwStrip::kClocks, h = r.getHeight() - 12.0f;
    juce::Path p;
    float x = r.getX() + 4.0f + w * (float) (DwStrip::kClocks - (int) levels.size()), y = 0.0f;
    for (size_t i = 0; i < levels.size(); ++i)
    {
        y = r.getBottom() - 6.0f - levels[i] * h;
        if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
        x += w;
        p.lineTo (x, y);
    }
    g.setColour (text());
    g.strokePath (p, juce::PathStrokeType (1.1f));
    if (running) drawLamp (g, x - w * 0.5f, y, true, 2.4f);
}

DwWord::DwWord (juce::String s, const juce::Font& f, juce::Colour c, juce::Justification j) : text (std::move (s)), font (f), colour (c), just (j) { setInterceptsMouseClicks (false, false); }
void DwWord::paint (juce::Graphics& g)
{
    const float x = just == kLeft ? 0.0f : (just == kMid ? (float) getWidth() * 0.5f : (float) getWidth());
    put (*this, g, text, font, x, 12.0f, shade (*this, colour), just);
}

DwText::DwText (std::function<juce::String()> s, const juce::Font& f, juce::Colour c, juce::Justification j) : source (std::move (s)), font (f), colour (c), just (j)
{
    setInterceptsMouseClicks (false, false);
    look();
}
bool DwText::look()
{
    const auto now = source();
    if (now == text) return false;
    text = now;
    repaint();
    return true;
}
void DwText::paint (juce::Graphics& g)
{
    const float x = just == kLeft ? 0.0f : (just == kMid ? (float) getWidth() * 0.5f : (float) getWidth());
    put (*this, g, text, font, x, 12.0f, shade (*this, colour), just);
}

DwFeedbackLine::DwFeedbackLine (DwProcessor& p) : proc (p) { setInterceptsMouseClicks (false, false); look(); }
bool DwFeedbackLine::look()
{
    const auto s = proc.getReader().read();
    const bool now = s.feedbackFrom != dw::feedbackOff && s.feedbackAmount != 0;
    if (now == on) return false;
    on = now;
    repaint();
    return true;
}
void DwFeedbackLine::paint (juce::Graphics& g)
{
    const float h = (float) getHeight() - 3.0f;
    line (g, { { 11.0f, h }, { 3.5f, h }, { 3.5f, 3.0f }, { 11.0f, 3.0f } }, ! on);
}
