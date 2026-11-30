#include "Widgets.h"

namespace m1cr0::ui
{
    using namespace swtd::colours;

    juce::String noteName (int n)
    {
        static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        return juce::String (names[((n % 12) + 12) % 12]) + juce::String (n / 12 - 1);
    }

    // ---- Stepper ------------------------------------------------------------------------------
    Stepper::Stepper (juce::String l, int lo_, int hi_, int d)
        : label (std::move (l)), lo (lo_), hi (hi_), def (d), value (d) {}

    void Stepper::setValue (int v, bool notify)
    {
        v = juce::jlimit (lo, hi, v);
        if (v == value) return;
        value = v;
        repaint();
        if (notify && onChange) onChange (value);
    }

    void Stepper::paint (juce::Graphics& g)
    {
        auto r = getLocalBounds();
        if (label.isNotEmpty()) drawLabel (g, label, r.removeFromTop (18));
        auto box = r.toFloat().reduced (0.5f);
        g.setColour (isEnabled() ? inset : inset.withAlpha (0.5f));
        g.fillRoundedRectangle (box, 4.0f);
        g.setColour (isMouseOver() ? borderHi.brighter (0.25f) : border);
        g.drawRoundedRectangle (box, 4.0f, 1.0f);

        auto inner = r.reduced (2);
        const int zone = zoneWidth();
        g.setFont (bold (16.0f));
        g.setColour (value > lo ? textMuted : textOff);
        g.drawText (juce::String::fromUTF8 ("\xE2\x88\x92"), inner.removeFromLeft (zone), juce::Justification::centred);
        g.setColour (value < hi ? textMuted : textOff);
        g.drawText ("+", inner.removeFromRight (zone), juce::Justification::centred);
        g.setColour (isEnabled() ? c::copperSoft : textOff);
        g.setFont (mono (15.0f));
        g.drawText (textFromValue (value), inner, juce::Justification::centred, true);
    }

    void Stepper::mouseDown (const juce::MouseEvent& e)
    {
        dragStart = value; dragged = false; downX = e.x;
        if (e.mods.isPopupMenu() && onRightClick) { dragged = true; onRightClick(); }
    }

    void Stepper::mouseDrag (const juce::MouseEvent& e)
    {
        if (e.mods.isPopupMenu()) return;
        const int dy = -e.getDistanceFromDragStartY();
        if (std::abs (dy) < 3 && ! dragged) return;
        dragged = true;
        const double perPixel = (hi - lo) > 200 ? 1.0 : ((hi - lo) > 40 ? 0.35 : 0.12);
        setValue (dragStart + (int) std::round (dy * perPixel), true);
    }

    void Stepper::mouseUp (const juce::MouseEvent& e)
    {
        if (dragged || e.mouseWasDraggedSinceMouseDown() || e.mods.isPopupMenu()) return;
        const int step = e.mods.isShiftDown() ? bigStep : 1;
        if (downX < zoneWidth() + 2) setValue (value - step, true);
        else if (downX > getWidth() - zoneWidth() - 2) setValue (value + step, true);
    }

    void Stepper::mouseDoubleClick (const juce::MouseEvent& e)
    {
        if (e.x >= zoneWidth() && e.x <= getWidth() - zoneWidth()) setValue (def, true);
    }

    void Stepper::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
    {
        wheelAcc += w.deltaY * 8.0f;
        const int steps = (int) wheelAcc;
        if (steps == 0) return;
        wheelAcc -= (float) steps;
        setValue (value + steps * (e.mods.isShiftDown() ? bigStep : 1), true);
    }

