#include "Editor.h"
#include "SwtdKofi.h"   /* (a copy of swtd-common's) */

namespace m1cr0
{
    using namespace ui;
    namespace col = swtd::colours;

    namespace
    {
        void panel (juce::Graphics& g, juce::Rectangle<int> r) { swtd::drawPanel (g, r.toFloat(), 7.0f); }

        juce::String fmtHz (double hz) { return juce::String (hz, hz < 100.0 ? 2 : 1) + " Hz"; }

        juce::String fmtCents (double c)
        {
            if (std::abs (c) < 0.05) return juce::String::fromUTF8 ("\xC2\xB1" "0 c");
            return (c > 0 ? "+" : juce::String::fromUTF8 ("\xE2\x88\x92")) + juce::String (std::abs (c), 1) + " c";
        }
    }

    class Editor::Content : public juce::Component
    {
    public:
        explicit Content (Processor& p, Editor& e)
            : proc (p), editor (e), wheel (p), keyboard (p), list (p),
              root ("Root key", 0, 11, 0), refA ("A4 reference", 4000, 4800, 4400),
              chFrom ("First ch", 1, 16, 1), chTo ("Last ch", 1, 16, 4), monoCh ("Channel", 1, 16, 1),
              bend ("Bend range", 1, 96, 2), device ("SysEx device", 0, 127, 127)
        {
            // Library
            libView.setViewedComponent (&list, false);
            libView.setScrollBarsShown (true, false);
            libView.setScrollBarThickness (8);
            addAndMakeVisible (libView);
            list.onPick = [this] (const LibraryEntry& entry)
            {
                proc.setSlotScale (proc.currentSlot(), entry.scale, entry.category);
                message = {};
            };

            for (auto* b : { &loadScl, &loadKbm, &saveScl, &clearKbm, &sendTuning, &sendSetup, &resetMts })
            {
                b->getProperties().set ("caps", true);
                addAndMakeVisible (*b);
            }
            loadScl.onClick = [this] { chooseFile (false); };
            loadKbm.onClick = [this] { chooseFile (true); };
            saveScl.onClick = [this] { saveFile(); };
            clearKbm.onClick = [this] { proc.setSlotKeyMap (proc.currentSlot(), std::nullopt); message = "Key map cleared: every key plays the next note of the scale."; };
            sendTuning.onClick = [this] { proc.sendTuningNow(); message = "Tuning sent."; };
            sendSetup.onClick = [this]
            {
                proc.sendSetupNow();
                message = proc.hardware().profile == Profile::Mpe ? "MPE on, pitch bend range 48 sent." : "Pitch bend range sent (RPN 0).";
            };
            resetMts.onClick = [this] { proc.mts().resetAndTakeOver(); };
            sendTuning.getProperties().set ("solid", true);

            // Toggles with an LED
            for (auto* b : { &mtsToggle, &listen, &pcSlots })
            {
                b->setClickingTogglesState (false);
                b->getProperties().set ("led", true);
                addAndMakeVisible (*b);
            }
            mtsToggle.onClick = [this] { proc.setMtsEnabled (! proc.mts().isWanted()); };
            listen.onClick = [this]
            {
                if (auto* prm = proc.params.getParameter ("listen")) prm->setValueNotifyingHost (listen.getToggleState() ? 0.0f : 1.0f);
            };
            pcSlots.onClick = [this]
            {
                auto h = proc.hardware();
                h.programChangeSelectsSlot = ! h.programChangeSelectsSlot;
                proc.setHardware (h);
            };
            hostMenuOnRightClick (mtsToggle, "mts");
            addAndMakeVisible (kofi);
            hostMenuOnRightClick (listen, "listen");

            // Tuning steppers
            static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
            root.textFromValue = [] (int v) { return juce::String (names[v]); };
            root.bigStep = 7;
            root.onChange = [this] (int v)
            {
                if (auto* prm = proc.params.getParameter ("root")) prm->setValueNotifyingHost (prm->convertTo0to1 ((float) v));
            };
            root.onRightClick = [this] { hostMenu ("root"); };
            root.setTooltip ("The key that plays the first note of the scale, at its normal pitch.");
            refA.textFromValue = [] (int v) { return juce::String (v / 10.0, 1) + " Hz"; };
            refA.onChange = [this] (int v)
            {
                if (auto* prm = proc.params.getParameter ("refA")) prm->setValueNotifyingHost (prm->convertTo0to1 ((float) v / 10.0f));
            };
            refA.onRightClick = [this] { hostMenu ("refA"); };
            refA.setTooltip ("Concert pitch. 440 is standard, 432 and 415 (baroque) are common too. Shift = steps of 1 Hz.");
            for (auto* s : { &root, &refA, &chFrom, &chTo, &monoCh, &bend, &device }) addAndMakeVisible (*s);

            chFrom.onChange = [this] (int v) { auto h = proc.hardware(); h.firstChannel = v; h.lastChannel = juce::jmax (v, h.lastChannel); proc.setHardware (h); };
            chTo.onChange = [this] (int v) { auto h = proc.hardware(); h.lastChannel = v; h.firstChannel = juce::jmin (v, h.firstChannel); proc.setHardware (h); };
            monoCh.onChange = [this] (int v) { auto h = proc.hardware(); h.monoChannel = v; proc.setHardware (h); };
            bend.onChange = [this] (int v) { auto h = proc.hardware(); h.bendRange = v; proc.setHardware (h); };
            bend.textFromValue = [] (int v) { return juce::String::fromUTF8 ("\xC2\xB1") + juce::String (v) + " st"; };
            bend.setTooltip ("Must match the pitch bend range set on the device.");
            device.textFromValue = [] (int v) { return v == 127 ? juce::String ("All") : juce::String (v); };
            device.onChange = [this] (int v) { auto h = proc.hardware(); h.sysexDevice = v; proc.setHardware (h); };
            device.setTooltip ("SysEx device ID. \"All\" (127) reaches every device; change it only when a device needs its own ID.");

            for (int i = 0; i < (int) Profile::count; ++i) profile.addItem (juce::String::fromUTF8 (profileInfo ((Profile) i).name), i + 1);
            profile.onChange = [this] { proc.setProfile ((Profile) (profile.getSelectedId() - 1)); };
            addAndMakeVisible (profile);

            // Standalone: MIDI devices
            if (proc.isStandalone())
            {
                for (auto* c : { &midiIn, &midiOut })
                {
                    addAndMakeVisible (*c);
                    c->onChange = [this, c] { pickDevice (c == &midiIn); };
                }
                refreshDevices();
            }

            // Slots
            for (int i = 0; i < 8; ++i)
            {
                auto* b = slotButtons.add (new juce::TextButton());
                b->setClickingTogglesState (false);
                b->onClick = [this, i] { proc.selectSlot (i); };
                b->getProperties().set ("plain", true);
                addAndMakeVisible (b);
                hostMenuOnRightClick (*b, "slot");
            }

            keyboard.onHover = [this] (int k) { hoverKey = k; repaint (playInfoArea); };
            addAndMakeVisible (wheel);
            addAndMakeVisible (keyboard);

            refresh (true);
        }

