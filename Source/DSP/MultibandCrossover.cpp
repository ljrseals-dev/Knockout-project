#include "MultibandCrossover.h"
#include <cmath>

// === BandFilter::process ===
float BandFilter::process(float x) noexcept {
    for (int i = 0; i < numSections; ++i) {
        auto& s = sections[i];
        float y = s.b0 * x + s.s1;
        s.s1 = s.b1 * x - s.a1 * y + s.s2;
        s.s2 = s.b2 * x - s.a2 * y;
        x = y;
    }
    return x;
}

// === Butterworth 2nd-order LP section ===
BandFilter::Section MultibandCrossover::butterLP2(float fc, double sr) {
    const double w0 = 2.0 * M_PI * fc / sr;
    const double k  = 1.0 / std::tan(w0 * 0.5);
    const double k2 = k * k;
    const double sq = std::sqrt(2.0) * k;
    const double a0 = k2 + sq + 1.0;
    BandFilter::Section s;
    s.b0 = float(1.0 / a0);
    s.b1 = float(2.0 / a0);
    s.b2 = float(1.0 / a0);
    s.a1 = float(2.0 * (1.0 - k2) / a0);
    s.a2 = float((k2 - sq + 1.0) / a0);
    return s;
}

BandFilter::Section MultibandCrossover::butterHP2(float fc, double sr) {
    const double w0 = 2.0 * M_PI * fc / sr;
    const double k  = std::tan(w0 * 0.5);
    const double k2 = k * k;
    const double sq = std::sqrt(2.0) * k;
    const double a0 = 1.0 + sq + k2;
    BandFilter::Section s;
    s.b0 = float(1.0 / a0);
    s.b1 = float(-2.0 / a0);
    s.b2 = float(1.0 / a0);
    s.a1 = float(2.0 * (k2 - 1.0) / a0);
    s.a2 = float((1.0 - sq + k2) / a0);
    return s;
}

// === Bark to Hz ===
static float barkToHz(float bark) {
    if (bark <= 0.0f) return 20.0f;
    if (bark >= 24.0f) return 20000.0f;
    float exp_term = std::pow(10.0f, bark / 1.18f);
    float f = 100.0f * (exp_term - 1.0f) / (2.0f - exp_term);
    return juce::jlimit(20.0f, 20000.0f, f);
}

void MultibandCrossover::prepare(double sr, int /*blockSize*/) {
    sampleRate = sr;
    rebuildFilters();
}

void MultibandCrossover::setType(CrossoverType t) {
    type = t;
    rebuildFilters();
}

void MultibandCrossover::setNumBands(int n) {
    numBands = juce::jlimit(2, MAX_BANDS, n);
    rebuildFilters();
}

void MultibandCrossover::rebuildFilters() {
    // Build Bark-scale crossover frequencies
    crossoverFreqs.resize(numBands + 1);
    const float fMax = static_cast<float>(sampleRate) / 2.2f;
    for (int i = 0; i <= numBands; ++i) {
        float bark = static_cast<float>(i) / numBands * 24.0f;
        float f = barkToHz(bark);
        crossoverFreqs[i] = juce::jlimit(20.0f, fMax, f);
    }

    // Design per-band filters
    for (int b = 0; b < numBands; ++b) {
        auto& filt = bandFilters[b];
        filt.reset();
        filt.numSections = 0;

        float fLow  = crossoverFreqs[b];
        float fHigh = crossoverFreqs[b + 1];

        if (type == CrossoverType::LR4) {
            buildLR4Section(filt, fLow, fHigh);
        } else {
            buildButterworthSection(filt, fLow, fHigh);
        }
    }
}

void MultibandCrossover::buildLR4Section(BandFilter& filt, float fLow, float fHigh) {
    int n = 0;
    const float fMax = static_cast<float>(sampleRate) / 2.2f;

    if (fLow < 30.0f) {
        filt.sections[n++] = butterLP2(fHigh, sampleRate);
        filt.sections[n++] = butterLP2(fHigh, sampleRate);
    } else if (fHigh > fMax * 0.98f) {
        filt.sections[n++] = butterHP2(fLow, sampleRate);
        filt.sections[n++] = butterHP2(fLow, sampleRate);
    } else {
        filt.sections[n++] = butterLP2(fHigh, sampleRate);
        filt.sections[n++] = butterLP2(fHigh, sampleRate);
        filt.sections[n++] = butterHP2(fLow, sampleRate);
        filt.sections[n++] = butterHP2(fLow, sampleRate);
    }
    filt.numSections = n;
}

void MultibandCrossover::buildButterworthSection(BandFilter& filt, float fLow, float fHigh) {
    int n = 0;
    const float fMax = static_cast<float>(sampleRate) / 2.2f;

    if (fLow < 30.0f) {
        filt.sections[n++] = butterLP2(fHigh, sampleRate);
        filt.sections[n++] = butterLP2(fHigh * 0.9f, sampleRate);
    } else if (fHigh > fMax * 0.98f) {
        filt.sections[n++] = butterHP2(fLow, sampleRate);
        filt.sections[n++] = butterHP2(fLow * 1.1f, sampleRate);
    } else {
        filt.sections[n++] = butterLP2(fHigh, sampleRate);
        filt.sections[n++] = butterHP2(fLow, sampleRate);
    }
    filt.numSections = n;
}

void MultibandCrossover::process(const float* input, float* const* bandOutputs,
                                 int numBandsToProcess, int numSamples) {
    jassert(numBandsToProcess <= numBands);
    for (int b = 0; b < numBandsToProcess; ++b) {
        float* out = bandOutputs[b];
        for (int i = 0; i < numSamples; ++i)
            out[i] = bandFilters[b].process(input[i]);
    }
}

// VERIFY: Sum of all band outputs equals input within -60dBFS for sine.
