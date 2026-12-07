#pragma once

#include <JuceHeader.h>
#include "../Core/DSPModule.h"

#include <array>
#include <cmath>

// Two independently tuned, stereo-linked split-band de-essing detectors.
// The first band targets the lower, softer Russian "Ш" sibilance region;
// the second targets the brighter "С" region.  Each band has its own
// frequency, threshold and maximum attenuation (Range).
class DeEsser final : public DSPModule
{
public:
    DeEsser() = default;

    void prepare (double newSampleRate,
                  int maximumBlockSize,
                  int numChannels) override
    {
        juce::ignoreUnused (maximumBlockSize);
        sampleRate = juce::jmax (8000.0, newSampleRate);
        preparedChannels = juce::jlimit (1, 2, numChannels);
        configureFilters();
        reset();
    }

    void reset() override
    {
        for (auto& filter : shFilters)
            filter.reset();
        for (auto& filter : sFilters)
            filter.reset();

        shEnvelope = 0.0f;
        sEnvelope = 0.0f;
    }

    void setParameters (bool shouldBeEnabled,
                        float shFrequencyHz,
                        float shThresholdDb,
                        float shRangeDb,
                        float sFrequencyHz,
                        float sThresholdDb,
                        float sRangeDb,
                        float dryWetPercent = 100.0f) noexcept
    {
        dryWet = juce::jlimit (0.0f, 100.0f, dryWetPercent) * 0.01f;
        const bool wasEnabled = isEnabled();
        setEnabled (shouldBeEnabled);
        if (wasEnabled && ! shouldBeEnabled)
            reset();

        shFrequencyHz = juce::jlimit (2000.0f, 9000.0f, shFrequencyHz);
        sFrequencyHz = juce::jlimit (3500.0f, 14000.0f, sFrequencyHz);

        if (std::abs (shFrequencyHz - shFrequency) >= 1.0f)
        {
            shFrequency = shFrequencyHz;
            configureBand (shFilters, shFrequency, bandQ);
        }

        if (std::abs (sFrequencyHz - sFrequency) >= 1.0f)
        {
            sFrequency = sFrequencyHz;
            configureBand (sFilters, sFrequency, bandQ);
        }

        shThreshold = juce::jlimit (-60.0f, -6.0f, shThresholdDb);
        sThreshold = juce::jlimit (-60.0f, -6.0f, sThresholdDb);
        shRange = juce::jlimit (0.0f, 18.0f, shRangeDb);
        sRange = juce::jlimit (0.0f, 18.0f, sRangeDb);
    }

    void process (juce::AudioBuffer<float>& buffer) override
    {
        if (! isEnabled() || preparedChannels <= 0 || buffer.getNumSamples() <= 0)
            return;

        if (shRange <= 0.001f && sRange <= 0.001f)
        {
            reset();
            return;
        }

        const int channels = juce::jmin (preparedChannels, buffer.getNumChannels());
        const int samples = buffer.getNumSamples();

        const float attackCoefficient = static_cast<float> (
            std::exp (-1.0 / (sampleRate * 0.00035)));
        const float releaseCoefficient = static_cast<float> (
            std::exp (-1.0 / (sampleRate * 0.070)));

        for (int sample = 0; sample < samples; ++sample)
        {
            std::array<float, 2> shBandSample {};
            std::array<float, 2> sBandSample {};
            float shDetector = 0.0f;
            float sDetector = 0.0f;

            // Linked stereo detection keeps the gain reduction identical in L/R
            // and avoids the vocal image moving when only one side has a strong S.
            for (int channel = 0; channel < channels; ++channel)
            {
                const float input = buffer.getSample (channel, sample);
                shBandSample[static_cast<size_t> (channel)] =
                    shFilters[static_cast<size_t> (channel)].process (input);
                sBandSample[static_cast<size_t> (channel)] =
                    sFilters[static_cast<size_t> (channel)].process (input);

                shDetector = juce::jmax (shDetector,
                    std::abs (shBandSample[static_cast<size_t> (channel)]));
                sDetector = juce::jmax (sDetector,
                    std::abs (sBandSample[static_cast<size_t> (channel)]));
            }

            shEnvelope = followEnvelope (shEnvelope, shDetector,
                                         attackCoefficient, releaseCoefficient);
            sEnvelope = followEnvelope (sEnvelope, sDetector,
                                        attackCoefficient, releaseCoefficient);

            const float shReductionDb = calculateReductionDb (
                shEnvelope, shThreshold, shRange);
            const float sReductionDb = calculateReductionDb (
                sEnvelope, sThreshold, sRange);

            const float shRemoval = 1.0f - juce::Decibels::decibelsToGain (-shReductionDb);
            const float sRemoval = 1.0f - juce::Decibels::decibelsToGain (-sReductionDb);

            for (int channel = 0; channel < channels; ++channel)
            {
                const size_t index = static_cast<size_t> (channel);
                const float input = buffer.getSample (channel, sample);
                const float processed = input
                    - shBandSample[index] * shRemoval
                    - sBandSample[index] * sRemoval;
                const float output = input + (processed - input) * dryWet;
                buffer.setSample (channel, sample,
                    std::isfinite (output) ? output : 0.0f);
            }
        }
    }

private:
    struct BandPassFilter
    {
        float b0 = 0.0f;
        float b1 = 0.0f;
        float b2 = 0.0f;
        float a1 = 0.0f;
        float a2 = 0.0f;
        float x1 = 0.0f;
        float x2 = 0.0f;
        float y1 = 0.0f;
        float y2 = 0.0f;

