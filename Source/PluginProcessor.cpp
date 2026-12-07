#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <algorithm>

VOX_COREAudioProcessor::VOX_COREAudioProcessor()
#ifndef JucePlugin_PreferredChannelConfigurations
    : AudioProcessor (BusesProperties()
                     #if ! JucePlugin_IsMidiEffect
                      #if ! JucePlugin_IsSynth
                       .withInput  ("Input", juce::AudioChannelSet::mono(), true)
                      #endif
                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)
                     #endif
                      ),
#else
    :
#endif
      parameters (*this, nullptr, "VOX_CORE_PARAMETERS", createParameterLayout())
{
    // Mouth cleanup is the first stage: transient lip clicks and breath noise are
    // reduced before corrective EQ, de-essing and compression.
    auto mouthModule = std::make_unique<MouthCleanup>();
    mouthCleanup = mouthModule.get();
    dspChain.addModule (std::move (mouthModule));

    // Low Cut follows mouth cleanup and removes subsonic rumble.
    auto lowCutModule = std::make_unique<LowCut>();
    lowCut = lowCutModule.get();
    dspChain.addModule (std::move (lowCutModule));

    auto suppressor = std::make_unique<ResonanceSuppressor>();
    resonanceSuppressor = suppressor.get();
    dspChain.addModule (std::move (suppressor));

    // De-Esser follows corrective resonance suppression and sits immediately
    // before the FET compressor, so sibilants are controlled before compression.
    auto deEsserModule = std::make_unique<DeEsser>();
    deEsser = deEsserModule.get();
    dspChain.addModule (std::move (deEsserModule));

    auto compressor = std::make_unique<FETCompressor>();
    fetCompressor = compressor.get();
    dspChain.addModule (std::move (compressor));

    // The EQ follows resonance suppression, de-essing and FET compression in the serial chain.
    auto equalizer = std::make_unique<AnalogEQ>();
    analogEQ = equalizer.get();
    dspChain.addModule (std::move (equalizer));

    // Saturation follows the corrective and tonal stages in the serial chain.
    auto saturator = std::make_unique<Saturation>();
    saturation = saturator.get();
    dspChain.addModule (std::move (saturator));

    // Transient Shaper replaces the planned stereo widener as the final stage.
    // Its LOW/HIGH controls are neutral at 0%, so the default signal is unchanged.
    auto transientModule = std::make_unique<TransientShaper>();
    transientShaper = transientModule.get();
    dspChain.addModule (std::move (transientModule));

    // CORE is the final fixed-effect stage, after Transient Shaper.
    auto coreModule = std::make_unique<CoreEffect>();
    coreEffect = coreModule.get();
    dspChain.addModule (std::move (coreModule));

    mouthClickAmountParameter = parameters.getRawParameterValue ("mouthClickAmount");
    mouthBreathAmountParameter = parameters.getRawParameterValue ("mouthBreathAmount");

    lowCutEnabledParameter = parameters.getRawParameterValue ("lowCutEnabled");
    lowCutFrequencyParameter = parameters.getRawParameterValue ("lowCutFrequency");
    lowCutSlopeParameter = parameters.getRawParameterValue ("lowCutSlope");

    resonanceEnabledParameter = parameters.getRawParameterValue ("resonanceEnabled");
    resonanceSensitivityParameter = parameters.getRawParameterValue ("resonanceSensitivity");

    resonanceLowEnabledParameter = parameters.getRawParameterValue ("resonanceLowEnabled");
    resonanceMidEnabledParameter = parameters.getRawParameterValue ("resonanceMidEnabled");
    resonanceHighEnabledParameter = parameters.getRawParameterValue ("resonanceHighEnabled");

    resonanceLowAmountParameter = parameters.getRawParameterValue ("resonanceLowAmount");
    resonanceMidAmountParameter = parameters.getRawParameterValue ("resonanceMidAmount");
    resonanceHighAmountParameter = parameters.getRawParameterValue ("resonanceHighAmount");

    deEsserEnabledParameter = parameters.getRawParameterValue ("deEsserEnabled");
    deEsserShFrequencyParameter = parameters.getRawParameterValue ("deEsserShFrequency");
    deEsserShThresholdParameter = parameters.getRawParameterValue ("deEsserShThreshold");
    deEsserShRangeParameter = parameters.getRawParameterValue ("deEsserShRange");
    deEsserSFrequencyParameter = parameters.getRawParameterValue ("deEsserSFrequency");
    deEsserSThresholdParameter = parameters.getRawParameterValue ("deEsserSThreshold");
    deEsserSRangeParameter = parameters.getRawParameterValue ("deEsserSRange");
    deEsserDryWetParameter = parameters.getRawParameterValue ("deEsserDryWet");

    fetEnabledParameter = parameters.getRawParameterValue ("fetEnabled");
    fetInputParameter = parameters.getRawParameterValue ("fetInput");
    fetThresholdParameter = parameters.getRawParameterValue ("fetThreshold");
    fetAttackParameter = parameters.getRawParameterValue ("fetAttack");
    fetReleaseParameter = parameters.getRawParameterValue ("fetRelease");
    fetOutputParameter = parameters.getRawParameterValue ("fetOutput");
    fetMixParameter = parameters.getRawParameterValue ("fetMix");
    fetRatio4Parameter = parameters.getRawParameterValue ("fetRatio4");
    fetRatio8Parameter = parameters.getRawParameterValue ("fetRatio8");
    fetRatio12Parameter = parameters.getRawParameterValue ("fetRatio12");
    fetRatio20Parameter = parameters.getRawParameterValue ("fetRatio20");

    analogEqEnabledParameter = parameters.getRawParameterValue ("analogEqEnabled");
    eqLowFrequencyParameter = parameters.getRawParameterValue ("eqLowFrequency");
    eqLowGainParameter = parameters.getRawParameterValue ("eqLowGain");
    eqMidFrequencyParameter = parameters.getRawParameterValue ("eqMidFrequency");
    eqMidGainParameter = parameters.getRawParameterValue ("eqMidGain");
    eqMidQParameter = parameters.getRawParameterValue ("eqMidQ");
    eqHighFrequencyParameter = parameters.getRawParameterValue ("eqHighFrequency");
    eqHighGainParameter = parameters.getRawParameterValue ("eqHighGain");

    saturationEnabledParameter = parameters.getRawParameterValue ("saturationEnabled");
    saturationDriveParameter = parameters.getRawParameterValue ("saturationDrive");
    saturationToneParameter = parameters.getRawParameterValue ("saturationTone");
    saturationMixParameter = parameters.getRawParameterValue ("saturationMix");
    saturationOutputParameter = parameters.getRawParameterValue ("saturationOutput");
    saturationTubeParameter = parameters.getRawParameterValue ("saturationTube");
    saturationTapeParameter = parameters.getRawParameterValue ("saturationTape");

    transientEnabledParameter = parameters.getRawParameterValue ("transientEnabled");
    transientCrossoverParameter = parameters.getRawParameterValue ("transientCrossover");
    transientLowAttackParameter = parameters.getRawParameterValue ("transientLowAttack");
    transientLowSustainParameter = parameters.getRawParameterValue ("transientLowSustain");
    transientHighAttackParameter = parameters.getRawParameterValue ("transientHighAttack");
    transientHighSustainParameter = parameters.getRawParameterValue ("transientHighSustain");
    coreMixParameter = parameters.getRawParameterValue ("coreEnabled");
}

