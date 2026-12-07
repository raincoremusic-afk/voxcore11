#pragma once

#include <JuceHeader.h>

#include "DSP/Core/DSPChain.h"
#include "DSP/Core/SpectrumAnalyzer.h"
#include "DSP/Modules/ResonanceSuppressor.h"
#include "DSP/Modules/DeEsser.h"
#include "DSP/Modules/FETCompressor.h"
#include "DSP/Modules/AnalogEQ.h"
#include "DSP/Modules/Saturation.h"
#include "DSP/Modules/TransientShaper.h"
#include "DSP/Modules/LowCut.h"
#include "DSP/Modules/MouthCleanup.h"
#include "DSP/Modules/CoreEffect.h"

#include <atomic>
#include <vector>

class VOX_COREAudioProcessor : public juce::AudioProcessor
{
public:
    VOX_COREAudioProcessor();
    ~VOX_COREAudioProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;

   #ifndef JucePlugin_PreferredChannelConfigurations
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
   #endif

    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override;

    const juce::String getName() const override;
    bool acceptsMidi() const override;
    bool producesMidi() const override;
    bool isMidiEffect() const override;
    double getTailLengthSeconds() const override;

    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int index, const juce::String& newName) override;

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState& getParameters() noexcept
    {
        return parameters;
    }

    void requestMouthLearn() noexcept
    {
        if (mouthCleanup != nullptr)
            mouthCleanup->requestLearn();
    }

    bool isMouthLearning() const noexcept
    {
        return mouthCleanup != nullptr && mouthCleanup->isLearning();
    }

    float getMouthLearnProgress() const noexcept
    {
        return mouthCleanup != nullptr ? mouthCleanup->getLearnProgress() : 0.0f;
    }

    SpectrumAnalyzer& getSpectrumAnalyzer() noexcept
    {
        return spectrumAnalyzer;
    }

    float getSuppressorReductionDbAtFrequency (double frequency) const noexcept
    {
        return resonanceSuppressor != nullptr
            ? resonanceSuppressor->getReductionDbAtFrequency (frequency, spectrumAnalyzer.getSampleRate())
            : 0.0f;
    }

    float getFetGainReductionDb() const noexcept
    {
        return fetCompressor != nullptr ? fetCompressor->getGainReductionDb() : 0.0f;
    }

    float getFetInputPeakDb() const noexcept
    {
        return fetCompressor != nullptr ? fetCompressor->getInputPeakDb() : -90.0f;
    }

    float getFetOutputPeakDb() const noexcept
    {
        return fetCompressor != nullptr ? fetCompressor->getOutputPeakDb() : -90.0f;
    }
    float getInputEnvelope() const noexcept { return inputEnvelope.load (std::memory_order_relaxed); }

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    juce::AudioProcessorValueTreeState parameters;

    DSPChain dspChain;
    ResonanceSuppressor* resonanceSuppressor = nullptr;
    DeEsser* deEsser = nullptr;
    FETCompressor* fetCompressor = nullptr;
    AnalogEQ* analogEQ = nullptr;
    Saturation* saturation = nullptr;
    TransientShaper* transientShaper = nullptr;
    MouthCleanup* mouthCleanup = nullptr;
    LowCut* lowCut = nullptr;
    CoreEffect* coreEffect = nullptr;

    SpectrumAnalyzer spectrumAnalyzer;
    std::atomic<float> inputEnvelope { 0.0f };
    juce::AudioBuffer<float> analyzerInputBuffer;
    std::vector<float> analyzerInputDelay;
    int analyzerDelayWritePosition = 0;

    std::atomic<float>* mouthClickAmountParameter = nullptr;
    std::atomic<float>* mouthBreathAmountParameter = nullptr;

    std::atomic<float>* lowCutEnabledParameter = nullptr;
    std::atomic<float>* lowCutFrequencyParameter = nullptr;
    std::atomic<float>* lowCutSlopeParameter = nullptr;

    std::atomic<float>* resonanceEnabledParameter = nullptr;
    std::atomic<float>* resonanceSensitivityParameter = nullptr;

    std::atomic<float>* resonanceLowEnabledParameter = nullptr;
    std::atomic<float>* resonanceMidEnabledParameter = nullptr;
    std::atomic<float>* resonanceHighEnabledParameter = nullptr;

    std::atomic<float>* resonanceLowAmountParameter = nullptr;
    std::atomic<float>* resonanceMidAmountParameter = nullptr;
    std::atomic<float>* resonanceHighAmountParameter = nullptr;

    std::atomic<float>* deEsserEnabledParameter = nullptr;
    std::atomic<float>* deEsserShFrequencyParameter = nullptr;
    std::atomic<float>* deEsserShThresholdParameter = nullptr;
    std::atomic<float>* deEsserShRangeParameter = nullptr;
    std::atomic<float>* deEsserSFrequencyParameter = nullptr;
    std::atomic<float>* deEsserSThresholdParameter = nullptr;
    std::atomic<float>* deEsserSRangeParameter = nullptr;
    std::atomic<float>* deEsserDryWetParameter = nullptr;

    std::atomic<float>* fetEnabledParameter = nullptr;
    std::atomic<float>* fetInputParameter = nullptr;
    std::atomic<float>* fetThresholdParameter = nullptr;
    std::atomic<float>* fetAttackParameter = nullptr;
    std::atomic<float>* fetReleaseParameter = nullptr;
    std::atomic<float>* fetOutputParameter = nullptr;
    std::atomic<float>* fetMixParameter = nullptr;
    std::atomic<float>* fetRatio4Parameter = nullptr;
    std::atomic<float>* fetRatio8Parameter = nullptr;
    std::atomic<float>* fetRatio12Parameter = nullptr;
    std::atomic<float>* fetRatio20Parameter = nullptr;

    std::atomic<float>* analogEqEnabledParameter = nullptr;
    std::atomic<float>* eqLowFrequencyParameter = nullptr;
    std::atomic<float>* eqLowGainParameter = nullptr;
    std::atomic<float>* eqMidFrequencyParameter = nullptr;
    std::atomic<float>* eqMidGainParameter = nullptr;
    std::atomic<float>* eqMidQParameter = nullptr;
    std::atomic<float>* eqHighFrequencyParameter = nullptr;
    std::atomic<float>* eqHighGainParameter = nullptr;

    std::atomic<float>* saturationEnabledParameter = nullptr;
    std::atomic<float>* saturationDriveParameter = nullptr;
    std::atomic<float>* saturationToneParameter = nullptr;
    std::atomic<float>* saturationMixParameter = nullptr;
    std::atomic<float>* saturationOutputParameter = nullptr;
    std::atomic<float>* saturationTubeParameter = nullptr;
    std::atomic<float>* saturationTapeParameter = nullptr;

    std::atomic<float>* transientEnabledParameter = nullptr;
    std::atomic<float>* transientCrossoverParameter = nullptr;
    std::atomic<float>* transientLowAttackParameter = nullptr;
    std::atomic<float>* transientLowSustainParameter = nullptr;
    std::atomic<float>* transientHighAttackParameter = nullptr;
    std::atomic<float>* transientHighSustainParameter = nullptr;
    std::atomic<float>* coreMixParameter = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VOX_COREAudioProcessor)
};
