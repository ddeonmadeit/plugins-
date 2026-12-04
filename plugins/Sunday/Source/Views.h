#pragma once

#include <dd_gui/dd_gui.h>

#include "PluginProcessor.h"

/**
    The choir loft: a dark church wall with a lit window, three risers, the singers who sing each note
    (Size per note; women in front, men behind). Faces warm up as their section sings. Drag up or down to
    change the size of the choir; right-click for automation. Stays dark in both themes, like every drawn scene.
*/
class LoftView : public juce::Component, private juce::Timer
{
public:
    explicit LoftView (SundayProcessor&);

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

private:
    struct Seat { juce::Point<float> p; float scale; bool women; float phase; };

    void timerCallback() override;
    std::vector<Seat> seats() const;
    void paintRoom (juce::Graphics&) const;
    void paintSingers (juce::Graphics&, const std::vector<Seat>&) const;

    SundayProcessor& proc;
    juce::RangedAudioParameter* size = nullptr;
    juce::RangedAudioParameter* group = nullptr;
    float levelW = 0.0f, levelM = 0.0f, time = 0.0f;
    int lastSize = -1, lastGroup = -1, lastStatus = -1;
    float dragY = 0.0f;
    int dragSize = 0;
    bool dragging = false, popup = false;
};

/** The vowel keys: OOH OH AH EH EE MM, and WORDS to sing the lyric. The lit one is what the choir sings. */
class VowelKeys : public juce::Component, private juce::Timer
{
public:
    explicit VowelKeys (SundayProcessor&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;

private:
    void timerCallback() override;
    juce::Rectangle<float> keyBounds (int index) const;
    juce::RangedAudioParameter* vowel = nullptr;
    int shown = -1;
};

/** The lyric on a console display, one syllable per note: the one just sung glows, the next is underlined. */
class LyricConsole : public juce::Component, private juce::Timer
{
public:
    explicit LyricConsole (SundayProcessor&);
    void paint (juce::Graphics&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override { editLyrics(); }
    void editLyrics();

private:
    void timerCallback() override;
    SundayProcessor& proc;
    sunday::LyricDisplay display;
    int version = -1, sung = -2, next = -2, vowel = -1, status = -1;
    float bloom = 0.0f;
};