    // ---- Scale wheel --------------------------------------------------------------------------
    void ScaleWheel::paint (juce::Graphics& g)
    {
        const auto& sc = proc.scale();
        const auto& t = proc.table();
        const int n = juce::jmax (1, sc.size());
        const double period = sc.period();
        const bool octave = std::abs (period - 1200.0) < 0.01;

        auto area = getLocalBounds().toFloat();
        const float R = juce::jmin (area.getWidth(), area.getHeight()) * 0.5f - 34.0f;
        const auto ctr = area.getCentre();
        auto at = [&] (double cents, float radius)
        {
            const double a = juce::MathConstants<double>::twoPi * cents / period - juce::MathConstants<double>::halfPi;
            return juce::Point<float> (ctr.x + radius * (float) std::cos (a), ctr.y + radius * (float) std::sin (a));
        };

        // Dial body: dark disc, soft rim light from the upper left.
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff17191c), ctr.x - R * 0.6f, ctr.y - R * 0.7f,
                                                 juce::Colour (0xff0b0c0d), ctr.x + R * 0.6f, ctr.y + R * 0.8f, true));
        g.fillEllipse (juce::Rectangle<float> (R * 2, R * 2).withCentre (ctr));
        g.setColour (border);
        g.drawEllipse (juce::Rectangle<float> (R * 2, R * 2).withCentre (ctr), 1.2f);
        g.setColour (juce::Colours::white.withAlpha (0.035f));
        g.drawEllipse (juce::Rectangle<float> (R * 2 - 3, R * 2 - 3).withCentre (ctr), 1.0f);
        g.setColour (c::grid);
        g.drawEllipse (juce::Rectangle<float> (R * 1.36f, R * 1.36f).withCentre (ctr), 1.0f);

        // Reference: 100-cent steps (12-TET when the period is an octave), names from the root.
        const int root = (int) proc.params.getRawParameterValue ("root")->load();
        const int refSteps = (int) std::floor (period / 100.0 + 0.001);
        for (int k = 0; k <= refSteps; ++k)
        {
            const double cents = k * 100.0;
            if (cents >= period - 0.01 && k > 0) break;
            g.setColour (c::grid.brighter (0.25f));
            g.drawLine ({ at (cents, R - 1.0f), at (cents, R - 10.0f) }, 1.0f);
            if (octave)
            {
                static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
                auto p = at (cents, R + 17.0f);
                g.setColour (k == 0 ? textMuted : swtd::colours::label);
                g.setFont (semi (13.0f));
                g.drawText (names[(root + k) % 12], juce::Rectangle<float> (34, 18).withCentre (p), juce::Justification::centred);
            }
        }

        // Which degrees are sounding.
        std::vector<bool> lit ((size_t) n, false);
        const int middle = 60 + root;
        const double rootFreq = t.freq[(size_t) juce::jlimit (0, 127, middle)];
        for (int key = 0; key < 128; ++key)
        {
            if (! held[(size_t) key]) continue;
            double c = 1200.0 * std::log2 (t.freq[(size_t) key] / rootFreq);
            c = std::fmod (c, period); if (c < 0) c += period;
            int best = 0; double bestD = 1e9;
            for (int d = 0; d < n; ++d)
            {
                const double dc = d == 0 ? 0.0 : sc.cents[(size_t) d - 1];
                const double dist = std::min (std::abs (dc - c), period - std::abs (dc - c));
                if (dist < bestD) { bestD = dist; best = d; }
            }
            lit[(size_t) best] = true;
        }

        // Degrees: a spoke each, the farther from 12-TET the warmer.
        const bool labels = n <= 24;
        for (int d = 0; d < n; ++d)
        {
            const double cents = d == 0 ? 0.0 : sc.cents[(size_t) d - 1];
            const double off = octave ? std::abs (cents - 100.0 * std::round (cents / 100.0)) : 25.0;
            const auto col = c::copperSoft.interpolatedWith (c::copper, (float) juce::jlimit (0.0, 1.0, off / 30.0));
            const float rIn = R * (n > 40 ? 0.74f : 0.70f);
            const float rOut = R * 0.93f;
            g.setColour (col.withAlpha (lit[(size_t) d] ? 1.0f : 0.75f));
            g.drawLine ({ at (cents, rIn), at (cents, rOut) }, n > 40 ? 1.2f : 2.0f);
            const float dot = n > 40 ? 3.0f : (n > 24 ? 5.0f : 7.0f);
            const auto p = at (cents, rOut);
            if (lit[(size_t) d])
            {
                g.setColour (c::copper.withAlpha (0.28f));
                g.fillEllipse (juce::Rectangle<float> (dot * 3.4f, dot * 3.4f).withCentre (p));
            }
            g.setColour (lit[(size_t) d] ? c::copperSoft : col);
            g.fillEllipse (juce::Rectangle<float> (dot, dot).withCentre (p));
            if (labels)
            {
                g.setColour (lit[(size_t) d] ? swtd::colours::text : textMuted);
                g.setFont (mono (n > 13 ? 11.0f : 12.5f));
                const auto lp = at (cents, R * 0.56f);
                g.drawText (juce::String (cents, cents == std::floor (cents) ? 0 : 1), juce::Rectangle<float> (58, 16).withCentre (lp), juce::Justification::centred);
            }
        }

        // Centre: number of notes and the period.
        g.setColour (swtd::colours::text);
        g.setFont (bold (40.0f));
        g.drawText (juce::String (n), juce::Rectangle<float> (120, 44).withCentre ({ ctr.x, ctr.y - 12 }), juce::Justification::centred);
        drawLabel (g, n == 1 ? "step" : "notes", juce::Rectangle<int> (120, 16).withCentre ({ (int) ctr.x, (int) ctr.y + 18 }), juce::Justification::centred);
        g.setColour (textMuted);
        g.setFont (mono (12.0f));
        const juce::String per = octave ? "octave" : (std::abs (period - 1901.955) < 0.01 ? "tritave 3:1" : juce::String (period, 1) + " c");
        g.drawText (per, juce::Rectangle<float> (140, 16).withCentre ({ ctr.x, ctr.y + 36 }), juce::Justification::centred);
    }

    // ---- Keyboard ------------------------------------------------------------------------------
    juce::Rectangle<float> Keyboard::keysArea() const
    {
        return getLocalBounds().toFloat().withTrimmedTop (40.0f);
    }

    juce::Rectangle<float> Keyboard::keyRect (int key, juce::Rectangle<float> area) const
    {
        int whites = 0;
        for (int k = lowKey; k <= highKey; ++k) if (! isBlack (k)) ++whites;
        const float w = area.getWidth() / (float) whites;
        int idx = 0;
        for (int k = lowKey; k < key; ++k) if (! isBlack (k)) ++idx;
        if (! isBlack (key)) return { area.getX() + idx * w, area.getY(), w, area.getHeight() };
        const float bw = w * 0.62f;
        return { area.getX() + idx * w - bw * 0.5f, area.getY(), bw, area.getHeight() * 0.6f };
    }

    int Keyboard::keyAt (juce::Point<float> p) const
    {
        const auto area = keysArea();
        if (! area.contains (p)) return -1;
        for (int k = lowKey; k <= highKey; ++k) if (isBlack (k) && keyRect (k, area).contains (p)) return k;
        for (int k = lowKey; k <= highKey; ++k) if (! isBlack (k) && keyRect (k, area).contains (p)) return k;
        return -1;
    }

    void Keyboard::paint (juce::Graphics& g)
    {
        const auto& t = proc.table();
        const auto area = keysArea();

        // Cents bars: offset of every key from 12-TET, ±50 cents full height.
        auto bars = getLocalBounds().toFloat().withHeight (34.0f);
        g.setColour (inset);
        g.fillRoundedRectangle (bars, 3.0f);
        const float mid = bars.getCentreY();
        g.setColour (c::grid);
        g.drawHorizontalLine ((int) mid, bars.getX(), bars.getRight());
        for (int k = lowKey; k <= highKey; ++k)
        {
            auto kr = keyRect (k, area);
            const float x = kr.getCentreX();
            if (! t.mapped[(size_t) k])
            {
                g.setColour (textOff);
                g.drawLine (x - 3, mid - 3, x + 3, mid + 3, 1.0f);
                g.drawLine (x - 3, mid + 3, x + 3, mid - 3, 1.0f);
                continue;
            }
            double cts = t.centsFromEqual (k);
            if (std::abs (cts) > 50.01) cts -= 100.0 * std::round (cts / 100.0);   // far off: show it from the nearest key
            const float h = (float) juce::jlimit (-1.0, 1.0, cts / 50.0) * (bars.getHeight() * 0.5f - 2.0f);
            const float bw = isBlack (k) ? 3.0f : 4.0f;
            g.setColour ((held[(size_t) k] ? c::copperSoft : (isBlack (k) ? c::copperDim : c::copper)).withAlpha (std::abs (h) < 0.5f ? 0.5f : 1.0f));
            if (std::abs (h) < 0.5f) g.fillRect (x - bw * 0.5f, mid - 0.5f, bw, 1.5f);
            else g.fillRect (juce::Rectangle<float> (x - bw * 0.5f, juce::jmin (mid, mid - h), bw, std::abs (h)));
        }

        // Keys.
        for (int pass = 0; pass < 2; ++pass)
            for (int k = lowKey; k <= highKey; ++k)
            {
                if (isBlack (k) != (pass == 1)) continue;
                auto r = keyRect (k, area).reduced (pass == 0 ? 0.5f : 0.0f, 0.0f);
                const bool on = held[(size_t) k] || k == playing;
                const bool mapped = t.mapped[(size_t) k];
                if (pass == 0)
                {
                    g.setGradientFill (juce::ColourGradient (on ? c::copperSoft : juce::Colour (0xffd9d6d0), r.getX(), r.getY(),
                                                             on ? c::copper : juce::Colour (0xffb9b5ae), r.getX(), r.getBottom(), false));
                    g.fillRoundedRectangle (r.withTrimmedTop (-3.0f), 3.0f);
                    if (! mapped) { g.setColour (juce::Colours::black.withAlpha (0.45f)); g.fillRect (r); }
                    g.setColour (juce::Colour (0xff3a3a3a));
                    g.drawVerticalLine ((int) r.getRight(), r.getY(), r.getBottom());
                    if (k % 12 == 0)
                    {
                        g.setColour (juce::Colour (0xff6b6660));
                        g.setFont (semi (11.5f));
                        g.drawText (noteName (k), r.withTrimmedTop (r.getHeight() - 18), juce::Justification::centred);
                    }
                }
                else
                {
                    g.setGradientFill (juce::ColourGradient (on ? c::copper : juce::Colour (0xff26282b), r.getX(), r.getY(),
                                                             on ? c::copperEdge : juce::Colour (0xff111213), r.getX(), r.getBottom(), false));
                    g.fillRoundedRectangle (r, 2.5f);
                    g.setColour (juce::Colours::white.withAlpha (on ? 0.2f : 0.08f));
                    g.drawLine (r.getX() + 2, r.getBottom() - 4, r.getRight() - 2, r.getBottom() - 4, 1.0f);
                    if (! mapped) { g.setColour (juce::Colours::black.withAlpha (0.5f)); g.fillRoundedRectangle (r, 2.5f); }
                }
                if (k == hover && ! on)
                {
                    g.setColour (c::copper.withAlpha (0.18f));
                    g.fillRect (r);
                }
            }
        g.setColour (border);
        g.drawRect (area);
    }

    void Keyboard::mouseDown (const juce::MouseEvent& e)
    {
        const int k = keyAt (e.position);
        if (k < 0) return;
        const auto area = keysArea();
        const auto r = keyRect (k, area);
        const int vel = juce::jlimit (30, 127, (int) (40 + 87 * (e.position.y - r.getY()) / r.getHeight()));
        playing = k;
        proc.playKey (k, vel);
        repaint();
    }

    void Keyboard::mouseDrag (const juce::MouseEvent& e)
    {
        const int k = keyAt (e.position);
        if (k == playing) return;
        if (playing >= 0) proc.playKey (playing, 0);
        playing = k;
        if (k >= 0) proc.playKey (k, 90);
        repaint();
    }

    void Keyboard::mouseUp (const juce::MouseEvent&)
    {
        if (playing >= 0) proc.playKey (playing, 0);
        playing = -1;
        repaint();
    }

    void Keyboard::mouseMove (const juce::MouseEvent& e)
    {
        const int k = keyAt (e.position);
        if (k == hover) return;
        hover = k;
        if (onHover) onHover (k);
        repaint();
    }

    void Keyboard::mouseExit (const juce::MouseEvent&)
    {
        hover = -1;
        if (onHover) onHover (-1);
        repaint();
    }

    // ---- Library -------------------------------------------------------------------------------
    LibraryList::LibraryList (Processor& p) : proc (p)
    {
        juce::String cat;
        const auto& lib = library();
        for (int i = 0; i < (int) lib.size(); ++i)
        {
            if (cat != juce::String (lib[(size_t) i].category))
            {
                cat = lib[(size_t) i].category;
                rows.push_back ({ true, cat, -1 });
            }
            rows.push_back ({ false, juce::String (lib[(size_t) i].scale.name), i });
        }
    }

    int LibraryList::preferredHeight() const
    {
        int h = 4;
        for (auto& r : rows) h += r.header ? headH : rowH;
        return h;
    }

    int LibraryList::rowAt (int y) const
    {
        int top = 4;
        for (int i = 0; i < (int) rows.size(); ++i)
        {
            const int h = rows[(size_t) i].header ? headH : rowH;
            if (y >= top && y < top + h) return i;
            top += h;
        }
        return -1;
    }

    void LibraryList::paint (juce::Graphics& g)
    {
        const auto currentName = juce::String (proc.scale().name);
        int top = 4;
        for (int i = 0; i < (int) rows.size(); ++i)
        {
            const auto& r = rows[(size_t) i];
            const int h = r.header ? headH : rowH;
            juce::Rectangle<int> b (0, top, getWidth(), h);
            if (r.header)
            {
                drawLabel (g, r.text, b.withTrimmedLeft (10).withTrimmedTop (8), juce::Justification::centredLeft, c::copperDim.brighter (0.4f));
            }
            else
            {
                const bool sel = r.text == currentName;
                if (sel || i == hover)
                {
                    g.setColour (sel ? c::copperWell : key);
                    g.fillRoundedRectangle (b.reduced (4, 1).toFloat(), 4.0f);
                    if (sel) { g.setColour (c::copperEdge); g.drawRoundedRectangle (b.reduced (4, 1).toFloat().reduced (0.5f), 4.0f, 1.0f); }
                }
                g.setColour (sel ? c::copperSoft : swtd::colours::text);
                g.setFont (text (14.5f));
                g.drawText (r.text, b.withTrimmedLeft (16).withTrimmedRight (8), juce::Justification::centredLeft, true);
            }
            top += h;
        }
    }

    void LibraryList::mouseDown (const juce::MouseEvent& e)
    {
        const int i = rowAt (e.y);
        if (i < 0 || rows[(size_t) i].header) return;
        if (onPick) onPick (library()[(size_t) rows[(size_t) i].entry]);
        repaint();
    }

    void LibraryList::mouseMove (const juce::MouseEvent& e)
    {
        const int i = rowAt (e.y);
        const int h = (i >= 0 && ! rows[(size_t) i].header) ? i : -1;
        if (h != hover) { hover = h; repaint(); }
    }
}