        void refresh (bool full = false)
        {
            // Held keys from every source.
            bool keysChanged = false;
            for (int k = 0; k < 128; ++k)
            {
                const bool d = proc.isKeyDown (k);
                if (d != keyboard.held[(size_t) k]) { keyboard.held[(size_t) k] = d; wheel.held[(size_t) k] = d; keysChanged = true; }
            }
            if (keysChanged) { keyboard.repaint(); wheel.repaint(); }

            const auto& hw = proc.hardware();
            if (full || tuningDirty)
            {
                tuningDirty = false;
                root.setValue ((int) proc.params.getRawParameterValue ("root")->load());
                refA.setValue ((int) std::lround (proc.params.getRawParameterValue ("refA")->load() * 10.0f));
                const bool hasMap = proc.slot (proc.currentSlot()).keyMap.has_value();
                root.setEnabled (! hasMap);
                refA.setEnabled (! hasMap);
                clearKbm.setVisible (hasMap);
                profile.setSelectedId ((int) hw.profile + 1, juce::dontSendNotification);
                chFrom.setValue (hw.firstChannel); chTo.setValue (hw.lastChannel);
                monoCh.setValue (hw.monoChannel); bend.setValue ((int) hw.bendRange); device.setValue (hw.sysexDevice);
                for (int i = 0; i < 8; ++i)
                {
                    auto* b = slotButtons[i];
                    b->setButtonText (juce::String (i + 1) + "  " + shortName (proc.slot (i).scale.name));
                    b->setToggleState (i == proc.currentSlot(), juce::dontSendNotification);
                    b->setTooltip (juce::String (proc.slot (i).scale.name) + (proc.hardware().programChangeSelectsSlot ? "  (program change " + juce::String (i) + ")" : juce::String()));
                }
                pcSlots.setToggleState (hw.programChangeSelectsSlot, juce::dontSendNotification);
                layoutOutput();
                list.repaint();
                wheel.repaint();
                keyboard.repaint();
                repaint();
            }

            const bool listenOn = proc.params.getRawParameterValue ("listen")->load() > 0.5f;
            listen.setToggleState (listenOn, juce::dontSendNotification);

            auto st = proc.mts().status();
            int clients = proc.mts().clients();
            bool registered = proc.mts().isRegistered();
           #if M1CR0_SELFTEST
            // Test builds: show the connected state for screenshots on machines without libMTS.
            if (auto fake = juce::SystemStats::getEnvironmentVariable ("M1CR0_SNAP_MTS_CLIENTS", {}); fake.isNotEmpty())
            { st = MtsMaster::Status::Connected; clients = fake.getIntValue(); registered = true; }
           #endif
            mtsToggle.setToggleState (registered, juce::dontSendNotification);
            resetMts.setVisible (proc.mts().canReset());
            if (st != lastStatus || clients != lastClients)
            {
                lastStatus = st; lastClients = clients;
                repaint (headerArea);
            }
            const int act = proc.midiActivity();
            if (act != lastActivity) { lastActivity = act; activityGlow = 1.0f; }
            else activityGlow *= 0.8f;
            repaint (activityArea);

            if (proc.isStandalone() && ++deviceTick % 45 == 0) refreshDevices();
        }

