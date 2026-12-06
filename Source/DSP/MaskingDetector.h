#pragma once
#include <JuceHeader.h>
#include <array>
#include <atomic>

class MaskingDetector {
public:
    static constexpr int NUM_BARK_BANDS = 24;
    static constexpr int FFT_ORDER      = 11;   // 2048
    static constexpr int FFT_SIZE       = 1 << FFT_ORDER;

    void prepare(double sampleRate, int blockSize);
    void analyse(const float* signal, const float* masker, int numSamples);
    float getMaskingScore(int band) const noexcept { return maskingScores[band].load(std::memory_order_relaxed); }

private:
    juce::dsp::FFT fft { FFT_ORDER };
    std::array<float, FFT_SIZE * 2> fftBuffer;   // interleaved real/imag
    std::array<float, FFT_SIZE> windowCoeffs;

    static const float BARK_EDGES[25];
    std::array<std::vector<int>, NUM_BARK_BANDS> bandBinIndices;
    float spreadMatrix[NUM_BARK_BANDS][NUM_BARK_BANDS];

    std::array<float, NUM_BARK_BANDS> prevErbSignal{};
    std::array<float, NUM_BARK_BANDS> prevErbMasker{};
    std::array<std::atomic<float>, NUM_BARK_BANDS> maskingScores;

    int analysisCounter = 0;
    static constexpr int ANALYSIS_RATE = 4;

    double sampleRate = 48000.0;

    void buildBarkBandIndices();
    void buildSpreadingMatrix();
    void computeSpectrum(const float* audio, int numSamples, float* magnitudes);
    void computeErbEnergy(const float* magnitudes, float* erb);
    void applySpread(const float* erb, float* spreadOut);
};
