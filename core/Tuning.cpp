#include "Tuning.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <sstream>

namespace m1cr0
{
    namespace
    {
        int floorDiv (int a, int b) { return (a >= 0) ? a / b : -((-a + b - 1) / b); }
        int floorMod (int a, int b) { return a - floorDiv (a, b) * b; }

        std::string trim (const std::string& s)
        {
            const auto b = s.find_first_not_of (" \t\r\n");
            if (b == std::string::npos) return {};
            const auto e = s.find_last_not_of (" \t\r\n");
            return s.substr (b, e - b + 1);
        }

        // Non-comment lines. The description line of a .scl may be empty, so empty lines are kept.
        std::vector<std::string> contentLines (const std::string& text)
        {
            std::vector<std::string> out;
            std::istringstream in (text);
            std::string line;
            while (std::getline (in, line))
            {
                if (! line.empty() && line.back() == '\r') line.pop_back();
                if (! line.empty() && line[0] == '!') continue;
                out.push_back (line);
            }
            return out;
        }

        std::string firstToken (const std::string& s)
        {
            std::istringstream in (s);
            std::string t;
            in >> t;
            return t;
        }

        bool parseInt (const std::string& t, int& out)
        {
            if (t.empty()) return false;
            char* end = nullptr;
            const long v = std::strtol (t.c_str(), &end, 10);
            if (end == t.c_str() || *end != 0) return false;
            out = (int) v;
            return true;
        }

        // One pitch line of a .scl: "701.955", "3/2" or "2".
        bool parsePitch (const std::string& line, double& cents)
        {
            const auto t = firstToken (line);
            if (t.empty()) return false;
            if (t.find ('.') != std::string::npos)
            {
                char* end = nullptr;
                cents = std::strtod (t.c_str(), &end);
                return end != t.c_str() && std::isfinite (cents);
            }
            const auto slash = t.find ('/');
            int num = 0, den = 1;
            if (slash == std::string::npos)
            {
                if (! parseInt (t, num)) return false;
            }
            else if (! parseInt (t.substr (0, slash), num) || ! parseInt (t.substr (slash + 1), den))
                return false;
            if (num <= 0 || den <= 0) return false;
            cents = 1200.0 * std::log2 ((double) num / (double) den);
            return true;
        }

        Scale fromCents (std::string name, std::string description, std::vector<double> cents)
        {
            Scale s;
            s.name = std::move (name);
            s.description = std::move (description);
            s.cents = std::move (cents);
            return s;
        }

        Scale fromRatios (std::string name, std::string description, const std::vector<std::pair<int, int>>& ratios)
        {
            std::vector<double> c;
            for (auto [n, d] : ratios) c.push_back (1200.0 * std::log2 ((double) n / (double) d));
            return fromCents (std::move (name), std::move (description), std::move (c));
        }

        // A 12-note scale given as cents of C, C#, ... B (C = 0). Period 1200.
        Scale twelve (std::string name, std::string description, std::array<double, 12> c)
        {
            std::vector<double> v (c.begin() + 1, c.end());
            v.push_back (1200.0);
            return fromCents (std::move (name), std::move (description), std::move (v));
        }
    }

    double Scale::centsOf (int degree) const
    {
        const int n = size();
        if (n == 0) return degree * 100.0;
        const int oct = floorDiv (degree, n);
        const int d = floorMod (degree, n);
        return oct * period() + (d == 0 ? 0.0 : cents[(size_t) d - 1]);
    }

    double equalFreq (double note, double refA) { return refA * std::pow (2.0, (note - 69.0) / 12.0); }

    double TuningTable::semitones (int note) const
    {
        return 69.0 + 12.0 * std::log2 (freq[(size_t) note] / 440.0);
    }

    double TuningTable::centsFromEqual (int note) const
    {
        return (semitones (note) - note) * 100.0;
    }

