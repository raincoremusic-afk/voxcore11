#pragma once

#include <JuceHeader.h>
#include "PluginProcessor.h"

#include <array>
#include <vector>

class SpectrumDisplay final : public juce::Component,
                              private juce::Timer
{
public:
    explicit SpectrumDisplay (VOX_COREAudioProcessor& processor);
    ~SpectrumDisplay() override;

    void paint (juce::Graphics& g) override;
    void setSuppressorOverlayVisible (bool shouldBeVisible) noexcept
    {
        suppressorOverlayVisible = shouldBeVisible;
        repaint();
    }
    void setDeEsserOverlayVisible (bool shouldBeVisible) noexcept
    {
        deEsserOverlayVisible = shouldBeVisible;
        repaint();
    }
    void setEqualizerOverlayVisible (bool shouldBeVisible) noexcept
    {
        equalizerOverlayVisible = shouldBeVisible;
        repaint();
    }
    void setLowCutOverlayVisible (bool shouldBeVisible) noexcept
    {
        lowCutOverlayVisible = shouldBeVisible;
        repaint();
    }

private:
    void timerCallback() override;
    static constexpr int fftOrder = 13;
    static constexpr int fftSize = 1 << fftOrder;
    static constexpr int numBins = fftSize / 2 + 1;
    static constexpr int fifoReadBlock = 16384;
    static constexpr float floorDb = -90.0f;

    VOX_COREAudioProcessor& processor;
    SpectrumAnalyzer& analyzer;
    bool suppressorOverlayVisible = true;
    bool deEsserOverlayVisible = false;
    bool equalizerOverlayVisible = false;
    bool lowCutOverlayVisible = false;
    std::atomic<float>* eqLowFrequency = nullptr;
    std::atomic<float>* eqLowGain = nullptr;
    std::atomic<float>* eqMidFrequency = nullptr;
    std::atomic<float>* eqMidGain = nullptr;
    std::atomic<float>* eqMidQ = nullptr;
    std::atomic<float>* eqHighFrequency = nullptr;
    std::atomic<float>* eqHighGain = nullptr;
    std::atomic<float>* lowCutFrequency = nullptr;
    std::atomic<float>* lowCutSlope = nullptr;
    std::atomic<float>* lowCutEnabled = nullptr;
    std::atomic<float>* deEsserShFrequency = nullptr;
    std::atomic<float>* deEsserShThreshold = nullptr;
    std::atomic<float>* deEsserSFrequency = nullptr;
    std::atomic<float>* deEsserSThreshold = nullptr;
    juce::dsp::FFT fft { fftOrder };

    std::array<SpectrumAnalyzer::SamplePair, fifoReadBlock> incomingSamples {};
    std::array<float, fftSize> inputRing {};
    std::array<float, fftSize> outputRing {};
    std::array<float, fftSize * 2> inputFftData {};
    std::array<float, fftSize * 2> outputFftData {};

    std::vector<float> windowValues;
    std::vector<float> inputDb;
    std::vector<float> outputDb;

    int ringWritePosition = 0;
    int samplesInBuffer = 0;

    float windowSum = 1.0f;

    void calculateSpectrum();
    juce::Rectangle<float> getPlotBounds() const;

    juce::Path createSpectrumPath (const std::vector<float>& spectrum,
                                   juce::Rectangle<float> plot,
                                   double sampleRate) const;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SpectrumDisplay)
};




class CompressorMeter final : public juce::Component,
                              private juce::Timer
{
public:
    explicit CompressorMeter (VOX_COREAudioProcessor& processor);
    ~CompressorMeter() override;
    void paint (juce::Graphics& g) override;

private:
    void timerCallback() override;
    VOX_COREAudioProcessor& processor;
    float smoothedReduction = 0.0f;
    float smoothedInputDb = -90.0f;
    float smoothedOutputDb = -90.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CompressorMeter)
};

