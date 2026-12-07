#include "ResonanceSuppressor.h"

#include <algorithm>
#include <cmath>

ResonanceSuppressor::ResonanceSuppressor()
{
    for (auto& value : reductionDb)
        value.store (0.0f, std::memory_order_relaxed);
}

void ResonanceSuppressor::prepare (double sampleRate,
                                   int maximumBlockSize,
                                   int numChannels)
{
    juce::ignoreUnused (maximumBlockSize);

    currentSampleRate = sampleRate;
    preparedChannels = juce::jlimit (1, 2, numChannels);

    inputRing.setSize (preparedChannels, fftSize);
    outputRing.setSize (preparedChannels, outputRingSize);
    inputRing.clear();
    outputRing.clear();

    fftData.malloc (static_cast<size_t> (fftSize * 2));

    windowValues.resize (fftSize);

    const size_t totalBins =
        static_cast<size_t> (preparedChannels * numBins);

    magnitudes.resize (totalBins, 0.0f);
    targetGains.resize (totalBins, 1.0f);
    gainValues.resize (totalBins, 1.0f);

    // Periodic Hann window. At 4x overlap, the sum of squared
    // analysis/synthesis windows is 1.5, so OLA uses 2/3.
    for (int i = 0; i < fftSize; ++i)
    {
        const float phase =
            juce::MathConstants<float>::twoPi
            * static_cast<float> (i)
            / static_cast<float> (fftSize);

        windowValues[static_cast<size_t> (i)] =
            0.5f - 0.5f * std::cos (phase);
    }

    reset();
}

void ResonanceSuppressor::reset()
{
    inputRing.clear();
    outputRing.clear();

    if (fftData != nullptr)
        juce::FloatVectorOperations::clear (fftData.get(), fftSize * 2);

    std::fill (magnitudes.begin(), magnitudes.end(), 0.0f);
    std::fill (targetGains.begin(), targetGains.end(), 1.0f);
    std::fill (gainValues.begin(), gainValues.end(), 1.0f);
    for (auto& value : reductionDb)
        value.store (0.0f, std::memory_order_relaxed);

    inputWritePosition = 0;
    outputReadPosition = 0;
    samplesCollected = 0;
    samplesSinceLastFrame = 0;
}

int ResonanceSuppressor::getLatencySamples() const noexcept
{
    return fftSize;
}

void ResonanceSuppressor::setActive (bool value) noexcept
{
    active.store (value, std::memory_order_relaxed);
}

void ResonanceSuppressor::setSensitivity (float value) noexcept
{
    sensitivity.store (juce::jlimit (0.0f, 1.0f, value),
                       std::memory_order_relaxed);
}

void ResonanceSuppressor::setLowEnabled (bool value) noexcept
{
    lowEnabled.store (value, std::memory_order_relaxed);
}

void ResonanceSuppressor::setMidEnabled (bool value) noexcept
{
    midEnabled.store (value, std::memory_order_relaxed);
}

void ResonanceSuppressor::setHighEnabled (bool value) noexcept
{
    highEnabled.store (value, std::memory_order_relaxed);
}

void ResonanceSuppressor::setLowAmount (float value) noexcept
{
    lowAmount.store (juce::jlimit (0.0f, 1.0f, value),
                     std::memory_order_relaxed);
}

void ResonanceSuppressor::setMidAmount (float value) noexcept
{
    midAmount.store (juce::jlimit (0.0f, 1.0f, value),
                     std::memory_order_relaxed);
}

void ResonanceSuppressor::setHighAmount (float value) noexcept
{
    highAmount.store (juce::jlimit (0.0f, 1.0f, value),
                      std::memory_order_relaxed);
}

