#pragma once
// M1CR0 core · scales, Scala files (.scl / .kbm) and the 128-note tuning table.
// Plain C++, no JUCE, so it can be tested on its own.

#include <array>
#include <optional>
#include <string>
#include <vector>

namespace m1cr0
{
    // A scale: degrees in cents above the root, the last one is the period (usually 1200 = octave).
    struct Scale
    {
        std::string name;
        std::string description;
        std::vector<double> cents;  // degree 1..n, cents.back() is the period

        int size() const { return (int) cents.size(); }
        double period() const { return cents.empty() ? 1200.0 : cents.back(); }
        // Cents of any degree, also negative or above the period.
        double centsOf (int degree) const;
    };

    // Keyboard mapping as in a Scala .kbm file. size == 0 means: every key is the next degree.
    struct KeyMap
    {
        std::string name;
        int size = 0;
        int firstNote = 0, lastNote = 127;
        int middleNote = 60;      // key that plays degree 0
        int referenceNote = 69;   // key with a fixed frequency
        double referenceFreq = 440.0;
        int octaveDegree = 0;     // degree that counts as one "octave" of the mapping (0 = scale size)
        std::vector<int> map;     // degree per key of the pattern, -1 = key not mapped
    };

    struct ParseResult
    {
        std::optional<Scale> scale;
        std::optional<KeyMap> keyMap;
        std::string error;  // empty when it worked
    };

    ParseResult parseScl (const std::string& text, const std::string& fallbackName = {});
    ParseResult parseKbm (const std::string& text, const std::string& fallbackName = {});
    std::string writeScl (const Scale& s);

    // The finished table: one frequency per MIDI note, and which keys play at all.
    struct TuningTable
    {
        std::array<double, 128> freq {};
        std::array<bool, 128> mapped {};
        std::string name;

        double semitones (int note) const;        // 69 + 12·log2(f/440), fractional MIDI note
        double centsFromEqual (int note) const;   // deviation from 12-TET at A4 = 440 Hz
        // True when every key repeats the same offset every 12 keys (needed for the octave SysEx forms).
        bool repeatsEvery12 (double toleranceCents = 0.05) const;
    };

    // Default mapping: root key (pitch class 0..11 above C) plays degree 0 at its 12-TET pitch,
    // with A4 = refA Hz. Each next key is the next degree.
    TuningTable buildTable (const Scale& s, int rootPitchClass, double refA);
    // Mapping from a .kbm file.
    TuningTable buildTable (const Scale& s, const KeyMap& k);

    double equalFreq (double note, double refA = 440.0);

    // ---- Built-in library --------------------------------------------------------------------
    struct LibraryEntry
    {
        std::string category;
        Scale scale;
    };
    const std::vector<LibraryEntry>& library();
    Scale equalDivision (int steps, double periodCents = 1200.0, const std::string& name = {});
}
