#include "Library.h"

namespace sunday
{
const Zone* Singer::find (int vowel, int layer, float note) const noexcept
{
    const auto& list = zones[(size_t) vowel][(size_t) layer];
    if (list.empty())
        return nullptr;
    const Zone* best = &list.front();
    float bestDist = 1.0e9f;
    for (const auto& z : list)
    {
        // Prefer transposing down a little over up (a voice pushed up sounds thinner).
        const float d = (float) z.note - note;
        const float dist = d >= 0.0f ? d * 0.9f : -d;
        if (dist < bestDist)
        {
            bestDist = dist;
            best = &z;
        }
    }
    return best;
}

//==============================================================================
juce::File ChoirLibrary::findInstalled()
{
    const auto env = juce::SystemStats::getEnvironmentVariable ("SUNDAY_LIBRARY", {});
    juce::Array<juce::File> candidates;
    if (env.isNotEmpty())
        candidates.add (juce::File (env));
   #if JUCE_MAC
    candidates.add (juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                        .getChildFile ("Application Support/ddeonmadeit/Sunday/Library"));
    candidates.add (juce::File::getSpecialLocation (juce::File::commonApplicationDataDirectory)
                        .getChildFile ("Application Support/ddeonmadeit/Sunday/Library"));
   #else
    candidates.add (juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                        .getChildFile ("ddeonmadeit/Sunday/Library"));
    candidates.add (juce::File::getSpecialLocation (juce::File::commonApplicationDataDirectory)
                        .getChildFile ("ddeonmadeit/Sunday/Library"));
   #endif
    for (auto& c : candidates)
        if (c.getChildFile ("catalog.json").existsAsFile())
            return c;
    return {};
}

bool ChoirLibrary::open (const juce::File& dir)
{
    singers.clear();
    directory = dir;
    if (! dir.getChildFile ("catalog.json").existsAsFile())
        return false;
    const auto catalog = juce::JSON::parse (dir.getChildFile ("catalog.json"));
    sampleRate = (double) catalog.getProperty ("sampleRate", 32000.0);
    if (auto* list = catalog["singers"].getArray())
        singers.addArray (*list);
    return ! singers.isEmpty();
}

Bank::Ptr ChoirLibrary::load (int layerMask, const std::atomic<bool>* cancel) const
{
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    Bank::Ptr bank = new Bank();
    bank->sampleRate = sampleRate;
    bank->layerMask = layerMask;
    static const juce::String vowelNames ("aeiou");

    for (const auto& sv : singers)
    {
        Singer s;
        s.id = sv["id"].toString();
        s.women = sv["group"].toString() == "women";
        s.lo = (int) sv["lo"];
        s.hi = (int) sv["hi"];
        std::array<std::vector<float>, kNumLayers> levels;
        if (auto* zones = sv["zones"].getArray())
            for (const auto& zv : *zones)
            {
                if (cancel != nullptr && cancel->load())
                    return nullptr;
                const int layer = (int) zv["layer"];
                if (juce::isPositiveAndBelow (layer, (int) kNumLayers))
                    levels[(size_t) layer].push_back ((float) (double) zv.getProperty ("loudness", -24.0));
                const int vowel = vowelNames.indexOf (zv["vowel"].toString());
                if (vowel < 0 || ! juce::isPositiveAndBelow (layer, (int) kNumLayers) || (layerMask & (1 << layer)) == 0)
                    continue;
                std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (directory.getChildFile (zv["file"].toString())));
                if (reader == nullptr)
                    continue;
                Zone z;
                z.note = (int) zv["note"];
                z.cents = (float) (double) zv["cents"];
                z.frames = (int) reader->lengthInSamples;
                z.onset = juce::jlimit (0, z.frames - 1, (int) zv["onset"]);
                z.loopStart = (int) zv["loopStart"];
                z.loopEnd = (int) zv["loopEnd"];
                z.loudness = (float) (double) zv.getProperty ("loudness", -24.0);
                // A loop the builder could only match badly would thump: the neighbouring note covers it.
                if (z.loopEnd <= z.loopStart + 64 || z.loopEnd > z.frames - 4 || (double) zv.getProperty ("loopMatch", 1.0) < 0.5)
                    continue;
                juce::AudioBuffer<float> buf ((int) reader->numChannels, z.frames);
                reader->read (&buf, 0, z.frames, 0, true, true);
                z.pcm.resize ((size_t) z.frames + 4);
                const float* src = buf.getReadPointer (0);
                for (int i = 0; i < z.frames; ++i)
                    z.pcm[(size_t) i] = (int16_t) juce::jlimit (-32767, 32767, juce::roundToInt (src[i] * 32767.0f));
                s.zones[(size_t) vowel][(size_t) layer].push_back (std::move (z));
            }
        for (auto& perVowel : s.zones)
            for (auto& list : perVowel)
                std::sort (list.begin(), list.end(), [] (const Zone& a, const Zone& b) { return a.note < b.note; });
        for (int layer = 0; layer < kNumLayers; ++layer)
        {
            auto& l = levels[(size_t) layer];
            if (l.empty())
                continue;
            std::nth_element (l.begin(), l.begin() + (long) l.size() / 2, l.end());
            const float median = l[l.size() / 2];
            // Each note keeps a quarter of how far it sat from the singer's middle (higher notes ring out a
            // little more), so playing up the keyboard doesn't jump in level from one recording to the next.
            for (auto& perVowel : s.zones)
                for (auto& z : perVowel[(size_t) layer])
                    z.gain = juce::Decibels::decibelsToGain (juce::jlimit (-12.0f, 24.0f,
                                 Singer::kLayerTargetDb[layer] - median - 0.75f * (z.loudness - median)));
        }
        bank->singers.push_back (std::move (s));
    }
    return bank->singers.empty() ? nullptr : bank;
}