    bool TuningTable::repeatsEvery12 (double tol) const
    {
        for (int n = 12; n < 128; ++n)
        {
            if (mapped[(size_t) n] != mapped[(size_t) (n % 12)]) return false;
            if (std::abs (centsFromEqual (n) - centsFromEqual (n % 12)) > tol) return false;
        }
        return true;
    }

    ParseResult parseScl (const std::string& text, const std::string& fallbackName)
    {
        ParseResult r;
        const auto lines = contentLines (text);
        if (lines.size() < 2) { r.error = "Not a Scala file: too short."; return r; }

        Scale s;
        s.description = trim (lines[0]);
        s.name = fallbackName.empty() ? s.description : fallbackName;

        int count = 0;
        size_t i = 1;
        while (i < lines.size() && trim (lines[i]).empty()) ++i;
        if (i >= lines.size() || ! parseInt (firstToken (lines[i]), count) || count < 1 || count > 1024)
        {
            r.error = "Not a Scala file: the note count is missing.";
            return r;
        }
        ++i;
        for (; i < lines.size() && (int) s.cents.size() < count; ++i)
        {
            if (trim (lines[i]).empty()) continue;
            double c = 0;
            if (! parsePitch (lines[i], c))
            {
                r.error = "Line \"" + trim (lines[i]) + "\" is not a pitch.";
                return r;
            }
            s.cents.push_back (c);
        }
        if ((int) s.cents.size() != count)
        {
            r.error = "The file says " + std::to_string (count) + " notes but has " + std::to_string (s.cents.size()) + ".";
            return r;
        }
        if (s.period() <= 0.0)
        {
            r.error = "The last pitch (the period) must be above the root.";
            return r;
        }
        if (s.name.empty()) s.name = "Untitled scale";
        r.scale = std::move (s);
        return r;
    }

    ParseResult parseKbm (const std::string& text, const std::string& fallbackName)
    {
        ParseResult r;
        std::vector<std::string> lines;
        for (auto& l : contentLines (text))
            if (! trim (l).empty()) lines.push_back (trim (l));

        if (lines.size() < 7) { r.error = "Not a keyboard mapping: too short."; return r; }
        KeyMap k;
        k.name = fallbackName;
        int v[5];
        for (int i = 0; i < 5; ++i)
            if (! parseInt (firstToken (lines[(size_t) i]), v[i])) { r.error = "Keyboard mapping: line " + std::to_string (i + 1) + " is not a number."; return r; }
        k.size = v[0]; k.firstNote = v[1]; k.lastNote = v[2]; k.middleNote = v[3]; k.referenceNote = v[4];
        k.referenceFreq = std::strtod (firstToken (lines[5]).c_str(), nullptr);
        if (! parseInt (firstToken (lines[6]), k.octaveDegree)) { r.error = "Keyboard mapping: the octave degree is missing."; return r; }

        if (k.size < 0 || k.size > 1024 || k.referenceFreq <= 0.0
            || k.middleNote < 0 || k.middleNote > 127 || k.referenceNote < 0 || k.referenceNote > 127)
        {
            r.error = "Keyboard mapping has values out of range.";
            return r;
        }
        k.firstNote = std::clamp (k.firstNote, 0, 127);
        k.lastNote = std::clamp (k.lastNote, 0, 127);
        for (int i = 0; i < k.size; ++i)
        {
            const size_t li = 7 + (size_t) i;
            int d = -1;
            if (li < lines.size())
            {
                const auto t = firstToken (lines[li]);
                if (t != "x" && t != "X" && ! parseInt (t, d)) { r.error = "Keyboard mapping: \"" + t + "\" is not a degree."; return r; }
            }
            k.map.push_back (d);
        }
        r.keyMap = std::move (k);
        return r;
    }

    std::string writeScl (const Scale& s)
    {
        std::ostringstream o;
        o << "! " << s.name << ".scl\n!\n" << s.description << "\n " << s.size() << "\n!\n";
        o.setf (std::ios::fixed);
        o.precision (5);
        for (double c : s.cents) o << " " << c << "\n";
        return o.str();
    }