VOX_COREAudioProcessor::~VOX_COREAudioProcessor() = default;

juce::AudioProcessorValueTreeState::ParameterLayout
VOX_COREAudioProcessor::createParameterLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    // Mouth cleanup controls default to zero so existing sessions retain their sound.
    layout.add (std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { "mouthClickAmount", 1 }, "Mouth De-Click",
        juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 0.0f));
    layout.add (std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { "mouthBreathAmount", 1 }, "De-Breathe",
        juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 0.0f));

    // Vocal Low Cut: an intentionally conservative starting point. The module
    // is bypassed by default; 80 Hz / 12 dB per octave is ready when engaged.
    layout.add (std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID { "lowCutEnabled", 1 }, "Vocal Low Cut Enabled", false));
    layout.add (std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { "lowCutFrequency", 1 }, "Vocal Low Cut Frequency",
        juce::NormalisableRange<float> (20.0f, 300.0f, 1.0f, 0.35f), 80.0f));
    layout.add (std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID { "lowCutSlope", 1 }, "Vocal Low Cut Slope",
        juce::StringArray { "12 dB/oct", "24 dB/oct" }, 0));

    layout.add (std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID { "resonanceEnabled", 1 }, "Resonance Suppressor", true));

    layout.add (std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { "resonanceSensitivity", 1 }, "Resonance Sensitivity",
        juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.0f));

    layout.add (std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID { "resonanceLowEnabled", 1 }, "Low Band Enabled", true));
    layout.add (std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID { "resonanceMidEnabled", 1 }, "Mid Band Enabled", true));
    layout.add (std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID { "resonanceHighEnabled", 1 }, "High Band Enabled", true));

    layout.add (std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { "resonanceLowAmount", 1 }, "Low Band Amount",
        juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.0f));
    layout.add (std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { "resonanceMidAmount", 1 }, "Mid Band Amount",
        juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.0f));
    layout.add (std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { "resonanceHighAmount", 1 }, "High Band Amount",
        juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.0f));

    // Two independent de-essing regions: a lower, softer Ш band and a
    // brighter С band. Range starts at 0 dB, so the module is active but neutral.
    layout.add (std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID { "deEsserEnabled", 1 }, "De-Esser Enabled", true));
    layout.add (std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { "deEsserShFrequency", 1 }, "De-Esser SH Frequency",
        juce::NormalisableRange<float> (2000.0f, 9000.0f, 1.0f), 4500.0f));
    layout.add (std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { "deEsserShThreshold", 1 }, "De-Esser SH Threshold",
        juce::NormalisableRange<float> (-60.0f, -6.0f, 0.1f), -30.0f));
    layout.add (std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { "deEsserShRange", 1 }, "De-Esser SH Range",
        juce::NormalisableRange<float> (0.0f, 18.0f, 0.1f), 0.0f));
    layout.add (std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { "deEsserSFrequency", 1 }, "De-Esser S Frequency",
        juce::NormalisableRange<float> (3500.0f, 14000.0f, 1.0f), 7000.0f));
    layout.add (std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { "deEsserSThreshold", 1 }, "De-Esser S Threshold",
        juce::NormalisableRange<float> (-60.0f, -6.0f, 0.1f), -32.0f));
    layout.add (std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { "deEsserSRange", 1 }, "De-Esser S Range",
        juce::NormalisableRange<float> (0.0f, 18.0f, 0.1f), 0.0f));
    layout.add (std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { "deEsserDryWet", 1 }, "De-Esser Dry Wet",
        juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 100.0f));

    layout.add (std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID { "fetEnabled", 1 }, "FET Compressor Enabled", true));

    layout.add (std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { "fetInput", 1 }, "FET Input",
        juce::NormalisableRange<float> (-24.0f, 24.0f, 0.1f), 0.0f));

    layout.add (std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { "fetThreshold", 1 }, "FET Threshold",
        juce::NormalisableRange<float> (-48.0f, 0.0f, 0.1f), -18.0f));

    layout.add (std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID { "fetRatio", 1 }, "FET Ratio",
        juce::StringArray { "4:1", "8:1", "12:1", "20:1" }, 0));

    // Four exclusive 1176-style ratio keys; one ratio is active at a time.
    layout.add (std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID { "fetRatio4", 1 }, "FET Ratio 4:1", true));
    layout.add (std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID { "fetRatio8", 1 }, "FET Ratio 8:1", false));
    layout.add (std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID { "fetRatio12", 1 }, "FET Ratio 12:1", false));
    layout.add (std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID { "fetRatio20", 1 }, "FET Ratio 20:1", false));

    layout.add (std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { "fetAttack", 1 }, "FET Attack",
        juce::NormalisableRange<float> (0.02f, 0.8f, 0.01f), 0.3f));

    layout.add (std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { "fetRelease", 1 }, "FET Release",
        juce::NormalisableRange<float> (50.0f, 1100.0f, 1.0f), 120.0f));

    layout.add (std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { "fetOutput", 1 }, "FET Output",
        juce::NormalisableRange<float> (-24.0f, 24.0f, 0.1f), 0.0f));

    layout.add (std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { "fetMix", 1 }, "FET Mix",
        juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 100.0f));

    // Neutral EQ defaults: the module is active, but all three bands are flat.
    layout.add (std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID { "analogEqEnabled", 1 }, "Analog EQ Enabled", true));
    layout.add (std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { "eqLowFrequency", 1 }, "EQ Low Frequency",
        juce::NormalisableRange<float> (35.0f, 350.0f, 1.0f), 100.0f));
    layout.add (std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { "eqLowGain", 1 }, "EQ Low Gain",
        juce::NormalisableRange<float> (-12.0f, 12.0f, 0.1f), 0.0f));
    layout.add (std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { "eqMidFrequency", 1 }, "EQ Mid Frequency",
        juce::NormalisableRange<float> (200.0f, 8000.0f, 1.0f), 1000.0f));
    layout.add (std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { "eqMidGain", 1 }, "EQ Mid Gain",
        juce::NormalisableRange<float> (-12.0f, 12.0f, 0.1f), 0.0f));
    layout.add (std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { "eqMidQ", 1 }, "EQ Mid Q",
        juce::NormalisableRange<float> (0.4f, 4.0f, 0.01f), 1.0f));
    layout.add (std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { "eqHighFrequency", 1 }, "EQ High Frequency",
        juce::NormalisableRange<float> (2000.0f, 18000.0f, 1.0f), 8000.0f));
    layout.add (std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { "eqHighGain", 1 }, "EQ High Gain",
        juce::NormalisableRange<float> (-12.0f, 12.0f, 0.1f), 0.0f));

    // Tube / Tape Saturation: enabled by default, with neutral Drive and Tone.
    layout.add (std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID { "saturationEnabled", 1 }, "Saturation Enabled", true));
    layout.add (std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { "saturationDrive", 1 }, "Saturation Drive",
        juce::NormalisableRange<float> (0.0f, 24.0f, 0.1f), 0.0f));
    layout.add (std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { "saturationTone", 1 }, "Saturation Tone",
        juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 50.0f));
    layout.add (std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { "saturationMix", 1 }, "Saturation Dry Wet",
        juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 100.0f));
    layout.add (std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { "saturationOutput", 1 }, "Saturation Output",
        juce::NormalisableRange<float> (-12.0f, 12.0f, 0.1f), 0.0f));
    layout.add (std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID { "saturationTube", 1 }, "Saturation Tube Mode", true));
    layout.add (std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID { "saturationTape", 1 }, "Saturation Tape Mode", false));

    // Two-band transient shaping replaces the planned stereo widener.
    layout.add (std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID { "transientEnabled", 1 }, "Transient Shaper Enabled", true));
    layout.add (std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { "transientCrossover", 1 }, "Transient Crossover",
        juce::NormalisableRange<float> (80.0f, 1600.0f, 1.0f, 0.35f), 250.0f));
    layout.add (std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { "transientLowAttack", 1 }, "Transient Low Attack",
        juce::NormalisableRange<float> (-100.0f, 100.0f, 0.1f), 0.0f));
    layout.add (std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { "transientLowSustain", 1 }, "Transient Low Sustain",
        juce::NormalisableRange<float> (-100.0f, 100.0f, 0.1f), 0.0f));
    layout.add (std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { "transientHighAttack", 1 }, "Transient High Attack",
        juce::NormalisableRange<float> (-100.0f, 100.0f, 0.1f), 0.0f));
    layout.add (std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { "transientHighSustain", 1 }, "Transient High Sustain",
        juce::NormalisableRange<float> (-100.0f, 100.0f, 0.1f), 0.0f));

    // CORE is continuous 0–100 intensity. Keeping the parameter ID means old saved
    // ON states (normalised value 1.0) restore as full intensity in this float range.
    layout.add (std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { "coreEnabled", 1 }, "CORE",
        juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 0.0f));

    return layout;
}

