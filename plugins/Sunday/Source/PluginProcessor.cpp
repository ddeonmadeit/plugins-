#include "PluginProcessor.h"
#include "PluginEditor.h"

#if DD_HAS_PRESET_DATA
 #include "PresetData.h"
#endif

using sunday::P;

namespace
{
struct RoomSpec { float size, dampHz, preDelayMs, earlyScale, wet; };
constexpr RoomSpec kRooms[] = {
    { 0.10f, 7000.0f,  3.0f, 0.35f, 0.75f },   // Studio
    { 0.38f, 6000.0f,  9.0f, 0.70f, 0.95f },   // Chapel
    { 0.62f, 5200.0f, 16.0f, 1.00f, 1.00f },   // Church
    { 0.92f, 4300.0f, 26.0f, 1.60f, 1.05f },   // Cathedral
    { 0.72f, 7200.0f, 22.0f, 1.30f, 0.95f },   // Hall
};
constexpr float kEarlyL[] = { 7.1f, 11.9f, 17.3f, 23.9f, 31.1f, 41.3f };
constexpr float kEarlyR[] = { 8.3f, 13.7f, 19.1f, 26.3f, 34.7f, 44.9f };

const char* kDefaultLyrics = "A-ma-zing grace how sweet the sound";
} // namespace

SundayProcessor::SundayProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "Sunday", sunday::createLayout()),
      presets (apvts, { "GOSPEL", "CHURCH", "HUMS", "PADS", "WORDS", "SOUL", "NEO SOUL", "INTERNET GIRL", "UNIQUE" },
               DD_PLUGIN_COMPANY, DD_PLUGIN_NAME)
{
    params.attach (apvts);
    setLyrics (kDefaultLyrics);
    // Presets that sing words carry their lyric; the others leave the user's lyric alone.
    presets.onApplyExtra = [this] (const juce::var& extra)
    {
        if (extra.hasProperty ("lyrics"))
            setLyrics (extra["lyrics"].toString());
    };
    presets.onCaptureExtra = [this]
    {
        auto* obj = new juce::DynamicObject();
        obj->setProperty ("lyrics", getLyrics());
        return juce::var (obj);
    };
   #if DD_HAS_PRESET_DATA
    for (int i = 0; i < PresetData::namedResourceListSize; ++i)
    {
        int size = 0;
        if (const char* data = PresetData::getNamedResource (PresetData::namedResourceList[i], size))
            presets.addFactoryPreset (juce::String::fromUTF8 (data, size),
                                      PresetData::getNamedResourceOriginalFilename (PresetData::namedResourceList[i]));
    }
   #endif
    presets.finishLoading();
    if (presets.getNumFactoryPresets() > 0)
        presets.loadPreset (0);
}

SundayProcessor::~SundayProcessor()
{
    if (bankKind >= 0)
        shared->release (bankKind);
}

bool SundayProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
}

void SundayProcessor::prepareToPlay (double sampleRate, int)
{
    sr = sampleRate;
    choir.prepare (sr);
    space.prepare (sr);
    space.reset();
    early.prepare ((int) (0.12 * sr));
    earlyLp.setCutoff (5500.0f, sr);
    earlyLp.reset();
    sideHp1.set (dd::Biquad::Type::HighPass, 200.0f, 0.5412f, 0.0f, sr);
    sideHp2.set (dd::Biquad::Type::HighPass, 200.0f, 1.3066f, 0.0f, sr);
    sideHp1.reset();
    for (auto& d : dcIn)
    {
        d.prepare (sr);
        d.reset();
    }
    sideHp2.reset();
    for (auto& t : toneSplit)
    {
        t.setCutoff (900.0f, sr);
        t.reset();
    }
    room = -1;
    tapeStop.prepare (sr);
    clipper.prepare (sr, kChunk);
    clipper.reset();
    setLatencySamples (clipper.getLatency());
    outGainSm.reset (sr, 0.03);
    outGainSm.setCurrentAndTargetValue (dd::dbToGain (params.get (P::outGain)));
    roomMixSm.reset (sr, 0.05);
    roomMixSm.setCurrentAndTargetValue (params.get (P::roomMix));
    toneSm.reset (sr / kChunk, 0.05);
    toneSm.setCurrentAndTargetValue (params.get (P::tone));
    clock = 0;
    lastNoteOnAt = -((int64_t) 1 << 40);
}