    TuningTable buildTable (const Scale& s, int rootPitchClass, double refA)
    {
        TuningTable t;
        t.name = s.name;
        const int middle = 60 + std::clamp (rootPitchClass, 0, 11);
        const double rootFreq = equalFreq (middle, refA);
        for (int n = 0; n < 128; ++n)
        {
            t.freq[(size_t) n] = rootFreq * std::pow (2.0, s.centsOf (n - middle) / 1200.0);
            t.mapped[(size_t) n] = true;
        }
        return t;
    }

    TuningTable buildTable (const Scale& s, const KeyMap& k)
    {
        TuningTable t;
        t.name = s.name;
        const int octaveDegree = k.octaveDegree > 0 ? k.octaveDegree : s.size();

        // Formal cents of a key, also for unmapped keys (needed when the reference key is unmapped).
        auto keyCents = [&] (int note, bool& isMapped) -> double
        {
            const int idx = note - k.middleNote;
            isMapped = note >= k.firstNote && note <= k.lastNote;
            if (k.size == 0) return s.centsOf (idx);
            const int oct = floorDiv (idx, k.size);
            const int pos = floorMod (idx, k.size);
            int degree = k.map[(size_t) pos];
            if (degree < 0) { isMapped = false; degree = pos; }
            return s.centsOf (oct * octaveDegree + degree);
        };

        bool dummy = false;
        const double refCents = keyCents (k.referenceNote, dummy);
        for (int n = 0; n < 128; ++n)
        {
            bool m = true;
            const double c = keyCents (n, m);
            t.freq[(size_t) n] = k.referenceFreq * std::pow (2.0, (c - refCents) / 1200.0);
            t.mapped[(size_t) n] = m;
        }
        return t;
    }

    Scale equalDivision (int steps, double periodCents, const std::string& name)
    {
        std::vector<double> c;
        for (int i = 1; i <= steps; ++i) c.push_back (periodCents * i / steps);
        return fromCents (name.empty() ? std::to_string (steps) + "-EDO" : name,
                          std::to_string (steps) + " equal steps per " + (periodCents == 1200.0 ? std::string ("octave") : std::to_string ((int) std::round (periodCents)) + " cents"),
                          std::move (c));
    }

