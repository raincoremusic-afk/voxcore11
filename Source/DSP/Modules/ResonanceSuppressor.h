#pragma once

#include <JuceHeader.h>
#include "../Core/DSPModule.h"

#include <atomic>
#include <array>
#include <vector>

class ResonanceSuppressor : public DSPModule
{
public:
    ResonanceSuppressor();

    void prepare (double sampleRate,
                  int maximumBlockSize,
                  int numChannels) override;

    void reset() override;
    void process (juce::AudioBuffer<float>& buffer) override;

    int getLatencySamples() const noexcept override;

    void setActive (bool shouldBeActive) noexcept;
    void setSensitivity (float value) noexcept;

    void setLowEnabled (bool value) noexcept;
    void setMidEnabled (bool value) noexcept;
    void setHighEnabled (bool value) noexcept;

    void setLowAmount (float value) noexcept;
    void setMidAmount (float value) noexcept;
    void setHighAmount (float value) noexcept;

    // Live per-frequency attenuation produced by the suppressor.
    // Positive values are reduction in dB; reads are safe from the GUI thread.
    float getReductionDbAtFrequency (double frequency, double sampleRate) const noexcept;

private:
    static constexpr int fftOrder = 11;
    static constexpr int fftSize = 1 << fftOrder;
    static constexpr int hopSize = fftSize / 4;
    static constexpr int numBins = fftSize / 2 + 1;
    static constexpr int outputRingSize = fftSize * 4;

    juce::dsp::FFT fft { fftOrder };

    juce::AudioBuffer<float> inputRing;
    juce::AudioBuffer<float> outputRing;
    juce::HeapBlock<float> fftData;

    std::vector<float> windowValues;
    std::vector<float> magnitudes;
    std::vector<float> targetGains;
    std::vector<float> gainValues;
    std::array<std::atomic<float>, numBins> reductionDb;

    std::atomic<bool> active { false };
    std::atomic<bool> lowEnabled { true };
    std::atomic<bool> midEnabled { true };
    std::atomic<bool> highEnabled { true };

    std::atomic<float> sensitivity { 0.0f };
    std::atomic<float> lowAmount { 0.0f };
    std::atomic<float> midAmount { 0.0f };
    std::atomic<float> highAmount { 0.0f };

    double currentSampleRate = 44100.0;

    int inputWritePosition = 0;
    int outputReadPosition = 0;
    int samplesCollected = 0;
    int samplesSinceLastFrame = 0;
    int preparedChannels = 0;

    float getBandAmount (double frequency,
                         float low,
                         float mid,
                         float high) const noexcept;

    void processFrame (int channel);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ResonanceSuppressor)
};