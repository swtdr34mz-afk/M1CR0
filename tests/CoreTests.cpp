// M1CR0 core tests: plain asserts, run by ctest.

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>

#include "Retune.h"
#include "Tuning.h"

using namespace m1cr0;

static int failures = 0;
#define CHECK(cond) do { if (! (cond)) { std::printf ("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)
static bool near (double a, double b, double tol) { return std::abs (a - b) <= tol; }

static void testScl()
{
    const char* scl =
        "! test.scl\n!\nMeantone test\n 4\n!\n 100.0\n 5/4\n 3/2 fifth\n 2/1\n";
    auto r = parseScl (scl, "test");
    CHECK (r.error.empty());
    CHECK (r.scale && r.scale->size() == 4);
    CHECK (near (r.scale->cents[1], 386.3137, 0.001));
    CHECK (near (r.scale->cents[2], 701.955, 0.001));
    CHECK (near (r.scale->period(), 1200.0, 1e-9));
    CHECK (r.scale->description == "Meantone test");

    // Empty description line is allowed.
    auto e = parseScl ("!\n\n 1\n 2/1\n");
    CHECK (e.error.empty() && e.scale && e.scale->size() == 1);

    CHECK (! parseScl ("hello\n 3\n 1.0\n").error.empty());
    CHECK (! parseScl ("x\n 2\n abc\n 2/1\n").error.empty());
    CHECK (! parseScl ("x\n 1\n -3/2\n").error.empty());

    // Round trip through the writer.
    auto ji = library()[1].scale;
    auto back = parseScl (writeScl (ji));
    CHECK (back.scale && back.scale->size() == 12 && near (back.scale->cents[6], ji.cents[6], 1e-4));
}

static void testTables()
{
    auto t = buildTable (equalDivision (12), 0, 440.0);
    CHECK (near (t.freq[69], 440.0, 1e-9));
    CHECK (near (t.freq[60], 261.6256, 1e-3));
    CHECK (t.repeatsEvery12());

    // Just intonation on C: A is 5/3 above 12-TET C.
    const Scale& ji = library()[1].scale;
    auto j = buildTable (ji, 0, 440.0);
    CHECK (near (j.freq[60], 261.6256, 1e-3));
    CHECK (near (j.freq[69], 261.6256 * 5.0 / 3.0, 1e-3));
    CHECK (near (j.freq[72], 2 * 261.6256, 1e-3));
    CHECK (j.repeatsEvery12());
    CHECK (near (j.centsFromEqual (64), -13.686, 0.01)); // pure major third

    // Root on D moves the pattern.
    auto jd = buildTable (ji, 2, 440.0);
    CHECK (near (jd.freq[62], equalFreq (62), 1e-6));
    CHECK (near (jd.freq[66] / jd.freq[62], 1.25, 1e-9));

    // 31-EDO does not repeat every 12 keys.
    auto e31 = buildTable (equalDivision (31), 0, 440.0);
    CHECK (! e31.repeatsEvery12());
    CHECK (near (e31.freq[91] / e31.freq[60], 2.0, 1e-9));

    // Bohlen-Pierce: 13 keys = 3:1.
    for (auto& e : library())
        if (e.scale.name == "Bohlen-Pierce")
        {
            auto bp = buildTable (e.scale, 0, 440.0);
            CHECK (near (bp.freq[73] / bp.freq[60], 3.0, 1e-9));
        }

    // Every library scale gives sane numbers.
    for (auto& e : library())
    {
        auto x = buildTable (e.scale, 0, 440.0);
        CHECK (e.scale.size() > 0 && e.scale.period() > 0);
        CHECK (std::isfinite (x.freq[0]) && std::isfinite (x.freq[127]) && x.freq[61] > x.freq[60]);
    }
}

