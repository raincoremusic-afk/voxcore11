#pragma once

#include <JuceHeader.h>
#include "DSP/Core/DSPModule.h"

#include <array>
#include <cmath>
#include <complex>

// A dedicated vocal high-pass stage. The 24 dB/oct option uses two cascaded
// Butterworth sections (Q = 0.5412 and 1.3066). Coefficients are updated only
// when the user changes a setting, not per sample.
class LowCut final : public DSPModule
{
public:
    LowCut() = default;

    void prepare (double newSampleRate,
                  int maximumBlockSize,
                  int numChannels) override
    {
        juce::ignoreUnused (maximumBlockSize, numChannels);
        sampleRate = newSampleRate > 1000.0 ? newSampleRate : 44100.0;
        reset();
        updateCoefficients();
    }

    void reset() override
    {
        for (auto& channel : states)
            for (auto& state : channel)
                state = {};
    }

    void setParameters (bool shouldBeEnabled,
                        float newCutoffHz,
                        int newSlopeDbPerOctave) noexcept
    {
        setEnabled (shouldBeEnabled);

        const float safeMaximum = static_cast<float> (sampleRate * 0.45);
        const float boundedCutoff = juce::jlimit (20.0f,
            juce::jmax (21.0f, safeMaximum), newCutoffHz);
        const int boundedSlope = newSlopeDbPerOctave >= 24 ? 24 : 12;

        if (std::abs (boundedCutoff - cutoffHz) > 0.01f || boundedSlope != slopeDbPerOctave)
        {
            cutoffHz = boundedCutoff;
            slopeDbPerOctave = boundedSlope;
            updateCoefficients();
        }
    }

    void process (juce::AudioBuffer<float>& buffer) override
    {
        if (! isEnabled())
            return;

        const int channels = juce::jmin (2, buffer.getNumChannels());
        const int samples = buffer.getNumSamples();

        for (int channel = 0; channel < channels; ++channel)
        {
            auto* data = buffer.getWritePointer (channel);
            auto& channelStates = states[static_cast<size_t> (channel)];

            for (int sample = 0; sample < samples; ++sample)
            {
                float value = processBiquad (data[sample], coefficients[0], channelStates[0]);
                if (slopeDbPerOctave >= 24)
                    value = processBiquad (value, coefficients[1], channelStates[1]);
                data[sample] = value;
            }
        }
    }

    static float calculateResponseDb (double frequencyHz,
                                      double currentSampleRate,
                                      float cutoffFrequencyHz,
                                      int slopeDbPerOctave) noexcept
    {
        const double safeSampleRate = currentSampleRate > 1000.0 ? currentSampleRate : 44100.0;
        const double safeCutoff = juce::jlimit (20.0,
            safeSampleRate * 0.45, static_cast<double> (cutoffFrequencyHz));
        const auto first = makeHighPassCoefficients (safeSampleRate, safeCutoff, 0.70710678);

        const double omega = juce::MathConstants<double>::twoPi
                           * juce::jlimit (1.0, safeSampleRate * 0.499, frequencyHz)
                           / safeSampleRate;
        const std::complex<double> z1 (std::cos (omega), -std::sin (omega));
        const std::complex<double> z2 = z1 * z1;

        const auto sectionMagnitude = [&] (const BiquadCoefficients& c)
        {
            const std::complex<double> numerator = static_cast<double> (c.b0)
                + static_cast<double> (c.b1) * z1
                + static_cast<double> (c.b2) * z2;
            const std::complex<double> denominator = 1.0
                + static_cast<double> (c.a1) * z1
                + static_cast<double> (c.a2) * z2;
            return std::abs (numerator / denominator);
        };

        double magnitude = sectionMagnitude (first);
        if (slopeDbPerOctave >= 24)
        {
            const auto second = makeHighPassCoefficients (safeSampleRate, safeCutoff, 0.54119610);
            const auto third = makeHighPassCoefficients (safeSampleRate, safeCutoff, 1.30656296);
            // A 4th-order Butterworth is formed by the two Q sections above.
            magnitude = sectionMagnitude (second) * sectionMagnitude (third);
        }

        const double db = 20.0 * std::log10 (juce::jmax (magnitude, 1.0e-9));
        return static_cast<float> (juce::jlimit (-72.0, 0.0, db));
    }

private:
    struct BiquadCoefficients
    {
        float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f;
        float a1 = 0.0f, a2 = 0.0f;
    };

    struct BiquadState
    {
        float z1 = 0.0f;
        float z2 = 0.0f;
    };

    static BiquadCoefficients makeHighPassCoefficients (double sr,
                                                         double cutoff,
                                                         double q) noexcept
    {
        const double safeCutoff = juce::jlimit (5.0, sr * 0.45, cutoff);
        const double omega = juce::MathConstants<double>::twoPi * safeCutoff / sr;
        const double cosine = std::cos (omega);
        const double sine = std::sin (omega);
        const double alpha = sine / (2.0 * q);
        const double a0 = 1.0 + alpha;
        const double scale = 1.0 / a0;
        const double onePlusCosine = 1.0 + cosine;

        BiquadCoefficients result;
        result.b0 = static_cast<float> (0.5 * onePlusCosine * scale);
        result.b1 = static_cast<float> (-onePlusCosine * scale);
        result.b2 = result.b0;
        result.a1 = static_cast<float> (-2.0 * cosine * scale);
        result.a2 = static_cast<float> ((1.0 - alpha) * scale);
        return result;
    }

    static float processBiquad (float input,
                                const BiquadCoefficients& c,
                                BiquadState& state) noexcept
    {
        const float output = c.b0 * input + state.z1;
        state.z1 = c.b1 * input - c.a1 * output + state.z2;
        state.z2 = c.b2 * input - c.a2 * output;
        return output;
    }

    void updateCoefficients() noexcept
    {
        coefficients[0] = makeHighPassCoefficients (sampleRate, cutoffHz, 0.70710678);
        // 4th-order Butterworth pole pair: Q=0.5412 and Q=1.3066.
        coefficients[1] = makeHighPassCoefficients (sampleRate, cutoffHz, 1.30656296);
        if (slopeDbPerOctave >= 24)
            coefficients[0] = makeHighPassCoefficients (sampleRate, cutoffHz, 0.54119610);
        else
            coefficients[1] = makeHighPassCoefficients (sampleRate, cutoffHz, 0.70710678);
    }

    double sampleRate = 44100.0;
    float cutoffHz = 80.0f;
    int slopeDbPerOctave = 12;
    std::array<BiquadCoefficients, 2> coefficients {};
    std::array<std::array<BiquadState, 2>, 2> states {};
};
