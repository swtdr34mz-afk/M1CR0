#include "Retune.h"

#include <algorithm>
#include <cmath>

namespace m1cr0
{
    namespace sysex
    {
        std::array<uint8_t, 3> encodeFreq (double hz)
        {
            if (! (hz > 0.0)) return { 0, 0, 0 };
            const double semis = 69.0 + 12.0 * std::log2 (hz / 440.0);
            if (semis <= 0.0) return { 0, 0, 0 };
            int xx = (int) std::floor (semis);
            int frac = (int) std::lround ((semis - xx) * 16384.0);
            if (frac >= 16384) { ++xx; frac = 0; }
            if (xx > 127 || (xx == 127 && frac >= 16383)) return { 0x7F, 0x7F, 0x7E }; // highest value, 7F7F7F is reserved
            return { (uint8_t) xx, (uint8_t) ((frac >> 7) & 0x7F), (uint8_t) (frac & 0x7F) };
        }

        double decodeFreq (uint8_t xx, uint8_t yy, uint8_t zz)
        {
            const double semis = xx + ((yy << 7) | zz) / 16384.0;
            return 440.0 * std::pow (2.0, (semis - 69.0) / 12.0);
        }

        Bytes bulkDump (const TuningTable& t, int program, int deviceId)
        {
            Bytes b { 0xF0, 0x7E, (uint8_t) (deviceId & 0x7F), 0x08, 0x01, (uint8_t) (program & 0x7F) };
            for (int i = 0; i < 16; ++i)
            {
                char c = i < (int) t.name.size() ? t.name[(size_t) i] : ' ';
                if (c < 0x20 || c > 0x7E) c = ' ';
                b.push_back ((uint8_t) c);
            }
            for (int n = 0; n < 128; ++n)
                for (auto v : encodeFreq (t.freq[(size_t) n])) b.push_back (v);
            uint8_t sum = 0;
            for (size_t i = 1; i < b.size(); ++i) sum ^= b[i];
            b.push_back (sum & 0x7F);
            b.push_back (0xF7);
            return b;
        }

        std::vector<Bytes> singleNoteChange (const TuningTable& t, int program, int deviceId)
        {
            std::vector<Bytes> out;
            for (int start = 0; start < 128; start += 64)
            {
                Bytes b { 0xF0, 0x7F, (uint8_t) (deviceId & 0x7F), 0x08, 0x02, (uint8_t) (program & 0x7F), 64 };
                for (int n = start; n < start + 64; ++n)
                {
                    b.push_back ((uint8_t) n);
                    for (auto v : encodeFreq (t.freq[(size_t) n])) b.push_back (v);
                }
                b.push_back (0xF7);
                out.push_back (std::move (b));
            }
            return out;
        }

        static Bytes octaveHeader (bool realTime, int deviceId, uint8_t form)
        {
            // Channel mask: all 16 channels.
            return { 0xF0, (uint8_t) (realTime ? 0x7F : 0x7E), (uint8_t) (deviceId & 0x7F), 0x08, form, 0x03, 0x7F, 0x7F };
        }

        Bytes octave1Byte (const TuningTable& t, bool realTime, int deviceId)
        {
            auto b = octaveHeader (realTime, deviceId, 0x08);
            for (int pc = 0; pc < 12; ++pc)
            {
                const int c = (int) std::lround (t.centsFromEqual (60 + pc));
                b.push_back ((uint8_t) std::clamp (0x40 + c, 0, 0x7F));
            }
            b.push_back (0xF7);
            return b;
        }

        Bytes octave2Byte (const TuningTable& t, bool realTime, int deviceId)
        {
            auto b = octaveHeader (realTime, deviceId, 0x09);
            for (int pc = 0; pc < 12; ++pc)
            {
                const double c = t.centsFromEqual (60 + pc);
                const int v = std::clamp (8192 + (int) std::lround (c * 8192.0 / 100.0), 0, 16383);
                b.push_back ((uint8_t) ((v >> 7) & 0x7F));
                b.push_back ((uint8_t) (v & 0x7F));
            }
            b.push_back (0xF7);
            return b;
        }
    }

    // ------------------------------------------------------------------------------------------

    Retuner::Retuner()
    {
        tuning = buildTable (equalDivision (12), 0, 440.0);
        lastBend.fill (-1);
    }

    int Retuner::activeVoices() const
    {
        if (settings.mode == OutMode::Mono) return monoNote >= 0 ? 1 : 0;
        return (int) std::count_if (voices.begin(), voices.end(), [] (const Voice& v) { return v.on; });
    }

    int Retuner::bendValue (double offsetSemis) const
    {
        const double range = std::max (0.01, settings.bendRange);
        return std::clamp ((int) std::lround (8192.0 + offsetSemis / range * 8192.0), 0, 16383);
    }

    Retuner::Target Retuner::targetFor (int key, double extra) const
    {
        const double semis = tuning.semitones (key) + extra;
        const int note = std::clamp ((int) std::lround (semis), 0, 127);
        return { note, bendValue (semis - note) };
    }

