#include "TransientDetector.h"
#include <cmath>

void TransientDetector::prepare(double sampleRate, int /*blockSize*/) {
    this->sampleRate = sampleRate;
    reset();
    // Hann window
    for (int i = 0; i < FLUX_FFT_SIZE; ++i)
        hannWindow[i] = 0.5f * (1.0f - std::cos(2.0f * M_PI * i / FLUX_FFT_SIZE));
    firstFlux = true;
}

void TransientDetector::reset() {
    rmsHistory[0] = rmsHistory[1] = rmsHistory[2] = 0.0f;
    rmsIdx = 0;
    prevMagnitude.fill(0.0f);
    firstFlux = true;
}

float TransientDetector::detect(const float* audio, int numSamples) {
    if (numSamples == 0) return 0.0f;

    // === Energy derivative ===
    float rms = 0.0f;
    for (int i = 0; i < numSamples; ++i)
        rms += audio[i] * audio[i];
    rms = std::sqrt(rms / numSamples);
    rmsHistory[rmsIdx] = rms;
    rmsIdx = (rmsIdx + 1) % 3;
    // Simple derivative using rms[n] - rms[n-1] (use index 0 and 2 after 3 samples)
    float deriv = 0.0f;
    if (rmsHistory[2] > 1e-6f) {
        deriv = (rmsHistory[0] - rmsHistory[2]) / rmsHistory[2];
    }
    float energyScore = juce::jlimit(0.0f, 1.0f, std::abs(deriv) * 5.0f);

    // === Spectral flux ===
    // Windowed FFT
    std::fill(fftBuf.begin(), fftBuf.end(), 0.0f);
    int copyLen = std::min(numSamples, FLUX_FFT_SIZE);
    for (int i = 0; i < copyLen; ++i)
        fftBuf[i] = audio[i] * hannWindow[i];
    fluxFft.performRealOnlyForwardTransform(fftBuf.data(), false);

    float flux = 0.0f;
    if (!firstFlux) {
        for (int i = 0; i < FLUX_FFT_SIZE/2; ++i) {
            float real = fftBuf[2*i];
            float imag = fftBuf[2*i+1];
            float mag = std::sqrt(real*real + imag*imag);
            float diff = mag - prevMagnitude[i];
            if (diff > 0.0f) flux += diff;
        }
        flux /= (FLUX_FFT_SIZE/2);
    }
    // Store for next time
    for (int i = 0; i < FLUX_FFT_SIZE/2; ++i) {
        float real = fftBuf[2*i];
        float imag = fftBuf[2*i+1];
        prevMagnitude[i] = std::sqrt(real*real + imag*imag);
    }
    firstFlux = false;
    float fluxScore = juce::jlimit(0.0f, 1.0f, flux * 15.0f);

    // === Crest factor ===
    float peak = 0.0f;
    for (int i = 0; i < numSamples; ++i)
        peak = std::max(peak, std::abs(audio[i]));
    float crest = peak / (rms + 1e-6f);
    float crestScore = juce::jlimit(0.0f, 1.0f, (crest - 3.0f) / 15.0f);

    // Fusion: 0.30*energy + 0.25*flux + 0.20*crest
    float score = 0.30f * energyScore + 0.25f * fluxScore + 0.20f * crestScore;
    return juce::jlimit(0.0f, 1.0f, score);
}

// VERIFY: Impulse scores > 0.5.