    const std::vector<LibraryEntry>& library()
    {
        static const std::vector<LibraryEntry> lib = []
        {
            std::vector<LibraryEntry> l;
            auto add = [&] (const char* cat, Scale s) { l.push_back ({ cat, std::move (s) }); };

            // Western, historical
            add ("Western", equalDivision (12, 1200.0, "12-TET (standard)"));
            add ("Western", fromRatios ("Just Intonation", "5-limit just intonation. Pure thirds and fifths, chords ring without beating.",
                { {16,15}, {9,8}, {6,5}, {5,4}, {4,3}, {45,32}, {3,2}, {8,5}, {5,3}, {9,5}, {15,8}, {2,1} }));
            add ("Western", fromRatios ("Pythagorean", "Stacked pure fifths. Bright, wide thirds, very pure fourths and fifths.",
                { {256,243}, {9,8}, {32,27}, {81,64}, {4,3}, {729,512}, {3,2}, {128,81}, {27,16}, {16,9}, {243,128}, {2,1} }));
            add ("Western", twelve ("Meantone 1/4 comma", "Renaissance keyboard tuning. Pure major thirds, soft and sweet in the near keys.",
                { 0, 76.049, 193.157, 310.265, 386.314, 503.422, 579.471, 696.578, 772.627, 889.735, 1006.843, 1082.892 }));
            add ("Western", twelve ("Werckmeister III", "Baroque well temperament (1691). Every key playable, each with its own colour.",
                { 0, 90.225, 192.180, 294.135, 390.225, 498.045, 588.270, 696.090, 792.180, 888.270, 996.090, 1092.180 }));
            add ("Western", twelve ("Kirnberger III", "Well temperament by a student of Bach. Pure C major third, smooth near keys.",
                { 0, 90.225, 193.157, 294.135, 386.314, 498.045, 590.224, 696.578, 792.180, 889.735, 996.090, 1088.269 }));
            add ("Western", twelve ("Vallotti", "18th century well temperament, still common for baroque music.",
                { 0, 94.135, 196.090, 298.045, 392.180, 501.955, 592.180, 698.045, 796.090, 894.135, 1000.000, 1090.225 }));

            // Arabic and Turkish (maqam on 12 keys: the white keys get the neutral tones)
            add ("Maqam", twelve ("Maqam Rast (on C)", "Arabic Rast on C: E and B a quarter tone low. Play from E for Sikah.",
                { 0, 100, 200, 300, 350, 500, 600, 700, 800, 900, 1000, 1050 }));
            add ("Maqam", twelve ("Maqam Bayati (on D)", "Arabic Bayati: E a quarter tone low. Play from D, with F# for Saba.",
                { 0, 100, 200, 300, 350, 500, 600, 700, 800, 900, 1000, 1100 }));
            add ("Maqam", equalDivision (24, 1200.0, "24-EDO quarter tones"));
            add ("Maqam", equalDivision (53, 1200.0, "53-EDO (Turkish comma grid)"));

            // Asia
            add ("Asia", equalDivision (5, 1200.0, "Slendro (5 equal)"));
            add ("Asia", fromCents ("Pelog (approx.)", "Javanese 7-note pelog, one common measured tuning. Every gamelan is tuned a bit differently.",
                { 120, 270, 540, 670, 785, 950, 1200 }));
            add ("Asia", fromRatios ("Shruti (22)", "Indian 22-shruti system as just ratios.",
                { {256,243}, {16,15}, {10,9}, {9,8}, {32,27}, {6,5}, {5,4}, {81,64}, {4,3}, {27,20}, {45,32}, {729,512},
                  {3,2}, {128,81}, {8,5}, {5,3}, {27,16}, {16,9}, {9,5}, {15,8}, {243,128}, {2,1} }));
            add ("Asia", fromRatios ("Japanese In (Miyako-bushi)", "Pentatonic in-scale of koto and shamisen music, just ratios.",
                { {16,15}, {4,3}, {3,2}, {8,5}, {2,1} }));

            // Equal divisions
            add ("Equal", equalDivision (19));
            add ("Equal", equalDivision (22));
            add ("Equal", equalDivision (31));
            add ("Equal", equalDivision (17));
            add ("Equal", equalDivision (10));
            add ("Equal", equalDivision (7, 1200.0, "7-EDO (Thai-like)"));

            // Experimental
            add ("Experimental", fromRatios ("Harmonic series 8\xE2\x80\x93" "16", "Overtones 8 to 16 of one fundamental. Very pure, a bit alien.",
                { {9,8}, {10,8}, {11,8}, {12,8}, {13,8}, {14,8}, {15,8}, {2,1} }));
            add ("Experimental", fromCents ("Wendy Carlos Alpha", "No octaves: 78 cent steps. Near-perfect thirds and fifths, from \"Beauty in the Beast\".",
                { 78.0 }));
            add ("Experimental", fromCents ("Wendy Carlos Beta", "No octaves: 63.8 cent steps.", { 63.8 }));
            add ("Experimental", fromCents ("Wendy Carlos Gamma", "No octaves: 35.1 cent steps, very fine.", { 35.1 }));
            add ("Experimental", equalDivision (13, 1200.0 * std::log2 (3.0), "Bohlen-Pierce"));
            l.back().scale.description = "13 steps over a tritave (3:1) instead of an octave. Built for odd harmonics.";
            add ("Experimental", fromCents ("Stretched octave 1210", "12 notes with a slightly wide octave, like a real piano.",
                { 100.833, 201.667, 302.5, 403.333, 504.167, 605, 705.833, 806.667, 907.5, 1008.333, 1109.167, 1210.0 }));
            return l;
        }();
        return lib;
    }
}