float ResonanceSuppressor::getReductionDbAtFrequency (double frequency,
                                                       double sampleRate) const noexcept
{
    if (frequency <= 0.0 || sampleRate <= 0.0)
        return 0.0f;

    const double binPosition = frequency * static_cast<double> (fftSize) / sampleRate;
    const int lowerBin = juce::jlimit (0, numBins - 1,
        static_cast<int> (std::floor (binPosition)));
    const int upperBin = juce::jmin (numBins - 1, lowerBin + 1);
    const float fraction = static_cast<float> (juce::jlimit (
        0.0, 1.0, binPosition - static_cast<double> (lowerBin)));

    const float lower = reductionDb[static_cast<size_t> (lowerBin)]
        .load (std::memory_order_relaxed);
    const float upper = reductionDb[static_cast<size_t> (upperBin)]
        .load (std::memory_order_relaxed);
    return lower + fraction * (upper - lower);
}

float ResonanceSuppressor::getBandAmount (double frequency,
                                          float low,
                                          float mid,
                                          float high) const noexcept
{
    if (frequency <= 0.0)
        return 0.0f;

    const auto smoothCrossfade = [] (double freq,
                                     double boundary,
                                     float lower,
                                     float upper) noexcept
    {
        constexpr float halfWidthOctaves = 1.0f / 6.0f;

        const float distance =
            static_cast<float> (std::log2 (freq / boundary));

        if (distance <= -halfWidthOctaves)
            return lower;

        if (distance >= halfWidthOctaves)
            return upper;

        float t = (distance + halfWidthOctaves)
                / (2.0f * halfWidthOctaves);

        // Smoothstep crossfade avoids an abrupt change at the split.
        t = t * t * (3.0f - 2.0f * t);

        return lower + t * (upper - lower);
    };

    const float lowMid = smoothCrossfade (frequency, 250.0, low, mid);
    return smoothCrossfade (frequency, 5000.0, lowMid, high);
}

void ResonanceSuppressor::process (juce::AudioBuffer<float>& buffer)
{
    if (preparedChannels == 0)
        return;

    const int channels =
        juce::jmin (buffer.getNumChannels(), preparedChannels);

    const int numSamples = buffer.getNumSamples();

    for (int sample = 0; sample < numSamples; ++sample)
    {
        for (int channel = 0; channel < channels; ++channel)
        {
            const float input = buffer.getSample (channel, sample);
            const float output =
                outputRing.getSample (channel, outputReadPosition);

            outputRing.setSample (channel, outputReadPosition, 0.0f);
            inputRing.setSample (channel, inputWritePosition, input);
            buffer.setSample (channel, sample, output);
        }

        inputWritePosition = (inputWritePosition + 1) % fftSize;
        outputReadPosition = (outputReadPosition + 1) % outputRingSize;

        samplesCollected = juce::jmin (fftSize, samplesCollected + 1);
        ++samplesSinceLastFrame;

        if (samplesCollected >= fftSize && samplesSinceLastFrame >= hopSize)
        {
            samplesSinceLastFrame = 0;

            for (int channel = 0; channel < channels; ++channel)
                processFrame (channel);
        }
    }
}