static void testKbm()
{
    // 12-key map with key 1 (C#) unmapped, A4 = 432 Hz, middle C.
    const char* kbm = "! test.kbm\n12\n0\n127\n60\n69\n432.0\n12\n0\nx\n2\n3\n4\n5\n6\n7\n8\n9\n10\n11\n";
    auto r = parseKbm (kbm, "t");
    CHECK (r.error.empty() && r.keyMap);
    CHECK (r.keyMap->map[1] == -1);
    auto t = buildTable (equalDivision (12), *r.keyMap);
    CHECK (near (t.freq[69], 432.0, 1e-9));
    CHECK (near (t.freq[60], 432.0 * std::pow (2.0, -9.0 / 12.0), 1e-6));
    CHECK (! t.mapped[61] && ! t.mapped[73] && t.mapped[62]);

    // Linear map (size 0) with 31-EDO and a reference that is not the middle key.
    auto lin = parseKbm ("0\n0\n127\n60\n60\n261.0\n0\n");
    CHECK (lin.error.empty());
    auto t31 = buildTable (equalDivision (31), *lin.keyMap);
    CHECK (near (t31.freq[60], 261.0, 1e-9) && near (t31.freq[91], 522.0, 1e-9));

    CHECK (! parseKbm ("12\n0\n").error.empty());
}

static void testSysex()
{
    // A4 = 440 is exactly 45 00 00.
    auto a = sysex::encodeFreq (440.0);
    CHECK (a[0] == 69 && a[1] == 0 && a[2] == 0);
    // Half a semitone up: fraction 8192 = 40 00.
    auto h = sysex::encodeFreq (440.0 * std::pow (2.0, 0.5 / 12.0));
    CHECK (h[0] == 69 && h[1] == 0x40 && h[2] == 0);
    for (double f : { 30.0, 261.63, 1234.5, 8000.0 })
    {
        auto e = sysex::encodeFreq (f);
        CHECK (near (sysex::decodeFreq (e[0], e[1], e[2]), f, f * 0.00001));
    }
    auto top = sysex::encodeFreq (20000.0);
    CHECK (! (top[0] == 0x7F && top[1] == 0x7F && top[2] == 0x7F));

    auto ji = buildTable (library()[1].scale, 0, 440.0);
    auto bulk = sysex::bulkDump (ji, 3, 0x7F);
    CHECK (bulk.size() == 408);
    CHECK (bulk[0] == 0xF0 && bulk[1] == 0x7E && bulk[3] == 0x08 && bulk[4] == 0x01 && bulk[5] == 3 && bulk.back() == 0xF7);
    uint8_t sum = 0;
    for (size_t i = 1; i < bulk.size() - 2; ++i) sum ^= bulk[i];
    CHECK ((sum & 0x7F) == bulk[bulk.size() - 2]);
    for (size_t i = 1; i < bulk.size() - 1; ++i) CHECK (bulk[i] < 0x80);
    // Note 64 (E, pure third) decodes back.
    const size_t o = 6 + 16 + 64 * 3;
    CHECK (near (sysex::decodeFreq (bulk[o], bulk[o + 1], bulk[o + 2]), ji.freq[64], 0.01));

    auto single = sysex::singleNoteChange (ji);
    CHECK (single.size() == 2 && single[0].size() == 7 + 64 * 4 + 1 && single[1][7] == 64);

    auto o1 = sysex::octave1Byte (ji);
    CHECK (o1.size() == 8 + 12 + 1 && o1[4] == 0x08);
    CHECK (o1[8] == 0x40);                 // C unchanged
    CHECK (o1[8 + 4] == 0x40 - 14);        // E −14 cents
    auto o2 = sysex::octave2Byte (ji);
    CHECK (o2.size() == 8 + 24 + 1 && o2[4] == 0x09);
    const int e2 = (o2[8 + 8] << 7) | o2[8 + 9];
    CHECK (near ((e2 - 8192) * 100.0 / 8192.0, -13.686, 0.02));
}

static std::vector<Msg> run (Retuner& r, std::initializer_list<Msg> in)
{
    std::vector<Msg> out;
    for (auto& m : in) r.process (m, out);
    return out;
}

static double soundingSemis (const Msg& bend, const Msg& note, double range)
{
    const int v = bend.b[1] | (bend.b[2] << 7);
    return note.b[1] + (v - 8192) / 8192.0 * range;
}

