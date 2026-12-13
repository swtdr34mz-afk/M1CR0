// Test builds: the editor as a picture, without a window (M1CR0Snapshot out.png [slot]),
// or the SWTD AUDIO page's film as frames: M1CR0Snapshot film <dir> (13.2 s, 30 fps, 1280 x 832; ffmpeg makes the mp4).
#include "Processor.h"

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    m1cr0::Processor p;
    p.prepareToPlay (48000, 256);
    if (argc > 2 && juce::String (argv[1]) == "film")
    {
        juce::File dir = juce::File::getCurrentWorkingDirectory().getChildFile (argv[2]);
        dir.createDirectory();
        p.selectSlot (0);
        p.syncNow();
        std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
        ed->setSize (1280, 832);
        // one frame per timer tick, so the editor's own timers run in between
        struct Filmer : juce::Timer
        {
            m1cr0::Processor& p; juce::Component& ed; juce::File dir; int f = 0, slot = -1;
            Filmer (m1cr0::Processor& pp, juce::Component& e, juce::File d) : p (pp), ed (e), dir (d) {}
            void timerCallback() override
            {
                const int fps = 30, frames = 396;
                const int chord[] = { 60, 64, 67, 71, 72 };
                if (f >= frames) { stopTimer(); juce::MessageManager::getInstance()->stopDispatchLoop(); return; }
                const double t = f / (double) fps;
                // 1: pick a scale (slots 1-4), 2: play it (an arpeggio), 3: any synth (slots 5-8, the chord held)
                const int want = t < 4.4 ? (int) (t / 1.1) : (t < 8.8 ? 1 : 4 + juce::jmin (3, (int) ((t - 8.8) / 1.1)));
                if (want != slot) { p.selectSlot (want); p.syncNow(); slot = want; }
                for (int k = 0; k < 5; ++k)
                {
                    bool down = false;
                    if (t >= 4.4 && t < 8.8) { const double u = std::fmod (t - 4.4, 2.2); down = u >= k * 0.3 && u < k * 0.3 + 0.9; }
                    else if (t >= 8.8) down = k != 3;
                    if (down != p.isKeyDown (chord[k])) p.playKey (chord[k], down ? 96 : 0);
                }
                for (int b = 0; b < 6; ++b) { juce::AudioBuffer<float> buf (2, 256); buf.clear(); juce::MidiBuffer mb; p.processBlock (buf, mb); }
                auto img = ed.createComponentSnapshot (ed.getLocalBounds(), true, 1.0f);
                juce::File out = dir.getChildFile (juce::String::formatted ("f%04d.png", f));
                out.deleteFile();
                juce::FileOutputStream os (out);
                juce::PNGImageFormat().writeImageToStream (img, os);
                ++f;
            }
        } filmer (p, *ed, dir);
        filmer.startTimer (20);
        juce::MessageManager::getInstance()->runDispatchLoop();
        const int frames = filmer.f;
        ed.reset();
        std::printf ("wrote %d frames into %s\n", frames, dir.getFullPathName().toRawUTF8());
        return 0;
    }
    p.selectSlot (argc > 2 ? juce::String (argv[2]).getIntValue() : 1);
    p.syncNow();
    std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
    ed->setSize (1200, 780);
    auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
    juce::File out = juce::File::getCurrentWorkingDirectory().getChildFile (argc > 1 ? argv[1] : "m1cr0.png");
    out.deleteFile();
    juce::FileOutputStream os (out);
    juce::PNGImageFormat().writeImageToStream (img, os);
    std::printf ("wrote %s\n", out.getFullPathName().toRawUTF8());
    ed.reset();
    return 0;
}