        void markTuningChanged() { tuningDirty = true; }

        void paint (juce::Graphics& g) override
        {
            swtd::glass::background (g, getLocalBounds().toFloat());

            // Header
            g.setColour (col::brand.withAlpha (0.35f));
            g.fillRect (headerArea.withTop (headerArea.getBottom() - 1));
            swtd::glass::dotText (g, "SWTD AUDIO", { 22.0f, 12.0f, 90.0f, 12.0f }, 9.0f, swtd::glass::VIOLET, juce::Justification::centredLeft);
            {
                // the name in lit dots: M (cyan) 1 (violet) CR (cyan) 0 (violet)
                const float h = 22.0f, cw = 6.0f * h / 8.2f, x = 20.0f, y = 30.0f;
                const char* parts[] = { "M", "1", "CR", "0" };
                float px = x;
                for (int i = 0; i < 4; ++i)
                {
                    const float w = cw * (float) juce::String (parts[i]).length();
                    swtd::glass::dotText (g, parts[i], { px, y, w, h }, h, i % 2 ? swtd::glass::VIOLET : swtd::glass::CYAN, juce::Justification::centredLeft);
                    px += w;
                }
            }
            g.setColour (col::textMuted);
            g.setFont (text (13.5f));
            g.drawText ("microtuning for every synth", 118, 32, 200, 22, juce::Justification::centredLeft);
            g.setColour (col::textOff);
            g.setFont (mono (11.0f));
            g.drawText ("v" JucePlugin_VersionString, 118, 14, 80, 14, juce::Justification::centredLeft);

            if (! proc.isStandalone())
            {
                drawLabel (g, "MIDI out", { 360, 12, 200, 16 });
                g.setColour (col::textMuted);
                g.setFont (text (13.5f));
                g.drawText ("Route this plugin's MIDI output to your synth in the DAW.", 360, 30, 420, 20, juce::Justification::centredLeft);
            }
            else
            {
                drawLabel (g, "MIDI in", midiIn.getBounds().translated (0, -18).withHeight (16));
                drawLabel (g, "MIDI out", midiOut.getBounds().translated (0, -18).withHeight (16));
            }

            // MTS-ESP status next to its toggle
            {
                juce::String s;
                juce::Colour cl = col::textMuted;
                switch (lastStatus)
                {
                    case MtsMaster::Status::Connected:
                        s = lastClients == 1 ? juce::String::fromUTF8 ("Master \xC2\xB7 1 plugin tuned") : juce::String::fromUTF8 ("Master \xC2\xB7 ") + juce::String (lastClients) + " plugins tuned";
                        cl = lastClients > 0 ? col::goodSoft : col::textMuted; break;
                    case MtsMaster::Status::NoLibrary: s = "libMTS not installed (see README)"; cl = col::warn; break;
                    case MtsMaster::Status::OtherMaster: s = "Another MTS-ESP master is active"; cl = col::warn; break;
                    case MtsMaster::Status::Off: s = "Off"; break;
                }
                g.setColour (cl);
                g.setFont (text (13.5f));
                g.drawText (s, mtsStatusArea, juce::Justification::centredLeft, true);
                if (proc.mts().libraryOutdated())
                {
                    g.setColour (col::warn);
                    g.setFont (text (12.0f));
                    g.drawText ("libMTS is old: update it from ODDSound", mtsStatusArea.translated (0, 16), juce::Justification::centredLeft, true);
                }
            }

            // Panels
            for (auto r : { leftPanel, centrePanel, rightPanel, playPanel, slotPanel }) panel (g, r);
            drawLabel (g, "Scale library", leftPanel.reduced (14, 0).withY (leftPanel.getY() + 10).withHeight (18));
            drawLabel (g, "Tuning", rightPanel.reduced (14, 0).withY (rightPanel.getY() + 10).withHeight (18));
            drawLabel (g, "Output", { rightPanel.getX() + 14, outputTop, 200, 18 });
            g.setColour (col::border);
            g.fillRect (rightPanel.getX() + 14, outputTop - 10, rightPanel.getWidth() - 28, 1);
            drawLabel (g, "Slots", slotPanel.withWidth (80).withTrimmedLeft (16));

            // Key map line
            {
                const auto& sl = proc.slot (proc.currentSlot());
                auto r = keymapArea;
                g.setColour (col::textMuted);
                g.setFont (text (13.5f));
                juce::String s = sl.keyMap ? "Key map: " + juce::String (sl.keyMap->name.empty() ? "loaded .kbm" : sl.keyMap->name)
                                           : juce::String ("Key map: every key = next note");
                g.drawText (s, r, juce::Justification::centredLeft, true);
            }

            // Scale info under the wheel
            {
                const auto& sc = proc.scale();
                const auto& sl = proc.slot (proc.currentSlot());
                auto r = infoArea;
                g.setColour (col::text);
                g.setFont (bold (20.0f));
                g.drawText (juce::String (sc.name), r.removeFromTop (26), juce::Justification::centredLeft, true);
                auto desc = r.removeFromTop (40);
                drawWrapped (g, juce::String (sc.description), desc, text (14.0f), col::textMuted);
                g.setFont (mono (12.5f));
                g.setColour (c::copperDim.brighter (0.5f));
                const auto dot = juce::String::fromUTF8 ("  \xC2\xB7  ");
                juce::String facts = sl.category.toUpperCase() + dot + juce::String (sc.size()) + " notes" + dot + "period "
                                   + juce::String (sc.period(), 2) + " c";
                if (! sl.keyMap)
                    facts << dot << "root " << root.textFromValue (root.getValue()) << dot << "A4 " << juce::String (refA.getValue() / 10.0, 1) << " Hz";
                g.drawText (facts, r.removeFromTop (18), juce::Justification::centredLeft, true);
            }

            // Output hint (and warnings)
            {
                const auto& hw = proc.hardware();
                juce::String hint = juce::String::fromUTF8 (profileInfo (hw.profile).hint);
                auto colour = col::textMuted;
                if (! proc.tuningFitsProfile())
                {
                    hint = "This scale doesn't repeat every 12 keys, so the octave form can't carry it. Use the bulk dump, MPE or several channels instead.";
                    colour = col::warn;
                }
                drawWrapped (g, hint, hintArea, text (13.5f), colour);
            }

            // Play row: hover info or the last message
            {
                drawLabel (g, "Play", playInfoArea.withWidth (60));
                auto r = playInfoArea.withTrimmedLeft (60);
                g.setFont (text (14.0f));
                if (hoverKey >= 0)
                {
                    const auto& t = proc.table();
                    juce::String s = noteName (hoverKey) + "   ";
                    if (! t.mapped[(size_t) hoverKey]) s << "not mapped (silent)";
                    else s << fmtHz (equalFreq (hoverKey)) << juce::String::fromUTF8 ("  \xE2\x86\x92  ") << fmtHz (t.freq[(size_t) hoverKey])
                           << "   " << fmtCents (t.centsFromEqual (hoverKey));
                    g.setColour (col::text);
                    g.drawText (s, r, juce::Justification::centredLeft, true);
                }
                else
                {
                    g.setColour (message.isNotEmpty() ? c::copperSoft : col::textOff);
                    g.drawText (message.isNotEmpty() ? message : juce::String ("Click the keys, play your keyboard, or drop .scl / .kbm files anywhere."),
                                r, juce::Justification::centredLeft, true);
                }
            }

            // MIDI activity LED
            drawLabel (g, "Out", activityArea.withTrimmedLeft (14), juce::Justification::centredLeft);
            swtd::drawLed (g, { (float) activityArea.getX() + 5.0f, (float) activityArea.getCentreY() }, 7.0f, c::copper.withAlpha (juce::jmax (0.25f, activityGlow)), activityGlow > 0.1f);
            g.setColour (col::textOff);
            g.setFont (mono (12.0f));
            g.drawText (juce::String (proc.activeVoices()) + " voices", activityArea.withTrimmedLeft (50), juce::Justification::centredLeft);
        }