static void testRetuner()
{
    Retuner r;
    std::vector<Msg> tmp;
    Retuner::Settings s;
    s.mode = OutMode::Channels; s.firstChannel = 1; s.lastChannel = 3; s.bendRange = 48.0;
    r.setSettings (s, tmp);
    auto ji = buildTable (library()[1].scale, 0, 440.0);
    r.setTuning (ji, tmp);

    // C, E, G chord: three channels, E bent down 13.7 cents.
    auto out = run (r, { Msg::make (0x90, 60, 100), Msg::make (0x90, 64, 100), Msg::make (0x90, 67, 100) });
    CHECK (out.size() == 6);
    CHECK (out[0].type() == 0xE0 && out[1].type() == 0x90);
    CHECK (out[1].channel() != out[3].channel() && out[3].channel() != out[5].channel());
    for (auto& m : out) CHECK (m.channel() >= 1 && m.channel() <= 3);
    CHECK (near (soundingSemis (out[2], out[3], 48.0), ji.semitones (64), 0.01));
    CHECK (r.activeVoices() == 3);

    // Fourth note steals the oldest (C).
    out = run (r, { Msg::make (0x90, 72, 90) });
    CHECK (out[0].type() == 0x80 && out[0].b[1] == 60);
    CHECK (r.activeVoices() == 3);

    // Note off finds the right channel.
    out = run (r, { Msg::make (0x80, 64, 0) });
    CHECK (out.size() == 1 && out[0].type() == 0x80 && out[0].b[1] == 64);
    CHECK (r.activeVoices() == 2);

    // Mod wheel goes to every member channel.
    out = run (r, { Msg::make (0xB0, 1, 50) });
    CHECK (out.size() == 3);

    // Pitch wheel up: held voices are re-bent.
    out = run (r, { Msg::make (0xE0, 0x7F, 0x7F) });
    CHECK (out.size() == 2 && out[0].type() == 0xE0);

    // 31-EDO: keys spread out, every target is within half a semitone of its note.
    r.setTuning (buildTable (equalDivision (31), 0, 440.0), tmp);
    run (r, { Msg::make (0xE0, 0, 0x40), Msg::make (0xB0, 123, 0) });
    for (int k = 30; k < 100; ++k)
    {
        auto t = r.targetFor (k);
        CHECK (std::abs ((t.bend - 8192) / 8192.0 * 48.0) <= 0.51);
    }

    // Unmapped keys are dropped.
    auto kbm = parseKbm ("12\n0\n127\n60\n69\n440\n12\n0\nx\n2\n3\n4\n5\n6\n7\n8\n9\n10\n11\n");
    r.setTuning (buildTable (equalDivision (12), *kbm.keyMap), tmp);
    CHECK (run (r, { Msg::make (0x90, 61, 100) }).empty());

    // Mono: last note wins, legato order, falls back to the held note.
    Retuner m;
    s.mode = OutMode::Mono; s.firstChannel = 0; s.bendRange = 2.0;
    m.setSettings (s, tmp);
    m.setTuning (ji, tmp);
    run (m, { Msg::make (0x90, 60, 100) });
    out = run (m, { Msg::make (0x90, 64, 100) });
    CHECK (out.size() == 3 && out[0].type() == 0xE0 && out[1].type() == 0x90 && out[1].b[1] == 64 && out[2].type() == 0x80 && out[2].b[1] == 60);
    out = run (m, { Msg::make (0x80, 64, 0) });
    CHECK (out.size() >= 2 && out.back().type() == 0x80 && out.back().b[1] == 64);
    bool backToC = false;
    for (auto& x : out) if (x.type() == 0x90 && x.b[1] == 60) backToC = true;
    CHECK (backToC);
    out = run (m, { Msg::make (0x80, 60, 0) });
    CHECK (out.size() == 1 && out[0].type() == 0x80);
    CHECK (m.activeVoices() == 0);

    // Through: notes untouched.
    Retuner th;
    s.mode = OutMode::Through;
    th.setSettings (s, tmp);
    out = run (th, { Msg::make (0x93, 64, 100) });
    CHECK (out.size() == 1 && out[0].b[0] == 0x93 && out[0].b[1] == 64);

    // RPN messages.
    std::vector<Msg> rpn;
    bendRangeMessages (2, 48.0, rpn);
    CHECK (rpn.size() == 6 && rpn[2].b[1] == 6 && rpn[2].b[2] == 48 && rpn[0].channel() == 2);
    rpn.clear();
    mpeConfigMessages (0, 15, rpn);
    CHECK (rpn.size() == 5 && rpn[1].b[2] == 6 && rpn[2].b[2] == 15);
}

int main()
{
    testScl();
    testTables();
    testKbm();
    testSysex();
    testRetuner();
    if (failures == 0) std::printf ("All M1CR0 core tests passed.\n");
    return failures == 0 ? 0 : 1;
}