const juce::String VOX_COREAudioProcessor::getName() const { return JucePlugin_Name; }

bool VOX_COREAudioProcessor::acceptsMidi() const
{
   #if JucePlugin_WantsMidiInput
    return true;
   #else
    return false;
   #endif
}

bool VOX_COREAudioProcessor::producesMidi() const
{
   #if JucePlugin_ProducesMidiOutput
    return true;
   #else
    return false;
   #endif
}

bool VOX_COREAudioProcessor::isMidiEffect() const
{
   #if JucePlugin_IsMidiEffect
    return true;
   #else
    return false;
   #endif
}

double VOX_COREAudioProcessor::getTailLengthSeconds() const { return 0.0; }
int VOX_COREAudioProcessor::getNumPrograms() { return 1; }
int VOX_COREAudioProcessor::getCurrentProgram() { return 0; }
void VOX_COREAudioProcessor::setCurrentProgram (int index) { juce::ignoreUnused (index); }
const juce::String VOX_COREAudioProcessor::getProgramName (int index) { juce::ignoreUnused (index); return {}; }
void VOX_COREAudioProcessor::changeProgramName (int index, const juce::String& newName) { juce::ignoreUnused (index, newName); }

void VOX_COREAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    dspChain.prepare (sampleRate, samplesPerBlock, getTotalNumOutputChannels());

    const int latency = dspChain.getLatencySamples();
    setLatencySamples (latency);

    analyzerInputBuffer.setSize (1, juce::jmax (1, samplesPerBlock), false, true, true);

    // Align the analyzer's INPUT trace with the delayed DSP OUTPUT trace.
    // The delay is allocated here, never inside processBlock().
    analyzerInputDelay.assign (static_cast<size_t> (juce::jmax (1, latency)), 0.0f);
    analyzerDelayWritePosition = 0;

    spectrumAnalyzer.setSampleRate (sampleRate);
}

