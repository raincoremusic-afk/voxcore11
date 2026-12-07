#pragma once

#include <JuceHeader.h>
#include "../Core/DSPModule.h"

#include <array>
#include <cmath>

// Three-band analogue-style equaliser.  The implementation uses fixed-size
// biquad state and coefficients, so processing does not allocate memory.
class AnalogEQ final : public DSPModule
{
public:
    // JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR declares a copy constructor,
    // which suppresses the compiler-generated default constructor. Keep an
    // explicit default constructor so std::make_unique<AnalogEQ>() is valid.
    AnalogEQ() = default;

    void prepare (double newSampleRate,
                  int maximumBlockSize,
                  int numChannels) override
    {
        juce::ignoreUnused (maximumBlockSize);
        sampleRate = juce::jmax (1000.0, newSampleRate);
        preparedChannels = juce::jlimit (1, 2, numChannels);
        updateCoefficients();
        reset();
    }

    void reset() override
    {
        for (auto& state : lowState)  state = {};
        for (auto& state : midState)  state = {};
        for (auto& state : highState) state = {};
    }

    void setParameters (bool shouldBeEnabled,
                        float newLowFrequency, float newLowGain,
                        float newMidFrequency, float newMidGain, float newMidQ,
                        float newHighFrequency, float newHighGain) noexcept
    {
        setEnabled (shouldBeEnabled);

        const float safeLowFrequency = juce::jlimit (35.0f, 350.0f, newLowFrequency);
        const float safeLowGain = juce::jlimit (-12.0f, 12.0f, newLowGain);
        const float safeMidFrequency = juce::jlimit (200.0f, 8000.0f, newMidFrequency);
        const float safeMidGain = juce::jlimit (-12.0f, 12.0f, newMidGain);
        const float safeMidQ = juce::jlimit (0.4f, 4.0f, newMidQ);
        const float safeHighFrequency = juce::jlimit (2000.0f, 18000.0f, newHighFrequency);
        const float safeHighGain = juce::jlimit (-12.0f, 12.0f, newHighGain);

        const bool changed = safeLowFrequency != lowFrequency || safeLowGain != lowGain
                          || safeMidFrequency != midFrequency || safeMidGain != midGain
                          || safeMidQ != midQ || safeHighFrequency != highFrequency
                          || safeHighGain != highGain;

        if (changed)
        {
            lowFrequency = safeLowFrequency;
            lowGain = safeLowGain;
            midFrequency = safeMidFrequency;
            midGain = safeMidGain;
            midQ = safeMidQ;
            highFrequency = safeHighFrequency;
            highGain = safeHighGain;
            updateCoefficients();
        }
    }

    void process (juce::AudioBuffer<float>& buffer) override
    {
        if (! isEnabled() || preparedChannels <= 0 || buffer.getNumSamples() <= 0)
            return;

        // Cached coefficients are rebuilt only when a parameter changes.
        // Sample processing uses fixed-size state and performs no allocations.
        const int channels = juce::jmin (preparedChannels, buffer.getNumChannels());
        const int samples = buffer.getNumSamples();

        for (int channel = 0; channel < channels; ++channel)
        {
            auto* data = buffer.getWritePointer (channel);
            auto& lowChannelState = lowState[static_cast<size_t> (channel)];
            auto& midChannelState = midState[static_cast<size_t> (channel)];
            auto& highChannelState = highState[static_cast<size_t> (channel)];

            for (int sample = 0; sample < samples; ++sample)
            {
                float value = data[sample];
                value = processSample (value, lowCoefficients, lowChannelState);
                value = processSample (value, midCoefficients, midChannelState);
                value = processSample (value, highCoefficients, highChannelState);
                data[sample] = value;
            }
        }
    }

private:
    struct Coefficients
    {
        float b0 = 1.0f;
        float b1 = 0.0f;
        float b2 = 0.0f;
        float a1 = 0.0f;
        float a2 = 0.0f;
    };

    struct State
    {
        float z1 = 0.0f;
        float z2 = 0.0f;
    };

    static float processSample (float input,
                                const Coefficients& coefficients,
                                State& state) noexcept
    {
        const float output = coefficients.b0 * input + state.z1;
        state.z1 = coefficients.b1 * input - coefficients.a1 * output + state.z2;
        state.z2 = coefficients.b2 * input - coefficients.a2 * output;
        return std::isfinite (output) ? output : 0.0f;
    }

    void updateCoefficients() noexcept
    {
        lowCoefficients = makeLowShelf (sampleRate, lowFrequency, lowGain);
        midCoefficients = makePeak (sampleRate, midFrequency, midGain, midQ);
        highCoefficients = makeHighShelf (sampleRate, highFrequency, highGain);
    }

    static double getSafeFrequency (double rate, float frequency) noexcept
    {
        return juce::jlimit (10.0, rate * 0.45,
                             static_cast<double> (frequency));
    }

    static Coefficients makePeak (double rate, float frequency,
                                  float gainDb, float q) noexcept
    {
        const double f = getSafeFrequency (rate, frequency);
        const double A = std::pow (10.0, static_cast<double> (gainDb) / 40.0);
        const double w0 = juce::MathConstants<double>::twoPi * f / rate;
        const double cosine = std::cos (w0);
        const double alpha = std::sin (w0)
                           / (2.0 * juce::jmax (0.1, static_cast<double> (q)));

        const double b0 = 1.0 + alpha * A;
        const double b1 = -2.0 * cosine;
        const double b2 = 1.0 - alpha * A;
        const double a0 = 1.0 + alpha / A;
        const double a1 = -2.0 * cosine;
        const double a2 = 1.0 - alpha / A;

        return { static_cast<float> (b0 / a0),
                 static_cast<float> (b1 / a0),
                 static_cast<float> (b2 / a0),
                 static_cast<float> (a1 / a0),
                 static_cast<float> (a2 / a0) };
    }

