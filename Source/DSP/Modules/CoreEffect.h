#pragma once

#include <JuceHeader.h>
#include "../Core/DSPModule.h"

#include <algorithm>
#include <cmath>
#include <vector>

// CORE finishing stage: audible but controlled chorus, short room and harmonics.
// All delay memory is allocated in prepare(); process() performs no allocation.
class CoreEffect final : public DSPModule
{
public:
    CoreEffect() = default;

    void prepare (double newSampleRate, int maximumBlockSize, int numChannels) override
    {
        juce::ignoreUnused (maximumBlockSize);
        sampleRate = juce::jlimit (8000.0, 192000.0, newSampleRate);
        channels = juce::jlimit (1, 2, numChannels);

        const int chorusSize = juce::jmax (16, static_cast<int> (std::ceil (sampleRate * 0.060)));
        const int roomSize = juce::jmax (32, static_cast<int> (std::ceil (sampleRate * 0.090)));
        chorusDelay.assign (static_cast<size_t> (channels), std::vector<float> (static_cast<size_t> (chorusSize), 0.0f));
        roomDelay.assign (static_cast<size_t> (channels), std::vector<float> (static_cast<size_t> (roomSize), 0.0f));
        chorusWrite.assign (static_cast<size_t> (channels), 0);
        roomWrite.assign (static_cast<size_t> (channels), 0);
        phase.assign (static_cast<size_t> (channels), 0.0f);

        chorusBase = static_cast<float> (sampleRate * 0.021);
        chorusDepth = static_cast<float> (sampleRate * 0.006);
        roomTapA = juce::jmax (1, static_cast<int> (sampleRate * 0.017));
        roomTapB = juce::jmax (1, static_cast<int> (sampleRate * 0.029));
        roomTapC = juce::jmax (1, static_cast<int> (sampleRate * 0.043));
        roomTapD = juce::jmax (1, static_cast<int> (sampleRate * 0.061));
        lfoIncrement = juce::MathConstants<float>::twoPi * 0.19f / static_cast<float> (sampleRate);
        reset();
    }

    void reset() override
    {
        for (auto& line : chorusDelay) std::fill (line.begin(), line.end(), 0.0f);
        for (auto& line : roomDelay) std::fill (line.begin(), line.end(), 0.0f);
        std::fill (chorusWrite.begin(), chorusWrite.end(), 0);
        std::fill (roomWrite.begin(), roomWrite.end(), 0);
        std::fill (phase.begin(), phase.end(), 0.0f);
    }

    void setMix (float newMix) noexcept
    {
        mix = juce::jlimit (0.0f, 1.0f, newMix);
    }

    void process (juce::AudioBuffer<float>& buffer) override
    {
        if (! isEnabled() || channels <= 0 || buffer.getNumSamples() <= 0 || mix <= 0.00001f)
            return;

        const float chorusProgress = smoothProgress (mix, 0.00f, 0.62f);
        const float roomProgress = smoothProgress (mix, 0.22f, 0.88f);
        const float harmonicProgress = smoothProgress (mix, 0.58f, 1.00f);
        const float chorusAmount = 0.20f * chorusProgress;
        const float roomAmount = 0.07f * roomProgress;
        const float harmonicAmount = 0.03f * harmonicProgress;
        const float dryAmount = 1.0f - chorusAmount - roomAmount - harmonicAmount;
        const int activeChannels = juce::jmin (channels, buffer.getNumChannels());
        for (int ch = 0; ch < activeChannels; ++ch)
        {
            auto* data = buffer.getWritePointer (ch);
            auto& chorus = chorusDelay[static_cast<size_t> (ch)];
            auto& room = roomDelay[static_cast<size_t> (ch)];
            int& cWrite = chorusWrite[static_cast<size_t> (ch)];
            int& rWrite = roomWrite[static_cast<size_t> (ch)];
            float& lfo = phase[static_cast<size_t> (ch)];
            const int cSize = static_cast<int> (chorus.size());
            const int rSize = static_cast<int> (room.size());
            const float channelPhase = ch == 0 ? 0.0f : 1.35f;

            for (int i = 0; i < buffer.getNumSamples(); ++i)
            {
                const float input = data[i];
                chorus[static_cast<size_t> (cWrite)] = input;

                const float modulation = std::sin (lfo + channelPhase);
                const float delay = juce::jlimit (8.0f, static_cast<float> (cSize - 3),
                                                   chorusBase + chorusDepth * modulation);
                float readPosition = static_cast<float> (cWrite) - delay;
                while (readPosition < 0.0f) readPosition += static_cast<float> (cSize);
                const int indexA = static_cast<int> (readPosition);
                const int indexB = (indexA + 1) % cSize;
                const float fraction = readPosition - static_cast<float> (indexA);
                const float chorusSample = chorus[static_cast<size_t> (indexA)] * (1.0f - fraction)
                                         + chorus[static_cast<size_t> (indexB)] * fraction;

                const auto tap = [&room, rSize, rWrite] (int delaySamples) noexcept
                {
                    const int index = (rWrite - delaySamples + rSize) % rSize;
                    return room[static_cast<size_t> (index)];
                };
                const float roomSample = 0.34f * (tap (roomTapA) + tap (roomTapB))
                                       + 0.16f * (tap (roomTapC) + tap (roomTapD));
                room[static_cast<size_t> (rWrite)] = input + roomSample * 0.24f;

                // Harmonic colour fades in last, after chorus and room have developed.
                const float harmonic = std::tanh (input * 2.0f);
                data[i] = input * dryAmount + chorusSample * chorusAmount
                        + roomSample * roomAmount + harmonic * harmonicAmount;

                cWrite = (cWrite + 1) % cSize;
                rWrite = (rWrite + 1) % rSize;
                lfo += lfoIncrement;
                if (lfo >= juce::MathConstants<float>::twoPi)
                    lfo -= juce::MathConstants<float>::twoPi;
            }
        }
    }

private:
    static float smoothProgress (float value, float start, float end) noexcept
    {
        const float t = juce::jlimit (0.0f, 1.0f, (value - start) / juce::jmax (0.0001f, end - start));
        return t * t * (3.0f - 2.0f * t);
    }
    double sampleRate = 44100.0;
    float mix = 1.0f;
    int channels = 0;
    float chorusBase = 926.1f;
    float chorusDepth = 264.6f;
    float lfoIncrement = 0.0f;
    int roomTapA = 749;
    int roomTapB = 1277;
    int roomTapC = 1896;
    int roomTapD = 2680;
    std::vector<std::vector<float>> chorusDelay;
    std::vector<std::vector<float>> roomDelay;
    std::vector<int> chorusWrite;
    std::vector<int> roomWrite;
    std::vector<float> phase;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CoreEffect)
};
