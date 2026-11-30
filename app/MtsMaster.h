#pragma once
// MTS-ESP master: tells every MTS-ESP plugin in the session (and in other apps, via IPC) the tuning.
// Only one master may exist at a time. libMTS is ODDSound's free library; without it this does nothing.

#include <juce_core/juce_core.h>

#include "Tuning.h"
#include "libMTSMaster.h"

namespace m1cr0
{
    class MtsMaster
    {
    public:
        enum class Status { NoLibrary, OtherMaster, Off, Connected };

        ~MtsMaster() { setEnabled (false); }

        static juce::File libraryFile()
        {
           #if JUCE_WINDOWS
            return juce::File::getSpecialLocation (juce::File::globalApplicationsDirectory)
                       .getChildFile ("Common Files").getChildFile ("MTS-ESP").getChildFile ("LIBMTS.dll");
           #elif JUCE_MAC
            return juce::File ("/Library/Application Support/MTS-ESP/libMTS.dylib");
           #else
            return juce::File ("/usr/local/lib/libMTS.so");
           #endif
        }

        static bool libraryInstalled() { return libraryFile().existsAsFile(); }

        // Returns the new status.
        Status setEnabled (bool shouldBeOn)
        {
            if (! shouldBeOn)
            {
                if (registered) MTS_DeregisterMaster();
                registered = false;
                wanted = false;
                return status();
            }
            wanted = true;
            if (! registered && libraryInstalled() && MTS_CanRegisterMaster())
            {
                MTS_RegisterMaster();
                registered = true;
                send();
            }
            return status();
        }

        // After a DAW crash the library can still think a master exists. Only offered with IPC.
        bool canReset() const { return ! registered && libraryInstalled() && ! MTS_CanRegisterMaster() && MTS_HasIPC(); }
        void resetAndTakeOver()
        {
            if (! canReset()) return;
            MTS_Reinitialize();
            MTS_RegisterMaster();
            registered = true;
            send();
        }

        Status status() const
        {
            if (! libraryInstalled()) return Status::NoLibrary;
            if (registered) return Status::Connected;
            if (! MTS_CanRegisterMaster()) return Status::OtherMaster;
            return Status::Off;
        }

        int clients() const { return registered ? MTS_GetNumClients() : 0; }
        bool isRegistered() const { return registered; }
        bool isWanted() const { return wanted; }
        bool libraryOutdated() const { return registered && MTS_Master_ShouldUpdateLibrary(); }

        void setTuning (const TuningTable& t, const juce::String& name, double periodCents)
        {
            table = t;
            scaleName = name.substring (0, 60);
            period = periodCents;
            send();
        }

        // Call now and then: picks up a master that was closed elsewhere.
        void poll()
        {
            if (wanted && ! registered) setEnabled (true);
        }

    private:
        void send()
        {
            if (! registered) return;
            MTS_SetNoteTunings (table.freq.data());
            MTS_ClearNoteFilter();
            for (int n = 0; n < 128; ++n)
                if (! table.mapped[(size_t) n]) MTS_FilterNote (true, (char) n, -1);
            MTS_SetScaleName (scaleName.toRawUTF8());
            MTS_SetPeriodRatio (std::pow (2.0, period / 1200.0));
        }

        bool registered = false, wanted = false;
        TuningTable table = buildTable (equalDivision (12), 0, 440.0);
        juce::String scaleName { "12-TET" };
        double period = 1200.0;
    };
}