void VOX_COREAudioProcessor::releaseResources()
{
    dspChain.reset();
    std::fill (analyzerInputDelay.begin(), analyzerInputDelay.end(), 0.0f);
    analyzerDelayWritePosition = 0;
}

#ifndef JucePlugin_PreferredChannelConfigurations
bool VOX_COREAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
  #if JucePlugin_IsMidiEffect
    juce::ignoreUnused (layouts);
    return true;
  #else
    // VOX CORE accepts a mono vocal input and always produces stereo output.
    if (layouts.getMainInputChannelSet() != juce::AudioChannelSet::mono())
        return false;

    if (layouts.getMainOutputChannelSet() != juce::AudioChannelSet::stereo())
        return false;

    return true;
  #endif
}
#endif

void VOX_COREAudioProcessor::processBlock (
    juce::AudioBuffer<float>& buffer,
    juce::MidiBuffer& midiMessages)
{
    juce::ScopedNoDenormals noDenormals;
    juce::ignoreUnused (midiMessages);

    const int numSamples = buffer.getNumSamples();
    const int inputChannels = juce::jmin (getTotalNumInputChannels(), buffer.getNumChannels());
    const int outputChannels = getTotalNumOutputChannels();
    float blockPeak = 0.0f;
    for (int channel = 0; channel < inputChannels; ++channel)
        blockPeak = juce::jmax (blockPeak, buffer.getMagnitude (channel, 0, numSamples));
    const float previousEnvelope = inputEnvelope.load (std::memory_order_relaxed);
    inputEnvelope.store (juce::jmax (blockPeak, previousEnvelope * 0.86f), std::memory_order_relaxed);

    for (int channel = inputChannels; channel < outputChannels; ++channel)
        buffer.clear (channel, 0, numSamples);

    const bool canCapture = inputChannels > 0
        && numSamples <= analyzerInputBuffer.getNumSamples()
        && ! analyzerInputDelay.empty();

    if (canCapture)
    {
        for (int sample = 0; sample < numSamples; ++sample)
        {
            float monoInput = 0.0f;

            for (int channel = 0; channel < inputChannels; ++channel)
                monoInput += buffer.getSample (channel, sample);

            monoInput /= static_cast<float> (inputChannels);

            const float delayedInput = analyzerInputDelay[
                static_cast<size_t> (analyzerDelayWritePosition)];

            analyzerInputDelay[
                static_cast<size_t> (analyzerDelayWritePosition)] = monoInput;

            analyzerInputBuffer.setSample (0, sample, delayedInput);

            analyzerDelayWritePosition++;
            if (analyzerDelayWritePosition >= static_cast<int> (analyzerInputDelay.size()))
                analyzerDelayWritePosition = 0;
        }
    }

    if (mouthCleanup != nullptr)
    {
        const float clickAmount = mouthClickAmountParameter != nullptr
            ? mouthClickAmountParameter->load (std::memory_order_relaxed) : 0.0f;
        const float breathAmount = mouthBreathAmountParameter != nullptr
            ? mouthBreathAmountParameter->load (std::memory_order_relaxed) : 0.0f;
        mouthCleanup->setAmounts (clickAmount, breathAmount);
    }

    if (lowCut != nullptr)
    {
        const bool enabled = lowCutEnabledParameter != nullptr
            && lowCutEnabledParameter->load (std::memory_order_relaxed) > 0.5f;
        const float cutoff = lowCutFrequencyParameter != nullptr
            ? lowCutFrequencyParameter->load (std::memory_order_relaxed) : 80.0f;
        const int slope = lowCutSlopeParameter != nullptr
            && lowCutSlopeParameter->load (std::memory_order_relaxed) >= 0.5f ? 24 : 12;
        lowCut->setParameters (enabled, cutoff, slope);
    }

    if (resonanceSuppressor != nullptr)
    {
        const auto loadBool = [] (const std::atomic<float>* value) noexcept
        {
            return value != nullptr && value->load (std::memory_order_relaxed) > 0.5f;
        };

        const auto loadFloat = [] (const std::atomic<float>* value, float fallback) noexcept
        {
            return value != nullptr ? value->load (std::memory_order_relaxed) : fallback;
        };

        resonanceSuppressor->setActive (loadBool (resonanceEnabledParameter));
        resonanceSuppressor->setSensitivity (loadFloat (resonanceSensitivityParameter, 0.0f));

        resonanceSuppressor->setLowEnabled (loadBool (resonanceLowEnabledParameter));
        resonanceSuppressor->setMidEnabled (loadBool (resonanceMidEnabledParameter));
        resonanceSuppressor->setHighEnabled (loadBool (resonanceHighEnabledParameter));

        resonanceSuppressor->setLowAmount (loadFloat (resonanceLowAmountParameter, 0.0f));
        resonanceSuppressor->setMidAmount (loadFloat (resonanceMidAmountParameter, 0.0f));
        resonanceSuppressor->setHighAmount (loadFloat (resonanceHighAmountParameter, 0.0f));
    }

    if (deEsser != nullptr)
    {
        const auto loadFloat = [] (const std::atomic<float>* value, float fallback) noexcept
        {
            return value != nullptr
                ? value->load (std::memory_order_relaxed)
                : fallback;
        };
        const bool deEsserEnabled = deEsserEnabledParameter != nullptr
            && deEsserEnabledParameter->load (std::memory_order_relaxed) > 0.5f;

        deEsser->setParameters (
            deEsserEnabled,
            loadFloat (deEsserShFrequencyParameter, 4500.0f),
            loadFloat (deEsserShThresholdParameter, -30.0f),
            loadFloat (deEsserShRangeParameter, 0.0f),
            loadFloat (deEsserSFrequencyParameter, 7000.0f),
            loadFloat (deEsserSThresholdParameter, -32.0f),
            loadFloat (deEsserSRangeParameter, 0.0f),
            loadFloat (deEsserDryWetParameter, 100.0f));
    }

    if (fetCompressor != nullptr)
    {
        const auto loadFloat = [] (const std::atomic<float>* value, float fallback) noexcept
        {
            return value != nullptr
                ? value->load (std::memory_order_relaxed)
                : fallback;
        };

        const bool compressorEnabled =
            fetEnabledParameter != nullptr
            && fetEnabledParameter->load (std::memory_order_relaxed) > 0.5f;

        fetCompressor->setEnabled (compressorEnabled);
        fetCompressor->setInput (loadFloat (fetInputParameter, 0.0f));
        fetCompressor->setThreshold (loadFloat (fetThresholdParameter, -18.0f));
        fetCompressor->setAttack (loadFloat (fetAttackParameter, 0.3f));
        fetCompressor->setRelease (loadFloat (fetReleaseParameter, 120.0f));
        fetCompressor->setOutput (loadFloat (fetOutputParameter, 0.0f));
        fetCompressor->setMix (loadFloat (fetMixParameter, 100.0f));

        const auto loadBool = [] (const std::atomic<float>* value, bool fallback) noexcept
        {
            return value != nullptr
                ? value->load (std::memory_order_relaxed) > 0.5f
                : fallback;
        };

        // Old projects may contain more than one engaged ratio from the former
        // multi-select design. Resolve them to exactly one ratio (highest selected).
        const bool ratio20 = loadBool (fetRatio20Parameter, false);
        const bool ratio12 = ! ratio20 && loadBool (fetRatio12Parameter, false);
        const bool ratio8  = ! ratio20 && ! ratio12 && loadBool (fetRatio8Parameter, false);
        const bool ratio4  = ! ratio20 && ! ratio12 && ! ratio8;
        fetCompressor->setRatioButtons (ratio4, ratio8, ratio12, ratio20);

        if (! compressorEnabled)
            fetCompressor->resetGainReductionMeter();
    }

    if (analogEQ != nullptr)
    {
        const auto loadFloat = [] (const std::atomic<float>* value, float fallback) noexcept
        {
            return value != nullptr
                ? value->load (std::memory_order_relaxed)
                : fallback;
        };

        const bool eqEnabled = analogEqEnabledParameter != nullptr
            && analogEqEnabledParameter->load (std::memory_order_relaxed) > 0.5f;

        analogEQ->setParameters (
            eqEnabled,
            loadFloat (eqLowFrequencyParameter, 100.0f),
            loadFloat (eqLowGainParameter, 0.0f),
            loadFloat (eqMidFrequencyParameter, 1000.0f),
            loadFloat (eqMidGainParameter, 0.0f),
            loadFloat (eqMidQParameter, 1.0f),
            loadFloat (eqHighFrequencyParameter, 8000.0f),
            loadFloat (eqHighGainParameter, 0.0f));
    }

    if (saturation != nullptr)
    {
        const auto loadFloat = [] (const std::atomic<float>* value, float fallback) noexcept
        {
            return value != nullptr
                ? value->load (std::memory_order_relaxed)
                : fallback;
        };
        const auto loadBool = [] (const std::atomic<float>* value, bool fallback) noexcept
        {
            return value != nullptr
                ? value->load (std::memory_order_relaxed) > 0.5f
                : fallback;
        };

        const bool tapeMode = loadBool (saturationTapeParameter, false)
                           && ! loadBool (saturationTubeParameter, true);

        saturation->setParameters (
            loadBool (saturationEnabledParameter, true),
            loadFloat (saturationDriveParameter, 0.0f),
            loadFloat (saturationToneParameter, 50.0f),
            loadFloat (saturationMixParameter, 100.0f),
            loadFloat (saturationOutputParameter, 0.0f),
            tapeMode);
    }

    if (transientShaper != nullptr)
    {
        const auto loadFloat = [] (const std::atomic<float>* value, float fallback) noexcept
        {
            return value != nullptr
                ? value->load (std::memory_order_relaxed)
                : fallback;
        };
        const bool enabled = transientEnabledParameter != nullptr
            && transientEnabledParameter->load (std::memory_order_relaxed) > 0.5f;
        transientShaper->setParameters (
            enabled,
            loadFloat (transientCrossoverParameter, 250.0f),
            loadFloat (transientLowAttackParameter, 0.0f),
            loadFloat (transientLowSustainParameter, 0.0f),
            loadFloat (transientHighAttackParameter, 0.0f),
            loadFloat (transientHighSustainParameter, 0.0f));
    }

    if (coreEffect != nullptr)
    {
        const float coreAmount = coreMixParameter != nullptr
            ? coreMixParameter->load (std::memory_order_relaxed) : 0.0f;
        coreEffect->setEnabled (true);
        coreEffect->setMix (coreAmount * 0.01f);
    }

    // Duplicate the mono vocal signal to both output channels before stereo DSP.
    // This prevents a silent right channel and gives stereo modules two channels
    // to process while retaining a true mono input bus.
    if (inputChannels == 1 && outputChannels >= 2)
        buffer.copyFrom (1, 0, buffer, 0, 0, numSamples);

    dspChain.process (buffer);

    if (canCapture)
        spectrumAnalyzer.pushSamples (analyzerInputBuffer.getReadPointer (0), buffer);
}

