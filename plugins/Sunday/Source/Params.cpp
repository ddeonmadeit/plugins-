#include "Params.h"

#include <dd_dsp/dd_dsp.h>

namespace sunday
{
namespace
{
using K = Kind;
using U = Unit;

const std::array<ParamSpec, (size_t) kNumParams>& table()
{
    static const std::array<ParamSpec, (size_t) kNumParams> t {{
        { P::vowel,        "vowel",        "Vowel",          K::Choice, 0, 6, 2, 0, U::None, &vowelNames() },
        { P::style,        "style",        "Style",          K::Choice, 0, 1, 1, 0, U::None, &styleNames() },
        { P::group,        "group",        "Voices",         K::Choice, 0, 2, 0, 0, U::None, &groupNames() },
        { P::size,         "size",         "Size",           K::Int,    1, 10, 6, 0, U::None, nullptr },
        { P::dynamics,     "dynamics",     "Dynamics",       K::Float,  0, 1, 0.6f, 0, U::Percent, nullptr },
        { P::velSens,      "velSens",      "Velocity",       K::Float,  0, 1, 0.5f, 0, U::Percent, nullptr },
        { P::attack,       "attack",       "Attack",         K::Float,  1, 3000, 25, 200, U::Ms, nullptr },
        { P::release,      "release",      "Release",        K::Float,  30, 6000, 500, 700, U::Ms, nullptr },
        { P::looseness,    "looseness",    "Looseness",      K::Float,  0, 1, 0.35f, 0, U::Percent, nullptr },
        { P::vibrato,      "vibrato",      "Vibrato",        K::Float,  0, 1, 0, 0, U::Percent, nullptr },
        { P::breath,       "breath",       "Breath",         K::Float,  0, 1, 0.2f, 0, U::Percent, nullptr },
        { P::diction,      "diction",      "Diction",        K::Float,  0, 1, 0.6f, 0, U::Percent, nullptr },
        { P::legato,       "legato",       "Legato",         K::Bool,   0, 1, 1, 0, U::None, nullptr },
        { P::glide,        "glide",        "Glide",          K::Float,  0, 600, 90, 120, U::Ms, nullptr },
        { P::tone,         "tone",         "Tone",           K::Float,  -1, 1, 0, 0, U::Bipolar, nullptr },
        { P::room,         "room",         "Room",           K::Choice, 0, 4, 2, 0, U::None, &roomNames() },
        { P::roomMix,      "roomMix",      "Room Mix",       K::Float,  0, 1, 0.3f, 0, U::Percent, nullptr },
        { P::width,        "width",        "Width",          K::Float,  0, 1, 0.8f, 0, U::Percent, nullptr },
        { P::outGain,      "outGain",      "Output",         K::Float,  -24, 12, 0, 0, U::Db, nullptr },
        { P::perfTapeStop, "perfTapeStop", "Tape Stop",      K::Bool,   0, 1, 0, 0, U::None, nullptr },
        { P::perfTapeTime, "perfTapeTime", "Tape Stop Time", K::Choice, 0, 8, 3, 0, U::None, &dd::TapeStop::timeNames() },
    }};
    return t;
}

juce::String formatValue (Unit unit, float v)
{
    switch (unit)
    {
        case U::Percent: return juce::String (juce::roundToInt (v * 100.0f)) + "%";
        case U::Hz:      return v >= 1000.0f ? juce::String (v / 1000.0f, 2) + " kHz" : juce::String (juce::roundToInt (v)) + " Hz";
        case U::Ms:      return v >= 1000.0f ? juce::String (v / 1000.0f, 2) + " s" : juce::String (v, v < 10.0f ? 1 : 0) + " ms";
        case U::Db:      return (v > 0.0f ? "+" : "") + juce::String (v, 1) + " dB";
        case U::Semis:   return (v > 0.0f ? "+" : "") + juce::String (juce::roundToInt (v)) + " st";
        case U::Bipolar: return (v > 0.0f ? "+" : "") + juce::String (juce::roundToInt (v * 100.0f));
        case U::None:    break;
    }
    return juce::String (v, 2);
}
} // namespace

const juce::StringArray& vowelNames()
{
    static const juce::StringArray n { "OOH", "OH", "AH", "EH", "EE", "MM", "WORDS" };
    return n;
}

const juce::StringArray& styleNames()
{
    static const juce::StringArray n { "Straight", "Vibrato" };
    return n;
}

const juce::StringArray& groupNames()
{
    static const juce::StringArray n { "Mixed", "Women", "Men" };
    return n;
}

const juce::StringArray& roomNames()
{
    static const juce::StringArray n { "Studio", "Chapel", "Church", "Cathedral", "Hall" };
    return n;
}

const char* id (P p)
{
    jassert (table()[(size_t) p].param == p); // table order must match the enum
    return table()[(size_t) p].id;
}

juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    for (const auto& s : table())
    {
        const juce::ParameterID pid { s.id, 1 };
        switch (s.kind)
        {
            case K::Float:
            {
                juce::NormalisableRange<float> range (s.min, s.max);
                if (s.centre > 0.0f)
                    range.setSkewForCentre (s.centre);
                const auto unit = s.unit;
                layout.add (std::make_unique<juce::AudioParameterFloat> (pid, s.name, range, s.def,
                    juce::AudioParameterFloatAttributes().withStringFromValueFunction ([unit] (float v, int) { return formatValue (unit, v); })));
                break;
            }
            case K::Int:
                layout.add (std::make_unique<juce::AudioParameterInt> (pid, s.name, (int) s.min, (int) s.max, (int) s.def));
                break;
            case K::Bool:
                layout.add (std::make_unique<juce::AudioParameterBool> (pid, s.name, s.def >= 0.5f));
                break;
            case K::Choice:
                layout.add (std::make_unique<juce::AudioParameterChoice> (pid, s.name, *s.choices, (int) s.def));
                break;
        }
    }
    return layout;
}

void ParamCache::attach (juce::AudioProcessorValueTreeState& state)
{
    for (int i = 0; i < kNumParams; ++i)
    {
        values[(size_t) i] = state.getRawParameterValue (id ((P) i));
        jassert (values[(size_t) i] != nullptr);
    }
}
} // namespace sunday
