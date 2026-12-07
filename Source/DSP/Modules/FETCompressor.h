#pragma once

#include <JuceHeader.h>
#include "../Core/DSPModule.h"

#include <atomic>

class FETCompressor final : public DSPModule
{
public:
    FETCompressor() = default;

    void prepare (double sampleRate,
                  int maximumBlockSize,
                  int numChannels) override;

    void reset() override;
    void process (juce::AudioBuffer<float>& buffer) override;

    void setInput (float decibels) noexcept;
    void setThreshold (float decibels) noexcept;
    void setRatio (float ratio) noexcept; // Legacy single-ratio API.
    void setRatioButtons (bool ratio4, bool ratio8, bool ratio12, bool ratio20) noexcept;
    void setAttack (float milliseconds) noexcept;
    void setRelease (float milliseconds) noexcept;
    void setOutput (float decibels) noexcept;
    void setMix (float percent) noexcept;

    float getGainReductionDb() const noexcept;
    float getInputPeakDb() const noexcept;
    float getOutputPeakDb() const noexcept;
    void resetGainReductionMeter() noexcept;

private:
    double sampleRate = 44100.0;
    float envelope = 0.0f;

    std::atomic<float> inputDb { 0.0f };
    std::atomic<float> thresholdDb { -18.0f };
    std::atomic<float> ratio { 4.0f };
    std::atomic<int> ratioMask { 0x01 };
    std::atomic<float> attackMs { 0.3f };
    std::atomic<float> releaseMs { 120.0f };
    std::atomic<float> outputDb { 0.0f };
    std::atomic<float> mixPercent { 100.0f };
    std::atomic<float> gainReductionDb { 0.0f };
    std::atomic<float> inputPeakDb { -90.0f };
    std::atomic<float> outputPeakDb { -90.0f };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FETCompressor)
};