        void configure (double rate, float frequency, float q) noexcept
        {
            const double safeRate = juce::jmax (8000.0, rate);
            const double safeFrequency = juce::jlimit (80.0, safeRate * 0.45,
                                                        static_cast<double> (frequency));
            const double omega = juce::MathConstants<double>::twoPi
                               * safeFrequency / safeRate;
            const double sine = std::sin (omega);
            const double cosine = std::cos (omega);
            const double alpha = sine / (2.0 * juce::jmax (0.25, static_cast<double> (q)));
            const double a0 = 1.0 + alpha;

            // RBJ constant-peak band-pass, normalised by a0.
            b0 = static_cast<float> (alpha / a0);
            b1 = 0.0f;
            b2 = static_cast<float> (-alpha / a0);
            a1 = static_cast<float> (-2.0 * cosine / a0);
            a2 = static_cast<float> ((1.0 - alpha) / a0);
        }

        float process (float input) noexcept
        {
            const float output = b0 * input + b1 * x1 + b2 * x2
                               - a1 * y1 - a2 * y2;
            x2 = x1;
            x1 = input;
            y2 = y1;
            y1 = output;
            return output;
        }

        void reset() noexcept
        {
            x1 = x2 = y1 = y2 = 0.0f;
        }
    };

    template <std::size_t NumChannels>
    void configureBand (std::array<BandPassFilter, NumChannels>& filters,
                        float frequency,
                        float q) noexcept
    {
        for (auto& filter : filters)
            filter.configure (sampleRate, frequency, q);
    }

    void configureFilters() noexcept
    {
        configureBand (shFilters, shFrequency, bandQ);
        configureBand (sFilters, sFrequency, bandQ);
    }

    static float followEnvelope (float current,
                                 float input,
                                 float attackCoefficient,
                                 float releaseCoefficient) noexcept
    {
        const float coefficient = input > current ? attackCoefficient : releaseCoefficient;
        return coefficient * current + (1.0f - coefficient) * input;
    }

    static float calculateReductionDb (float envelope,
                                       float thresholdDb,
                                       float rangeDb) noexcept
    {
        if (rangeDb <= 0.001f || envelope <= 1.0e-8f)
            return 0.0f;

        const float levelDb = juce::Decibels::gainToDecibels (envelope, -100.0f);
        const float overThreshold = levelDb - thresholdDb;
        constexpr float kneeDb = 4.0f;

        if (overThreshold <= -0.5f * kneeDb)
            return 0.0f;

        float compressedOver = overThreshold;
        if (overThreshold < 0.5f * kneeDb)
        {
            const float kneePosition = overThreshold + 0.5f * kneeDb;
            compressedOver = (kneePosition * kneePosition) / (2.0f * kneeDb);
        }

        // Approximate a gentle 3:1 detector curve, capped by the user Range.
        return juce::jlimit (0.0f, rangeDb, compressedOver * (2.0f / 3.0f));
    }

    static constexpr float bandQ = 2.2f;

    double sampleRate = 44100.0;
    int preparedChannels = 0;
    float shFrequency = 4500.0f;
    float shThreshold = -30.0f;
    float shRange = 0.0f;
    float sFrequency = 7000.0f;
    float sThreshold = -32.0f;
    float sRange = 0.0f;
    float dryWet = 1.0f;

    std::array<BandPassFilter, 2> shFilters {};
    std::array<BandPassFilter, 2> sFilters {};
    float shEnvelope = 0.0f;
    float sEnvelope = 0.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DeEsser)
};