//==============================================================================
ChoirShared::ChoirShared() : juce::Thread ("Sunday library")
{
    for (auto& u : users) u.store (0);
    for (auto& i : installed) i.store (nullptr);
    if (library.open (ChoirLibrary::findInstalled()))
        lyricist.loadDictionary (library.dictionaryFile());
    startThread (juce::Thread::Priority::low);
}

ChoirShared::~ChoirShared()
{
    cancel.store (true);
    stopThread (8000);
}

void ChoirShared::waitUntilReady (int kind, int timeoutMs) const
{
    const auto start = juce::Time::getMillisecondCounter();
    while (isLoading (kind) && juce::Time::getMillisecondCounter() - start < (juce::uint32) timeoutMs)
        juce::Thread::sleep (2);
}

void ChoirShared::run()
{
    while (! threadShouldExit())
    {
        const auto now = juce::Time::getMillisecondCounter();
        for (int k = 0; k < kNumBankKinds; ++k)
        {
            const bool wanted = users[(size_t) k].load (std::memory_order_relaxed) > 0;
            if (wanted && owned[(size_t) k] == nullptr && library.isOpen())
            {
                auto bank = library.load (layerMaskFor (k), &cancel);
                if (threadShouldExit())
                    return;
                owned[(size_t) k] = bank;
                installed[(size_t) k].store (bank.get(), std::memory_order_release);
                if (bank == nullptr)
                    return;     // the library is unreadable: nothing more to do
            }
            if (wanted)
                unusedSince[(size_t) k] = now;
            else if (owned[(size_t) k] != nullptr && now - unusedSince[(size_t) k] > 30000)
            {
                installed[(size_t) k].store (nullptr, std::memory_order_release);
                retired.emplace_back (now, owned[(size_t) k]);
                owned[(size_t) k] = nullptr;
            }
        }
        retired.erase (std::remove_if (retired.begin(), retired.end(), [now] (auto& r) { return now - r.first > 30000; }),
                       retired.end());
        wait (40);
    }
}
} // namespace sunday
