// Test builds: runs the plugin's processor like a DAW would and checks the MIDI that comes out.
#include <cstdio>
#include "Processor.h"

using namespace m1cr0;
static int fails = 0;
#define CHECK(c) do { if (! (c)) { std::printf ("FAIL %d: %s\n", __LINE__, #c); ++fails; } } while (0)

static juce::MidiBuffer run (Processor& p, juce::MidiBuffer in)
{
    juce::AudioBuffer<float> buf (2, 256);
    p.processBlock (buf, in);
    return in;
}

int main()
{
    juce::ScopedJuceInitialiser_GUI init;
    Processor p;
    p.prepareToPlay (48000, 256);
    p.selectSlot (1);                       // Just Intonation
    // parameter changes reach the processor through the message loop
    p.syncNow();
    CHECK (juce::String (p.scale().name) == "Just Intonation");

    // Plugins only: notes pass untouched.
    run (p, {});
    juce::MidiBuffer in;
    in.addEvent (juce::MidiMessage::noteOn (1, 64, (juce::uint8) 100), 10);
    auto out = run (p, in);
    int notes = 0;
    for (auto m : out) if (m.getMessage().isNoteOn()) { ++notes; CHECK (m.getMessage().getNoteNumber() == 64 && m.samplePosition == 10); }
    CHECK (notes == 1);
    in.clear(); in.addEvent (juce::MidiMessage::noteOff (1, 64), 0); run (p, in);

    // MPE: E gets its own channel and a bend down ~13.7 cents.
    p.setProfile (Profile::Mpe);
    run (p, {});
    in.clear(); in.addEvent (juce::MidiMessage::noteOn (1, 64, (juce::uint8) 100), 5);
    out = run (p, in);
    int bendVal = -1, ch = -1;
    for (auto m : out)
    {
        auto x = m.getMessage();
        if (x.isPitchWheel()) bendVal = x.getPitchWheelValue();
        if (x.isNoteOn()) ch = x.getChannel();
    }
    CHECK (ch >= 2 && ch <= 16);
    CHECK (bendVal > 0 && std::abs ((bendVal - 8192) / 8192.0 * 48.0 * 100.0 - (-13.69)) < 0.5);
    in.clear(); in.addEvent (juce::MidiMessage::noteOff (1, 64), 0); run (p, in);

    // Bulk dump: switching profile and changing the root sends a 408-byte SysEx.
    p.setProfile (Profile::MtsBulk);
    out = run (p, {});
    int sysex = 0;
    for (auto m : out) if (m.getMessage().isSysEx() && m.numBytes == 408) ++sysex;
    CHECK (sysex == 1);

    // State round trip.
    juce::MemoryBlock mb;
    p.getStateInformation (mb);
    Processor q;
    q.setStateInformation (mb.getData(), (int) mb.getSize());
    q.syncNow();
    CHECK (q.hardware().profile == Profile::MtsBulk);
    CHECK (juce::String (q.scale().name) == "Just Intonation");
    CHECK (q.slot (3).scale.name == p.slot (3).scale.name);

    std::printf (fails == 0 ? "Processor test passed.\n" : "Processor test FAILED.\n");
    return fails == 0 ? 0 : 1;
}