        void resized() override
        {
            headerArea = { 0, 0, baseW, 64 };
            leftPanel   = { 16, 76, 276, 472 };
            centrePanel = { 304, 76, 560, 472 };
            rightPanel  = { 876, 76, 308, 472 };
            playPanel   = { 16, 560, 1168, 140 };
            slotPanel   = { 16, 712, 1168, 54 };

            // Header
            if (proc.isStandalone())
            {
                midiIn.setBounds (360, 30, 200, 26);
                midiOut.setBounds (572, 30, 200, 26);
            }
            mtsToggle.setBounds (816, 18, 116, 30);
            mtsStatusArea = { 942, 16, 206, 20 };
            kofi.setBounds (1162, 22, 22, 22);
            resetMts.setBounds (942, 38, 72, 20);

            // Library
            auto l = leftPanel.reduced (8, 0);
            auto bottom = l.removeFromBottom (82).reduced (6, 10);
            auto row1 = bottom.removeFromTop (28);
            loadScl.setBounds (row1.removeFromLeft (row1.getWidth() / 2 - 3));
            row1.removeFromLeft (6);
            loadKbm.setBounds (row1);
            bottom.removeFromTop (6);
            saveScl.setBounds (bottom.removeFromTop (28));
            libView.setBounds (l.withTrimmedTop (34));
            list.setBounds (0, 0, libView.getWidth() - 8, list.preferredHeight());

            // Centre
            auto c = centrePanel.reduced (20, 12);
            infoArea = c.removeFromBottom (88);
            wheel.setBounds (c);

            // Right: tuning
            auto r = rightPanel.reduced (14, 0);
            int y = rightPanel.getY() + 34;
            root.setBounds (r.getX(), y, 118, 50);
            refA.setBounds (r.getX() + 128, y, r.getWidth() - 128, 50);
            y += 60;
            keymapArea = { r.getX(), y, r.getWidth() - 72, 26 };
            clearKbm.setBounds (r.getRight() - 64, y + 1, 64, 24);
            y += 46;
            outputTop = y;
            y += 24;
            profile.setBounds (r.getX(), y, r.getWidth(), 30);
            y += 40;
            channelRow = { r.getX(), y, r.getWidth(), 50 };
            y += 60;
            hintArea = { r.getX(), y, r.getWidth(), rightPanel.getBottom() - 52 - y };
            auto buttons = juce::Rectangle<int> (r.getX(), rightPanel.getBottom() - 44, r.getWidth(), 30);
            sendTuning.setBounds (buttons.removeFromLeft (buttons.getWidth() / 2 - 4));
            buttons.removeFromLeft (8);
            sendSetup.setBounds (buttons);
            layoutOutput();

            // Play
            auto p = playPanel.reduced (14, 8);
            auto top = p.removeFromTop (26);
            listen.setBounds (top.removeFromRight (112).withHeight (24));
            top.removeFromRight (12);
            activityArea = top.removeFromRight (150);
            playInfoArea = top;
            p.removeFromTop (4);
            keyboard.setBounds (p);

            // Slots
            auto s = slotPanel.reduced (12, 10).withTrimmedLeft (64);
            pcSlots.setBounds (s.removeFromRight (196));
            s.removeFromRight (10);
            const int w = (s.getWidth() - 7 * 6) / 8;
            for (int i = 0; i < 8; ++i) slotButtons[i]->setBounds (s.getX() + i * (w + 6), s.getY(), w, s.getHeight());
        }

