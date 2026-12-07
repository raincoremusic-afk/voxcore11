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
        const int roomSize = juce::jmax (64, static_cast<int> (std::ceil (sampleRate * 0.82)));
        const int shimmerSize = juce::jmax (64, static_cast<int> (std::ceil (sampleRate * 0.065)));
        chorusDelay.assign (static_cast<size_t> (channels), std::vector<float> (static_cast<size_t> (chorusSize), 0.0f));
        roomDelay.assign (static_cast<size_t> (channels), std::vector<float> (static_cast<size_t> (roomSize), 0.0f));
        shimmerDelay.assign (static_cast<size_t> (channels), std::vector<float> (static_cast<size_t> (shimmerSize), 0.0f));
        chorusWrite.assign (static_cast<size_t> (channels), 0);
        roomWrite.assign (static_cast<size_t> (channels), 0);
        shimmerWrite.assign (static_cast<size_t> (channels), 0);
        phase.assign (static_cast<size_t> (channels), 0.0f);
        shimmerPhase.assign (static_cast<size_t> (channels), 0.0f);

        chorusBase = static_cast<float> (sampleRate * 0.021);
        chorusDepth = static_cast<float> (sampleRate * 0.006);
        roomTapA = juce::jmax (1, static_cast<int> (sampleRate * 0.071));
        roomTapB = juce::jmax (1, static_cast<int> (sampleRate * 0.113));
        roomTapC = juce::jmax (1, static_cast<int> (sampleRate * 0.173));
        roomTapD = juce::jmax (1, static_cast<int> (sampleRate * 0.239));
        lfoIncrement = juce::MathConstants<float>::twoPi * 0.19f / static_cast<float> (sampleRate);
        shimmerIncrement = 50.0f / static_cast<float> (sampleRate);
        reset();
    }

    void reset() override
    {
        for (auto& line : chorusDelay) std::fill (line.begin(), line.end(), 0.0f);
        for (auto& line : roomDelay) std::fill (line.begin(), line.end(), 0.0f);
        for (auto& line : shimmerDelay) std::fill (line.begin(), line.end(), 0.0f);
        std::fill (chorusWrite.begin(), chorusWrite.end(), 0);
        std::fill (roomWrite.begin(), roomWrite.end(), 0);
        std::fill (shimmerWrite.begin(), shimmerWrite.end(), 0);
        std::fill (phase.begin(), phase.end(), 0.0f);
        std::fill (shimmerPhase.begin(), shimmerPhase.end(), 0.0f);
    }

    void setMix (float newMix) noexcept
    {
        mix = juce::jlimit (0.0f, 1.0f, newMix);
    }

    void process (juce::AudioBuffer<float>& buffer) override
    {
        if (! isEnabled() || channels <= 0 || buffer.getNumSamples() <= 0 || mix <= 0.00001f)
            return;

        const float chorusProgress = smoothProgress (mix, 0.00f, 0.52f);
        const float roomProgress = smoothProgress (mix, 0.12f, 0.78f);
        const float shimmerProgress = smoothProgress (mix, 0.48f, 1.00f);
        const float harmonicProgress = smoothProgress (mix, 0.66f, 1.00f);
        const float chorusAmount = 0.18f * chorusProgress;
        const float roomAmount = 0.15f * roomProgress;
        const float shimmerAmount = 0.085f * shimmerProgress;
        const float harmonicAmount = 0.035f * harmonicProgress;
        const float dryAmount = 1.0f - chorusAmount - roomAmount - shimmerAmount - harmonicAmount;
        const int activeChannels = juce::jmin (channels, buffer.getNumChannels());
        for (int ch = 0; ch < activeChannels; ++ch)
        {
            auto* data = buffer.getWritePointer (ch);
            auto& chorus = chorusDelay[static_cast<size_t> (ch)];
            auto& room = roomDelay[static_cast<size_t> (ch)];
            auto& shimmer = shimmerDelay[static_cast<size_t> (ch)];
            int& cWrite = chorusWrite[static_cast<size_t> (ch)];
            int& rWrite = roomWrite[static_cast<size_t> (ch)];
            int& sWrite = shimmerWrite[static_cast<size_t> (ch)];
            float& lfo = phase[static_cast<size_t> (ch)];
            float& shimmerLfo = shimmerPhase[static_cast<size_t> (ch)];
            const int cSize = static_cast<int> (chorus.size());
            const int rSize = static_cast<int> (room.size());
            const int sSize = static_cast<int> (shimmer.size());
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
                const float roomSample = 0.27f * (tap (roomTapA) + tap (roomTapB))
                                       + 0.13f * (tap (roomTapC) + tap (roomTapD));
                shimmer[static_cast<size_t> (sWrite)] = input * 0.22f + roomSample * 0.42f;
                const auto readShimmer = [&shimmer, sSize, sWrite] (float delaySamples) noexcept
                {
                    float read = static_cast<float> (sWrite) - delaySamples;
                    while (read < 0.0f) read += static_cast<float> (sSize);
                    const int ia = static_cast<int> (read) % sSize, ib = (ia + 1) % sSize;
                    const float frac = read - std::floor (read);
                    return shimmer[static_cast<size_t> (ia)] * (1.0f - frac) + shimmer[static_cast<size_t> (ib)] * frac;
                };
                const float phaseA = shimmerLfo, phaseB = phaseA < 0.5f ? phaseA + 0.5f : phaseA - 0.5f;
                const float maxDelay = static_cast<float> (sampleRate * 0.040), minDelay = static_cast<float> (sampleRate * 0.020);
                const float delayA = maxDelay - (maxDelay - minDelay) * phaseA;
                const float delayB = maxDelay - (maxDelay - minDelay) * phaseB;
                const float weightA = 0.5f - 0.5f * std::cos (phaseA * juce::MathConstants<float>::twoPi);
                const float shimmerSample = readShimmer (delayA) * weightA + readShimmer (delayB) * (1.0f - weightA);
                room[static_cast<size_t> (rWrite)] = input + roomSample * 0.24f + shimmerSample * 0.10f;
                const float harmonic = std::tanh (input * 2.0f);
                data[i] = input * dryAmount + chorusSample * chorusAmount + roomSample * roomAmount
                        + shimmerSample * shimmerAmount + harmonic * harmonicAmount;
                cWrite = (cWrite + 1) % cSize; rWrite = (rWrite + 1) % rSize; sWrite = (sWrite + 1) % sSize;
                shimmerLfo += shimmerIncrement; if (shimmerLfo >= 1.0f) shimmerLfo -= 1.0f;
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
    float shimmerIncrement = 0.0f;
    float chorusBase = 926.1f;
    float chorusDepth = 264.6f;
    float lfoIncrement = 0.0f;
    int roomTapA = 749;
    int roomTapB = 1277;
    int roomTapC = 1896;
    int roomTapD = 2680;
    std::vector<std::vector<float>> chorusDelay;
    std::vector<std::vector<float>> roomDelay, shimmerDelay;
    std::vector<int> chorusWrite, roomWrite, shimmerWrite;
    std::vector<float> phase, shimmerPhase;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CoreEffect)
};
