#pragma once
// M1CR0 controls: value stepper, scale wheel, keyboard with cents bars, library list.

#include <juce_gui_basics/juce_gui_basics.h>

#include "Look.h"
#include "Processor.h"

namespace m1cr0::ui
{
    juce::String noteName (int midiNote);   // "C4"

    // A small LCD-like value with − / + zones, drag, wheel, double-click resets. Right-click: onRightClick.
    class Stepper : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        Stepper (juce::String labelText, int lo, int hi, int def);

        std::function<juce::String (int)> textFromValue = [] (int v) { return juce::String (v); };
        std::function<void (int)> onChange;
        std::function<void()> onRightClick;

        int getValue() const { return value; }
        void setValue (int v, bool notify = false);
        void setRange (int newLo, int newHi) { lo = newLo; hi = newHi; setValue (value); }
        void setDefault (int d) { def = d; }
        int bigStep = 10;

        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseDoubleClick (const juce::MouseEvent&) override;
        void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
        void mouseEnter (const juce::MouseEvent&) override { repaint(); }
        void mouseExit (const juce::MouseEvent&) override { repaint(); }

    private:
        juce::String label;
        int lo, hi, def, value;
        int dragStart = 0, downX = 0;
        bool dragged = false;
        float wheelAcc = 0.0f;
        int zoneWidth() const { return juce::jmin (24, getWidth() / 4); }
    };

    // The scale as a circle: one turn = one period. Faint ticks: 12-TET. Copper: the scale's degrees.
    class ScaleWheel : public juce::Component
    {
    public:
        explicit ScaleWheel (Processor& p) : proc (p) {}
        void paint (juce::Graphics&) override;
        std::array<bool, 128> held {};

    private:
        Processor& proc;
    };

    // Keyboard C2..C7: click to play, bars above show each key's offset from 12-TET in cents.
    class Keyboard : public juce::Component
    {
    public:
        explicit Keyboard (Processor& p) : proc (p) {}
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseMove (const juce::MouseEvent&) override;
        void mouseExit (const juce::MouseEvent&) override;
        std::array<bool, 128> held {};
        std::function<void (int)> onHover;   // key, -1 = none

        static constexpr int lowKey = 36, highKey = 96;

    private:
        Processor& proc;
        int playing = -1, hover = -1;
        juce::Rectangle<float> keyRect (int key, juce::Rectangle<float> area) const;
        int keyAt (juce::Point<float> p) const;
        juce::Rectangle<float> keysArea() const;
        static bool isBlack (int key) { const int pc = key % 12; return pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10; }
    };

    // Built-in scales by category, plus the current custom one.
    class LibraryList : public juce::Component
    {
    public:
        explicit LibraryList (Processor& p);
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseMove (const juce::MouseEvent&) override;
        void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint(); }
        int preferredHeight() const;
        std::function<void (const LibraryEntry&)> onPick;

    private:
        struct Row { bool header; juce::String text; int entry; };
        std::vector<Row> rows;
        Processor& proc;
        int hover = -1;
        static constexpr int rowH = 27, headH = 30;
        int rowAt (int y) const;
    };
}