        void loadFiles (const juce::Array<juce::File>& files)
        {
            for (auto& f : files)
            {
                const auto ext = f.getFileExtension().toLowerCase();
                const auto txt = f.loadFileAsString().toStdString();
                if (ext == ".scl")
                {
                    auto res = parseScl (txt, f.getFileNameWithoutExtension().toStdString());
                    if (res.scale) { proc.setSlotScale (proc.currentSlot(), *res.scale, "Custom"); message = "Loaded " + f.getFileName() + " into slot " + juce::String (proc.currentSlot() + 1) + "."; }
                    else message = f.getFileName() + ": " + juce::String (res.error);
                }
                else if (ext == ".kbm")
                {
                    auto res = parseKbm (txt, f.getFileName().toStdString());
                    if (res.keyMap) { proc.setSlotKeyMap (proc.currentSlot(), res.keyMap); message = "Key map " + f.getFileName() + " loaded."; }
                    else message = f.getFileName() + ": " + juce::String (res.error);
                }
                proc.lastFolder = f.getParentDirectory().getFullPathName();
            }
            repaint();
        }

    private:
        void layoutOutput()
        {
            const auto p = proc.hardware().profile;
            const bool mts = p == Profile::MtsBulk || p == Profile::MtsRealtime || p == Profile::MtsOctave1 || p == Profile::MtsOctave2;
            const bool poly = p == Profile::Poly, mono = p == Profile::Mono;
            chFrom.setVisible (poly); chTo.setVisible (poly);
            monoCh.setVisible (mono);
            bend.setVisible (poly || mono);
            device.setVisible (mts);
            sendTuning.setVisible (mts);
            sendSetup.setVisible (poly || mono || p == Profile::Mpe);
            sendSetup.setButtonText (p == Profile::Mpe ? "Send MPE setup" : "Send bend range");

            auto row = channelRow;
            const int gap = 8;
            if (poly)
            {
                const int w = (row.getWidth() - 2 * gap) / 3;
                chFrom.setBounds (row.removeFromLeft (w)); row.removeFromLeft (gap);
                chTo.setBounds (row.removeFromLeft (w)); row.removeFromLeft (gap);
                bend.setBounds (row);
            }
            else if (mono)
            {
                const int w = (row.getWidth() - gap) / 2;
                monoCh.setBounds (row.removeFromLeft (w)); row.removeFromLeft (gap);
                bend.setBounds (row);
            }
            else if (mts) device.setBounds (row.withWidth (140));

            // Buttons: one centred when only one is shown.
            auto buttons = juce::Rectangle<int> (rightPanel.getX() + 14, rightPanel.getBottom() - 44, rightPanel.getWidth() - 28, 30);
            if (mts) sendTuning.setBounds (buttons);
            else sendSetup.setBounds (buttons);
            // Without a row of steppers the hint can start higher.
            const int top = (poly || mono || mts) ? channelRow.getBottom() + 10 : channelRow.getY();
            hintArea = { channelRow.getX(), top, channelRow.getWidth(), buttons.getY() - 8 - top };
            repaint();
        }

