#include "Choir.h"

namespace sunday
{
namespace
{
inline float white (uint32_t& s) noexcept
{
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    return (float) (int32_t) s * (1.0f / 2147483648.0f);
}

inline float smoothstep (float a, float b, float x) noexcept
{
    const float t = juce::jlimit (0.0f, 1.0f, (x - a) / (b - a));
    return t * t * (3.0f - 2.0f * t);
}

inline float moveTowards (float x, float target, float step) noexcept
{
    return x < target ? std::min (target, x + step) : std::max (target, x - step);
}

/** Hermite read; indices past the loop end wrap to its start (the builder baked the loop's crossfade in). */
inline float readZone (const Zone& z, double pos) noexcept
{
    const int i = (int) pos;
    const float f = (float) (pos - (double) i);
    const int16_t* d = z.pcm.data();
    int i0 = i - 1, i2 = i + 1, i3 = i + 2;
    if (i3 >= z.loopEnd)
    {
        const int len = z.loopEnd - z.loopStart;
        if (i2 >= z.loopEnd)
            i2 -= len;
        i3 -= len;
    }
    if (i0 < 0)
        i0 = 0;
    const float xm1 = d[i0], x0 = d[i], x1 = d[i2], x2 = d[i3];
    const float c1 = 0.5f * (x1 - xm1);
    const float c2 = xm1 - 2.5f * x0 + 2.0f * x1 - 0.5f * x2;
    const float c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
    return (((c3 * f + c2) * f + c1) * f + x0) * (1.0f / 32767.0f);
}

int pickVowel (const VowelShape& shape, float pick) noexcept { return pick < shape.mix ? shape.b : shape.a; }

// First two formants of each vowel (Hz): the breath of an "h" takes the shape of the vowel after it.
constexpr float kF1[kNumVowels] = { 750.0f, 520.0f, 300.0f, 480.0f, 330.0f };
constexpr float kF2[kNumVowels] = { 1200.0f, 1800.0f, 2300.0f, 850.0f, 760.0f };

// The RMS a vowel sits at once the library levelled its singer (-24 dB).
constexpr float kVowelRms = 0.063f;
} // namespace

//==============================================================================
void ChoirEngine::prepare (double sampleRate)
{
    sr = sampleRate;
    libRatio = (float) (libSr / sr);
    reset();
}

void ChoirEngine::reset()
{
    for (auto& v : voices)
        v.active = false;
    for (auto& g : groups)
        g.used = false;
    sustainDown = false;
    for (auto& l : sectionLevels)
        l.store (0.0f);
    tickPos = kBlock;
}

float ChoirEngine::rand01() noexcept
{
    return white (seed) * 0.5f + 0.5f;
}

float ChoirEngine::sungKey (const Singer& singer, int key) noexcept
{
    // A note out of a singer's reach is sung an octave nearer, as a real section would.
    for (int i = 0; i < 4 && key < singer.lo - 3; ++i)
        key += 12;
    for (int i = 0; i < 4 && key > singer.hi + 3; ++i)
        key -= 12;
    return (float) key;
}

float ChoirEngine::bandNorm (float hz, float q) const noexcept
{
    // White noise (RMS 0.577) through a unity-peak band-pass keeps roughly its bandwidth's share of the power.
    const float share = juce::jlimit (0.002f, 1.0f, 1.5708f * (hz / std::max (0.1f, q)) / (float) (sr * 0.5));
    return 1.0f / (0.577f * std::sqrt (share));
}

VowelShape ChoirEngine::shapeFor (const Group& g, const ChoirSettings& s) const noexcept
{
    return g.words ? g.syl.vowel : shapeForChoice (s.vowelChoice);
}

//==============================================================================
void ChoirEngine::setBank (const Bank* b, const ChoirSettings& s)
{
    if (b == bank)
        return;
    bank = b;
    if (bank != nullptr)
    {
        libSr = (float) bank->sampleRate;
        libRatio = (float) (libSr / sr);
        // Seats across the stage: women and men interleaved, nobody on the same spot.
        int w = 0, m = 0;
        for (size_t i = 0; i < bank->singers.size() && i < seats.size(); ++i)
        {
            const bool women = bank->singers[i].women;
            const float t = std::fmod ((women ? 0.31f : 0.69f) + 0.6180339f * (float) (women ? w++ : m++), 1.0f);
            seats[i] = t * 1.8f - 0.9f;
        }
    }
    for (auto& v : voices)
        if (v.active)
        {
            kill (v);
            v.group = -1;
        }
    for (int gi = 0; gi < kMaxGroups; ++gi)
    {
        groups[(size_t) gi].voices = 0;
        if (groups[(size_t) gi].used && groups[(size_t) gi].gate)
            spawnSingers (gi, s, false);
    }
}

int ChoirEngine::allocGroup()
{
    for (int i = 0; i < kMaxGroups; ++i)
        if (! groups[(size_t) i].used)
            return i;
    // All in use: take the oldest let-go note (else the oldest held one); its singers finish on their own.
    int best = -1;
    for (int pass = 0; pass < 2 && best < 0; ++pass)
        for (int i = 0; i < kMaxGroups; ++i)
            if ((pass == 1 || ! groups[(size_t) i].gate) && (best < 0 || groups[(size_t) i].serial < groups[(size_t) best].serial))
                best = i;
    detachGroupVoices (best, groups[(size_t) best].gate);
    return best;
}

ChoirEngine::Voice* ChoirEngine::allocVoice()
{
    Voice* best = nullptr;
    for (auto& v : voices)
        if (! v.active)
            return &v;
    // Steal the quietest released singer, else the oldest.
    for (auto& v : voices)
        if (v.releasing && (best == nullptr || v.amp < best->amp))
            best = &v;
    if (best == nullptr)
        for (auto& v : voices)
            if (best == nullptr || v.serial < best->serial)
                best = &v;
    if (best->group >= 0)
        --groups[(size_t) best->group].voices;
    return best;
}

void ChoirEngine::kill (Voice& v)
{
    v.released = v.releasing = true;
    v.numSegs = v.segIdx = 0;
    v.voiceTarget = 0.0f;
    v.noiseOn = false;
}

void ChoirEngine::detachGroupVoices (int gi, bool quick)
{
    for (auto& v : voices)
        if (v.active && v.group == gi)
        {
            if (quick)
                kill (v);
            v.group = -1;
        }
    groups[(size_t) gi].voices = 0;
    groups[(size_t) gi].used = false;
}

//==============================================================================
void ChoirEngine::noteOn (int key, float velocity, const Syllable& syllable, const ChoirSettings& s)
{
    if (s.legato)
    {
        // A note that follows one let go a moment ago carries on with that note's singers: they glide to
        // it and sing the new syllable without starting again.
        int best = -1;
        float bestDist = 7.5f;
        for (int gi = 0; gi < kMaxGroups; ++gi)
        {
            const auto& g = groups[(size_t) gi];
            const float d = std::abs ((float) (g.key - key));
            if (g.used && g.grace >= 0 && g.voices > 0 && d < bestDist)
            {
                best = gi;
                bestDist = d;
            }
        }
        if (best >= 0)
        {
            takeover (best, key, syllable, s, true);
            return;
        }
    }
    const int gi = allocGroup();
    auto& g = groups[(size_t) gi];
    g = Group();
    g.used = g.gate = true;
    g.key = key;
    g.velocity = velocity;
    g.words = s.vowelChoice == ChoirSettings::kWords;
    g.syl = syllable;
    g.serial = ++serial;
    spawnSingers (gi, s, true);
}

void ChoirEngine::noteOff (int key, const ChoirSettings& s)
{
    int gi = -1;
    for (int i = 0; i < kMaxGroups; ++i)
    {
        const auto& g = groups[(size_t) i];
        if (g.used && g.gate && g.key == key && (gi < 0 || g.serial > groups[(size_t) gi].serial))
            gi = i;
    }
    if (gi < 0)
        return;
    if (sustainDown)
    {
        groups[(size_t) gi].gate = false;
        groups[(size_t) gi].sustained = true;
        return;
    }
    endGroup (gi, s, true);
}

void ChoirEngine::setSustain (bool down, const ChoirSettings& s)
{
    sustainDown = down;
    if (down)
        return;
    for (int gi = 0; gi < kMaxGroups; ++gi)
        if (groups[(size_t) gi].used && groups[(size_t) gi].sustained)
        {
            groups[(size_t) gi].sustained = false;
            releaseGroup (gi, s);
        }
}

void ChoirEngine::allNotesOff (const ChoirSettings& s)
{
    for (int gi = 0; gi < kMaxGroups; ++gi)
        if (groups[(size_t) gi].used)
        {
            groups[(size_t) gi].gate = groups[(size_t) gi].sustained = false;
            releaseGroup (gi, s);
        }
}

void ChoirEngine::endGroup (int gi, const ChoirSettings& s, bool allowMerge)
{
    auto& g = groups[(size_t) gi];
    g.gate = false;
    if (! s.legato)
    {
        releaseGroup (gi, s);
        return;
    }
    if (allowMerge)
    {
        // Overlapping legato: the note pressed just before this one was let go moves these singers there.
        int best = -1;
        float bestDist = 7.5f;
        for (int hi = 0; hi < kMaxGroups; ++hi)
        {
            const auto& h = groups[(size_t) hi];
            const float d = std::abs ((float) (h.key - g.key));
            if (hi != gi && h.used && h.gate && ! h.merged && h.sinceStart < ms (90.0f) && d < bestDist)
            {
                best = hi;
                bestDist = d;
            }
        }
        if (best >= 0)
        {
            const int key = groups[(size_t) best].key;
            const Syllable syl = groups[(size_t) best].syl;
            const uint32_t newer = groups[(size_t) best].serial;
            detachGroupVoices (best, true);
            takeover (gi, key, syl, s, false);
            groups[(size_t) gi].serial = newer;
            return;
        }
    }
    g.grace = ms (60.0f);
}

void ChoirEngine::releaseGroup (int gi, const ChoirSettings& s)
{
    groups[(size_t) gi].grace = -1;
    for (auto& v : voices)
        if (v.active && v.group == gi)
            startRelease (v, s);
}

void ChoirEngine::takeover (int gi, int key, const Syllable& syl, const ChoirSettings& s, bool articulate)
{
    auto& g = groups[(size_t) gi];
    const bool words = s.vowelChoice == ChoirSettings::kWords;
    for (auto& v : voices)
    {
        if (! v.active || v.group != gi)
            continue;
        v.key = sungKey (*v.singer, key);
        v.released = v.releasing = false;
        v.fadeSamples = ms (80.0f);
        if (words && v.words && ! syl.hold)
        {
            // End the old word and start the new one without stopping the note.
            v.numSegs = v.segIdx = v.segPos = 0;
            if (articulate)
            {
                if (v.syl.hasOffglide)
                {
                    Seg o;
                    o.len = ms (60.0f);
                    o.mouth = v.mouthSetting;
                    o.vowel = (int8_t) pickVowel (v.syl.offglide, v.vowelPick);
                    o.fadeMs = 45.0f;
                    pushSeg (v, o, s);
                }
                for (int i = 0; i < v.syl.numCoda; ++i)
                    addConsonant (v, v.syl.coda[(size_t) i], true, v.vowel, s, 0.6f);
            }
            appendOnset (v, articulate ? &syl : nullptr, syl.vowel, s);
        }
        v.syl = syl;
        v.words = words;
    }
    g.key = key;
    g.syl = syl;
    g.words = words;
    g.gate = true;
    g.grace = -1;
    g.sinceStart = 0;
    g.merged = true;
}

//==============================================================================
void ChoirEngine::spawnSingers (int gi, const ChoirSettings& s, bool articulate)
{
    if (bank == nullptr || bank->singers.empty())
        return;
    const auto& g = groups[(size_t) gi];
    // Mixed: women above the middle of the keyboard, men below, both across the break (G3 .. D#4).
    const float wWomen = s.group == 1 ? 1.0f : s.group == 2 ? 0.0f : smoothstep (55.5f, 63.5f, (float) g.key);
    for (int pool = 0; pool < 2; ++pool)
    {
        const bool women = pool == 0;
        const float w = women ? wWomen : 1.0f - wWomen;
        if (w < 0.03f)
            continue;
        std::array<std::pair<float, int>, 64> cand {};
        int nc = 0;
        for (int i = 0; i < (int) bank->singers.size() && nc < (int) cand.size(); ++i)
        {
            const auto& sg = bank->singers[(size_t) i];
            if (sg.women != women)
                continue;
            const float outside = g.key < sg.lo ? (float) (sg.lo - g.key) : g.key > sg.hi ? (float) (g.key - sg.hi) : 0.0f;
            cand[(size_t) nc++] = { outside * 4.0f + rand01() * 1.5f, i };   // who reaches it, then a different mix each note
        }
        if (nc == 0)
            continue;
        const int want = juce::jlimit (1, nc, (int) std::lround ((float) s.size * (0.35f + 0.65f * w)));
        std::partial_sort (cand.begin(), cand.begin() + want, cand.begin() + nc);
        // Bigger sections get thicker, not much louder (uncorrelated singers add up as sqrt(n)).
        const float poolGain = std::sqrt (w) * std::pow ((float) want, -0.45f);
        for (int k = 0; k < want; ++k)
            spawnVoice (gi, cand[(size_t) k].second, poolGain, s, articulate);
    }
}

void ChoirEngine::spawnVoice (int gi, int singerIndex, float poolGain, const ChoirSettings& s, bool articulate)
{
    Voice* vp = allocVoice();
    auto& g = groups[(size_t) gi];
    const auto& sg = bank->singers[(size_t) singerIndex];
    Voice& v = *vp;
    v = Voice();
    v.active = true;
    v.group = gi;
    ++g.voices;
    v.singer = &sg;
    v.women = sg.women;
    v.serial = ++serial;
    v.rng = v.serial * 2654435761u + 0x6d2b79f5u;
    v.words = g.words;
    v.syl = g.syl;
    v.velocity = g.velocity;
    v.key = v.pitch = sungKey (sg, g.key);

    const float loose = s.looseness;
    v.detune = (0.03f + 0.16f * loose) * (rand01() + rand01() - 1.0f);
    v.vibRate = 4.7f + 1.1f * rand01();
    v.vibPhase = rand01() * juce::MathConstants<float>::twoPi;
    v.drift1 = rand01() * juce::MathConstants<float>::twoPi;
    v.drift2 = rand01() * juce::MathConstants<float>::twoPi;
    v.driftRate1 = 0.09f + 0.12f * rand01();
    v.driftRate2 = 0.21f + 0.2f * rand01();
    v.layerTh = 0.3f + 0.4f * rand01();
    v.vowelPick = rand01();
    const float seat = juce::jlimit (-1.0f, 1.0f, seats[(size_t) singerIndex % seats.size()] * s.width);
    const float th = (seat + 1.0f) * juce::MathConstants<float>::pi * 0.25f;
    v.panL = std::cos (th);
    v.panR = std::sin (th);
    v.baseLevel = poolGain;
    // Most singers land together; a few come in late (Looseness).
    const float late = rand01();
    v.delay = ms (0.3f + loose * 38.0f * late * late);
    v.fadeSamples = ms (45.0f);
    v.breathHp.setCutoff (1400.0f, sr);
    v.breathLp.setCutoff (6500.0f, sr);

    appendOnset (v, articulate && g.words ? &g.syl : nullptr, shapeFor (g, s), s);
}

//==============================================================================
void ChoirEngine::pushSeg (Voice& v, const Seg& seg, const ChoirSettings& s)
{
    const bool idle = v.segIdx >= v.numSegs;
    if (idle)
        v.numSegs = v.segIdx = v.segPos = 0;
    if (v.numSegs >= kMaxSegs)
        return;
    v.segs[(size_t) v.numSegs++] = seg;
    if (idle)
        enterSeg (v, seg, s);
}

void ChoirEngine::enterSeg (Voice& v, const Seg& seg, const ChoirSettings& s)
{
    v.voiceTarget = seg.voice;
    v.mouthSetting = seg.mouth;
    if (seg.vowel >= 0 && seg.vowel != v.vowel)
    {
        v.vowel = seg.vowel;
        v.fadeSamples = std::max (1, ms (seg.fadeMs));
    }
    v.noiseOn = seg.noiseDb > -100.0f && s.diction > 0.001f && seg.len > 0;
    if (! v.noiseOn)
        return;
    const float diction = 2.0f * std::pow (s.diction, 1.5f);
    const float base = kVowelRms * dd::dbToGain (seg.noiseDb) * diction * v.baseLevel * s.expression;
    v.nf1.reset();
    v.nf1.set (seg.n1, seg.q1, sr);
    v.ng1 = base * bandNorm (seg.n1, seg.q1);
    v.ng2 = 0.0f;
    if (seg.n2 > 0.0f)
    {
        v.nf2.reset();
        v.nf2.set (seg.n2, seg.q2, sr);
        v.ng2 = base * bandNorm (seg.n2, seg.q2) * (seg.shape == 2 ? 0.5f : 1.0f);
    }
    v.noiseT = 0;
    v.noiseLen = seg.len;
    v.noiseShape = seg.shape;
    v.noiseAtt = std::max (1, std::min (ms (15.0f), seg.len / 4));
    v.noiseRel = std::max (1, seg.len / 3);
    v.burst = 1.0f;
    v.burstCoef = std::exp (-1.0f / (0.005f * (float) sr));
}

void ChoirEngine::appendOnset (Voice& v, const Syllable* syl, const VowelShape& shape, const ChoirSettings& s)
{
    const int vowel = pickVowel (shape, v.vowelPick);
    if (v.numSegs == 0 && v.age == 0)
        v.vowel = vowel;
    if (syl != nullptr && ! syl->hold)
        for (int i = 0; i < syl->numOnset; ++i)
            addConsonant (v, syl->onset[(size_t) i], false, vowel, s);
    Seg fin;
    fin.len = 0;
    fin.voice = 1.0f;
    fin.mouth = shape.hum ? -1.0f : 0.0f;
    fin.vowel = (int8_t) vowel;
    fin.fadeMs = 60.0f;
    pushSeg (v, fin, s);
}

void ChoirEngine::startRelease (Voice& v, const ChoirSettings& s)
{
    if (v.released)
        return;
    v.released = true;
    if (! v.words)
        return;
    // A choir sings the end of the word at the cut-off: the second vowel of a diphthong, then the consonants.
    if (v.syl.hasOffglide)
    {
        Seg o;
        o.len = ms (110.0f);
        o.mouth = v.mouthSetting;
        o.vowel = (int8_t) pickVowel (v.syl.offglide, v.vowelPick);
        o.fadeMs = 55.0f;
        pushSeg (v, o, s);
    }
    for (int i = 0; i < v.syl.numCoda; ++i)
        addConsonant (v, v.syl.coda[(size_t) i], true, v.vowel, s);
}

void ChoirEngine::addConsonant (Voice& v, int c, bool coda, int vowel, const ChoirSettings& s, float lenScale)
{
    const float scale = (0.8f + 0.4f * s.diction) * lenScale;
    auto seg = [&] (float lenMs, float voice, float mouth, float n1 = 0.0f, float q1 = 1.0f, float n2 = 0.0f,
                    float q2 = 1.0f, float db = -200.0f, uint8_t shape = 0, int8_t toVowel = -1)
    {
        Seg g;
        g.len = ms (lenMs * scale);
        g.voice = voice;
        g.mouth = mouth;
        g.n1 = n1;
        g.q1 = q1;
        g.n2 = n2;
        g.q2 = q2;
        g.noiseDb = db;
        g.shape = shape;
        g.vowel = toVowel;
        g.fadeMs = 40.0f;
        pushSeg (v, g, s);
    };
    constexpr float hum = -1.0f;
    const int vw = juce::jlimit (0, (int) kNumVowels - 1, vowel);

    if (! coda)
    {
        switch (c)
        {
            case cS:  seg (85, 0, 0, 7200, 2.2f, 0, 1, -4); break;
            case cZ:  seg (70, 0.4f, 900, 6800, 2.0f, 0, 1, -12); break;
            case cSH: seg (90, 0, 0, 2900, 1.6f, 5000, 1.2f, -7); break;
            case cZH: seg (70, 0.4f, 900, 2900, 1.6f, 0, 1, -14); break;
            case cF:  seg (70, 0, 0, 6000, 0.35f, 0, 1, -16); break;
            case cV:  seg (55, 0.45f, 800, 5000, 0.4f, 0, 1, -22); break;
            case cTH: seg (60, 0, 0, 6500, 0.35f, 0, 1, -18); break;
            case cDH: seg (45, 0.45f, 1000, 5000, 0.4f, 0, 1, -24); break;
            case cHH: seg (65, 0, 0, kF1[vw] * 1.1f, 3.0f, kF2[vw], 3.0f, -12); break;
            case cP:  seg (42, 0, 0, 900, 0.5f, 2600, 1.0f, -6, 2); break;
            case cT:  seg (42, 0, 0, 4500, 1.2f, 1900, 1.5f, -4, 2); break;
            case cK:  seg (50, 0, 0, 2300, 2.0f, 3300, 1.0f, -5, 2); break;
            case cB:  seg (22, 0.35f, 450, 900, 0.6f, 0, 1, -16, 1); break;
            case cD:  seg (22, 0.35f, 450, 3800, 1.0f, 0, 1, -14, 1); break;
            case cG:  seg (25, 0.35f, 450, 2300, 1.5f, 0, 1, -13, 1); break;
            case cCH: seg (18, 0, 0, 4500, 1.2f, 0, 1, -6, 1); seg (70, 0, 0, 3000, 1.6f, 0, 1, -7); break;
            case cJH: seg (18, 0.35f, 450, 3800, 1.0f, 0, 1, -14, 1); seg (55, 0.4f, 900, 3000, 1.6f, 0, 1, -13); break;
            case cM:  seg (75, 0.85f, hum); break;
            case cN:  seg (62, 0.8f, hum * 1.4f); break;
            case cNG: seg (62, 0.8f, hum * 1.25f); break;
            case cL:  seg (55, 0.8f, 1100); break;
            case cR:  seg (55, 0.75f, 1500); break;
            case cW:  seg (65, 0.9f, 900, 0, 1, 0, 1, -200, 0, (int8_t) vU); break;
            case cY:  seg (55, 0.9f, 0, 0, 1, 0, 1, -200, 0, (int8_t) vI); break;
            default:  break;
        }
        return;
    }

    switch (c)
    {
        case cP:  seg (35, 0, 0); seg (60, 0, 0, 900, 0.5f, 2600, 1.0f, -8, 2); break;
        case cT:  seg (35, 0, 0); seg (60, 0, 0, 4500, 1.2f, 1900, 1.5f, -5, 2); break;
        case cK:  seg (35, 0, 0); seg (65, 0, 0, 2300, 2.0f, 3300, 1.0f, -6, 2); break;
        case cB:  seg (30, 0.3f, 450); seg (35, 0, 0, 900, 0.6f, 0, 1, -14, 1); break;
        case cD:  seg (30, 0.3f, 450); seg (35, 0, 0, 3800, 1.0f, 0, 1, -12, 1); break;
        case cG:  seg (30, 0.3f, 450); seg (35, 0, 0, 2300, 1.5f, 0, 1, -12, 1); break;
        case cCH: seg (30, 0, 0); seg (90, 0, 0, 3000, 1.6f, 0, 1, -8); break;
        case cJH: seg (30, 0.3f, 450); seg (80, 0.35f, 900, 3000, 1.6f, 0, 1, -13); break;
        case cS:  seg (140, 0, 0, 7200, 2.2f, 0, 1, -4); break;
        case cZ:  seg (115, 0.3f, 900, 6800, 2.0f, 0, 1, -11); break;
        case cSH: seg (140, 0, 0, 2900, 1.6f, 5000, 1.2f, -7); break;
        case cZH: seg (105, 0.3f, 900, 2900, 1.6f, 0, 1, -13); break;
        case cF:  seg (100, 0, 0, 6000, 0.35f, 0, 1, -15); break;
        case cV:  seg (90, 0.35f, 800, 5000, 0.4f, 0, 1, -21); break;
        case cTH: seg (95, 0, 0, 6500, 0.35f, 0, 1, -17); break;
        case cDH: seg (70, 0.35f, 1000, 5000, 0.4f, 0, 1, -22); break;
        case cM:  seg (70, 0.9f, hum); break;
        case cN:  seg (60, 0.9f, hum * 1.4f); break;
        case cNG: seg (60, 0.9f, hum * 1.25f); break;
        case cL:  seg (70, 0.85f, 1100); break;
        default:  break;   // R, W, Y, H: a choir leaves them off the end of a word
    }
}

//==============================================================================
const Zone* ChoirEngine::findZone (const Singer& singer, int vowel, int layer, float key) const noexcept
{
    if (auto* z = singer.find (vowel, layer, key))
        return z;
    static constexpr int order[] = { kStraight, kFull, kSoft };
    for (int l : order)
        if (auto* z = singer.find (vowel, l, key))
            return z;
    for (int k = 0; k < kNumVowels; ++k)   // a vowel this singer lacks: the nearest one they recorded
        for (int l : order)
            if (auto* z = singer.find ((vowel + k) % kNumVowels, l, key))
                return z;
    return nullptr;
}

double ChoirEngine::midPos (const Zone& z, Voice& v) const noexcept
{
    // Join a recording where the note has got to (still in its attack), or anywhere in its loop.
    const double p = (double) z.onset + (double) v.age * (double) libRatio;
    if (p < (double) z.loopStart)
        return p;
    return (double) z.loopStart + (double) (white (v.rng) * 0.5f + 0.5f) * (double) (z.loopEnd - z.loopStart - 2);
}

void ChoirEngine::updateStreams (Voice& v, const ChoirSettings& s, float dyn)
{
    std::array<float, kNumLayers> w {};
    if (s.vibratoStyle)
    {
        // Each singer crosses from the soft take to the full one at their own point, so the choir swells.
        const float full = smoothstep (v.layerTh - 0.14f, v.layerTh + 0.14f, dyn);
        w[kSoft] = 1.0f - full;
        w[kFull] = full;
    }
    else
        w[kStraight] = 1.0f;

    for (auto& st : v.streams)
        st.target = 0.0f;
    const float preroll = (0.008f + 0.05f * s.breath) * libSr;
    for (int layer = 0; layer < kNumLayers; ++layer)
    {
        if (w[(size_t) layer] < 0.0005f)
            continue;
        const Zone* z = findZone (*v.singer, v.vowel, layer, v.key);
        if (z == nullptr)
            continue;
        Stream* st = nullptr;
        for (auto& c : v.streams)
            if (c.zone == z)
                st = &c;
        if (st == nullptr)
        {
            for (auto& c : v.streams)
                if (c.zone == nullptr)
                {
                    st = &c;
                    break;
                }
            if (st == nullptr)
                for (auto& c : v.streams)
                    if (c.target <= 0.0f && (st == nullptr || c.gain < st->gain))
                        st = &c;
            if (st == nullptr)
                continue;
            st->zone = z;
            st->pos = v.fresh ? std::max (0.0, (double) z->onset - (double) preroll) : midPos (*z, v);
            st->gain = 0.0f;
        }
        st->target = std::sqrt (st->target * st->target + w[(size_t) layer]);
        if (v.fresh)
            st->gain = st->target;
    }
    const float rate = 1.0f / (float) std::max (1, v.fadeSamples);
    for (auto& c : v.streams)
    {
        c.rate = rate;
        if (c.zone != nullptr && c.target <= 0.0f && c.gain <= 0.0f)
            c.zone = nullptr;
    }
}

//==============================================================================
void ChoirEngine::render (float* L, float* R, int n, const ChoirSettings& s)
{
    // The singers always run in whole steps of kBlock samples, whatever block sizes the host uses (FL Studio
    // splits a block at every event, down to single samples, and per-step work is most of the cost). A step
    // is rendered ahead and handed out as asked: a note may start up to kBlock - 1 samples (0.3 ms) late.
    while (n > 0)
    {
        if (tickPos >= kBlock)
        {
            renderTick (s);
            tickPos = 0;
        }
        const int m = std::min (n, kBlock - tickPos);
        for (int i = 0; i < m; ++i)
        {
            L[i] += tickL[(size_t) (tickPos + i)];
            R[i] += tickR[(size_t) (tickPos + i)];
        }
        tickPos += m;
        L += m;
        R += m;
        n -= m;
    }
}

void ChoirEngine::renderTick (const ChoirSettings& s)
{
    constexpr int n = kBlock;
    tickL.fill (0.0f);
    tickR.fill (0.0f);
    for (auto& v : voices)
        if (v.active)
            renderVoice (v, tickL.data(), tickR.data(), n, s);

    float lw = 0.0f, lm = 0.0f;
    for (const auto& v : voices)
        if (v.active)
            (v.women ? lw : lm) += v.amp * v.amp;
    sectionLevels[0].store (std::sqrt (lw) * 12.0f, std::memory_order_relaxed);
    sectionLevels[1].store (std::sqrt (lm) * 12.0f, std::memory_order_relaxed);

    for (int gi = 0; gi < kMaxGroups; ++gi)
    {
        auto& g = groups[(size_t) gi];
        if (! g.used)
            continue;
        g.sinceStart = std::min (g.sinceStart + n, 1 << 30);
        if (g.grace >= 0)
        {
            g.grace -= n;
            if (g.grace < 0)
                releaseGroup (gi, s);
        }
        if (! g.gate && ! g.sustained && g.grace < 0 && g.voices <= 0)
            g.used = false;
    }
}

int ChoirEngine::numSounding() const noexcept
{
    int count = 0;
    for (const auto& v : voices)
        count += v.active ? 1 : 0;
    return count;
}

void ChoirEngine::renderVoice (Voice& v, float* L, float* R, int n, const ChoirSettings& s)
{
    if (v.delay > 0)
    {
        v.delay -= n;   // a late singer: starts on a later block
        if (! v.released)
            return;
        v.delay = 0;
    }
    while (v.segIdx < v.numSegs && v.segPos >= v.segs[(size_t) v.segIdx].len)
    {
        v.segPos -= v.segs[(size_t) v.segIdx].len;
        if (++v.segIdx < v.numSegs)
            enterSeg (v, v.segs[(size_t) v.segIdx], s);
    }
    if (v.released && ! v.releasing && v.segIdx >= v.numSegs)
        v.releasing = true;

    // The fixed vowels follow the Vowel control while a note sounds.
    if (! v.words && v.segIdx >= v.numSegs && ! v.released)
    {
        const auto shape = shapeForChoice (s.vowelChoice == ChoirSettings::kWords ? 2 : s.vowelChoice);
        const int want = pickVowel (shape, v.vowelPick);
        if (want != v.vowel)
        {
            v.vowel = want;
            v.fadeSamples = ms (90.0f);
        }
        v.mouthSetting = shape.hum ? -1.0f : 0.0f;
    }

    const float blockSec = (float) n / (float) sr;
    const float dyn = juce::jlimit (0.0f, 1.0f, s.dynamics + s.velSens * (v.velocity - 0.65f) * 0.9f);

    // Pitch: glide, the singer's tuning and drift, added vibrato, a little sag as the note dies.
    if (s.glideMs < 1.0f)
        v.pitch = v.key;
    else
        v.pitch += (v.key - v.pitch) * (1.0f - std::exp (-blockSec / (s.glideMs * 0.001f / 3.0f)));
    constexpr float twoPi = juce::MathConstants<float>::twoPi;
    v.vibPhase = std::fmod (v.vibPhase + twoPi * v.vibRate * blockSec, twoPi);
    v.drift1 = std::fmod (v.drift1 + twoPi * v.driftRate1 * blockSec, twoPi);
    v.drift2 = std::fmod (v.drift2 + twoPi * v.driftRate2 * blockSec, twoPi);
    const float ageSec = (float) v.age / (float) sr;
    const float vib = s.vibrato * 0.42f * smoothstep (0.18f, 0.7f, ageSec) * std::sin (v.vibPhase);
    const float drift = (0.02f + 0.1f * s.looseness) * (std::sin (v.drift1) + 0.6f * std::sin (v.drift2));
    if (v.releasing)
        v.sag += (-0.16f * (0.3f + s.looseness) - v.sag) * (1.0f - std::exp (-blockSec / 0.25f));
    const float p = v.pitch + s.bend + v.detune + drift + vib + v.sag;

    // Mouth: open (darker when soft), a hum, or a consonant's closure.
    const float f0 = dd::midiToHz (p);
    const float openHz = std::min ((float) sr * 0.45f, s.vibratoStyle ? 6500.0f * std::exp2 (dyn * 1.3f) : 3000.0f * std::exp2 (dyn * 2.4f));
    const float humHz = std::max (330.0f, f0 * 1.7f);
    float mouthHz = juce::exactlyEqual (v.mouthSetting, 0.0f) ? openHz : v.mouthSetting < 0.0f ? humHz * -v.mouthSetting : v.mouthSetting;
    mouthHz = juce::jlimit (150.0f, openHz, mouthHz);
    const float target = std::log2 (mouthHz);
    v.mouthLog = v.fresh ? target : v.mouthLog + (target - v.mouthLog) * (1.0f - std::exp (-blockSec / 0.014f));
    v.mouth.set (std::exp2 (v.mouthLog), 0.72f, sr);
    v.closed = juce::jlimit (0.0f, 1.0f, (std::log2 (openHz) - v.mouthLog) / std::max (0.5f, std::log2 (openHz) - std::log2 (humHz)));
    const float leak = 0.06f * v.closed;

    // Level: dynamics, velocity, expression; a closed mouth loses level, so give some back.
    const float dynDb = s.vibratoStyle ? -8.0f + 5.5f * dyn : -11.0f + 13.0f * dyn;
    const float velGain = 1.0f - s.velSens * 0.45f * (1.0f - v.velocity);
    const float levelEnd = v.baseLevel * dd::dbToGain (dynDb) * velGain * s.expression * (1.0f + 0.45f * v.closed);
    float envEnd;
    if (v.releasing)
    {
        const float tau = v.voiceTarget < 0.05f ? 0.012f : std::max (0.005f, s.releaseMs * 0.001f / 6.9f);
        envEnd = v.env * std::exp (-blockSec / tau);
    }
    else
        envEnd = std::min (1.0f, v.env + blockSec / std::max (0.002f, s.attackMs * 0.001f));

    updateStreams (v, s, dyn);
    if (v.fresh)
        v.voiceGain = v.voiceTarget;
    const float vgEnd = v.voiceTarget + (v.voiceGain - v.voiceTarget) * std::exp (-blockSec / 0.007f);
    const float ampEnd = envEnd * vgEnd * levelEnd;
    const float amp0 = v.fresh ? 0.0f : v.amp;
    const float dAmp = (ampEnd - amp0) / (float) n;
    v.fresh = false;

    struct Active { const Zone* z; double pos, inc; float g0, dg; Stream* st; };
    std::array<Active, kMaxStreams> act {};
    int na = 0;
    for (auto& st : v.streams)
    {
        if (st.zone == nullptr)
            continue;
        const float g1 = moveTowards (st.gain, st.target, st.rate * (float) n);
        const float zg = st.zone->gain;
        act[(size_t) na++] = { st.zone, st.pos, (double) (std::exp2 ((p - st.zone->rootNote()) * (1.0f / 12.0f)) * libRatio),
                               st.gain * zg, (g1 - st.gain) * zg / (float) n, &st };
        st.gain = g1;
    }

    const float breathGain = s.breath * 0.022f * (1.0f - 0.8f * v.closed);
    for (int i = 0; i < n; ++i)
    {
        float x = 0.0f;
        for (int k = 0; k < na; ++k)
        {
            auto& a = act[(size_t) k];
            x += readZone (*a.z, a.pos) * (a.g0 + a.dg * (float) i);
            a.pos += a.inc;
            if (a.pos >= (double) a.z->loopEnd)
                a.pos -= (double) (a.z->loopEnd - a.z->loopStart);
        }
        const float a = amp0 + dAmp * (float) (i + 1);
        float out = (v.mouth.lp (x) + leak * x) * a;
        if (breathGain > 0.0f)
            out += v.breathLp.lp (v.breathHp.hp (white (v.rng))) * breathGain * a;
        if (v.noiseOn)
        {
            const float w = white (v.rng);
            const float ramp = juce::jlimit (0.0f, 1.0f, std::min ((float) v.noiseT / (float) v.noiseAtt,
                                                                   (float) (v.noiseLen - v.noiseT) / (float) v.noiseRel));
            const float e1 = v.noiseShape == 0 ? ramp : v.burst;
            const float e2 = v.noiseShape == 1 ? v.burst : ramp;
            v.burst *= v.burstCoef;
            float lp, bp, hp;
            v.nf1.process (w, lp, bp, hp);
            float nz = v.nf1.k * bp * v.ng1 * e1;
            if (v.ng2 > 0.0f)
            {
                v.nf2.process (w, lp, bp, hp);
                nz += v.nf2.k * bp * v.ng2 * e2;
            }
            out += nz;
            if (++v.noiseT >= v.noiseLen)
                v.noiseOn = false;
        }
        L[i] += out * v.panL;
        R[i] += out * v.panR;
    }
    for (int k = 0; k < na; ++k)
        act[(size_t) k].st->pos = act[(size_t) k].pos;

    v.amp = ampEnd;
    v.env = envEnd;
    v.voiceGain = vgEnd;
    v.level = levelEnd;
    v.segPos += n;
    v.age += n;
    if (v.releasing && v.env < 1.0e-4f && ! v.noiseOn)
    {
        v.active = false;
        if (v.group >= 0)
            --groups[(size_t) v.group].voices;
        v.group = -1;
    }
}
} // namespace sunday
