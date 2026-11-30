#include "Processor.h"
#include "Editor.h"

namespace m1cr0
{
    const ProfileInfo& profileInfo (Profile p)
    {
        static const ProfileInfo infos[] = {
            { "Plugins only (MTS-ESP)",
              "Tunes every MTS-ESP plugin in your DAW (Surge, Vital, Pigments, u-he and many more). MIDI passes through untouched." },
            { "MIDI Tuning \xE2\x80\x93 bulk dump",
              "For hardware with MIDI Tuning Standard. Sends the whole 128-note table as one SysEx. Allow SysEx on the device and pick its tuning slot if it has several." },
            { "MIDI Tuning \xE2\x80\x93 real-time",
              "For hardware with MIDI Tuning Standard real-time changes: the new tuning lands while notes are still held." },
            { "MIDI Tuning \xE2\x80\x93 octave (\xC2\xB1" "64 c)",
              "For devices that only take one offset per note name (the 1-byte scale/octave form). Works with 12-note scales." },
            { "MIDI Tuning \xE2\x80\x93 octave (\xC2\xB1" "100 c)",
              "Same as the octave form, with finer steps (2-byte). Works with 12-note scales." },
            { "MPE synth",
              "Every note gets its own channel (2\xE2\x80\x93" "16) and is bent to the exact pitch. Turn MPE on at the synth, pitch bend range 48. SEND MPE SETUP does that for synths that accept it." },
            { "Multitimbral / several synths",
              "Every note gets the next free channel of the range and is bent to the exact pitch. Set every part (or synth) to the same sound, one channel each, with the same pitch bend range as here. Polyphony = number of channels." },
            { "Mono synth",
              "One channel, last note wins, bent to the exact pitch. Set the synth's pitch bend range to the same value as here (2 is the usual default)." },
        };
        return infos[juce::jlimit (0, (int) Profile::count - 1, (int) p)];
    }

    namespace
    {
        const juce::StringArray rootNames { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };

        juce::AudioProcessorValueTreeState::ParameterLayout makeLayout()
        {
            using namespace juce;
            AudioProcessorValueTreeState::ParameterLayout l;
            l.add (std::make_unique<AudioParameterInt> (ParameterID { "slot", 1 }, "Scale slot", 1, 8, 1));
            l.add (std::make_unique<AudioParameterChoice> (ParameterID { "root", 1 }, "Root key", rootNames, 0));
            l.add (std::make_unique<AudioParameterFloat> (ParameterID { "refA", 1 }, "A4 reference",
                                                          NormalisableRange<float> (400.0f, 480.0f, 0.01f), 440.0f,
                                                          AudioParameterFloatAttributes().withLabel ("Hz")));
            l.add (std::make_unique<AudioParameterBool> (ParameterID { "listen", 1 }, "Listen", false));
            l.add (std::make_unique<AudioParameterBool> (ParameterID { "mts", 1 }, "MTS-ESP master", true));
            return l;
        }

        Scale libraryScale (const std::string& name)
        {
            for (auto& e : library())
                if (e.scale.name == name) return e.scale;
            return equalDivision (12, 1200.0, "12-TET (standard)");
        }

        juce::String libraryCategory (const std::string& name)
        {
            for (auto& e : library())
                if (e.scale.name == name) return e.category;
            return "Western";
        }

        bool isMtsProfile (Profile p)
        {
            return p == Profile::MtsBulk || p == Profile::MtsRealtime || p == Profile::MtsOctave1 || p == Profile::MtsOctave2;
        }

        Msg toMsg (const juce::MidiMessage& m)
        {
            Msg x;
            x.size = juce::jmin (3, m.getRawDataSize());
            for (int i = 0; i < x.size; ++i) x.b[i] = m.getRawData()[i];
            return x;
        }
    }

    // --------------------------------------------------------------------------------------------
    class Processor::StandaloneMidi : public juce::MidiInputCallback
    {
    public:
        explicit StandaloneMidi (Processor& p) : owner (p) {}
        ~StandaloneMidi() override { closeInput(); }

