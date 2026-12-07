#include "FETCompressor.h"

#include <cmath>

void FETCompressor::prepare (double newSampleRate,
                             int maximumBlockSize,
                             int numChannels)
{
    juce::ignoreUnused (maximumBlockSize, numChannels);

    sampleRate = juce::jmax (1.0, newSampleRate);
    reset();
}

void FETCompressor::reset()
{
    envelope = 0.0f;
    gainReductionDb.store (0.0f, std::memory_order_relaxed);
}

void FETCompressor::setInput (float value) noexcept
{
    inputDb.store (juce::jlimit (-24.0f, 24.0f, value),
                   std::memory_order_relaxed);
}

void FETCompressor::setThreshold (float value) noexcept
{
    thresholdDb.store (juce::jlimit (-48.0f, 0.0f, value),
                       std::memory_order_relaxed);
}

void FETCompressor::setRatio (float value) noexcept
{
    ratio.store (juce::jlimit (1.0f, 20.0f, value),
                 std::memory_order_relaxed);
}

void FETCompressor::setRatioButtons (bool ratio4, bool ratio8,
                                     bool ratio12, bool ratio20) noexcept
{
    // The four 1176 ratio keys are mutually exclusive. If a legacy preset
    // contains several true flags, resolve deterministically to the highest.
    const int mask = ratio20 ? 0x08
                   : ratio12 ? 0x04
                   : ratio8  ? 0x02
                   : 0x01;
    juce::ignoreUnused (ratio4);
    ratioMask.store (mask, std::memory_order_relaxed);
}

void FETCompressor::setAttack (float value) noexcept
{
    attackMs.store (juce::jlimit (0.02f, 0.8f, value),
                    std::memory_order_relaxed);
}

void FETCompressor::setRelease (float value) noexcept
{
    releaseMs.store (juce::jlimit (50.0f, 1100.0f, value),
                     std::memory_order_relaxed);
}

void FETCompressor::setOutput (float value) noexcept
{
    outputDb.store (juce::jlimit (-24.0f, 24.0f, value),
                    std::memory_order_relaxed);
}

void FETCompressor::setMix (float value) noexcept
{
    mixPercent.store (juce::jlimit (0.0f, 100.0f, value),
                      std::memory_order_relaxed);
}

float FETCompressor::getGainReductionDb() const noexcept
{
    return gainReductionDb.load (std::memory_order_relaxed);
}

float FETCompressor::getInputPeakDb() const noexcept
{
    return inputPeakDb.load (std::memory_order_relaxed);
}

float FETCompressor::getOutputPeakDb() const noexcept
{
    return outputPeakDb.load (std::memory_order_relaxed);
}

void FETCompressor::resetGainReductionMeter() noexcept
{
    gainReductionDb.store (0.0f, std::memory_order_relaxed);
    inputPeakDb.store (-90.0f, std::memory_order_relaxed);
    outputPeakDb.store (-90.0f, std::memory_order_relaxed);
}

