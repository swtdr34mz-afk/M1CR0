// Test builds: the editor as a picture, without a window (M1CR0Snapshot out.png [slot]).
#include "Processor.h"

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    m1cr0::Processor p;
    p.prepareToPlay (48000, 256);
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