    void Retuner::sendBend (int ch, int value, std::vector<Msg>& out)
    {
        if (lastBend[(size_t) ch] == value) return;
        lastBend[(size_t) ch] = value;
        out.push_back (Msg::make ((uint8_t) (0xE0 | ch), (uint8_t) (value & 0x7F), (uint8_t) ((value >> 7) & 0x7F)));
    }

    void Retuner::setSettings (const Settings& s, std::vector<Msg>& out)
    {
        const bool layout = s.mode != settings.mode || s.firstChannel != settings.firstChannel
                         || s.lastChannel != settings.lastChannel || s.masterChannel != settings.masterChannel;
        if (layout) allNotesOff (out);
        settings = s;
        settings.firstChannel = std::clamp (settings.firstChannel, 0, 15);
        settings.lastChannel = std::clamp (settings.lastChannel, settings.firstChannel, 15);
        settings.masterChannel = std::clamp (settings.masterChannel, 0, 15);
        lastBend.fill (-1);
        rebendAll (out);
    }

    void Retuner::setTuning (const TuningTable& t, std::vector<Msg>& out)
    {
        tuning = t;
        rebendAll (out);
    }

    void Retuner::rebendAll (std::vector<Msg>& out)
    {
        auto rebend = [&] (int ch, int inKey, int outNote)
        {
            const double semis = tuning.semitones (inKey) + wheelSemis;
            sendBend (ch, bendValue (semis - outNote), out);
        };
        if (settings.mode == OutMode::Channels)
        {
            for (auto& v : voices)
                if (v.on) rebend (v.outChannel, v.inKey, v.outNote);
        }
        else if (settings.mode == OutMode::Mono && monoNote >= 0)
        {
            rebend (settings.firstChannel, monoNote, voices[0].outNote);
        }
    }

    int Retuner::allocateChannel (std::vector<Msg>& out)
    {
        int best = -1;
        // Free channel that was released the longest time ago: its release tail had the most time.
        for (int ch = settings.firstChannel; ch <= settings.lastChannel; ++ch)
            if (! voices[(size_t) ch].on && (best < 0 || voices[(size_t) ch].age < voices[(size_t) best].age))
                best = ch;
        if (best >= 0) return best;
        // All busy: steal the oldest note.
        for (int ch = settings.firstChannel; ch <= settings.lastChannel; ++ch)
            if (best < 0 || voices[(size_t) ch].age < voices[(size_t) best].age) best = ch;
        auto& v = voices[(size_t) best];
        out.push_back (Msg::make ((uint8_t) (0x80 | v.outChannel), (uint8_t) v.outNote, 0));
        v.on = false;
        return best;
    }

    void Retuner::noteOn (int ch, int key, int vel, std::vector<Msg>& out)
    {
        if (! tuning.mapped[(size_t) key]) return;
        // Same key again without a note-off: end the old one first.
        for (auto& v : voices)
            if (v.on && v.inChannel == ch && v.inKey == key) noteOff (ch, key, 0, out);

        const int outCh = allocateChannel (out);
        const auto t = targetFor (key, wheelSemis);
        sendBend (outCh, t.bend, out);
        out.push_back (Msg::make ((uint8_t) (0x90 | outCh), (uint8_t) t.note, (uint8_t) vel));
        auto& v = voices[(size_t) outCh];
        v = { true, ch, key, outCh, t.note, ++clock };
    }

    void Retuner::noteOff (int ch, int key, int vel, std::vector<Msg>& out)
    {
        for (auto& v : voices)
            if (v.on && v.inChannel == ch && v.inKey == key)
            {
                out.push_back (Msg::make ((uint8_t) (0x80 | v.outChannel), (uint8_t) v.outNote, (uint8_t) vel));
                v.on = false;
                v.age = ++clock;
            }
    }

    void Retuner::monoOn (int key, int vel, std::vector<Msg>& out)
    {
        const int ch = settings.firstChannel;
        const auto t = targetFor (key, wheelSemis);
        const int oldOut = monoNote >= 0 ? voices[0].outNote : -1;
        if (oldOut >= 0 && oldOut == t.note)
        {
            out.push_back (Msg::make ((uint8_t) (0x80 | ch), (uint8_t) oldOut, 0));
            sendBend (ch, t.bend, out);
            out.push_back (Msg::make ((uint8_t) (0x90 | ch), (uint8_t) t.note, (uint8_t) vel));
        }
        else
        {
            // Legato order: bend, new note, then let go of the old one.
            sendBend (ch, t.bend, out);
            out.push_back (Msg::make ((uint8_t) (0x90 | ch), (uint8_t) t.note, (uint8_t) vel));
            if (oldOut >= 0) out.push_back (Msg::make ((uint8_t) (0x80 | ch), (uint8_t) oldOut, 0));
        }
        monoNote = key;
        monoVelocity = vel;
        voices[0].outNote = t.note;
    }

    void Retuner::monoOff (int key, std::vector<Msg>& out)
    {
        monoStack.erase (std::remove (monoStack.begin(), monoStack.end(), key), monoStack.end());
        if (key != monoNote) return;
        if (! monoStack.empty())
        {
            monoOn (monoStack.back(), monoVelocity, out);
            return;
        }
        out.push_back (Msg::make ((uint8_t) (0x80 | settings.firstChannel), (uint8_t) voices[0].outNote, 0));
        monoNote = -1;
    }

