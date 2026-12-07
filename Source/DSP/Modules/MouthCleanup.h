#pragma once

#include "../Core/DSPModule.h"

#include <atomic>
#include <vector>
#include <cmath>

// Mouth cleanup is intentionally conservative: it attenuates only the upper
// transient/breath band, leaving the vocal body and pitch information intact.
class MouthCleanup final : public DSPModule
{
public:
    void prepare (double newSampleRate, int, int numChannels) override
    {
        sampleRate = juce::jmax (8000.0, newSampleRate);
        states.assign (static_cast<size_t> (juce::jmax (1, numChannels)), State {});
        voiceCoeff = 1.0f - std::exp (-juce::MathConstants<float>::twoPi * 1150.0f
                                      / static_cast<float> (sampleRate));
        bandLowCoeff = voiceCoeff;
        bandHighCoeff = 1.0f - std::exp (-juce::MathConstants<float>::twoPi * 9200.0f
                                         / static_cast<float> (sampleRate));
        clickFastCoeff = 1.0f - std::exp (-1.0f / (0.00045f * static_cast<float> (sampleRate)));
        clickSlowCoeff = 1.0f - std::exp (-1.0f / (0.018f * static_cast<float> (sampleRate)));
        breathCoeff = 1.0f - std::exp (-1.0f / (0.024f * static_cast<float> (sampleRate)));
        breathReleaseCoeff = 1.0f - std::exp (-1.0f / (0.140f * static_cast<float> (sampleRate)));
        learnSamplesTarget = static_cast<int> (sampleRate * 3.0 * static_cast<double> (juce::jmax (1, numChannels)));
        reset();
    }

    void reset() override
    {
        for (auto& state : states)
            state = {};
        learning.store (false, std::memory_order_relaxed);
        learnProgress.store (0.0f, std::memory_order_relaxed);
    }

    void setAmounts (float clickPercent, float breathPercent) noexcept
    {
        clickAmount = juce::jlimit (0.0f, 1.0f, clickPercent * 0.01f);
        breathAmount = juce::jlimit (0.0f, 1.0f, breathPercent * 0.01f);
    }

    void requestLearn() noexcept
    {
        learnRequested.store (true, std::memory_order_release);
    }

    bool isLearning() const noexcept
    {
        return learning.load (std::memory_order_acquire);
    }

    float getLearnProgress() const noexcept
    {
        return learnProgress.load (std::memory_order_relaxed);
    }