class VOX_COREAudioProcessorEditor : public juce::AudioProcessorEditor, private juce::Timer
{
private:
    enum class Page
    {
        lowCut,
        suppressor,
        deEsser,
        compressor,
        equalizer,
        saturation,
        transientShaper
    };

    class KnobLookAndFeel final : public juce::LookAndFeel_V4
    {
    public:
        void setCoreAnimation (float pulse, float audio) noexcept { corePulse = pulse; coreAudio = audio; }
        void drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height,
                               float sliderPos, float rotaryStartAngle, float rotaryEndAngle,
                               juce::Slider& slider) override;
    private:
        float corePulse = 0.0f;
        float coreAudio = 0.0f;
    };

    class GlowLabelLookAndFeel final : public juce::LookAndFeel_V4
    {
    public:
        void drawLabel (juce::Graphics& g, juce::Label& label) override;
    };

    class ModuleNavButton final : public juce::TextButton
    {
    public:
        ModuleNavButton (const juce::String& text, int number, juce::Colour accentColour);
        void setAccentColour (juce::Colour colour) noexcept { accentColour = colour; repaint(); }
        void paintButton (juce::Graphics& g, bool highlighted, bool pressed) override;

    private:
        int moduleNumber = 0;
        juce::Colour accentColour { 0xff55d8e8 };
    };

    class PowerButton final : public juce::ToggleButton
    {
    public:
        PowerButton();
        void setAsCoreKnob (bool shouldUseCoreStyle = true) noexcept
        {
            coreKnobStyle = shouldUseCoreStyle;
            repaint();
        }
        void paintButton (juce::Graphics& g, bool highlighted, bool pressed) override;

    private:
        bool coreKnobStyle = false;
    };

    class BandButton final : public juce::ToggleButton
    {
    public:
        BandButton();
        void paintButton (juce::Graphics& g, bool highlighted, bool pressed) override;
    };

    class RatioButton final : public juce::ToggleButton
    {
    public:
        explicit RatioButton (const juce::String& caption);
        void paintButton (juce::Graphics& g, bool highlighted, bool pressed) override;

    private:
        juce::String buttonCaption;
    };

    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;
    using ComboBoxAttachment = juce::AudioProcessorValueTreeState::ComboBoxAttachment;

public:
    explicit VOX_COREAudioProcessorEditor (VOX_COREAudioProcessor& processor);
    ~VOX_COREAudioProcessorEditor() override;

    void paint (juce::Graphics& g) override;
    void resized() override;

