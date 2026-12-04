#pragma once

#include <juce_audio_formats/juce_audio_formats.h>

#include "Lyrics.h"

#include <map>

namespace sunday
{
/** Dynamic layers in the library: soft (pp, with the singers' vibrato), straight (no vibrato), full (forte). */
enum Layer { kSoft = 0, kStraight, kFull, kNumLayers };

/** One recorded note of one singer: mono 16-bit, attack then a seamless loop. */
struct Zone
{
    int note = 60;
    float cents = 0.0f;             // pitch of the recording against `note`; played back in tune
    int frames = 0, onset = 0;      // onset: where the voice starts (before it: the breath)
    int loopStart = 0, loopEnd = 0;
    float loudness = -24.0f;        // dB, as measured by the library builder
    float gain = 1.0f;              // levels the singer's take of this layer (see Singer::kLayerTargetDb)
    std::vector<int16_t> pcm;       // frames + 4 padding

    float rootNote() const noexcept { return (float) note + cents * 0.01f; }
};

struct Singer
{
    juce::String id;
    bool women = true;              // the women's pool sings soprano and alto (with the countertenor)
    int lo = 60, hi = 72;           // where the singer has recordings

    /** Where each layer's median note lands once levelled: the soft take a little under the straight one,
        the full take over it, the same for every singer (some sang their forte 10 dB over their straight). */
    static constexpr float kLayerTargetDb[3] = { -29.0f, -24.0f, -21.0f };
    std::array<std::array<std::vector<Zone>, kNumLayers>, kNumVowels> zones;   // each sorted by note

    /** The recording nearest `note` for a vowel and layer, or nullptr if that layer isn't loaded. */
    const Zone* find (int vowel, int layer, float note) const noexcept;
    bool hasLayer (int layer) const noexcept { return ! zones[0][(size_t) layer].empty(); }
};

/** The singers with some of their layers decoded. Immutable once loaded; shared with the audio thread. */
class Bank : public juce::ReferenceCountedObject
{
public:
    using Ptr = juce::ReferenceCountedObjectPtr<Bank>;
    double sampleRate = 32000.0;
    int layerMask = 0;
    std::vector<Singer> singers;
};

/**
    The installed library (catalog.json, FLAC, dict.txt). Located via $SUNDAY_LIBRARY, then
    ~/Library/Application Support/ddeonmadeit/Sunday/Library and /Library/... on macOS, or
    C:\ProgramData\ddeonmadeit\Sunday\Library (and the user's AppData) on Windows.
*/
class ChoirLibrary
{
public:
    static juce::File findInstalled();
    bool open (const juce::File& dir);
    bool isOpen() const noexcept { return ! singers.isEmpty(); }
    juce::File dictionaryFile() const { return directory.getChildFile ("dict.txt"); }

    /** Decodes the layers in `layerMask` (bit per Layer) for every singer. Blocking: background thread only. */
    Bank::Ptr load (int layerMask, const std::atomic<bool>* cancel = nullptr) const;

private:
    juce::File directory;
    double sampleRate = 32000.0;
    juce::Array<juce::var> singers;
};

/** What a style sings from: Straight uses the straight layer; Vibrato crossfades soft and full. */
enum BankKind { kStraightBank = 0, kVibratoBank, kNumBankKinds };
inline int layerMaskFor (int kind) noexcept { return kind == kStraightBank ? (1 << kStraight) : (1 << kSoft) | (1 << kFull); }

/**
    Shared by every Sunday instance in the process (juce::SharedResourcePointer): the installed library,
    the pronouncing dictionary and the decoded banks, so three choir tracks cost the memory of one.
    Instances say which bank kinds they need through atomics; this thread loads them and installs each as
    a raw pointer the audio threads read. Reference counts only change here; a bank nobody has wanted for
    30 s is unloaded, and waits another 30 s in a retire pool before it is freed.
*/
class ChoirShared : private juce::Thread
{
public:
    ChoirShared();
    ~ChoirShared() override;

    const ChoirLibrary& getLibrary() const noexcept { return library; }
    const Lyricist& getLyricist() const noexcept { return lyricist; }

    /** An instance starts / stops needing a bank kind. Lock-free (audio thread safe). */
    void retain (int kind) noexcept  { users[(size_t) kind].fetch_add (1, std::memory_order_relaxed); }
    void release (int kind) noexcept { users[(size_t) kind].fetch_sub (1, std::memory_order_relaxed); }
    const Bank* get (int kind) const noexcept { return installed[(size_t) kind].load (std::memory_order_acquire); }
    bool isLoading (int kind) const noexcept
    {
        return library.isOpen() && users[(size_t) kind].load (std::memory_order_relaxed) > 0 && get (kind) == nullptr;
    }
    /** Blocks until a kind someone wants is loaded (offline renders). */
    void waitUntilReady (int kind, int timeoutMs = 120000) const;

private:
    void run() override;

    ChoirLibrary library;
    Lyricist lyricist;
    std::array<std::atomic<int>, kNumBankKinds> users {};
    std::array<std::atomic<const Bank*>, kNumBankKinds> installed {};
    std::array<Bank::Ptr, kNumBankKinds> owned;
    std::array<juce::uint32, kNumBankKinds> unusedSince {};
    std::atomic<bool> cancel { false };
    std::vector<std::pair<juce::uint32, Bank::Ptr>> retired;
};
} // namespace sunday