//==============================================================================
void SundayProcessor::setLyrics (const juce::String& text)
{
    const juce::ScopedLock sl (lyricLock);
    lyricText = text;
    auto& next = sheet.beginWrite();
    shared->getLyricist().parse (text, next, display);
    next.version = ++sheetVersion;
    sheet.endWrite();
    ++lyricVersion;
}

juce::String SundayProcessor::getLyrics() const
{
    const juce::ScopedLock sl (lyricLock);
    return lyricText;
}

sunday::LyricDisplay SundayProcessor::getLyricDisplay() const
{
    const juce::ScopedLock sl (lyricLock);
    return display;
}

//==============================================================================
void SundayProcessor::updateSettings()
{
    auto& s = settings;
    s.vowelChoice = params.getInt (P::vowel);
    s.vibratoStyle = params.getInt (P::style) == 1;
    s.group = params.getInt (P::group);
    s.size = params.getInt (P::size);
    // The mod wheel rides the dynamics until the knob moves again.
    const float knob = params.get (P::dynamics);
    if (! juce::approximatelyEqual (knob, lastDynamicsKnob))
    {
        lastDynamicsKnob = knob;
        modWheel = -1.0f;
    }
    s.dynamics = modWheel >= 0.0f ? modWheel : knob;
    s.velSens = params.get (P::velSens);
    s.attackMs = params.get (P::attack);
    s.releaseMs = params.get (P::release);
    s.looseness = params.get (P::looseness);
    s.vibrato = params.get (P::vibrato);
    s.breath = params.get (P::breath);
    s.diction = params.get (P::diction);
    s.legato = params.getBool (P::legato);
    s.glideMs = params.get (P::glide);
    s.width = params.get (P::width);
}

void SundayProcessor::handleMidi (const juce::MidiMessage& m, const sunday::LyricSheet& lyric)
{
    auto& s = settings;
    if (m.isNoteOn())
    {
        sunday::Syllable syl;   // a plain "ah" when there are no words
        if (s.vowelChoice == sunday::ChoirSettings::kWords && lyric.count > 0)
        {
            // Notes that start together (a chord) share one syllable; the next note sings the next.
            if (clusterSyllable < 0 || clock - lastNoteOnAt > (int64_t) (0.04 * sr))
            {
                clusterSyllable = lyricNext % lyric.count;
                lyricNext = (clusterSyllable + 1) % lyric.count;
                lyricSung.store (clusterSyllable, std::memory_order_relaxed);
                lyricNextShown.store (lyricNext, std::memory_order_relaxed);
            }
            syl = lyric.syllables[(size_t) clusterSyllable];
        }
        lastNoteOnAt = clock;
        choir.noteOn (m.getNoteNumber(), m.getFloatVelocity(), syl, s);
    }
    else if (m.isNoteOff())
        choir.noteOff (m.getNoteNumber(), s);
    else if (m.isController())
    {
        const float v = (float) m.getControllerValue() / 127.0f;
        switch (m.getControllerNumber())
        {
            case 1:  modWheel = v; s.dynamics = v; break;
            case 11: s.expression = std::pow (v, 1.5f); break;
            case 64: choir.setSustain (m.getControllerValue() >= 64, s); break;
            default: break;
        }
        if (m.isAllNotesOff())
            choir.allNotesOff (s);
        if (m.isAllSoundOff())
            choir.reset();
    }
    else if (m.isPitchWheel())
        s.bend = (float) (m.getPitchWheelValue() - 8192) / 8192.0f * 2.0f;
}

void SundayProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int numSamples = buffer.getNumSamples();
    const int numCh = buffer.getNumChannels();
    buffer.clear();

    // The lyric starts again from the top whenever the song starts or jumps back (a loop).
    double bpm = 120.0;
    bool playing = false;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (auto b = pos->getBpm())
                bpm = juce::jlimit (30.0, 400.0, *b);
            playing = pos->getIsPlaying();
            if (auto ppq = pos->getPpqPosition())
            {
                if (playing && wasPlaying && *ppq < lastPpq - 0.01)
                    lyricRestart.store (true);
                lastPpq = *ppq;
            }
        }
    if (playing && ! wasPlaying)
        lyricRestart.store (true);
    wasPlaying = playing;

    const auto& lyric = sheet.read();
    if (lyric.version != seenVersion)
    {
        seenVersion = lyric.version;
        lyricRestart.store (true);
    }
    if (lyricRestart.exchange (false))
    {
        lyricNext = 0;
        clusterSyllable = -1;
        lyricSung.store (-1, std::memory_order_relaxed);
        lyricNextShown.store (0, std::memory_order_relaxed);
    }

    updateSettings();

    // The style's bank, shared with every other Sunday; while a new style loads, the old one sings on.
    const int kind = settings.vibratoStyle ? sunday::kVibratoBank : sunday::kStraightBank;
    if (kind != bankKind)
    {
        if (bankKind >= 0)
            shared->release (bankKind);
        shared->retain (kind);
        bankKind = kind;
    }
    if (isNonRealtime())
        shared->waitUntilReady (kind);
    const sunday::Bank* bank = shared->get (kind);
    if (bank == nullptr)
        bank = shared->get (kind == sunday::kVibratoBank ? sunday::kStraightBank : sunday::kVibratoBank);
    choir.setBank (bank, settings);

    tapeStop.set (params.getBool (P::perfTapeStop), dd::TapeStop::timeSeconds (params.getInt (P::perfTapeTime), bpm));

    auto it = midi.cbegin();
    for (int pos = 0; pos < numSamples; pos += kChunk)
    {
        const int n = std::min (kChunk, numSamples - pos);
        std::array<float, kChunk> l {}, r {};
        int done = 0;
        for (; it != midi.cend() && (*it).samplePosition < pos + n; ++it)
        {
            const int at = juce::jlimit (0, n, (*it).samplePosition - pos);
            if (at > done)
            {
                choir.render (l.data() + done, r.data() + done, at - done, settings);
                clock += at - done;
                done = at;
            }
            handleMidi ((*it).getMessage(), lyric);
        }
        if (n > done)
        {
            choir.render (l.data() + done, r.data() + done, n - done, settings);
            clock += n - done;
        }
        processChunk (l.data(), r.data(), n);
        if (numCh > 1)
        {
            std::copy (l.begin(), l.begin() + n, buffer.getWritePointer (0) + pos);
            std::copy (r.begin(), r.begin() + n, buffer.getWritePointer (1) + pos);
        }
        else
            for (int i = 0; i < n; ++i)
                buffer.getWritePointer (0)[pos + i] = 0.5f * (l[(size_t) i] + r[(size_t) i]);
    }
    scope.push (buffer.getReadPointer (0), numCh > 1 ? buffer.getReadPointer (1) : nullptr, numSamples);
}

void SundayProcessor::setRoom (int newRoom)
{
    newRoom = juce::jlimit (0, (int) std::size (kRooms) - 1, newRoom);
    if (newRoom == room)
        return;
    room = newRoom;
    const auto& spec = kRooms[room];
    space.setSize (spec.size);
    space.setDamping (spec.dampHz);
    space.setPreDelay (spec.preDelayMs);
    erScale = spec.earlyScale;
    wetGain = spec.wet;
}

