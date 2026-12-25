#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "Look.h"
#include "Processor.h"
#include "Widgets.h"
#include "SwtdPicture.h"

namespace m1cr0
{
    class Editor : public juce::AudioProcessorEditor,
                   public juce::FileDragAndDropTarget,
                   private juce::Timer
    {
    public:
        explicit Editor (Processor&);
        ~Editor() override;

        void paint (juce::Graphics&) override;
        void resized() override;

        bool isInterestedInFileDrag (const juce::StringArray&) override;
        void filesDropped (const juce::StringArray&, int, int) override;

        static constexpr int baseW = 1200, baseH = 780;

    private:
        class Content;
        void timerCallback() override;

        Processor& proc;
        ui::Look look;
        std::unique_ptr<Content> content;
        std::unique_ptr<juce::PropertiesFile> settings;

        swtd::SoftWindow softWindow{*this};          /* Windows: drawn in software (SwtdPicture.h) */
        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Editor)
    };
}
