#pragma once

#include <dd_gui/dd_gui.h>

#include "PluginProcessor.h"
#include "Views.h"

class SundayEditor : public juce::AudioProcessorEditor
{
public:
    explicit SundayEditor (SundayProcessor&);
    ~SundayEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    static constexpr int kBaseW = 1100, kBaseH = 760;

private:
    /** Everything is laid out at base size inside this, then scaled as one piece. */
    class Content : public juce::Component
    {
    public:
        explicit Content (SundayProcessor&);
        void paint (juce::Graphics&) override;
        void resized() override;

    private:
        dd::gui::TopBar topBar;
        dd::gui::DescriptionLine description;
        dd::gui::TapeStopControl tapeStop;
        LoftView loft;
        VowelKeys vowels;
        LyricConsole lyrics;
        juce::TextButton editButton { "EDIT" }, topButton { "FROM THE TOP" };
        dd::gui::Panel choir, singing, voice, room;
        juce::Rectangle<int> lyricPlate;
        dd::gui::Atmosphere atmosphere;   // keep last
    };

    SundayProcessor& proc;
    dd::gui::LookAndFeel lnf;
    juce::TooltipWindow tooltips { this, 600 };
    std::unique_ptr<Content> content;
    bool constructed = false;
};
