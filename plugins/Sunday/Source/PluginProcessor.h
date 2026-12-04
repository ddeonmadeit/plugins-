#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <dd_core/dd_core.h>
#include <dd_dsp/dd_dsp.h>

#include "Choir.h"
#include "Params.h"

class SundayProcessor : public juce::AudioProcessor
{
public:
    SundayProcessor();
    ~SundayProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return DD_PLUGIN_NAME; }
    bool acceptsMidi() const override  { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 6.0; }

    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    //==============================================================================
    /** The lyric the choir sings in WORDS mode (any thread but the audio thread). */
    void setLyrics (const juce::String& text);
    juce::String getLyrics() const;
    /** The parsed syllables to show, and a counter that moves whenever they change. */
    sunday::LyricDisplay getLyricDisplay() const;
    int getLyricVersion() const noexcept { return lyricVersion.load(); }
    /** The syllable sung last (-1: none yet) and the one the next note sings. */
    int getLyricSung() const noexcept { return lyricSung.load (std::memory_order_relaxed); }
    int getLyricNext() const noexcept { return lyricNextShown.load (std::memory_order_relaxed); }
    void restartLyrics() noexcept { lyricRestart.store (true); }

    bool libraryInstalled() const noexcept { return shared->getLibrary().isOpen(); }
    bool libraryLoading() const noexcept { return bankKind >= 0 && shared->isLoading (bankKind); }
    float sectionLevel (bool women) const noexcept { return choir.sectionLevel (women); }

    juce::AudioProcessorValueTreeState apvts;
    dd::PresetManager presets;
    dd::ScopeBuffer scope;
    float editorScale = 1.0f;

private:
    static constexpr int kChunk = 64;
    void handleMidi (const juce::MidiMessage& m, const sunday::LyricSheet& sheet);
    void updateSettings();
    void processChunk (float* L, float* R, int n);
    void setRoom (int room);

    juce::SharedResourcePointer<sunday::ChoirShared> shared;
    sunday::ParamCache params;
    sunday::ChoirEngine choir;
    sunday::ChoirSettings settings;
    double sr = 44100.0;
    int bankKind = -1;

    // Lyrics: parsed on the writer's thread, handed to the audio thread through a triple buffer.
    sunday::Latest<sunday::LyricSheet> sheet;
    mutable juce::CriticalSection lyricLock;
    juce::String lyricText;
    sunday::LyricDisplay display;
    uint32_t sheetVersion = 0, seenVersion = 0;
    std::atomic<int> lyricVersion { 0 }, lyricSung { -1 }, lyricNextShown { 0 };
    std::atomic<bool> lyricRestart { false };
    int lyricNext = 0, clusterSyllable = -1;
    int64_t clock = 0, lastNoteOnAt = -(int64_t) 1 << 40;
    bool wasPlaying = false;
    double lastPpq = 0.0;

    // MIDI controllers.
    float modWheel = -1.0f, lastDynamicsKnob = -1.0f;

    // Output: tone tilt, room (early reflections + FDN), tape stop, clipper, gain.
    std::array<dd::OnePole, 2> toneSplit;
    dd::Space space;
    dd::DelayBuffer early;
    dd::OnePole earlyLp;
    std::array<dd::DcBlocker, 2> dcIn; // the recorded voices' waveforms are lopsided: their envelopes leave DC
    dd::Biquad sideHp1, sideHp2; // keeps the low end mono: singers sit across the stage, the sub must not
    int room = -1;
    float erScale = 1.0f, wetGain = 1.0f;
    juce::SmoothedValue<float> outGainSm { 1.0f }, roomMixSm { 0.3f }, toneSm { 0.0f };
    dd::TapeStop tapeStop;
    dd::Clipper clipper;

    dd::HostProgramFollower hostProgram { *this, presets };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SundayProcessor)
};
