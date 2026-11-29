#pragma once
// LISTEN: a small soft synth that plays the tuning, so you can hear a scale before any device is set up.

#include <array>
#include <cmath>

#include "Tuning.h"

namespace m1cr0
{
    class Preview
    {
    public:
        void prepare (double sr) { sampleRate = sr; for (auto& v : voices) v = {}; }

        void noteOn (int key, int vel, const TuningTable& t)
        {
            if (key < 0 || key > 127 || ! t.mapped[(size_t) key]) return;
            Voice* use = nullptr;
            for (auto& v : voices) if (v.key == key && v.level > 0.0f) use = &v;
            if (use == nullptr)
                for (auto& v : voices) if (v.level <= 0.0001f && ! v.held) { use = &v; break; }
            if (use == nullptr)
            {
                use = &voices[0];
                for (auto& v : voices) if (v.age < use->age) use = &v;
            }
            use->key = key;
            use->freq = t.freq[(size_t) key];
            use->gain = 0.12f + 0.18f * (float) vel / 127.0f;
            use->held = true;
            use->age = ++clock;
        }

        void noteOff (int key)
        {
            for (auto& v : voices) if (v.key == key) v.held = false;
        }

        void allOff() { for (auto& v : voices) v.held = false; }

        // New tuning: held notes glide to their new pitch.
        void retune (const TuningTable& t)
        {
            for (auto& v : voices) if (v.key >= 0) v.freq = t.freq[(size_t) v.key];
        }

        void render (float* left, float* right, int n)
        {
            const float attack = 1.0f / (0.006f * (float) sampleRate);
            const float release = std::exp (-1.0f / (0.35f * (float) sampleRate));
            const double twoPi = 6.283185307179586;
            for (auto& v : voices)
            {
                if (v.level <= 0.00001f && ! v.held) continue;
                const double inc = v.freq / sampleRate;
                for (int i = 0; i < n; ++i)
                {
                    if (v.held) v.level = std::min (1.0f, v.level + attack);
                    else v.level *= release;
                    v.phase += inc;
                    if (v.phase >= 1.0) v.phase -= 1.0;
                    const double p = v.phase * twoPi;
                    // Mostly sine with a touch of 2nd and 3rd harmonic: easy to hear beating, never harsh.
                    const float s = (float) (std::sin (p) + 0.28 * std::sin (2.0 * p) + 0.12 * std::sin (3.0 * p));
                    const float out = s * v.gain * v.level;
                    left[i] += out;
                    right[i] += out;
                }
                if (! v.held && v.level < 0.00001f) { v.level = 0.0f; v.key = -1; }
            }
        }

    private:
        struct Voice
        {
            int key = -1;
            double freq = 440.0, phase = 0.0;
            float gain = 0.2f, level = 0.0f;
            bool held = false;
            unsigned age = 0;
        };
        std::array<Voice, 16> voices {};
        double sampleRate = 48000.0;
        unsigned clock = 0;
    };
}
