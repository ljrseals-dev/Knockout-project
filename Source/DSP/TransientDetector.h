#pragma once
#include <JuceHeader.h>

class TransientDetector {
public:
    void prepare(double sampleRate, int blockSize);
    float detect(const float* audio, int numSamples);
    void reset();

private:
    // Energy derivative
    float rmsHistory[3] = {0.0f, 0.0f, 0.0f};
    int rmsIdx = 0;

    // Spectral flux (1024-point FFT)
    static constexpr int FLUX_FFT_ORDER = 10;
    static constexpr int FLUX_FFT_SIZE = 1 << FLUX_FFT_ORDER;
    juce::dsp::FFT fluxFft { FLUX_FFT_ORDER };
    std::array<float, FLUX_FFT_SIZE * 2> fftBuf;
    std::array<float, FLUX_FFT_SIZE/2> prevMagnitude{};
    std::array<float, FLUX_FFT_SIZE> hannWindow;

    double sampleRate = 48000.0;
    bool firstFlux = true;
};
