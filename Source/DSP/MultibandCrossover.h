#pragma once
#include <JuceHeader.h>
#include <array>
#include <vector>

enum class CrossoverType { LR4 = 0, Butterworth = 1, LinearPhase = 2 };

struct BandFilter {
    static constexpr int MAX_SECTIONS = 8;
    struct Section {
        float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f;
        float a1 = 0.0f, a2 = 0.0f;
        float s1 = 0.0f, s2 = 0.0f;  // DF-II transposed state
    };
    std::array<Section, MAX_SECTIONS> sections;
    int numSections = 0;

    void reset() {
        for (auto& s : sections) { s.s1 = 0.0f; s.s2 = 0.0f; }
    }
    float process(float x) noexcept;
};

class MultibandCrossover {
public:
    static constexpr int MAX_BANDS = 12;

    void prepare(double sampleRate, int blockSize);
    void process(const float* input, float* const* bandOutputs, int numBands, int numSamples);
    void setType(CrossoverType t);
    void setNumBands(int n);
    int  getNumBands() const { return numBands; }
    float getCrossoverFreq(int bandIndex) const { return crossoverFreqs[bandIndex]; }
    const std::vector<float>& getCrossoverFreqs() const { return crossoverFreqs; }

private:
    double sampleRate = 48000.0;
    int numBands = 6;
    CrossoverType type = CrossoverType::LR4;
    std::vector<float> crossoverFreqs;
    std::array<BandFilter, MAX_BANDS> bandFilters;

    void rebuildFilters();
    void buildLR4Section(BandFilter& filt, float fLow, float fHigh);
    void buildButterworthSection(BandFilter& filt, float fLow, float fHigh);
    static BandFilter::Section butterLP2(float fc, double sr);
    static BandFilter::Section butterHP2(float fc, double sr);
};