        static juce::String shortName (const std::string& n)
        {
            juce::String s (n);
            s = s.upToFirstOccurrenceOf (" (", false, false);
            if (s.length() > 15) s = s.substring (0, 14).trimEnd() + juce::String::fromUTF8 ("\xE2\x80\xA6");
            return s;
        }

        void hostMenu (const juce::String& id)
        {
            auto* ctx = editor.getHostContext();
            auto* prm = proc.params.getParameter (id);
            if (ctx == nullptr || prm == nullptr) return;
            if (auto menu = ctx->getContextMenuForParameter (prm))
                menu->showNativeMenu (editor.getMouseXYRelative());
        }

        struct RightClick : juce::MouseListener
        {
            std::function<void()> fn;
            void mouseDown (const juce::MouseEvent& e) override { if (e.mods.isPopupMenu() && fn) fn(); }
        };
        juce::OwnedArray<RightClick> rightClicks;
        void hostMenuOnRightClick (juce::Component& c, const juce::String& id)
        {
            auto* rc = rightClicks.add (new RightClick());
            rc->fn = [this, id] { hostMenu (id); };
            c.addMouseListener (rc, false);
        }

        void chooseFile (bool kbm)
        {
            chooser = std::make_unique<juce::FileChooser> (kbm ? "Load a keyboard mapping (.kbm)" : "Load a Scala scale (.scl)",
                                                           juce::File (proc.lastFolder), kbm ? "*.kbm" : "*.scl");
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                                  [this] (const juce::FileChooser& fc)
                                  {
                                      if (fc.getResult().existsAsFile()) loadFiles ({ fc.getResult() });
                                  });
        }

