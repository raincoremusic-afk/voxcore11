#pragma once

#include <JuceHeader.h>
#include "DSPModule.h"

#include <memory>
#include <vector>

class DSPChain
{
public:
    void prepare (double sampleRate,
                  int maximumBlockSize,
                  int numChannels)
    {
        for (auto& module : modules)
            module->prepare (sampleRate, maximumBlockSize, numChannels);
    }

    void reset()
    {
        for (auto& module : modules)
            module->reset();
    }

    void process (juce::AudioBuffer<float>& buffer)
    {
        for (auto& module : modules)
        {
            if (module->isEnabled())
                module->process (buffer);
        }
    }

    void addModule (std::unique_ptr<DSPModule> module)
    {
        if (module != nullptr)
            modules.push_back (std::move (module));
    }

    int getLatencySamples() const noexcept
    {
        int total = 0;

        for (const auto& module : modules)
            total += module->getLatencySamples();

        return total;
    }

    void clear()
    {
        modules.clear();
    }

private:
    std::vector<std::unique_ptr<DSPModule>> modules;
};
