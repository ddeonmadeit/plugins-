#pragma once

namespace dd
{

/**
    Tells the host whenever the preset changes, however it changed (the plugin's own preset keys, a
    saved session, the host's program menu), so the host's program selector shows the preset's name.
    FL Studio names a generator's channel after the program when "Auto name channels" is on.
    Keep one per processor, declared after its PresetManager.
*/
class HostProgramFollower : private juce::ChangeListener
{
public:
    HostProgramFollower (juce::AudioProcessor& p, PresetManager& m) : processor (p), presets (m)
    {
        presets.addChangeListener (this);
    }

    ~HostProgramFollower() override { presets.removeChangeListener (this); }

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override
    {
        const int index = presets.getCurrentIndex();
        if (index == lastIndex)
            return;
        lastIndex = index;
        // Only factory presets are host programs; a user preset or Init leaves the host's name as it was.
        if (! juce::isPositiveAndBelow (index, presets.getNumFactoryPresets()))
            return;
        processor.updateHostDisplay (juce::AudioProcessor::ChangeDetails().withProgramChanged (true));
    }

    juce::AudioProcessor& processor;
    PresetManager& presets;
    int lastIndex = -2;
};

} // namespace dd