void FETCompressor::process (juce::AudioBuffer<float>& buffer)
{
    const int numChannels = buffer.getNumChannels();
    const int numSamples = buffer.getNumSamples();

    if (numChannels <= 0 || numSamples <= 0)
        return;

    const float inputGain = juce::Decibels::decibelsToGain (
        inputDb.load (std::memory_order_relaxed));

    const float outputGain = juce::Decibels::decibelsToGain (
        outputDb.load (std::memory_order_relaxed));

    const float threshold = thresholdDb.load (std::memory_order_relaxed);
    const int selectedRatio = ratioMask.load (std::memory_order_relaxed) & 0x0f;

    // Exactly one selected 1176 ratio is active at a time.
    const float compressionRatio = selectedRatio == 0x08 ? 20.0f
                                 : selectedRatio == 0x04 ? 12.0f
                                 : selectedRatio == 0x02 ? 8.0f
                                                        : 4.0f;

    const float attack = attackMs.load (std::memory_order_relaxed);
    const float release = releaseMs.load (std::memory_order_relaxed);

    const float wet = mixPercent.load (std::memory_order_relaxed) * 0.01f;
    const float dry = 1.0f - wet;

    const float attackCoefficient = std::exp (
        -1.0f / static_cast<float> (sampleRate * attack * 0.001));

    const float releaseCoefficient = std::exp (
        -1.0f / static_cast<float> (sampleRate * release * 0.001));

    const float kneeWidthDb = 6.0f;
    const float halfKneeDb = kneeWidthDb * 0.5f;

    float maximumGainReduction = 0.0f;
    float maximumInputPeak = 0.0f;
    float maximumOutputPeak = 0.0f;

    // Stereo-linked peak detector: both channels share one envelope.
    for (int sample = 0; sample < numSamples; ++sample)
    {
        float detectorInput = 0.0f;

        for (int channel = 0; channel < numChannels; ++channel)
        {
            const float sampleValue = buffer.getSample (channel, sample);
            const float gainedInput = sampleValue * inputGain;
            detectorInput = juce::jmax (detectorInput, std::abs (gainedInput));
            maximumInputPeak = juce::jmax (maximumInputPeak, std::abs (gainedInput));
        }

        const float coefficient =
            detectorInput > envelope
            ? attackCoefficient
            : releaseCoefficient;

        envelope = coefficient * envelope
                 + (1.0f - coefficient) * detectorInput;

        const float envelopeDb = juce::Decibels::gainToDecibels (
            juce::jmax (envelope, 1.0e-9f), -120.0f);

        const float overThreshold = envelopeDb - threshold;

        float reductionDb = 0.0f;

        if (compressionRatio > 1.0001f)
        {
            if (overThreshold >= halfKneeDb)
            {
                reductionDb = overThreshold
                    - overThreshold / compressionRatio;
            }
            else if (overThreshold > -halfKneeDb)
            {
                const float kneePosition = overThreshold + halfKneeDb;

                reductionDb =
                    (1.0f - 1.0f / compressionRatio)
                    * kneePosition * kneePosition
                    / (2.0f * kneeWidthDb);
            }
        }

        reductionDb = juce::jlimit (0.0f, 36.0f, reductionDb);
        maximumGainReduction = juce::jmax (
            maximumGainReduction, reductionDb);

        const float compressionGain =
            juce::Decibels::decibelsToGain (-reductionDb);

        for (int channel = 0; channel < numChannels; ++channel)
        {
            const float original = buffer.getSample (channel, sample);

            const float compressed =
                original * inputGain * compressionGain * outputGain;

            const float result = original * dry + compressed * wet;
            maximumOutputPeak = juce::jmax (maximumOutputPeak, std::abs (result));

            buffer.setSample (channel, sample, result);
        }
    }

    gainReductionDb.store (
        maximumGainReduction,
        std::memory_order_relaxed);

    // Peak meters are captured around this compressor only. Their release is
    // calculated in dB per second, so it remains stable across block sizes.
    const float decayDb = 24.0f * static_cast<float> (numSamples)
                        / static_cast<float> (sampleRate);

    const float blockInputDb = juce::Decibels::gainToDecibels (
        juce::jmax (maximumInputPeak, 1.0e-9f), -90.0f);
    const float blockOutputDb = juce::Decibels::gainToDecibels (
        juce::jmax (maximumOutputPeak, 1.0e-9f), -90.0f);

    const float previousInputDb = inputPeakDb.load (std::memory_order_relaxed);
    const float previousOutputDb = outputPeakDb.load (std::memory_order_relaxed);

    inputPeakDb.store (juce::jmax (blockInputDb, previousInputDb - decayDb),
                       std::memory_order_relaxed);
    outputPeakDb.store (juce::jmax (blockOutputDb, previousOutputDb - decayDb),
                        std::memory_order_relaxed);
}

