#pragma once

#include <JuceHeader.h>
#include "../Core/DSPModule.h"

#include <array>
#include <cmath>

// Tube / Tape saturation stage.  The module is deliberately neutral at the
// default Drive position (0 dB), so a newly-created instance is active but
// does not unexpectedly colour the vocal until the user turns Drive up.
class Saturation final : public DSPModule
{
public:
    Saturation() = default;

    void prepare (double newSampleRate,
                  int maximumBlockSize,
                  int numChannels) override
    {
        juce::ignoreUnused (maximumBlockSize);
        sampleRate = juce::jmax (1000.0, newSampleRate);
        preparedChannels = juce::jlimit (1, 2, numChannels);
        reset();
    }

    void reset() override
    {
        toneLowState.fill (0.0f);
    }

    void setParameters (bool shouldBeEnabled,
                        float newDriveDb,
                        float newTone,
                        float newMixPercent,
                        float newOutputDb,
                        bool useTapeMode) noexcept
    {
        setEnabled (shouldBeEnabled);
        driveDb = juce::jlimit (0.0f, 24.0f, newDriveDb);
        tone = juce::jlimit (0.0f, 100.0f, newTone);
        mixPercent = juce::jlimit (0.0f, 100.0f, newMixPercent);
        outputDb = juce::jlimit (-12.0f, 12.0f, newOutputDb);
        tapeMode = useTapeMode;
    }

    void process (juce::AudioBuffer<float>& buffer) override
    {
        if (! isEnabled() || preparedChannels <= 0 || buffer.getNumSamples() <= 0)
            return;

        const float driveAmount = driveDb / 24.0f;
        const float driveGain = juce::Decibels::decibelsToGain (driveDb);
        const float wetAmount = mixPercent * 0.01f;
        const float dryAmount = 1.0f - wetAmount;
        const float outputGain = juce::Decibels::decibelsToGain (outputDb);
        const float tonePosition = (tone - 50.0f) / 50.0f;
        const float highBandGain = 1.0f + tonePosition * 0.65f;

        // A gentle first-order split provides a broad tone tilt without adding
        // a second set of EQ controls or allocating anything on the audio thread.
        const double toneCutoff = 3600.0;
        const float lowPassCoefficient = static_cast<float> (
            std::exp (-juce::MathConstants<double>::twoPi * toneCutoff / sampleRate));

        const float tubeBias = 0.10f * driveAmount;
        const float tubeBiasCompensation = std::tanh (tubeBias);
        const float tubeNormaliser = juce::jmax (0.01f,
            std::tanh (driveGain + tubeBias) - tubeBiasCompensation);
        const float tapeDrive = driveGain * 1.25f;
        const float tapeNormaliser = juce::jmax (0.01f, std::atan (tapeDrive));

        const int channels = juce::jmin (preparedChannels, buffer.getNumChannels());
        const int samples = buffer.getNumSamples();

        for (int channel = 0; channel < channels; ++channel)
        {
            auto* data = buffer.getWritePointer (channel);
            float& lowState = toneLowState[static_cast<size_t> (channel)];

            for (int sample = 0; sample < samples; ++sample)
            {
                const float dry = data[sample];
                const float driven = dry * driveGain;

                const float tube = (std::tanh (driven + tubeBias) - tubeBiasCompensation)
                                 / tubeNormaliser;
                const float tape = std::atan (driven * 1.25f) / tapeNormaliser;
                const float shaped = tapeMode ? tape : tube;

                // Blend the nonlinear curve in from a mathematically neutral
                // signal as Drive rises from 0 to 24 dB.
                const float saturated = dry + (shaped - dry) * driveAmount;

                lowState = (1.0f - lowPassCoefficient) * saturated
                         + lowPassCoefficient * lowState;
                const float highBand = saturated - lowState;
                const float toned = lowState + highBand * highBandGain;
                const float wet = toned * outputGain;
                const float result = (dry * dryAmount + wet * wetAmount);

                data[sample] = std::isfinite (result) ? result : 0.0f;
            }
        }
    }

private:
    double sampleRate = 44100.0;
    int preparedChannels = 0;
    float driveDb = 0.0f;
    float tone = 50.0f;
    float mixPercent = 100.0f;
    float outputDb = 0.0f;
    bool tapeMode = false;
    std::array<float, 2> toneLowState {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Saturation)
};
