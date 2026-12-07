#pragma once

#include <JuceHeader.h>
#include <array>
#include <algorithm>
#include <atomic>

// Single-producer (audio thread), single-consumer (GUI thread) audio tap.
// The FIFO never allocates while audio is running.
class SpectrumAnalyzer
{
public:
    struct SamplePair
    {
        float input = 0.0f;
        float output = 0.0f;
    };

    static constexpr int fifoCapacity = 32768;

    SpectrumAnalyzer() : fifo (fifoCapacity)
    {
    }

    void setSampleRate (double newSampleRate) noexcept
    {
        sampleRate.store (newSampleRate, std::memory_order_relaxed);
    }

    double getSampleRate() const noexcept
    {
        return sampleRate.load (std::memory_order_relaxed);
    }

    void pushSamples (const float* inputMono,
                      const juce::AudioBuffer<float>& outputBuffer) noexcept
    {
        if (inputMono == nullptr)
            return;

        const int numSamples = outputBuffer.getNumSamples();
        const int channels = juce::jmin (2, outputBuffer.getNumChannels());

        const float* outputPointers[2] = { nullptr, nullptr };
        for (int channel = 0; channel < channels; ++channel)
            outputPointers[channel] = outputBuffer.getReadPointer (channel);

        int start1 = 0, size1 = 0, start2 = 0, size2 = 0;
        fifo.prepareToWrite (numSamples, start1, size1, start2, size2);

        auto writeRange = [&] (int destinationStart, int count, int sourceStart)
        {
            for (int i = 0; i < count; ++i)
            {
                float output = 0.0f;

                for (int channel = 0; channel < channels; ++channel)
                    output += outputPointers[channel][sourceStart + i];

                if (channels > 0)
                    output /= static_cast<float> (channels);

                samples[static_cast<size_t> (destinationStart + i)] =
                {
                    inputMono[sourceStart + i], output
                };
            }
        };

        writeRange (start1, size1, 0);
        writeRange (start2, size2, size1);
        fifo.finishedWrite (size1 + size2);
    }

    int readSamples (SamplePair* destination, int maximumSamples) noexcept
    {
        if (destination == nullptr || maximumSamples <= 0)
            return 0;

        int start1 = 0, size1 = 0, start2 = 0, size2 = 0;
        fifo.prepareToRead (maximumSamples, start1, size1, start2, size2);

        std::copy_n (samples.data() + start1, size1, destination);
        std::copy_n (samples.data() + start2, size2, destination + size1);

        fifo.finishedRead (size1 + size2);
        return size1 + size2;
    }

private:
    juce::AbstractFifo fifo;
    std::array<SamplePair, fifoCapacity> samples {};
    std::atomic<double> sampleRate { 44100.0 };
};