bool VOX_COREAudioProcessor::hasEditor() const { return true; }

juce::AudioProcessorEditor* VOX_COREAudioProcessor::createEditor()
{
    return new VOX_COREAudioProcessorEditor (*this);
}

void VOX_COREAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    const auto state = parameters.copyState();
    std::unique_ptr<juce::XmlElement> xml (state.createXml());
    if (xml != nullptr)
        copyXmlToBinary (*xml, destData);
}

void VOX_COREAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xmlState (getXmlFromBinary (data, sizeInBytes));

    if (xmlState != nullptr)
    {
        const auto restoredState = juce::ValueTree::fromXml (*xmlState);

        if (restoredState.isValid()
            && restoredState.getType() == parameters.state.getType())
        {
            parameters.replaceState (restoredState);

            // Normalize old multi-select presets into one active ratio before the
            // editor attachments are created. Highest previously selected ratio wins.
            const auto readRatioFlag = [this] (const char* id)
            {
                const auto* raw = parameters.getRawParameterValue (id);
                return raw != nullptr && raw->load (std::memory_order_relaxed) > 0.5f;
            };
            const int selectedRatio = readRatioFlag ("fetRatio20") ? 3
                                    : readRatioFlag ("fetRatio12") ? 2
                                    : readRatioFlag ("fetRatio8")  ? 1 : 0;
            const char* ratioIds[] = { "fetRatio4", "fetRatio8", "fetRatio12", "fetRatio20" };
            for (int i = 0; i < 4; ++i)
                if (auto* parameter = parameters.getParameter (ratioIds[i]))
                    parameter->setValueNotifyingHost (i == selectedRatio ? 1.0f : 0.0f);

            if (auto* legacyChoice = parameters.getParameter ("fetRatio"))
                legacyChoice->setValueNotifyingHost (static_cast<float> (selectedRatio) / 3.0f);

            // Tube and Tape are an exclusive image selector too. If an old state
            // has both (or neither) selected, use Tube as the deterministic default.
            const auto* tapeRaw = parameters.getRawParameterValue ("saturationTape");
            const auto* tubeRaw = parameters.getRawParameterValue ("saturationTube");
            const bool selectTape = tapeRaw != nullptr
                && tapeRaw->load (std::memory_order_relaxed) > 0.5f
                && (tubeRaw == nullptr || tubeRaw->load (std::memory_order_relaxed) <= 0.5f);
            if (auto* tubeParameter = parameters.getParameter ("saturationTube"))
                tubeParameter->setValueNotifyingHost (selectTape ? 0.0f : 1.0f);
            if (auto* tapeParameter = parameters.getParameter ("saturationTape"))
                tapeParameter->setValueNotifyingHost (selectTape ? 1.0f : 0.0f);
        }
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new VOX_COREAudioProcessor();
}