        bool openInput (const juce::String& id)
        {
            closeInput();
            if (id.isEmpty()) return true;
            input = juce::MidiInput::openDevice (id, this);
            if (input == nullptr) return false;
            input->start();
            return true;
        }

        bool openOutput (const juce::String& id)
        {
            const juce::ScopedLock sl (outLock);
            output.reset();
            if (id.isEmpty()) return true;
            output = juce::MidiOutput::openDevice (id);
            return output != nullptr;
        }

        void closeInput()
        {
            if (input != nullptr) input->stop();
            input.reset();
        }

        void send (const std::vector<Msg>& msgs, const std::vector<Bytes>& sys)
        {
            const juce::ScopedLock sl (outLock);
            if (output == nullptr) return;
            for (auto& s : sys) output->sendMessageNow (juce::MidiMessage (s.data(), (int) s.size()));
            for (auto& m : msgs) output->sendMessageNow (juce::MidiMessage (m.b, m.size));
        }

        void handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage& m) override
        {
            std::vector<Msg> out;
            std::vector<Bytes> sys;
            owner.handleIncoming (m, out, sys, true);
            send (out, sys);
            owner.activity += (int) (out.size() + sys.size());
        }

    private:
        Processor& owner;
        std::unique_ptr<juce::MidiInput> input;
        std::unique_ptr<juce::MidiOutput> output;
        juce::CriticalSection outLock;
    };

    // --------------------------------------------------------------------------------------------
    Processor::Processor()
        : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
          params (*this, nullptr, "M1CR0", makeLayout())
    {
        const char* defaults[] = { "12-TET (standard)", "Just Intonation", "Werckmeister III", "Maqam Rast (on C)",
                                   "24-EDO quarter tones", "19-EDO", "Slendro (5 equal)", "Bohlen-Pierce" };
        for (int i = 0; i < 8; ++i)
        {
            slots[(size_t) i].scale = libraryScale (defaults[i]);
            slots[(size_t) i].category = libraryCategory (defaults[i]);
        }
        for (auto& k : keysDown) k = false;

        for (auto* id : { "slot", "root", "refA", "mts" }) params.addParameterListener (id, this);

        if (isStandalone()) standaloneMidi = std::make_unique<StandaloneMidi> (*this);

        pendingSettings = retunerSettings();
        master.setEnabled (true);
        rebuild();
        startTimerHz (30);
    }

    Processor::~Processor()
    {
        stopTimer();
        for (auto* id : { "slot", "root", "refA", "mts" }) params.removeParameterListener (id, this);
        if (standaloneMidi != nullptr)
        {
            // Let go of held notes on the device.
            std::vector<Msg> out;
            {
                const juce::ScopedLock sl (pathLock);
                retuner.allNotesOff (out);
            }
            standaloneMidi->send (out, {});
            standaloneMidi.reset();
        }
        master.setEnabled (false);
    }

    bool Processor::isBusesLayoutSupported (const BusesLayout& l) const
    {
        const auto out = l.getMainOutputChannelSet();
        return out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
    }

    void Processor::prepareToPlay (double sampleRate, int)
    {
        preview.prepare (sampleRate);
        previewTable = current;
    }

    int Processor::currentSlot() const
    {
        return juce::jlimit (0, 7, (int) params.getRawParameterValue ("slot")->load() - 1);
    }

    void Processor::selectSlot (int i)
    {
        if (auto* p = params.getParameter ("slot"))
            p->setValueNotifyingHost (p->convertTo0to1 ((float) (juce::jlimit (0, 7, i) + 1)));
    }

    void Processor::setSlotScale (int i, const Scale& s, const juce::String& category)
    {
        auto& sl = slots[(size_t) juce::jlimit (0, 7, i)];
        sl.scale = s;
        sl.category = category;
        if (i == currentSlot()) rebuild();
    }

    void Processor::setSlotKeyMap (int i, std::optional<KeyMap> k)
    {
        slots[(size_t) juce::jlimit (0, 7, i)].keyMap = std::move (k);
        if (i == currentSlot()) rebuild();
    }

    void Processor::setMtsEnabled (bool on)
    {
        if (auto* p = params.getParameter ("mts")) p->setValueNotifyingHost (on ? 1.0f : 0.0f);
    }

    Retuner::Settings Processor::retunerSettings() const
    {
        Retuner::Settings s;
        switch (hw.profile)
        {
            case Profile::Mpe:
                s.mode = OutMode::Channels;
                s.firstChannel = 1; s.lastChannel = 15; s.masterChannel = 0;
                s.bendRange = 48.0;
                s.forwardCCsToAll = false;   // MPE: global CCs on the master channel
                break;
            case Profile::Poly:
                s.mode = OutMode::Channels;
                s.firstChannel = hw.firstChannel - 1; s.lastChannel = hw.lastChannel - 1; s.masterChannel = hw.firstChannel - 1;
                s.bendRange = hw.bendRange;
                s.forwardCCsToAll = true;
                break;
            case Profile::Mono:
                s.mode = OutMode::Mono;
                s.firstChannel = s.lastChannel = s.masterChannel = hw.monoChannel - 1;
                s.bendRange = hw.bendRange;
                break;
            default:
                s.mode = OutMode::Through;
                break;
        }
        return s;
    }

    bool Processor::profileNeeds12() const
    {
        return hw.profile == Profile::MtsOctave1 || hw.profile == Profile::MtsOctave2;
    }

    void Processor::setHardware (const HardwareSettings& h)
    {
        hw = h;
        hw.firstChannel = juce::jlimit (1, 16, hw.firstChannel);
        hw.lastChannel = juce::jlimit (hw.firstChannel, 16, hw.lastChannel);
        hw.monoChannel = juce::jlimit (1, 16, hw.monoChannel);
        hw.bendRange = juce::jlimit (1.0, 96.0, hw.bendRange);
        {
            const juce::SpinLock::ScopedLockType sl (lock);
            pendingSettings = retunerSettings();
            pendingSettingsFlag = true;
        }
        programChangeSelects = hw.programChangeSelectsSlot;
        if (isMtsProfile (hw.profile)) queueSysex();
        if (onTuningChanged) onTuningChanged();
    }

    void Processor::setProfile (Profile p)
    {
        auto h = hw;
        if (p == Profile::Poly && h.profile != Profile::Poly) { h.firstChannel = 1; h.lastChannel = 4; h.bendRange = 2.0; }
        if (p == Profile::Mono && h.profile != Profile::Mono) { h.monoChannel = 1; h.bendRange = 2.0; }
        h.profile = p;
        setHardware (h);
    }

    void Processor::queueSysex()
    {
        std::vector<Bytes> sys;
        switch (hw.profile)
        {
            case Profile::MtsBulk:     sys.push_back (sysex::bulkDump (current, 0, hw.sysexDevice)); break;
            case Profile::MtsRealtime: sys = sysex::singleNoteChange (current, 0, hw.sysexDevice); break;
            case Profile::MtsOctave1:  if (current.repeatsEvery12()) sys.push_back (sysex::octave1Byte (current, true, hw.sysexDevice)); break;
            case Profile::MtsOctave2:  if (current.repeatsEvery12()) sys.push_back (sysex::octave2Byte (current, true, hw.sysexDevice)); break;
            default: return;
        }
        const juce::SpinLock::ScopedLockType sl (lock);
        pendingSysex.clear();   // only the newest tuning matters
        for (auto& s : sys) pendingSysex.push_back (std::move (s));
    }

    void Processor::sendTuningNow() { queueSysex(); }

    void Processor::sendSetupNow()
    {
        std::vector<Msg> out;
        switch (hw.profile)
        {
            case Profile::Mpe:
                mpeConfigMessages (0, 15, out);
                for (int ch = 1; ch < 16; ++ch) bendRangeMessages (ch, 48.0, out);
                break;
            case Profile::Poly:
                for (int ch = hw.firstChannel - 1; ch < hw.lastChannel; ++ch) bendRangeMessages (ch, hw.bendRange, out);
                break;
            case Profile::Mono:
                bendRangeMessages (hw.monoChannel - 1, hw.bendRange, out);
                break;
            default:
                return;
        }
        const juce::SpinLock::ScopedLockType sl (lock);
        for (auto& m : out) pendingOut.push_back (m);
    }

    void Processor::rebuild()
    {
        const auto& sl = slots[(size_t) currentSlot()];
        const int root = (int) params.getRawParameterValue ("root")->load();
        const double refA = params.getRawParameterValue ("refA")->load();
        current = sl.keyMap ? buildTable (sl.scale, *sl.keyMap) : buildTable (sl.scale, root, refA);
        current.name = sl.scale.name;

        // MTS-ESP: unmapped keys get the next lower mapped pitch (as the library asks).
        auto forMts = current;
        double last = -1.0;
        for (int n = 0; n < 128; ++n)
        {
            if (forMts.mapped[(size_t) n]) last = forMts.freq[(size_t) n];
            else if (last > 0.0) forMts.freq[(size_t) n] = last;
        }
        master.setTuning (forMts, juce::String (sl.scale.name), sl.scale.period());

        {
            const juce::SpinLock::ScopedLockType l (lock);
            pendingTable = current;
            pendingTableFlag = true;
        }
        if (isMtsProfile (hw.profile)) queueSysex();
        if (onTuningChanged) onTuningChanged();
    }

    void Processor::parameterChanged (const juce::String&, float)
    {
        triggerAsyncUpdate();
    }

    void Processor::handleAsyncUpdate()
    {
        const int req = requestedSlot.exchange (-1);
        if (req >= 0 && req != currentSlot())
        {
            selectSlot (req);   // calls back into parameterChanged → another async round
            return;
        }
        const bool wantMts = params.getRawParameterValue ("mts")->load() > 0.5f;
        if (wantMts != master.isWanted()) master.setEnabled (wantMts);
        rebuild();
    }

    void Processor::timerCallback()
    {
        static int tick = 0;
        if (++tick % 30 == 0) master.poll();

        if (standaloneMidi != nullptr)
        {
            std::vector<Msg> out;
            std::vector<Bytes> sys;
            {
                const juce::ScopedLock sl (pathLock);
                applyPending (out, sys);
                voicesShown = retuner.activeVoices();
            }
            if (! out.empty() || ! sys.empty())
            {
                sendToDevice (out, sys);
            }
        }
    }

    void Processor::applyPending (std::vector<Msg>& out, std::vector<Bytes>& sys)
    {
        // Called with pathLock held.
        TuningTable t;
        Retuner::Settings s;
        bool newTable = false, newSettings = false;
        {
            const juce::SpinLock::ScopedTryLockType sl (lock);
            if (! sl.isLocked()) return;   // try again on the next call
            if (pendingSettingsFlag) { s = pendingSettings; newSettings = true; pendingSettingsFlag = false; }
            if (pendingTableFlag) { t = pendingTable; newTable = true; pendingTableFlag = false; }
            for (auto& b : pendingSysex) sys.push_back (std::move (b));
            pendingSysex.clear();
            for (auto& m : pendingOut) out.push_back (m);
            pendingOut.clear();
        }
        // SysEx first, so the device is retuned before notes arrive.
        if (newSettings) retuner.setSettings (s, out);
        if (newTable) retuner.setTuning (t, out);
    }

    void Processor::sendToDevice (const std::vector<Msg>& out, const std::vector<Bytes>& sys)
    {
        if (standaloneMidi != nullptr) standaloneMidi->send (out, sys);
        activity += (int) (out.size() + sys.size());
    }

    void Processor::handleIncoming (const juce::MidiMessage& m, std::vector<Msg>& out, std::vector<Bytes>& sys, bool)
    {
        if (m.isSysEx() || m.getRawDataSize() > 3) return;

        if (m.isNoteOn()) keysDown[(size_t) m.getNoteNumber()] = true;
        else if (m.isNoteOff()) keysDown[(size_t) m.getNoteNumber()] = false;

        if (m.isNoteOnOrOff())
        {
            const juce::SpinLock::ScopedLockType pl (previewLock);
            if (previewEvents.size() < 512)
                previewEvents.push_back ({ m.getNoteNumber(), m.isNoteOn() ? m.getVelocity() : 0 });
        }

        if (programChangeSelects && m.isProgramChange() && m.getProgramChangeNumber() < 8)
        {
            requestedSlot = m.getProgramChangeNumber();
            triggerAsyncUpdate();
            return;
        }

        const juce::ScopedLock sl (pathLock);
        applyPending (out, sys);
        retuner.process (toMsg (m), out);
        voicesShown = retuner.activeVoices();
    }

    void Processor::playKey (int key, int velocity)
    {
        const auto m = velocity > 0 ? juce::MidiMessage::noteOn (1, key, (juce::uint8) velocity)
                                    : juce::MidiMessage::noteOff (1, key);
        if (standaloneMidi != nullptr)
        {
            std::vector<Msg> out;
            std::vector<Bytes> sys;
            handleIncoming (m, out, sys, true);
            sendToDevice (out, sys);
            return;
        }
        const juce::SpinLock::ScopedLockType sl (lock);
        pendingKeys.push_back ({ key, velocity });
    }

    void Processor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
    {
        juce::ScopedNoDenormals nd;
        buffer.clear();

        if (standaloneMidi != nullptr)
        {
            midi.clear();   // the standalone app talks to its MIDI devices directly
        }
        else
        {
            juce::MidiBuffer result;
            std::vector<Msg> out;
            std::vector<Bytes> sys;
            out.reserve (64);

            std::vector<std::pair<int, int>> keys;
            {
                const juce::SpinLock::ScopedTryLockType sl (lock);
                if (sl.isLocked()) keys.swap (pendingKeys);
            }

            auto flush = [&] (int pos)
            {
                for (auto& s : sys) result.addEvent (s.data(), (int) s.size(), pos);
                for (auto& m : out) result.addEvent (m.b, m.size, pos);
                activity += (int) (out.size() + sys.size());
                out.clear();
                sys.clear();
            };

            {
                const juce::ScopedLock pl (pathLock);
                applyPending (out, sys);
            }
            flush (0);

            for (auto [key, vel] : keys)
            {
                handleIncoming (vel > 0 ? juce::MidiMessage::noteOn (1, key, (juce::uint8) vel) : juce::MidiMessage::noteOff (1, key), out, sys, false);
                flush (0);
            }
            for (const auto meta : midi)
            {
                const auto m = meta.getMessage();
                if (m.isSysEx()) { result.addEvent (m, meta.samplePosition); continue; }  // pass SysEx on
                handleIncoming (m, out, sys, false);
                flush (meta.samplePosition);
            }
            midi.swapWith (result);
        }

        // LISTEN
        {
            const juce::SpinLock::ScopedTryLockType pl (previewLock);
            const bool listen = params.getRawParameterValue ("listen")->load() > 0.5f;
            if (pl.isLocked())
            {
                for (auto [key, vel] : previewEvents)
                {
                    if (vel > 0 && listen) preview.noteOn (key, vel, previewTable);
                    else preview.noteOff (key);
                }
                previewEvents.clear();
            }
            if (! listen) preview.allOff();
        }
        {
            const juce::ScopedTryLock tl (pathLock);
            if (tl.isLocked() && retuner.getTuning().freq != previewTable.freq)
            {
                previewTable = retuner.getTuning();
                preview.retune (previewTable);
            }
        }
        auto* l = buffer.getWritePointer (0);
        auto* r = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) : l;
        if (r == l)
        {
            std::vector<float> tmp ((size_t) buffer.getNumSamples(), 0.0f);
            preview.render (l, tmp.data(), buffer.getNumSamples());
        }
        else preview.render (l, r, buffer.getNumSamples());
    }

    // ---- State ---------------------------------------------------------------------------------
    void Processor::getStateInformation (juce::MemoryBlock& dest)
    {
        juce::XmlElement root ("M1CR0");
        root.setAttribute ("version", JucePlugin_VersionString);
        root.addChildElement (params.copyState().createXml().release());

        auto* xs = root.createNewChildElement ("SLOTS");
        for (int i = 0; i < 8; ++i)
        {
            auto& s = slots[(size_t) i];
            auto* e = xs->createNewChildElement ("SLOT");
            e->setAttribute ("name", juce::String (s.scale.name));
            e->setAttribute ("category", s.category);
            e->setAttribute ("scl", juce::String (writeScl (s.scale)));
            if (s.keyMap)
            {
                const auto& k = *s.keyMap;
                juce::String kbm;
                kbm << k.size << "\n" << k.firstNote << "\n" << k.lastNote << "\n" << k.middleNote << "\n"
                    << k.referenceNote << "\n" << juce::String (k.referenceFreq, 6) << "\n" << k.octaveDegree << "\n";
                for (int d : k.map) kbm << (d < 0 ? juce::String ("x") : juce::String (d)) << "\n";
                e->setAttribute ("kbm", kbm);
                e->setAttribute ("kbmName", juce::String (k.name));
            }
        }
        auto* h = root.createNewChildElement ("HARDWARE");
        h->setAttribute ("profile", (int) hw.profile);
        h->setAttribute ("first", hw.firstChannel);
        h->setAttribute ("last", hw.lastChannel);
        h->setAttribute ("mono", hw.monoChannel);
        h->setAttribute ("bend", hw.bendRange);
        h->setAttribute ("pc", hw.programChangeSelectsSlot);
        h->setAttribute ("device", hw.sysexDevice);
        h->setAttribute ("midiIn", inputId);
        h->setAttribute ("midiOut", outputId);
        root.setAttribute ("folder", lastFolder);
        copyXmlToBinary (root, dest);
    }

    void Processor::setStateInformation (const void* data, int size)
    {
        auto xml = getXmlFromBinary (data, size);
        if (xml == nullptr || ! xml->hasTagName ("M1CR0")) return;

        if (auto* p = xml->getChildByName (params.state.getType()))
            params.replaceState (juce::ValueTree::fromXml (*p));

        if (auto* xs = xml->getChildByName ("SLOTS"))
        {
            int i = 0;
            for (auto* e : xs->getChildIterator())
            {
                if (i >= 8) break;
                auto r = parseScl (e->getStringAttribute ("scl").toStdString(), e->getStringAttribute ("name").toStdString());
                if (r.scale) { slots[(size_t) i].scale = *r.scale; slots[(size_t) i].category = e->getStringAttribute ("category", "Custom"); }
                slots[(size_t) i].keyMap.reset();
                if (e->hasAttribute ("kbm"))
                {
                    auto k = parseKbm (e->getStringAttribute ("kbm").toStdString(), e->getStringAttribute ("kbmName").toStdString());
                    if (k.keyMap) slots[(size_t) i].keyMap = k.keyMap;
                }
                ++i;
            }
        }
        if (auto* h = xml->getChildByName ("HARDWARE"))
        {
            HardwareSettings n;
            n.profile = (Profile) juce::jlimit (0, (int) Profile::count - 1, h->getIntAttribute ("profile", 0));
            n.firstChannel = h->getIntAttribute ("first", 1);
            n.lastChannel = h->getIntAttribute ("last", 4);
            n.monoChannel = h->getIntAttribute ("mono", 1);
            n.bendRange = h->getDoubleAttribute ("bend", 2.0);
            n.programChangeSelectsSlot = h->getBoolAttribute ("pc", false);
            n.sysexDevice = juce::jlimit (0, 127, h->getIntAttribute ("device", 127));
            setHardware (n);
            if (standaloneMidi != nullptr)
            {
                openMidiInput (h->getStringAttribute ("midiIn"));
                openMidiOutput (h->getStringAttribute ("midiOut"));
            }
        }
        lastFolder = xml->getStringAttribute ("folder");
        master.setEnabled (params.getRawParameterValue ("mts")->load() > 0.5f);
        rebuild();
    }

    void Processor::openMidiInput (const juce::String& id)
    {
        if (standaloneMidi == nullptr) return;
        inputId = standaloneMidi->openInput (id) ? id : juce::String();
    }

    void Processor::openMidiOutput (const juce::String& id)
    {
        if (standaloneMidi == nullptr) return;
        outputId = standaloneMidi->openOutput (id) ? id : juce::String();
        // A freshly opened device gets the tuning right away.
        if (outputId.isNotEmpty() && isMtsProfile (hw.profile)) queueSysex();
    }

    juce::AudioProcessorEditor* Processor::createEditor() { return new Editor (*this); }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new m1cr0::Processor(); }