void SundayProcessor::processChunk (float* L, float* R, int n)
{
    setRoom (params.getInt (P::room));
    toneSm.setTargetValue (params.get (P::tone));
    roomMixSm.setTargetValue (params.get (P::roomMix));
    outGainSm.setTargetValue (dd::dbToGain (params.get (P::outGain)));

    // Tone: a tilt around 900 Hz (up = brighter and thinner, down = darker and fuller).
    const float tone = toneSm.getNextValue();
    const float gHi = dd::dbToGain (tone * 7.0f), gLo = dd::dbToGain (-tone * 4.0f);
    std::array<int, 6> tapL {}, tapR {};
    for (size_t k = 0; k < tapL.size(); ++k)
    {
        tapL[k] = std::max (1, (int) (kEarlyL[k] * erScale * 0.001f * (float) sr));
        tapR[k] = std::max (1, (int) (kEarlyR[k] * erScale * 0.001f * (float) sr));
    }
    for (int i = 0; i < n; ++i)
    {
        float l = dcIn[0].process (L[i]), r = dcIn[1].process (R[i]);
        const float lowL = toneSplit[0].lp (l), lowR = toneSplit[1].lp (r);
        l = lowL * gLo + (l - lowL) * gHi;
        r = lowR * gLo + (r - lowR) * gHi;

        // The room: early reflections off the walls, then the tail.
        early.push (earlyLp.lp ((l + r) * 0.5f));
        float el = 0.0f, er = 0.0f, g = 0.5f;
        for (size_t k = 0; k < tapL.size(); ++k, g *= 0.78f)
        {
            el += early.readInt (tapL[k]) * g;
            er += early.readInt (tapR[k]) * g;
        }
        float wl, wr;
        space.process (l, r, wl, wr);
        const float mix = roomMixSm.getNextValue();
        const float wet = mix * wetGain;
        l = l * (1.0f - 0.45f * mix) + (wl * 1.3f + el * 0.5f) * wet;
        r = r * (1.0f - 0.45f * mix) + (wr * 1.3f + er * 0.5f) * wet;

        // Mono below ~200 Hz: the low men and the room's low end come from the middle.
        const float mid = 0.5f * (l + r);
        const float side = sideHp2.process (sideHp1.process (0.5f * (l - r)));
        l = mid + side;
        r = mid - side;

        tapeStop.process (l, r);

        // Output gain goes before the safety clipper, so a big chord turned up never passes -1 dBFS.
        const float gain = outGainSm.getNextValue();
        L[i] = l * gain;
        R[i] = r * gain;
    }

    float* chans[2] = { L, R };
    juce::dsp::AudioBlock<float> block (chans, 2, (size_t) n);
    clipper.process (block, 0.0f);
}

//==============================================================================
int SundayProcessor::getNumPrograms()           { return std::max (1, presets.getNumFactoryPresets()); }
int SundayProcessor::getCurrentProgram()        { return std::max (0, presets.getCurrentIndex()); }
void SundayProcessor::setCurrentProgram (int i)
{
    // Hosts may re-send the current program after restoring a project; don't wipe the user's tweaks.
    if (juce::isPositiveAndBelow (i, presets.getNumFactoryPresets()) && i != presets.getCurrentIndex())
        presets.loadPreset (i);
}

const juce::String SundayProcessor::getProgramName (int i)
{
    if (! juce::isPositiveAndBelow (i, presets.getNumFactoryPresets()))
        return "Init";
    return presets.get (i).name; // FL Studio names the channel after the program
}

void SundayProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    presets.writeState (state);
    state.setProperty ("lyrics", getLyrics(), nullptr);
    state.setProperty ("uiScale", editorScale, nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void SundayProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto tree = juce::ValueTree::fromXml (*xml);
            dd::replaceStateExactly (apvts, tree);
            presets.readState (tree);
            if (tree.hasProperty ("lyrics"))
                setLyrics (tree.getProperty ("lyrics").toString());
            editorScale = juce::jlimit (0.5f, 1.8f, (float) tree.getProperty ("uiScale", 1.0f));
        }
}

juce::AudioProcessorEditor* SundayProcessor::createEditor() { return new SundayEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new SundayProcessor(); }