private:
    void timerCallback() override;
    void showPage (Page page);
    void configureKnob (juce::Slider& slider,
                        double minimum,
                        double maximum,
                        double interval,
                        const juce::String& suffix,
                        int decimals,
                        double defaultValue);

    VOX_COREAudioProcessor& audioProcessor;
    SpectrumDisplay spectrumDisplay;
    CompressorMeter compressorMeter;
    KnobLookAndFeel knobLookAndFeel;
    GlowLabelLookAndFeel glowLabelLookAndFeel;

    Page currentPage = Page::suppressor;
    std::array<float, 6> moduleVisualFade { 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f };
    float animationPhase = 0.0f;
    float smoothedAudioEnvelope = 0.0f;

    juce::Label brandLabel;

    juce::Label mouthClickLabel;
    juce::Label mouthBreathLabel;
    juce::Slider mouthClickSlider;
    juce::Slider mouthBreathSlider;
    juce::TextButton mouthLearnButton { "LEARN" };

    ModuleNavButton lowCutTab { "LOW CUT", 0, juce::Colour (0xff78aab7) };
    ModuleNavButton suppressorTab { "SUPPRESSOR", 1, juce::Colour (0xff59c4cf) };
    ModuleNavButton deEsserTab { "DE-ESSER", 2, juce::Colour (0xff78aab7) };
    ModuleNavButton compressorTab { "COMPRESSOR", 3, juce::Colour (0xff7299a8) };
    ModuleNavButton equalizerTab { "ANALOG EQ", 4, juce::Colour (0xff8caeb8) };
    ModuleNavButton saturationTab { "SATURATION", 5, juce::Colour (0xff6baeb4) };
    ModuleNavButton transientTab { "TRANSIENT", 6, juce::Colour (0xff65b8c2) };

    PowerButton lowCutEnableButton;
    juce::Label lowCutFrequencyLabel;
    juce::Slider lowCutFrequencySlider;
    juce::ComboBox lowCutSlopeBox;

    PowerButton suppressorEnableButton;
    PowerButton deEsserEnableButton;
    PowerButton compressorEnableButton;
    PowerButton equalizerEnableButton;
    PowerButton saturationEnableButton;
    PowerButton transientEnableButton;
    juce::Slider coreMixSlider;
    BandButton lowBandButton;
    BandButton midBandButton;
    BandButton highBandButton;

    juce::Label lowBandLabel;
    juce::Label midBandLabel;
    juce::Label highBandLabel;
    juce::Label sensitivityLabel;

    juce::Slider lowAmountSlider;
    juce::Slider midAmountSlider;
    juce::Slider highAmountSlider;
    juce::Slider sensitivitySlider;

    juce::Label deEsserShFrequencyLabel;
    juce::Label deEsserShThresholdLabel;
    juce::Label deEsserShRangeLabel;
    juce::Label deEsserSFrequencyLabel;
    juce::Label deEsserSThresholdLabel;
    juce::Label deEsserSRangeLabel;
    juce::Label deEsserDryWetLabel;
    juce::Slider deEsserDryWetSlider;
    juce::Slider deEsserShFrequencySlider;
    juce::Slider deEsserShThresholdSlider;
    juce::Slider deEsserShRangeSlider;
    juce::Slider deEsserSFrequencySlider;
    juce::Slider deEsserSThresholdSlider;
    juce::Slider deEsserSRangeSlider;

    juce::Label fetInputLabel;
    juce::Label fetAttackLabel;
    juce::Label fetReleaseLabel;
    juce::Label fetOutputLabel;

    juce::Slider fetInputSlider;
    juce::Slider fetAttackSlider;
    juce::Slider fetReleaseSlider;
    juce::Slider fetOutputSlider;

    juce::Label eqLowFrequencyLabel;
    juce::Label eqLowGainLabel;
    juce::Label eqMidFrequencyLabel;
    juce::Label eqMidGainLabel;
    juce::Label eqMidQLabel;
    juce::Label eqHighFrequencyLabel;
    juce::Label eqHighGainLabel;

    juce::Slider eqLowFrequencySlider;
    juce::Slider eqLowGainSlider;
    juce::Slider eqMidFrequencySlider;
    juce::Slider eqMidGainSlider;
    juce::Slider eqMidQSlider;
    juce::Slider eqHighFrequencySlider;
    juce::Slider eqHighGainSlider;

    juce::Label saturationDriveLabel;
    juce::Label saturationToneLabel;
    juce::Label saturationMixLabel;
    juce::Label saturationOutputLabel;
    juce::Slider saturationDriveSlider;
    juce::Slider saturationToneSlider;
    juce::Slider saturationMixSlider;
    juce::Slider saturationOutputSlider;

    juce::Label transientLowAttackLabel;
    juce::Label transientLowSustainLabel;
    juce::Label transientHighAttackLabel;
    juce::Label transientHighSustainLabel;
    juce::Label transientCrossoverLabel;
    juce::Slider transientLowAttackSlider;
    juce::Slider transientLowSustainSlider;
    juce::Slider transientHighAttackSlider;
    juce::Slider transientHighSustainSlider;
    juce::Slider transientCrossoverSlider;

    RatioButton tubeModeButton { "TUBE" };
    RatioButton tapeModeButton { "TAPE" };

    RatioButton ratio4Button { "4:1" };
    RatioButton ratio8Button { "8:1" };
    RatioButton ratio12Button { "12:1" };
    RatioButton ratio20Button { "20:1" };

    std::unique_ptr<SliderAttachment> mouthClickAttachment;
    std::unique_ptr<SliderAttachment> mouthBreathAttachment;

    std::unique_ptr<SliderAttachment> lowCutFrequencyAttachment;
    std::unique_ptr<ButtonAttachment> lowCutEnableAttachment;
    std::unique_ptr<ComboBoxAttachment> lowCutSlopeAttachment;

    std::unique_ptr<SliderAttachment> lowAmountAttachment;
    std::unique_ptr<SliderAttachment> midAmountAttachment;
    std::unique_ptr<SliderAttachment> highAmountAttachment;
    std::unique_ptr<SliderAttachment> sensitivityAttachment;

    std::unique_ptr<SliderAttachment> deEsserShFrequencyAttachment;
    std::unique_ptr<SliderAttachment> deEsserShThresholdAttachment;
    std::unique_ptr<SliderAttachment> deEsserShRangeAttachment;
    std::unique_ptr<SliderAttachment> deEsserSFrequencyAttachment;
    std::unique_ptr<SliderAttachment> deEsserSThresholdAttachment;
    std::unique_ptr<SliderAttachment> deEsserSRangeAttachment;
    std::unique_ptr<SliderAttachment> deEsserDryWetAttachment;

    std::unique_ptr<SliderAttachment> fetInputAttachment;
    std::unique_ptr<SliderAttachment> fetAttackAttachment;
    std::unique_ptr<SliderAttachment> fetReleaseAttachment;
    std::unique_ptr<SliderAttachment> fetOutputAttachment;

    std::unique_ptr<SliderAttachment> eqLowFrequencyAttachment;
    std::unique_ptr<SliderAttachment> eqLowGainAttachment;
    std::unique_ptr<SliderAttachment> eqMidFrequencyAttachment;
    std::unique_ptr<SliderAttachment> eqMidGainAttachment;
    std::unique_ptr<SliderAttachment> eqMidQAttachment;
    std::unique_ptr<SliderAttachment> eqHighFrequencyAttachment;
    std::unique_ptr<SliderAttachment> eqHighGainAttachment;

    std::unique_ptr<SliderAttachment> saturationDriveAttachment;
    std::unique_ptr<SliderAttachment> saturationToneAttachment;
    std::unique_ptr<SliderAttachment> saturationMixAttachment;
    std::unique_ptr<SliderAttachment> saturationOutputAttachment;

    std::unique_ptr<SliderAttachment> transientLowAttackAttachment;
    std::unique_ptr<SliderAttachment> transientLowSustainAttachment;
    std::unique_ptr<SliderAttachment> transientHighAttackAttachment;
    std::unique_ptr<SliderAttachment> transientHighSustainAttachment;
    std::unique_ptr<SliderAttachment> transientCrossoverAttachment;

    std::unique_ptr<ButtonAttachment> transientEnableAttachment;
    std::unique_ptr<SliderAttachment> coreMixAttachment;
    std::unique_ptr<ButtonAttachment> saturationEnableAttachment;
    std::unique_ptr<ButtonAttachment> tubeModeAttachment;
    std::unique_ptr<ButtonAttachment> tapeModeAttachment;
    std::unique_ptr<ButtonAttachment> suppressorEnableAttachment;
    std::unique_ptr<ButtonAttachment> deEsserEnableAttachment;
    std::unique_ptr<ButtonAttachment> compressorEnableAttachment;
    std::unique_ptr<ButtonAttachment> equalizerEnableAttachment;
    std::unique_ptr<ButtonAttachment> lowEnabledAttachment;
    std::unique_ptr<ButtonAttachment> midEnabledAttachment;
    std::unique_ptr<ButtonAttachment> highEnabledAttachment;

    std::unique_ptr<ButtonAttachment> ratio4Attachment;
    std::unique_ptr<ButtonAttachment> ratio8Attachment;
    std::unique_ptr<ButtonAttachment> ratio12Attachment;
    std::unique_ptr<ButtonAttachment> ratio20Attachment;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VOX_COREAudioProcessorEditor)
};
