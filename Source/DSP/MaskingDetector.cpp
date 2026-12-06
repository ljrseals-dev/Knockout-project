#include "MaskingDetector.h"
#include <cmath>

const float MaskingDetector::BARK_EDGES[25] = {
    20, 100, 200, 300, 400, 510, 630, 770, 920, 1080,
    1270, 1480, 1720, 2000, 2320, 2700, 3150, 3700, 4400, 5300,
    6400, 7700, 9500, 12000, 22000
};

void MaskingDetector::prepare(double sampleRate, int blockSize) {
    this->sampleRate = sampleRate;
    buildBarkBandIndices();
    buildSpreadingMatrix();
    prevErbSignal.fill(0.0f);
    prevErbMasker.fill(0.0f);
    for (auto& a : maskingScores) a.store(0.0f, std::memory_order_relaxed);

    // Blackman-Harris window
    for (int i = 0; i < FFT_SIZE; ++i) {
        windowCoeffs[i] = 0.35875f
                        - 0.48829f * std::cos(2.0f * M_PI * i / FFT_SIZE)
                        + 0.14128f * std::cos(4.0f * M_PI * i / FFT_SIZE)
                        - 0.01168f * std::cos(6.0f * M_PI * i / FFT_SIZE);
    }
    (void)blockSize; // unused
}

void MaskingDetector::buildBarkBandIndices() {
    for (int b = 0; b < NUM_BARK_BANDS; ++b) {
        float fLow = BARK_EDGES[b];
        float fHigh = BARK_EDGES[b+1];
        bandBinIndices[b].clear();
        for (int k = 0; k <= FFT_SIZE/2; ++k) {
            float freq = k * sampleRate / FFT_SIZE;
            if (freq >= fLow && freq <= fHigh)
                bandBinIndices[b].push_back(k);
        }
    }
}

void MaskingDetector::buildSpreadingMatrix() {
    for (int i = 0; i < NUM_BARK_BANDS; ++i) {
        for (int j = 0; j < NUM_BARK_BANDS; ++j) {
            int dist = std::abs(i - j);
            float slope = (i < j) ? -25.0f : -10.0f;
            spreadMatrix[i][j] = std::pow(10.0f, dist * slope / 20.0f);
        }
    }
}

void MaskingDetector::computeSpectrum(const float* audio, int numSamples, float* magnitudes) {
    // Zero-pad up to FFT_SIZE
    std::fill(fftBuffer.begin(), fftBuffer.end(), 0.0f);
    for (int i = 0; i < numSamples && i < FFT_SIZE; ++i)
        fftBuffer[i] = audio[i] * windowCoeffs[i];

    fft.performRealOnlyForwardTransform(fftBuffer.data(), false);
    // fftBuffer now holds interleaved real/imag
    for (int i = 0; i <= FFT_SIZE/2; ++i) {
        float real = fftBuffer[2*i];
        float imag = fftBuffer[2*i+1];
        magnitudes[i] = std::sqrt(real*real + imag*imag);
    }
}

void MaskingDetector::computeErbEnergy(const float* magnitudes, float* erb) {
    for (int b = 0; b < NUM_BARK_BANDS; ++b) {
        float sum = 0.0f;
        for (int idx : bandBinIndices[b]) {
            if (idx <= FFT_SIZE/2) {
                float mag = magnitudes[idx];
                sum += mag * mag;
            }
        }
        int count = (int)bandBinIndices[b].size();
        erb[b] = std::sqrt(sum / (count > 0 ? count : 1));
    }
}

void MaskingDetector::applySpread(const float* erb, float* spreadOut) {
    for (int i = 0; i < NUM_BARK_BANDS; ++i) {
        float sum = 0.0f;
        for (int j = 0; j < NUM_BARK_BANDS; ++j)
            sum += spreadMatrix[i][j] * erb[j];
        spreadOut[i] = sum;
    }
}

void MaskingDetector::analyse(const float* signal, const float* masker, int numSamples) {
    if (++analysisCounter % ANALYSIS_RATE != 0) return;

    if (numSamples < FFT_SIZE) return;

    // Compute magnitudes
    std::array<float, FFT_SIZE/2+1> magSignal{}, magMasker{};
    computeSpectrum(signal, numSamples, magSignal.data());
    computeSpectrum(masker, numSamples, magMasker.data());

    // ERB energies
    std::array<float, NUM_BARK_BANDS> erbSignal{}, erbMasker{};
    computeErbEnergy(magSignal.data(), erbSignal.data());
    computeErbEnergy(magMasker.data(), erbMasker.data());

    // Temporal smoothing
    for (int b = 0; b < NUM_BARK_BANDS; ++b) {
        prevErbSignal[b] = 0.8f * prevErbSignal[b] + 0.2f * erbSignal[b];
        prevErbMasker[b] = 0.8f * prevErbMasker[b] + 0.2f * erbMasker[b];
    }

    // Apply spreading to smoothed masker
    std::array<float, NUM_BARK_BANDS> spreadMasker{};
    applySpread(prevErbMasker.data(), spreadMasker.data());

    // Masking score per band
    for (int b = 0; b < NUM_BARK_BANDS; ++b) {
        float sigDb = 20.0f * std::log10(prevErbSignal[b] + 1e-10f);
        float maskDb = 20.0f * std::log10(spreadMasker[b] + 1e-10f);
        float diff = maskDb - sigDb - 10.0f;  // threshold = 10 dB
        float score = juce::jlimit(0.0f, 1.0f, diff / 30.0f);
        maskingScores[b].store(score, std::memory_order_relaxed);
    }
}

// VERIFY: For 100 Hz masking 1000 Hz, score > 0.3 after 10 frames.