void ResonanceSuppressor::processFrame (int channel)
{
    auto* data = fftData.get();
    juce::FloatVectorOperations::clear (data, fftSize * 2);

    // Read the latest complete frame in chronological order.
    for (int i = 0; i < fftSize; ++i)
    {
        const int position = (inputWritePosition + i) % fftSize;

        data[i] = inputRing.getSample (channel, position)
                * windowValues[static_cast<size_t> (i)];
    }

    fft.performRealOnlyForwardTransform (data, true);

    const size_t channelOffset =
        static_cast<size_t> (channel * numBins);

    const bool isActive = active.load (std::memory_order_relaxed);
    const float sensitivityValue = sensitivity.load (std::memory_order_relaxed);

    const float lowValue = lowEnabled.load (std::memory_order_relaxed)
        ? lowAmount.load (std::memory_order_relaxed) : 0.0f;

    const float midValue = midEnabled.load (std::memory_order_relaxed)
        ? midAmount.load (std::memory_order_relaxed) : 0.0f;

    const float highValue = highEnabled.load (std::memory_order_relaxed)
        ? highAmount.load (std::memory_order_relaxed) : 0.0f;

    // Calculate all magnitudes before estimating local spectral peaks.
    for (int bin = 0; bin < numBins; ++bin)
    {
        const float real = data[bin * 2];
        const float imag = data[bin * 2 + 1];

        magnitudes[channelOffset + static_cast<size_t> (bin)] =
            std::sqrt (real * real + imag * imag);
    }

    // Sensitivity controls how far a peak must rise above its neighbourhood.
    const float thresholdMultiplier = 2.4f - sensitivityValue * 1.25f;

    for (int bin = 0; bin < numBins; ++bin)
    {
        const size_t index = channelOffset + static_cast<size_t> (bin);
        float targetGain = 1.0f;

        const double frequency =
            static_cast<double> (bin) * currentSampleRate
            / static_cast<double> (fftSize);

        const float bandAmount = getBandAmount (
            frequency, lowValue, midValue, highValue);

        if (isActive && bandAmount > 0.0001f
            && bin >= 2 && bin < numBins - 2)
        {
            const float magnitude = magnitudes[index];
            float localSum = 0.0f;
            int localCount = 0;

            for (int offset = -8; offset <= 8; ++offset)
            {
                if (std::abs (offset) <= 2)
                    continue;

                const int neighbour = bin + offset;

                if (neighbour < 0 || neighbour >= numBins)
                    continue;

                localSum += magnitudes[
                    channelOffset + static_cast<size_t> (neighbour)];
                ++localCount;
            }

            const float localAverage = localCount > 0
                ? localSum / static_cast<float> (localCount) : 0.0f;

            if (magnitude > 0.000001f && localAverage > 0.000001f)
            {
                const float peakRatio = magnitude / localAverage;

                if (peakRatio > thresholdMultiplier)
                {
                    const float excess = juce::jlimit (
                        0.0f, 1.0f,
                        1.0f - thresholdMultiplier / peakRatio);

                    targetGain = 1.0f - bandAmount * 0.80f * excess;
                }
            }
        }

        targetGains[index] = targetGain;
    }

    // Smooth neighbouring frequency-bin gains to avoid isolated notches.
    for (int bin = 0; bin < numBins; ++bin)
    {
        const size_t index = channelOffset + static_cast<size_t> (bin);
        const int previousBin = juce::jmax (0, bin - 1);
        const int nextBin = juce::jmin (numBins - 1, bin + 1);

        const float target =
            0.25f * targetGains[
                channelOffset + static_cast<size_t> (previousBin)]
            + 0.50f * targetGains[index]
            + 0.25f * targetGains[
                channelOffset + static_cast<size_t> (nextBin)];

        const float previousGain = gainValues[index];
        const float smoothing = target < previousGain ? 0.40f : 0.12f;
        const float newGain = previousGain + smoothing * (target - previousGain);

        gainValues[index] = newGain;

        // Channel 0 starts a fresh reduction frame; channel 1 contributes the
        // stronger of the two channels so the GUI meter remains stereo-aware.
        const float binReductionDb = juce::jmax (0.0f,
            -20.0f * std::log10 (juce::jmax (newGain, 1.0e-6f)));
        auto& reductionCell = reductionDb[static_cast<size_t> (bin)];
        if (channel == 0)
        {
            reductionCell.store (binReductionDb, std::memory_order_relaxed);
        }
        else
        {
            const float previous = reductionCell.load (std::memory_order_relaxed);
            if (binReductionDb > previous)
                reductionCell.store (binReductionDb, std::memory_order_relaxed);
        }

        data[bin * 2] *= newGain;
        data[bin * 2 + 1] *= newGain;
    }

    fft.performRealOnlyInverseTransform (data);

    // JUCE's inverse real FFT includes inverse-size normalisation.
    // The periodic Hann window with 4x overlap requires 2/3 OLA scaling.
    constexpr float overlapNormalisation = 2.0f / 3.0f;
    const int outputStart = outputReadPosition;

    for (int i = 0; i < fftSize; ++i)
    {
        const float processed =
            data[i] * windowValues[static_cast<size_t> (i)]
            * overlapNormalisation;

        const int outputPosition = (outputStart + i) % outputRingSize;

        outputRing.addSample (channel, outputPosition, processed);
    }
}