    static Coefficients makeLowShelf (double rate, float frequency,
                                      float gainDb) noexcept
    {
        constexpr double slope = 0.7071067811865476;
        const double f = getSafeFrequency (rate, frequency);
        const double A = std::pow (10.0, static_cast<double> (gainDb) / 40.0);
        const double w0 = juce::MathConstants<double>::twoPi * f / rate;
        const double cosine = std::cos (w0);
        const double sine = std::sin (w0);
        const double alpha = (sine * 0.5)
            * std::sqrt ((A + 1.0 / A) * (1.0 / slope - 1.0) + 2.0);
        const double beta = 2.0 * std::sqrt (A) * alpha;

        const double b0 = A * ((A + 1.0) - (A - 1.0) * cosine + beta);
        const double b1 = 2.0 * A * ((A - 1.0) - (A + 1.0) * cosine);
        const double b2 = A * ((A + 1.0) - (A - 1.0) * cosine - beta);
        const double a0 = (A + 1.0) + (A - 1.0) * cosine + beta;
        const double a1 = -2.0 * ((A - 1.0) + (A + 1.0) * cosine);
        const double a2 = (A + 1.0) + (A - 1.0) * cosine - beta;

        return { static_cast<float> (b0 / a0),
                 static_cast<float> (b1 / a0),
                 static_cast<float> (b2 / a0),
                 static_cast<float> (a1 / a0),
                 static_cast<float> (a2 / a0) };
    }

    static Coefficients makeHighShelf (double rate, float frequency,
                                       float gainDb) noexcept
    {
        constexpr double slope = 0.7071067811865476;
        const double f = getSafeFrequency (rate, frequency);
        const double A = std::pow (10.0, static_cast<double> (gainDb) / 40.0);
        const double w0 = juce::MathConstants<double>::twoPi * f / rate;
        const double cosine = std::cos (w0);
        const double sine = std::sin (w0);
        const double alpha = (sine * 0.5)
            * std::sqrt ((A + 1.0 / A) * (1.0 / slope - 1.0) + 2.0);
        const double beta = 2.0 * std::sqrt (A) * alpha;

        const double b0 = A * ((A + 1.0) + (A - 1.0) * cosine + beta);
        const double b1 = -2.0 * A * ((A - 1.0) + (A + 1.0) * cosine);
        const double b2 = A * ((A + 1.0) + (A - 1.0) * cosine - beta);
        const double a0 = (A + 1.0) - (A - 1.0) * cosine + beta;
        const double a1 = 2.0 * ((A - 1.0) - (A + 1.0) * cosine);
        const double a2 = (A + 1.0) - (A - 1.0) * cosine - beta;

        return { static_cast<float> (b0 / a0),
                 static_cast<float> (b1 / a0),
                 static_cast<float> (b2 / a0),
                 static_cast<float> (a1 / a0),
                 static_cast<float> (a2 / a0) };
    }

public:
    // Exact magnitude response of the same three biquads used by process().
    // The editor uses this to draw a truthful EQ curve instead of a sketch.
    static float calculateResponseDb (double frequency, double rate,
                                       float lowFrequency, float lowGain,
                                       float midFrequency, float midGain, float midQ,
                                       float highFrequency, float highGain) noexcept
    {
        rate = juce::jmax (1000.0, rate);
        const auto low = makeLowShelf (rate, lowFrequency, lowGain);
        const auto mid = makePeak (rate, midFrequency, midGain, midQ);
        const auto high = makeHighShelf (rate, highFrequency, highGain);
        const double omega = juce::MathConstants<double>::twoPi
                           * juce::jlimit (1.0, rate * 0.49, frequency) / rate;

        const auto magnitude = [omega] (const Coefficients& c) noexcept
        {
            const double cos1 = std::cos (omega);
            const double sin1 = std::sin (omega);
            const double cos2 = std::cos (2.0 * omega);
            const double sin2 = std::sin (2.0 * omega);

            const double numeratorReal = c.b0 + c.b1 * cos1 + c.b2 * cos2;
            const double numeratorImag = -c.b1 * sin1 - c.b2 * sin2;
            const double denominatorReal = 1.0 + c.a1 * cos1 + c.a2 * cos2;
            const double denominatorImag = -c.a1 * sin1 - c.a2 * sin2;
            const double numeratorPower = numeratorReal * numeratorReal
                                        + numeratorImag * numeratorImag;
            const double denominatorPower = denominatorReal * denominatorReal
                                          + denominatorImag * denominatorImag;
            return std::sqrt (numeratorPower / juce::jmax (1.0e-18, denominatorPower));
        };

        const double totalMagnitude = magnitude (low) * magnitude (mid) * magnitude (high);
        return static_cast<float> (juce::jlimit (-36.0, 36.0,
            20.0 * std::log10 (juce::jmax (1.0e-9, totalMagnitude))));
    }

private:
    double sampleRate = 44100.0;
    int preparedChannels = 0;

    float lowFrequency = 100.0f;
    float lowGain = 0.0f;
    float midFrequency = 1000.0f;
    float midGain = 0.0f;
    float midQ = 1.0f;
    float highFrequency = 8000.0f;
    float highGain = 0.0f;

    Coefficients lowCoefficients {}, midCoefficients {}, highCoefficients {};

    std::array<State, 2> lowState {};
    std::array<State, 2> midState {};
    std::array<State, 2> highState {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AnalogEQ)
};
