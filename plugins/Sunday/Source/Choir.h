#pragma once

#include <dd_dsp/dd_dsp.h>

#include "Library.h"

namespace sunday
{
/** What the processor tells the choir each block (from the parameters, the mod wheel and pitch bend). */
struct ChoirSettings
{
    static constexpr int kWords = 6;    // vowelChoice: sing the lyric

    int vowelChoice = 2;        // 0..5: OOH OH AH EH EE MM, or kWords
    bool vibratoStyle = true;   // the singers' own vibrato (soft + full takes) or straight tone
    int group = 0;              // 0 mixed (women above, men below), 1 women, 2 men
    int size = 6;               // singers per note
    float dynamics = 0.6f, velSens = 0.5f;
    float attackMs = 20.0f, releaseMs = 450.0f;
    float looseness = 0.35f, vibrato = 0.0f, breath = 0.2f, diction = 0.6f;
    bool legato = true;
    float glideMs = 90.0f;
    float width = 0.8f;
    float bend = 0.0f;          // semitones
    float expression = 1.0f;
};

/**
    The choir: every note is sung by several real singers from the bank (women above the middle of the
    keyboard, men below, both across the break). Each singer plays their own recording of the vowel with
    their own timing, tuning, drift and seat in the room; vowel changes crossfade between recordings, the
    soft and full takes crossfade with the dynamics, consonants are shaped noise and closed-mouth murmur
    around the vowels, and a hum is the singer's "oo" through a closing mouth.
*/
class ChoirEngine
{
public:
    static constexpr int kMaxVoices = 160, kMaxGroups = 48, kBlock = 16, kMaxSegs = 24, kMaxStreams = 4;

    void prepare (double sampleRate);
    void reset();

    /** The bank to sing from (null = silent). A different bank fades out what is sounding and re-sings held notes. */
    void setBank (const Bank* bank, const ChoirSettings& s);
    void noteOn (int key, float velocity, const Syllable& syllable, const ChoirSettings& s);
    void noteOff (int key, const ChoirSettings& s);
    void setSustain (bool down, const ChoirSettings& s);
    void allNotesOff (const ChoirSettings& s);
    /** Adds the choir into L and R. */
    void render (float* L, float* R, int n, const ChoirSettings& s);

    int numSounding() const noexcept;
    /** How loud the women's and men's voices are right now (0..1-ish), for the drawn loft. */
    float sectionLevel (bool women) const noexcept { return sectionLevels[women ? 0 : 1].load (std::memory_order_relaxed); }

    /** One articulation step: a consonant, a vowel change, a closing mouth. */
    struct Seg
    {
        int len = 0;                // samples
        float voice = 1.0f;         // vowel level
        float mouth = 0.0f;         // 0 open, < 0 hum (times -mouth), > 0 low-pass Hz
        float n1 = 0.0f, q1 = 1.0f, n2 = 0.0f, q2 = 1.0f;   // noise bands (0 Hz = none)
        float noiseDb = -200.0f;    // against the vowel
        uint8_t shape = 0;          // 0 sustained, 1 burst, 2 burst then aspiration
        int8_t vowel = -1;          // sung from here on (-1 = keep)
        float fadeMs = 70.0f;       // crossfade into that vowel
    };

private:
    struct Stream
    {
        const Zone* zone = nullptr;
        double pos = 0.0;
        float gain = 0.0f, target = 0.0f, rate = 0.0f;
    };

    struct Voice
    {
        bool active = false, fresh = true, released = false, releasing = false, words = false;
        int group = -1, delay = 0;
        bool women = true;
        const Singer* singer = nullptr;
        uint32_t serial = 0, rng = 1;
        int64_t age = 0;
        float key = 60.0f, pitch = 60.0f, detune = 0.0f, sag = 0.0f, velocity = 1.0f;
        float vibPhase = 0.0f, vibRate = 5.2f, drift1 = 0.0f, drift2 = 0.0f, driftRate1 = 0.2f, driftRate2 = 0.3f;
        float baseLevel = 1.0f, level = 0.0f, panL = 0.7f, panR = 0.7f, layerTh = 0.5f, vowelPick = 0.5f;
        float env = 0.0f, relCoef = 0.999f, voiceGain = 0.0f, voiceTarget = 1.0f, amp = 0.0f;
        float mouthLog = 14.0f, mouthSetting = 0.0f, closed = 0.0f;
        int vowel = vA, fadeSamples = 2000;
        Syllable syl;

        std::array<Seg, kMaxSegs> segs {};
        int numSegs = 0, segIdx = 0, segPos = 0;

        // Noise for the current consonant.
        dd::Svf nf1, nf2, mouth;
        float ng1 = 0.0f, ng2 = 0.0f, burst = 0.0f, burstCoef = 0.99f, asp = 0.0f;
        int noiseT = 0, noiseLen = 0, noiseAtt = 1, noiseRel = 1;
        uint8_t noiseShape = 0;
        bool noiseOn = false;
        dd::OnePole breathHp, breathLp;

        std::array<Stream, kMaxStreams> streams {};
    };

    struct Group
    {
        bool used = false, gate = false, sustained = false, words = false, merged = false;
        int key = 60, grace = -1, sinceStart = 0, voices = 0;
        float velocity = 1.0f;
        uint32_t serial = 0;
        Syllable syl;
    };

    void spawnSingers (int gi, const ChoirSettings& s, bool articulate);
    void spawnVoice (int gi, int singerIndex, float poolGain, const ChoirSettings& s, bool articulate);
    Voice* allocVoice();
    int allocGroup();
    void endGroup (int gi, const ChoirSettings& s, bool allowMerge);
    void releaseGroup (int gi, const ChoirSettings& s);
    void takeover (int gi, int key, const Syllable& syl, const ChoirSettings& s, bool articulate);
    void detachGroupVoices (int gi, bool quick);

    void appendOnset (Voice& v, const Syllable* syl, const VowelShape& shape, const ChoirSettings& s);
    void startRelease (Voice& v, const ChoirSettings& s);
    void addConsonant (Voice& v, int c, bool coda, int vowel, const ChoirSettings& s, float lenScale = 1.0f);
    void pushSeg (Voice& v, const Seg& seg, const ChoirSettings& s);
    void kill (Voice& v);
    double midPos (const Zone& z, Voice& v) const noexcept;
    static float sungKey (const Singer& singer, int key) noexcept;
    void enterSeg (Voice& v, const Seg& seg, const ChoirSettings& s);
    void updateStreams (Voice& v, const ChoirSettings& s, float dyn);
    const Zone* findZone (const Singer& singer, int vowel, int layer, float key) const noexcept;
    void renderTick (const ChoirSettings& s);
    void renderVoice (Voice& v, float* L, float* R, int n, const ChoirSettings& s);
    float bandNorm (float hz, float q) const noexcept;
    VowelShape shapeFor (const Group& g, const ChoirSettings& s) const noexcept;
    int ms (float milliseconds) const noexcept { return (int) (milliseconds * 0.001f * (float) sr); }
    float rand01() noexcept;

    double sr = 48000.0;
    float libRatio = 32000.0f / 48000.0f;
    const Bank* bank = nullptr;
    std::array<Voice, kMaxVoices> voices {};
    std::array<Group, kMaxGroups> groups {};
    std::array<float, 64> seats {};
    float libSr = 32000.0f;
    uint32_t serial = 0, seed = 0x9e3779b9u;
    bool sustainDown = false;
    std::array<std::atomic<float>, 2> sectionLevels {};
    std::array<float, kBlock> tickL {}, tickR {};
    int tickPos = kBlock;
};
} // namespace sunday
