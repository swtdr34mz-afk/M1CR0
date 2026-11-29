#pragma once
// M1CR0 core · getting a tuning into hardware and plugins that don't speak MTS-ESP.
//  - MIDI Tuning Standard SysEx (bulk dump, real-time single note, octave forms)
//  - Pitch-bend retuning: every note on its own channel, bent to the exact pitch (MPE, multitimbral, mono)

#include <array>
#include <cstdint>
#include <vector>

#include "Tuning.h"

namespace m1cr0
{
    using Bytes = std::vector<uint8_t>;

    namespace sysex
    {
        // 3 bytes per note: semitone, 14-bit fraction. 7F 7F 7F means "no change".
        std::array<uint8_t, 3> encodeFreq (double hz);
        double decodeFreq (uint8_t xx, uint8_t yy, uint8_t zz);

        // Non-real-time bulk tuning dump (F0 7E dev 08 01 ...), 408 bytes.
        Bytes bulkDump (const TuningTable& t, int program = 0, int deviceId = 0x7F);
        // Real-time single note tuning change (F0 7F dev 08 02 ...), all 128 notes in two messages.
        std::vector<Bytes> singleNoteChange (const TuningTable& t, int program = 0, int deviceId = 0x7F);
        // Scale/octave tuning, same offset every 12 keys. 1-byte form ±64 cents, 2-byte form ±100 cents.
        // Only meaningful when t.repeatsEvery12(). Offsets are taken from C..B of the middle octave.
        Bytes octave1Byte (const TuningTable& t, bool realTime = true, int deviceId = 0x7F);
        Bytes octave2Byte (const TuningTable& t, bool realTime = true, int deviceId = 0x7F);
    }

    // A short MIDI message (no SysEx).
    struct Msg
    {
        uint8_t b[3] { 0, 0, 0 };
        int size = 0;

        static Msg make (uint8_t status, uint8_t d1, uint8_t d2 = 0, int sz = 3) { Msg m; m.b[0] = status; m.b[1] = d1; m.b[2] = d2; m.size = sz; return m; }
        int type() const { return b[0] & 0xF0; }
        int channel() const { return b[0] & 0x0F; } // 0..15
    };

    enum class OutMode
    {
        Through,      // notes unchanged (for MTS SysEx devices, or plugins tuned by MTS-ESP)
        Channels,     // poly: each note on the next free channel of a range, retuned by pitch bend (MPE, multitimbral)
        Mono          // one channel, last note wins, retuned by pitch bend
    };

    // Turns incoming MIDI into retuned MIDI. Not thread-safe: call from one thread.
    class Retuner
    {
    public:
        struct Settings
        {
            OutMode mode = OutMode::Channels;
            int firstChannel = 1;   // 0-based, so 1 = MIDI channel 2 (MPE lower zone member channels 2..16)
            int lastChannel = 15;
            int masterChannel = 0;  // MPE/global channel for CCs that apply to everything (Channels mode)
            double bendRange = 48.0; // semitones the receiver's pitch bend covers (+/-)
            double inputBendRange = 2.0; // semitones of the controller's pitch wheel
            bool forwardCCsToAll = true; // send CCs / pressure to every member channel (multitimbral synths need this)
        };

        Retuner();
        void setSettings (const Settings& s, std::vector<Msg>& out);  // releases held notes when the layout changes
        const Settings& getSettings() const { return settings; }

        // New tuning: held notes are re-bent at once.
        void setTuning (const TuningTable& t, std::vector<Msg>& out);
        const TuningTable& getTuning() const { return tuning; }

        void process (const Msg& in, std::vector<Msg>& out);
        void allNotesOff (std::vector<Msg>& out);

        int activeVoices() const;

        // For tests and the display: which output note and bend a tuned key ends up on.
        struct Target { int note; int bend; };
        Target targetFor (int key, double extraSemis = 0.0) const;

    private:
        struct Voice
        {
            bool on = false;
            int inChannel = 0, inKey = 0;
            int outChannel = 0, outNote = 0;
            uint32_t age = 0;
        };

        Settings settings;
        TuningTable tuning;
        std::array<Voice, 16> voices {};        // one per output channel
        std::vector<int> monoStack;             // held input keys in Mono mode
        int monoNote = -1;
        int monoVelocity = 100;
        uint32_t clock = 0;
        double wheelSemis = 0.0;                // controller pitch wheel, in semitones
        std::array<int, 16> lastBend {};

        int bendValue (double offsetSemis) const;
        void sendBend (int channel, int value, std::vector<Msg>& out);
        int allocateChannel (std::vector<Msg>& out);
        void noteOn (int ch, int key, int vel, std::vector<Msg>& out);
        void noteOff (int ch, int key, int vel, std::vector<Msg>& out);
        void monoOn (int key, int vel, std::vector<Msg>& out);
        void monoOff (int key, std::vector<Msg>& out);
        void rebendAll (std::vector<Msg>& out);
    };

    // RPN 0 (pitch bend sensitivity) on one channel, as 6 CC messages.
    void bendRangeMessages (int channel, double semitones, std::vector<Msg>& out);
    // MPE configuration message (RPN 6) on the zone's master channel: lower zone with n member channels.
    void mpeConfigMessages (int masterChannel, int memberChannels, std::vector<Msg>& out);
}