    void process (juce::AudioBuffer<float>& buffer) override
    {
        if (learnRequested.exchange (false, std::memory_order_acq_rel))
            beginLearning();

        const int channels = juce::jmin (buffer.getNumChannels(), static_cast<int> (states.size()));
        const int samples = buffer.getNumSamples();

        for (int sample = 0; sample < samples; ++sample)
        {
            float blockRatio = 0.0f;
            float blockClickRatio = 0.0f;
            int activeChannels = 0;

            for (int channel = 0; channel < channels; ++channel)
            {
                auto& s = states[static_cast<size_t> (channel)];
                const float input = buffer.getSample (channel, sample);

                s.voiceLow += voiceCoeff * (input - s.voiceLow);
                s.bandLow += bandLowCoeff * (input - s.bandLow);
                s.bandHigh += bandHighCoeff * (input - s.bandHigh);
                const float upperBand = s.bandHigh - s.bandLow;

                const float absUpper = std::abs (upperBand);
                s.clickFast += clickFastCoeff * (absUpper - s.clickFast);
                s.clickSlow += clickSlowCoeff * (absUpper - s.clickSlow);
                const float clickRatio = s.clickFast / (s.clickSlow + 0.0008f);

                const float absVoice = std::abs (s.voiceLow);
                s.voiceEnvelope += breathCoeff * (absVoice - s.voiceEnvelope);
                s.breathEnvelope += breathCoeff * (absUpper - s.breathEnvelope);
                const float breathRatio = s.breathEnvelope / (s.voiceEnvelope + 0.0025f);

                if (learning.load (std::memory_order_relaxed))
                {
                    learnRatioSum += breathRatio;
                    learnClickSum += clickRatio;
                    ++learnSampleCount;
                    blockRatio += breathRatio;
                    blockClickRatio += clickRatio;
                    ++activeChannels;
                }

                const float clickThreshold = learnedClickThreshold;
                const float clickDetection = juce::jlimit (0.0f, 1.0f,
                    (clickRatio - clickThreshold) / juce::jmax (1.0f, clickThreshold * 1.8f));
                const float breathThreshold = learnedBreathThreshold;
                const float breathDetection = juce::jlimit (0.0f, 1.0f,
                    (breathRatio - breathThreshold) / juce::jmax (0.12f, breathThreshold * 1.25f));

                const float clickReduction = clickAmount * clickDetection * 0.82f;
                const float targetBreath = breathAmount * breathDetection * 0.78f;
                const float coeff = targetBreath > s.breathGain
                    ? breathCoeff : breathReleaseCoeff;
                s.breathGain += coeff * (targetBreath - s.breathGain);

                const float totalReduction = juce::jlimit (0.0f, 0.92f,
                    clickReduction + s.breathGain * (1.0f - clickReduction));
                buffer.setSample (channel, sample, input - upperBand * totalReduction);
            }

            juce::ignoreUnused (blockRatio, blockClickRatio, activeChannels);
            if (learning.load (std::memory_order_relaxed))
                advanceLearning();
        }
    }

private:
    struct State
    {
        float voiceLow = 0.0f;
        float bandLow = 0.0f;
        float bandHigh = 0.0f;
        float clickFast = 0.0f;
        float clickSlow = 0.0f;
        float voiceEnvelope = 0.0f;
        float breathEnvelope = 0.0f;
        float breathGain = 0.0f;
    };

    void beginLearning() noexcept
    {
        learnRatioSum = 0.0;
        learnClickSum = 0.0;
        learnSampleCount = 0;
        learning.store (true, std::memory_order_release);
        learnProgress.store (0.0f, std::memory_order_relaxed);
    }

    void advanceLearning() noexcept
    {
        if (learnSampleCount >= learnSamplesTarget)
        {
            const double count = static_cast<double> (juce::jmax (1, learnSampleCount));
            const float averageBreathRatio = static_cast<float> (learnRatioSum / count);
            const float averageClickRatio = static_cast<float> (learnClickSum / count);

            // Learned thresholds are deliberately above the measured average so
            // ordinary consonants and vocal brightness are not mistaken for noise.
            learnedBreathThreshold = juce::jlimit (0.10f, 1.80f, averageBreathRatio * 1.55f + 0.06f);
            learnedClickThreshold = juce::jlimit (1.35f, 8.0f, averageClickRatio * 1.65f + 0.45f);
            learning.store (false, std::memory_order_release);
            learnProgress.store (1.0f, std::memory_order_relaxed);
            return;
        }

        if ((learnSampleCount & 1023) == 0)
            learnProgress.store (juce::jlimit (0.0f, 1.0f,
                static_cast<float> (learnSampleCount) / static_cast<float> (juce::jmax (1, learnSamplesTarget))),
                std::memory_order_relaxed);
    }

    double sampleRate = 44100.0;
    float voiceCoeff = 0.1f;
    float bandLowCoeff = 0.1f;
    float bandHighCoeff = 0.7f;
    float clickFastCoeff = 0.1f;
    float clickSlowCoeff = 0.01f;
    float breathCoeff = 0.01f;
    float breathReleaseCoeff = 0.001f;
    float clickAmount = 0.0f;
    float breathAmount = 0.0f;
    float learnedBreathThreshold = 0.32f;
    float learnedClickThreshold = 2.2f;
    int learnSamplesTarget = 132300;
    int learnSampleCount = 0;
    double learnRatioSum = 0.0;
    double learnClickSum = 0.0;
    std::vector<State> states;
    std::atomic<bool> learnRequested { false };
    std::atomic<bool> learning { false };
    std::atomic<float> learnProgress { 0.0f };
};
