#pragma once

#include <JuceHeader.h>

class DSPModule
{
public:
    virtual ~DSPModule() = default;

    virtual void prepare (double sampleRate,
                          int maximumBlockSize,
                          int numChannels) = 0;

    virtual void reset() = 0;
    virtual void process (juce::AudioBuffer<float>& buffer) = 0;

    virtual int getLatencySamples() const noexcept
    {
        return 0;
    }

    void setEnabled (bool shouldBeEnabled) noexcept
    {
        enabled = shouldBeEnabled;
    }

    bool isEnabled() const noexcept
    {
        return enabled;
    }

protected:
    bool enabled = true;
};