    void Retuner::allNotesOff (std::vector<Msg>& out)
    {
        for (auto& v : voices)
            if (v.on)
            {
                out.push_back (Msg::make ((uint8_t) (0x80 | v.outChannel), (uint8_t) v.outNote, 0));
                v.on = false;
                v.age = ++clock;
            }
        if (monoNote >= 0)
            out.push_back (Msg::make ((uint8_t) (0x80 | settings.firstChannel), (uint8_t) voices[0].outNote, 0));
        monoNote = -1;
        monoStack.clear();
    }

    void Retuner::process (const Msg& in, std::vector<Msg>& out)
    {
        if (in.size == 0 || in.b[0] < 0x80) return;
        if (in.b[0] >= 0xF0) { out.push_back (in); return; }  // clock, start/stop: pass on

        const int type = in.type();
        const int ch = in.channel();
        const int d1 = in.b[1] & 0x7F, d2 = in.b[2] & 0x7F;

        if (settings.mode == OutMode::Through)
        {
            if ((type == 0x90 || type == 0x80 || type == 0xA0) && ! tuning.mapped[(size_t) d1]) return;
            out.push_back (in);
            return;
        }

        auto toAll = [&] (uint8_t status, uint8_t a, uint8_t b, int size)
        {
            if (settings.mode == OutMode::Mono) { out.push_back (Msg::make ((uint8_t) (status | settings.firstChannel), a, b, size)); return; }
            if (! settings.forwardCCsToAll) { out.push_back (Msg::make ((uint8_t) (status | settings.masterChannel), a, b, size)); return; }
            for (int c = settings.firstChannel; c <= settings.lastChannel; ++c)
                out.push_back (Msg::make ((uint8_t) (status | c), a, b, size));
        };

        switch (type)
        {
            case 0x90:
                if (d2 == 0) { process (Msg::make ((uint8_t) (0x80 | ch), (uint8_t) d1, 64), out); return; }
                if (settings.mode == OutMode::Mono)
                {
                    if (! tuning.mapped[(size_t) d1]) return;
                    monoStack.erase (std::remove (monoStack.begin(), monoStack.end(), d1), monoStack.end());
                    monoStack.push_back (d1);
                    monoOn (d1, d2, out);
                }
                else noteOn (ch, d1, d2, out);
                return;

            case 0x80:
                if (settings.mode == OutMode::Mono) monoOff (d1, out);
                else noteOff (ch, d1, d2, out);
                return;

            case 0xE0:
            {
                const int value = d1 | (d2 << 7);
                wheelSemis = (value - 8192) / 8192.0 * settings.inputBendRange;
                rebendAll (out);
                return;
            }

            case 0xA0:  // poly pressure follows its note
                if (settings.mode == OutMode::Mono)
                {
                    if (d1 == monoNote) out.push_back (Msg::make ((uint8_t) (0xD0 | settings.firstChannel), (uint8_t) d2, 0, 2));
                    return;
                }
                for (auto& v : voices)
                    if (v.on && v.inChannel == ch && v.inKey == d1)
                        out.push_back (Msg::make ((uint8_t) (0xA0 | v.outChannel), (uint8_t) v.outNote, (uint8_t) d2));
                return;

            case 0xB0:
                if (d1 == 120 || d1 == 123) { allNotesOff (out); }
                toAll (0xB0, (uint8_t) d1, (uint8_t) d2, 3);
                return;

            case 0xC0: toAll (0xC0, (uint8_t) d1, 0, 2); return;
            case 0xD0: toAll (0xD0, (uint8_t) d1, 0, 2); return;
            default: return;
        }
    }

    void bendRangeMessages (int channel, double semitones, std::vector<Msg>& out)
    {
        const uint8_t st = (uint8_t) (0xB0 | (channel & 0x0F));
        const int whole = std::clamp ((int) std::floor (semitones), 0, 127);
        const int cents = std::clamp ((int) std::lround ((semitones - whole) * 100.0), 0, 99);
        out.push_back (Msg::make (st, 101, 0));
        out.push_back (Msg::make (st, 100, 0));
        out.push_back (Msg::make (st, 6, (uint8_t) whole));
        out.push_back (Msg::make (st, 38, (uint8_t) cents));
        out.push_back (Msg::make (st, 101, 127));
        out.push_back (Msg::make (st, 100, 127));
    }

    void mpeConfigMessages (int masterChannel, int memberChannels, std::vector<Msg>& out)
    {
        const uint8_t st = (uint8_t) (0xB0 | (masterChannel & 0x0F));
        out.push_back (Msg::make (st, 101, 0));
        out.push_back (Msg::make (st, 100, 6));
        out.push_back (Msg::make (st, 6, (uint8_t) std::clamp (memberChannels, 0, 15)));
        out.push_back (Msg::make (st, 101, 127));
        out.push_back (Msg::make (st, 100, 127));
    }
}