        void saveFile()
        {
            const auto& sc = proc.scale();
            auto name = juce::File::createLegalFileName (juce::String (sc.name)) + ".scl";
            chooser = std::make_unique<juce::FileChooser> ("Save the scale as .scl", juce::File (proc.lastFolder).getChildFile (name), "*.scl");
            chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting,
                                  [this] (const juce::FileChooser& fc)
                                  {
                                      auto f = fc.getResult();
                                      if (f == juce::File()) return;
                                      if (f.replaceWithText (juce::String (writeScl (proc.scale())))) message = "Saved " + f.getFileName() + ".";
                                      else message = "Could not write " + f.getFileName() + ".";
                                      repaint();
                                  });
        }

        void refreshDevices()
        {
            auto fill = [] (juce::ComboBox& box, const juce::Array<juce::MidiDeviceInfo>& devs, const juce::String& current,
                            juce::Array<juce::MidiDeviceInfo>& store)
            {
                if (devs == store && box.getNumItems() > 0) return;
                store = devs;
                box.clear (juce::dontSendNotification);
                box.addItem ("None", 1);
                int sel = 1;
                for (int i = 0; i < devs.size(); ++i)
                {
                    box.addItem (devs[i].name, i + 2);
                    if (devs[i].identifier == current) sel = i + 2;
                }
                box.setSelectedId (sel, juce::dontSendNotification);
            };
            fill (midiIn, proc.midiInputs(), proc.midiInputId(), inDevices);
            fill (midiOut, proc.midiOutputs(), proc.midiOutputId(), outDevices);
        }

        void pickDevice (bool input)
        {
            auto& box = input ? midiIn : midiOut;
            auto& devs = input ? inDevices : outDevices;
            const int idx = box.getSelectedId() - 2;
            const auto id = juce::isPositiveAndBelow (idx, devs.size()) ? devs[idx].identifier : juce::String();
            if (input) proc.openMidiInput (id); else proc.openMidiOutput (id);
            if (id.isNotEmpty() && (input ? proc.midiInputId() : proc.midiOutputId()).isEmpty())
                message = "Could not open " + box.getText() + ". Is another app using it?";
            else message = {};
            repaint();
        }

        Processor& proc;
        Editor& editor;
        ScaleWheel wheel;
        Keyboard keyboard;
        LibraryList list;
        juce::Viewport libView;

        juce::TextButton loadScl { "Load .scl" }, loadKbm { "Load .kbm" }, saveScl { "Save as .scl" }, clearKbm { "Clear" },
                         sendTuning { "Send tuning" }, sendSetup { "Send bend range" }, resetMts { "Reset" },
                         mtsToggle { "MTS-ESP" }, listen { "Listen" }, pcSlots { "Prog change = slot" };
        swtd::KofiButton kofi;   /* right end of the header, on the MTS-ESP button's height */
        Stepper root, refA, chFrom, chTo, monoCh, bend, device;
        juce::ComboBox profile, midiIn, midiOut;
        juce::Array<juce::MidiDeviceInfo> inDevices, outDevices;
        juce::OwnedArray<juce::TextButton> slotButtons;
        std::unique_ptr<juce::FileChooser> chooser;

        juce::Rectangle<int> headerArea, leftPanel, centrePanel, rightPanel, playPanel, slotPanel;
        juce::Rectangle<int> infoArea, keymapArea, channelRow, hintArea, playInfoArea, activityArea, mtsStatusArea;
        int outputTop = 0;
        juce::String message;
        int hoverKey = -1, lastActivity = 0, lastClients = -1, deviceTick = 0;
        float activityGlow = 0.0f;
        MtsMaster::Status lastStatus = MtsMaster::Status::Off;
        bool tuningDirty = true;
    };

    // ---------------------------------------------------------------------------------------------
    Editor::Editor (Processor& p) : AudioProcessorEditor (p), proc (p)
    {
        setLookAndFeel (&look);
        juce::LookAndFeel::setDefaultLookAndFeel (&look);

        juce::PropertiesFile::Options o;
        o.applicationName = "M1CR0";
        o.folderName = "SWTD AUDIO";
        o.filenameSuffix = ".settings";
        o.osxLibrarySubFolder = "Application Support";
        settings = std::make_unique<juce::PropertiesFile> (o);

        content = std::make_unique<Content> (p, *this);
        content->setBounds (0, 0, baseW, baseH);
        addAndMakeVisible (*content);

        proc.onTuningChanged = [this] { if (content) content->markTuningChanged(); };

        setResizable (true, true);
        if (auto* c = getConstrainer())
        {
            c->setFixedAspectRatio ((double) baseW / baseH);
            c->setSizeLimits (baseW * 6 / 10, baseH * 6 / 10, baseW * 2, baseH * 2);
        }
        double scale = settings->getDoubleValue ("uiScale", 0.0);
        if (scale <= 0.0)
        {
            // First start: fit the screen.
            scale = 1.0;
            if (auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
                scale = juce::jlimit (0.6, 1.0, juce::jmin ((d->userArea.getWidth() - 80) / (double) baseW, (d->userArea.getHeight() - 120) / (double) baseH));
        }
        scale = juce::jlimit (0.6, 2.0, scale);
       #if M1CR0_SELFTEST
        if (auto s = juce::SystemStats::getEnvironmentVariable ("M1CR0_UI_SCALE", {}).getDoubleValue(); s > 0.1) scale = s;
       #endif
        setSize ((int) std::lround (baseW * scale), (int) std::lround (baseH * scale));
        startTimerHz (20);
    }

    Editor::~Editor()
    {
        stopTimer();
        proc.onTuningChanged = nullptr;
        settings->setValue ("uiScale", (double) getWidth() / baseW);   // size is kept for next time
        settings->saveIfNeeded();
        content = nullptr;
        juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
        setLookAndFeel (nullptr);
    }

    void Editor::paint (juce::Graphics& g) { swtd::glass::background (g, getLocalBounds().toFloat()); }

    void Editor::resized()
    {
        const float s = (float) getWidth() / (float) baseW;
        content->setTransform (juce::AffineTransform::scale (s));
    }

    void Editor::timerCallback()
    {
        content->refresh();
       #if M1CR0_SELFTEST
        // Test builds: set up a state from the environment, write a snapshot, quit.
        static int ticks = 0;
        const auto snap = juce::SystemStats::getEnvironmentVariable ("M1CR0_SNAP", {});
        if (snap.isEmpty()) return;
        ++ticks;
        if (ticks == 2)
        {
            auto env = [] (const char* k) { return juce::SystemStats::getEnvironmentVariable (k, {}); };
            if (env ("M1CR0_SNAP_SLOT").isNotEmpty()) proc.selectSlot (env ("M1CR0_SNAP_SLOT").getIntValue());
            if (env ("M1CR0_SNAP_PROFILE").isNotEmpty()) proc.setProfile ((Profile) env ("M1CR0_SNAP_PROFILE").getIntValue());
            if (env ("M1CR0_SNAP_SCALE").isNotEmpty())
                for (auto& e : library())
                    if (juce::String (e.scale.name) == env ("M1CR0_SNAP_SCALE")) proc.setSlotScale (proc.currentSlot(), e.scale, e.category);
            for (auto k : juce::StringArray::fromTokens (env ("M1CR0_SNAP_KEYS"), ",", {}))
                if (k.isNotEmpty()) proc.playKey (k.getIntValue(), 100);
        }
        if (ticks == 14)
        {
            const float scale = (float) juce::jmax (1.0, juce::SystemStats::getEnvironmentVariable ("M1CR0_SNAP_ZOOM", "1").getDoubleValue());
            auto img = content->createComponentSnapshot (content->getLocalBounds(), true, scale);
            juce::File f (snap);
            f.deleteFile();
            juce::FileOutputStream out (f);
            juce::PNGImageFormat().writeImageToStream (img, out);
            out.flush();
            if (auto* app = juce::JUCEApplicationBase::getInstance()) app->systemRequestedQuit();
        }
       #endif
    }

    bool Editor::isInterestedInFileDrag (const juce::StringArray& files)
    {
        for (auto& f : files)
            if (f.endsWithIgnoreCase (".scl") || f.endsWithIgnoreCase (".kbm")) return true;
        return false;
    }

    void Editor::filesDropped (const juce::StringArray& files, int, int)
    {
        juce::Array<juce::File> fs;
        for (auto& f : files) fs.add (juce::File (f));
        content->loadFiles (fs);
    }
}
