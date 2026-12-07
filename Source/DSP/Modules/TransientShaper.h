#pragma once

#include <JuceHeader.h>
#include "../Core/DSPModule.h"

#include <algorithm>
#include <cmath>
#include <vector>

// Two-band transient shaper. The low-pass stage is a pair of one-pole filters;
// the high band is the complementary residual, so LOW + HIGH reconstructs the
// original signal exactly when both bands are neutral.
class TransientShaper final : public DSPModule
{
public:
    // The JUCE non-copyable macro declares a copy constructor,
    // which suppresses the compiler-generated default constructor.
    TransientShaper() = default;

    void prepare (double newSampleRate,
                  int maximumBlockSize,
                  int numChannels) override
    {
        juce::ignoreUnused (maximumBlockSize);
        sampleRate = juce::jmax (8000.0, newSampleRate);
        preparedChannels = juce::jlimit (1, 2, numChannels);
        channelStates.assign (static_cast<size_t> (preparedChannels), ChannelState {});
        updateEnvelopeCoefficients();
        updateCrossoverCoefficient();
        reset();
    }

    void reset() override
    {
        for (auto& state : channelStates)
            state = {};
    }

    void setParameters (bool shouldBeEnabled,
                        float newCrossoverHz,
                        float newLowAttack,
                        float newLowSustain,
                        float newHighAttack,
                        float newHighSustain) noexcept
    {
        setEnabled (shouldBeEnabled);
        const float boundedCrossover = juce::jlimit (80.0f, 1600.0f, newCrossoverHz);
        if (boundedCrossover != crossoverHz)
        {
            crossoverHz = boundedCrossover;
            updateCrossoverCoefficient();
        }

        lowAttack = juce::jlimit (-100.0f, 100.0f, newLowAttack) * 0.01f;
        lowSustain = juce::jlimit (-100.0f, 100.0f, newLowSustain) * 0.01f;
        highAttack = juce::jlimit (-100.0f, 100.0f, newHighAttack) * 0.01f;
        highSustain = juce::jlimit (-100.0f, 100.0f, newHighSustain) * 0.01f;
    }

    void process (juce::AudioBuffer<float>& buffer) override
    {
        if (! isEnabled() || preparedChannels <= 0 || buffer.getNumSamples() <= 0)
            return;

        const int channels = juce::jmin (preparedChannels, buffer.getNumChannels());
        const int samples = buffer.getNumSamples();

        for (int channel = 0; channel < channels; ++channel)
        {
            auto* data = buffer.getWritePointer (channel);
            auto& state = channelStates[static_cast<size_t> (channel)];

            for (int sample = 0; sample < samples; ++sample)
            {
                const float input = data[sample];

                // Complementary two-pole low band and residual high band.
                state.lowPole1 += crossoverCoefficient * (input - state.lowPole1);
                state.lowPole2 += crossoverCoefficient * (state.lowPole1 - state.lowPole2);
                const float lowBand = state.lowPole2;
                const float highBand = input - lowBand;

                const float lowGain = shapeBand (std::abs (lowBand),
                                                 state.lowFast, state.lowSlow,
                                                 lowAttack, lowSustain);
                const float highGain = shapeBand (std::abs (highBand),
                                                  state.highFast, state.highSlow,
                                                  highAttack, highSustain);

                const float output = lowBand * lowGain + highBand * highGain;
                data[sample] = std::isfinite (output) ? output : 0.0f;
            }
        }
    }

private:
    struct ChannelState
    {
        float lowPole1 = 0.0f;
        float lowPole2 = 0.0f;
        float lowFast = 0.0f;
        float lowSlow = 0.0f;
        float highFast = 0.0f;
        float highSlow = 0.0f;
    };

    void updateCrossoverCoefficient() noexcept
    {
        const float safeFrequency = juce::jlimit (80.0f, static_cast<float> (sampleRate * 0.40),
                                                   crossoverHz);
        crossoverCoefficient = 1.0f - std::exp (
            -juce::MathConstants<float>::twoPi * safeFrequency / static_cast<float> (sampleRate));
    }

    void updateEnvelopeCoefficients() noexcept
    {
        const float rate = static_cast<float> (sampleRate);
        fastAttackCoefficient = std::exp (-1.0f / (rate * 0.0008f));
        fastReleaseCoefficient = std::exp (-1.0f / (rate * 0.060f));
        slowAttackCoefficient = std::exp (-1.0f / (rate * 0.012f));
        slowReleaseCoefficient = std::exp (-1.0f / (rate * 0.180f));
    }

    float shapeBand (float magnitude,
                     float& fastEnvelope,
                     float& slowEnvelope,
                     float attackAmount,
                     float sustainAmount) const noexcept
    {
        const float fastCoefficient = magnitude > fastEnvelope
            ? fastAttackCoefficient : fastReleaseCoefficient;
        const float slowCoefficient = magnitude > slowEnvelope
            ? slowAttackCoefficient : slowReleaseCoefficient;

        fastEnvelope = fastCoefficient * fastEnvelope
                     + (1.0f - fastCoefficient) * magnitude;
        slowEnvelope = slowCoefficient * slowEnvelope
                     + (1.0f - slowCoefficient) * magnitude;

        const float denominator = juce::jmax (fastEnvelope, 1.0e-5f);
        const float transientFocus = juce::jlimit (0.0f, 1.0f,
            (fastEnvelope - slowEnvelope) / denominator);
        const float sustainFocus = juce::jlimit (0.0f, 1.0f,
            slowEnvelope / denominator);

        const float gain = 1.0f
            + attackAmount * transientFocus * 0.75f
            + sustainAmount * sustainFocus * 0.50f;
        return juce::jlimit (0.25f, 1.75f, gain);
    }

    double sampleRate = 44100.0;
    int preparedChannels = 0;
    float crossoverHz = 250.0f;
    float crossoverCoefficient = 0.034f;
    float lowAttack = 0.0f;
    float lowSustain = 0.0f;
    float highAttack = 0.0f;
    float highSustain = 0.0f;

    float fastAttackCoefficient = 0.0f;
    float fastReleaseCoefficient = 0.0f;
    float slowAttackCoefficient = 0.0f;
    float slowReleaseCoefficient = 0.0f;
    std::vector<ChannelState> channelStates;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TransientShaper)
};
