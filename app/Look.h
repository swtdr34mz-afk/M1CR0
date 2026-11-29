#pragma once
// M1CR0's own touches on the shared SWTD AUDIO look: copper as the product colour,
// Fira Sans for all text (readable at small sizes), larger labels than the other tools.

#include <BinaryData.h>

#include "SwtdTheme.h"

namespace m1cr0::ui
{
    namespace c
    {
        inline const juce::Colour copper     { 0xfff2a46b };
        inline const juce::Colour copperSoft { 0xffffd3b3 };
        inline const juce::Colour copperWell { 0xff2a1b12 };
        inline const juce::Colour copperEdge { 0xff74492c };
        inline const juce::Colour copperDim  { 0xff8a5f42 };
        inline const juce::Colour grid       { 0xff2a2e33 };
    }

    struct Fonts
    {
        juce::Typeface::Ptr regular, semi, bold, mono;
        Fonts()
        {
            regular = juce::Typeface::createSystemTypefaceFor (BinaryData::FiraSansRegular_ttf, BinaryData::FiraSansRegular_ttfSize);
            semi    = juce::Typeface::createSystemTypefaceFor (BinaryData::FiraSansSemiBold_ttf, BinaryData::FiraSansSemiBold_ttfSize);
            bold    = juce::Typeface::createSystemTypefaceFor (BinaryData::FiraSansBold_ttf, BinaryData::FiraSansBold_ttfSize);
            mono    = juce::Typeface::createSystemTypefaceFor (BinaryData::DejaVuSansMono_ttf, BinaryData::DejaVuSansMono_ttfSize);
        }
        static Fonts& get() { static Fonts f; return f; }
    };

    inline juce::Font text (float h)  { return juce::Font (juce::FontOptions (Fonts::get().regular).withHeight (h)); }
    inline juce::Font semi (float h)  { return juce::Font (juce::FontOptions (Fonts::get().semi).withHeight (h)); }
    inline juce::Font bold (float h)  { return juce::Font (juce::FontOptions (Fonts::get().bold).withHeight (h)); }
    inline juce::Font mono (float h)  { return juce::Font (juce::FontOptions (Fonts::get().mono).withHeight (h)); }
    inline juce::Font label (float h = 12.5f) { return semi (h).withExtraKerningFactor (0.12f); }

    inline void drawLabel (juce::Graphics& g, const juce::String& s, juce::Rectangle<int> r,
                           juce::Justification j = juce::Justification::centredLeft,
                           juce::Colour col = swtd::colours::label)
    {
        g.setColour (col);
        g.setFont (label());
        g.drawText (swtd::upper (s), r, j, true);
    }

    // Word-wrapped text, returns the height used.
    inline int drawWrapped (juce::Graphics& g, const juce::String& s, juce::Rectangle<int> r, juce::Font f, juce::Colour col)
    {
        juce::AttributedString a;
        a.setText (s);
        a.setFont (f);
        a.setColour (col);
        a.setWordWrap (juce::AttributedString::byWord);
        a.setLineSpacing (2.0f);
        juce::TextLayout layout;
        layout.createLayout (a, (float) r.getWidth());
        layout.draw (g, r.toFloat().withHeight (juce::jmax ((float) r.getHeight(), layout.getHeight())));
        return (int) std::ceil (layout.getHeight());
    }

    class Look : public swtd::LookAndFeel
    {
    public:
        Look() : swtd::LookAndFeel (c::copper)
        {
            setColour (juce::PopupMenu::highlightedBackgroundColourId, c::copperWell);
            setColour (juce::PopupMenu::highlightedTextColourId, c::copperSoft);
            setColour (juce::TextButton::buttonOnColourId, c::copperWell);
            setColour (juce::TextButton::textColourOnId, c::copperSoft);
            setDefaultSansSerifTypeface (Fonts::get().regular);
        }

        juce::Typeface::Ptr getTypefaceForFont (const juce::Font& f) override
        {
            if (f.getTypefaceName() == juce::Font::getDefaultMonospacedFontName()) return Fonts::get().mono;
            if (f.isBold()) return Fonts::get().semi;
            return Fonts::get().regular;
        }

        juce::Font getComboBoxFont (juce::ComboBox&) override { return text (14.5f); }
        juce::Font getPopupMenuFont() override               { return text (15.0f); }
        juce::Font getTextButtonFont (juce::TextButton&, int h) override
        {
            return label (juce::jmin (13.5f, (float) h * 0.42f)).withExtraKerningFactor (0.14f);
        }

        void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down) override
        {
            const bool solid = b.getProperties().getWithDefault ("solid", false);
            const bool on = b.getToggleState() || solid;
            auto r = b.getLocalBounds().toFloat().reduced (0.5f);
            auto fill = on ? c::copperWell : swtd::colours::key;
            if (! b.isEnabled()) fill = fill.withMultipliedAlpha (0.5f);
            if (down) fill = fill.darker (0.25f);
            else if (over) fill = fill.brighter (0.1f);
            g.setColour (fill);
            g.fillRoundedRectangle (r, 4.0f);
            g.setColour (on ? c::copperEdge : swtd::colours::borderHi);
            g.drawRoundedRectangle (r, 4.0f, 1.0f);
            g.setColour (juce::Colours::white.withAlpha (0.05f));
            g.drawHorizontalLine ((int) r.getY() + 1, r.getX() + 4, r.getRight() - 4);
            if (b.getProperties().getWithDefault ("led", false))
                swtd::drawLed (g, { r.getX() + 12.0f, r.getCentreY() }, 6.0f, c::copper, b.getToggleState());
        }

        void drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool) override
        {
            const bool on = b.getToggleState() || (bool) b.getProperties().getWithDefault ("solid", false);
            const bool plain = b.getProperties().getWithDefault ("plain", false);
            g.setFont (plain ? semi (14.0f) : getTextButtonFont (b, b.getHeight()));
            g.setColour ((on ? c::copperSoft : (plain ? swtd::colours::text : swtd::colours::textMuted)).withMultipliedAlpha (b.isEnabled() ? 1.0f : 0.45f));
            auto r = b.getLocalBounds().reduced (6, 0);
            if (b.getProperties().getWithDefault ("led", false)) r.removeFromLeft (14);
            g.drawText (plain ? b.getButtonText() : swtd::upper (b.getButtonText()), r, juce::Justification::centred, true);
        }

        void drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box) override
        {
            auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h).reduced (0.5f);
            g.setColour (swtd::colours::inset);
            g.fillRoundedRectangle (r, 4.0f);
            g.setColour (box.isMouseOver (true) ? swtd::colours::textOff : swtd::colours::borderHi);
            g.drawRoundedRectangle (r, 4.0f, 1.0f);
            juce::Path p;
            const float cx = (float) w - 14.0f, cy = (float) h * 0.5f;
            p.addTriangle (cx - 4.5f, cy - 2.0f, cx + 4.5f, cy - 2.0f, cx, cy + 3.5f);
            g.setColour (swtd::colours::textMuted);
            g.fillPath (p);
        }

        void positionComboBoxText (juce::ComboBox& box, juce::Label& l) override
        {
            l.setBounds (8, 1, box.getWidth() - 30, box.getHeight() - 2);
            l.setFont (getComboBoxFont (box));
        }
    };
}
