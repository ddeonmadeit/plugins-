#pragma once

#include <juce_core/juce_core.h>

#include <array>
#include <atomic>
#include <unordered_map>

namespace sunday
{
/** The five vowels the singers recorded (VocalSet: a e i o u), in library order. */
enum Vowel : uint8_t { vA = 0, vE, vI, vO, vU, kNumVowels };

/** Consonants the choir can sing (ARPAbet names). */
enum Cons : uint8_t
{
    cB, cCH, cD, cDH, cF, cG, cHH, cJH, cK, cL, cM, cN, cNG, cP, cR, cS, cSH, cT, cTH, cV, cW, cY, cZ, cZH,
    kNumCons
};

/** A sung vowel colour: a blend of two recorded vowels (mix = weight of b), optionally hummed. */
struct VowelShape
{
    uint8_t a = vA, b = vA;
    float mix = 0.0f;
    bool hum = false;   // closed-mouth (nasal) instead of open

    bool operator== (const VowelShape& o) const noexcept { return a == o.a && b == o.b && juce::exactlyEqual (mix, o.mix) && hum == o.hum; }
};

/** One sung syllable: consonants before the vowel, the vowel (and the second vowel of a diphthong,
    sung at the release, as choirs do), consonants at the release. Plain data: the audio thread reads it. */
struct Syllable
{
    std::array<uint8_t, 4> onset {};
    uint8_t numOnset = 0;
    VowelShape vowel;
    bool hasOffglide = false;
    VowelShape offglide;
    std::array<uint8_t, 4> coda {};
    uint8_t numCoda = 0;
    bool hold = false;          // "-": carry on singing the previous syllable's vowel (a melisma)
};

/** The parsed lyric: what the audio thread steps through, one syllable per new note (chords share one). */
struct LyricSheet
{
    static constexpr int kMaxSyllables = 256;
    uint32_t version = 0;       // changes with every new lyric (the choir starts it from the top)
    int count = 0;
    std::array<Syllable, kMaxSyllables> syllables {};
};

/** Text shown for each syllable (message thread only), with where each word starts. */
struct LyricDisplay
{
    juce::StringArray syllables;        // one entry per Syllable in the sheet
    juce::Array<bool> startsWord;
};

/**
    Turns typed lyrics into syllables. Words come from the CMU Pronouncing Dictionary (shipped in the
    sample library as dict.txt), with choral pronunciations for church words, then letter rules for
    words it doesn't know. "-" or "_" between words holds the previous vowel over another note.
*/
class Lyricist
{
public:
    /** Loads dict.txt (word PHONES per line). Safe to call again; cheap once loaded. */
    void loadDictionary (const juce::File& dictFile);
    bool hasDictionary() const noexcept { return ! dict.empty(); }

    void parse (const juce::String& text, LyricSheet& sheet, LyricDisplay& display) const;

    /** Phones for one word (ARPAbet, no stress digits), e.g. "AA M EH N". Exposed for tests. */
    juce::StringArray phonesFor (const juce::String& word) const;

private:
    juce::StringArray letterRules (const juce::String& word) const;
    std::unordered_map<std::string, std::string> dict;
    juce::File loadedFrom;
};

/** A vowel colour for a sustained vowel choice (OOH, OH, AH, EH, EE, MM). */
VowelShape shapeForChoice (int choice);

/**
    Lock-free hand-over of the latest value from one writer thread to one reader thread (triple buffer).
    The writer never blocks; the reader always sees a complete value.
*/
template <typename T>
class Latest
{
public:
    T& beginWrite() noexcept { return slots[(size_t) back]; }
    void endWrite() noexcept
    {
        back = middle.exchange (back | kFresh, std::memory_order_acq_rel) & kIndex;
    }
    /** Reader: returns the newest complete value (or the previous one if nothing new). */
    const T& read() noexcept
    {
        if (middle.load (std::memory_order_relaxed) & kFresh)
            front = middle.exchange (front, std::memory_order_acq_rel) & kIndex;
        return slots[(size_t) front];
    }
    const T& current() const noexcept { return slots[(size_t) front]; }

private:
    static constexpr int kFresh = 4, kIndex = 3;
    std::array<T, 3> slots {};
    int back = 0, front = 1;
    std::atomic<int> middle { 2 };
};
} // namespace sunday
