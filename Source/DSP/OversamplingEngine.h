#pragma once
#include <JuceHeader.h>

class OversamplingEngine {
public:
    void prepare(double sampleRate, int maxBlockSize, int maxFactor = 8);
    void setFactor(int factor);
    int  getFactor() const { return factor; }

    float* upsample(const float* input, int numSamples, int& upsampledLength);
    void   downsample(const float* upsampled, int upsampledLen, float* output, int numOutputSamples);

private:
    int factor = 2;
    double sampleRate = 48000.0;
    int maxBlock = 1024;

    std::unique_ptr<juce::dsp::Oversampling<float>> juceOS;
    juce::HeapBlock<float> inputStorage;   // scratch for the pre-oversampling copy
    juce::HeapBlock<float> outputStorage;  // holds the last upsampled result for the caller
    int inputChannels = 1;
    juce::dsp::ProcessSpec spec;
};
