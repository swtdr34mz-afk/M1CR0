#pragma once
// M1CR0 · the plugin. Holds 8 scale slots, builds the tuning table and sends it three ways:
// MTS-ESP to plugins, MIDI Tuning SysEx to hardware that has it, pitch-bend retuning for everything else.

#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_audio_processors/juce_audio_processors.h>

#include "MtsMaster.h"
#include "Preview.h"
#include "Retune.h"
#include "Tuning.h"

namespace m1cr0
{
    // What the MIDI output is connected to.
    enum class Profile
    {
        PluginsOnly = 0,   // MTS-ESP only, MIDI passes through untouched
        MtsBulk,           // hardware with MIDI Tuning Standard (bulk dump)
        MtsRealtime,       // MIDI Tuning, real-time single note changes
        MtsOctave1,        // MIDI Tuning, octave form ±64 cents (12-note scales only)
        MtsOctave2,        // MIDI Tuning, octave form ±100 cents (12-note scales only)
        Mpe,               // MPE synth: channels 2–16, pitch bend ±48
        Poly,              // multitimbral synth or several synths: each part one channel
        Mono,              // mono synth: one channel
        count
    };

    struct ProfileInfo
    {
        const char* name;
        const char* hint;   // what to set on the device
    };
    const ProfileInfo& profileInfo (Profile p);

    struct Slot
    {
        Scale scale = equalDivision (12, 1200.0, "12-TET (standard)");
        std::optional<KeyMap> keyMap;
        juce::String category = "Western";
    };

    struct HardwareSettings
    {
        Profile profile = Profile::PluginsOnly;
        int firstChannel = 1, lastChannel = 4;   // 1-based, Poly
        int monoChannel = 1;                     // 1-based, Mono
        double bendRange = 2.0;                  // semitones, Poly / Mono (MPE always 48)
        bool programChangeSelectsSlot = false;
        int sysexDevice = 127;                   // 127 = all devices
    };

    class Processor : public juce::AudioProcessor,
                      private juce::AudioProcessorValueTreeState::Listener,
                      private juce::AsyncUpdater,
                      private juce::Timer
    {
    public:
        Processor();
        ~Processor() override;

        // ---- AudioProcessor
        void prepareToPlay (double sampleRate, int) override;
        void releaseResources() override {}
        bool isBusesLayoutSupported (const BusesLayout&) const override;
        void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
        juce::AudioProcessorEditor* createEditor() override;
        bool hasEditor() const override { return true; }
        const juce::String getName() const override { return "M1CR0"; }
        bool acceptsMidi() const override { return true; }
        bool producesMidi() const override { return true; }
        bool isMidiEffect() const override { return false; }
        double getTailLengthSeconds() const override { return 0.5; }
        int getNumPrograms() override { return 1; }
        int getCurrentProgram() override { return 0; }
        void setCurrentProgram (int) override {}
        const juce::String getProgramName (int) override { return {}; }
        void changeProgramName (int, const juce::String&) override {}
        void getStateInformation (juce::MemoryBlock&) override;
        void setStateInformation (const void*, int) override;

        // ---- Used by the editor (message thread)
        juce::AudioProcessorValueTreeState params;
        bool isStandalone() const { return wrapperType == wrapperType_Standalone; }

        int currentSlot() const;
        const Slot& slot (int i) const { return slots[(size_t) juce::jlimit (0, 7, i)]; }
        void setSlotScale (int i, const Scale& s, const juce::String& category);
        void setSlotKeyMap (int i, std::optional<KeyMap> k);
        void selectSlot (int i);

        const TuningTable& table() const { return current; }
        const Scale& scale() const { return slot (currentSlot()).scale; }

        const HardwareSettings& hardware() const { return hw; }
        void setHardware (const HardwareSettings& h);
        void setProfile (Profile p);   // also resets channels / bend to good defaults

        // Sends the tuning SysEx again, or the bend range (RPN) / MPE setup to the device.
        void sendTuningNow();
        void sendSetupNow();
        bool profileNeeds12() const;   // octave SysEx forms only work for 12-note octave scales
        bool tuningFitsProfile() const { return ! profileNeeds12() || current.repeatsEvery12(); }

        MtsMaster& mts() { return master; }
        void setMtsEnabled (bool on);
        void syncNow() { handleUpdateNowIfNeeded(); }   // apply parameter changes at once (tests)

        // On-screen keyboard (message thread).
        void playKey (int key, int velocity);  // velocity 0 = release

        // Lit keys on the display: input keys currently held.
        bool isKeyDown (int key) const { return key >= 0 && key < 128 && keysDown[(size_t) key].load(); }
        int activeVoices() const { return voicesShown.load(); }
        int midiActivity() const { return activity.load(); }   // counts up with every outgoing message

        // Standalone: MIDI devices handled directly (works without an audio device).
        juce::Array<juce::MidiDeviceInfo> midiInputs() const  { return juce::MidiInput::getAvailableDevices(); }
        juce::Array<juce::MidiDeviceInfo> midiOutputs() const { return juce::MidiOutput::getAvailableDevices(); }
        void openMidiInput (const juce::String& identifier);
        void openMidiOutput (const juce::String& identifier);
        juce::String midiInputId() const  { return inputId; }
        juce::String midiOutputId() const { return outputId; }

        std::function<void()> onTuningChanged;   // editor repaints

        static constexpr const char* sclFolderKey = "lastFolder";
        juce::String lastFolder;

    private:
        class StandaloneMidi;

        void parameterChanged (const juce::String&, float) override;
        void handleAsyncUpdate() override;
        void timerCallback() override;

        void rebuild();               // slots + params -> current table, publish everywhere
        Retuner::Settings retunerSettings() const;
        void queueSysex();

        // Everything below the lock is shared with the MIDI thread / audio thread.
        void handleIncoming (const juce::MidiMessage& m, std::vector<Msg>& out, std::vector<Bytes>& sys, bool fromDevice);
        void applyPending (std::vector<Msg>& out, std::vector<Bytes>& sys);
        void sendToDevice (const std::vector<Msg>& out, const std::vector<Bytes>& sys);

        std::array<Slot, 8> slots;
        HardwareSettings hw;
        TuningTable current;
        MtsMaster master;

        juce::SpinLock lock;            // guards the pending* fields and the queue
        TuningTable pendingTable;
        bool pendingTableFlag = true;
        Retuner::Settings pendingSettings;
        bool pendingSettingsFlag = true;
        std::vector<Bytes> pendingSysex;
        std::vector<Msg> pendingOut;    // messages to send (setup RPNs)
        std::vector<std::pair<int, int>> pendingKeys;   // on-screen keyboard: key, velocity

        juce::CriticalSection pathLock; // the retuner runs on whichever thread brings MIDI
        Retuner retuner;
        bool programChangeSelects = false;

        juce::SpinLock previewLock;
        std::vector<std::pair<int, int>> previewEvents;   // key, velocity (0 = off) from device / keyboard
        Preview preview;
        TuningTable previewTable;

        std::array<std::atomic<bool>, 128> keysDown {};
        std::atomic<int> voicesShown { 0 }, activity { 0 }, requestedSlot { -1 };

        std::unique_ptr<StandaloneMidi> standaloneMidi;
        juce::String inputId, outputId;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Processor)
    };
}
