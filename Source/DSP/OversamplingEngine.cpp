#include "OversamplingEngine.h"

// NOTE: this class is currently prepared (prepare()/setFactor() are called
// from KnockoutProcessor::prepareToPlay()) but NOT yet wired into the actual
// processBlock() signal path — the "os" APVTS choice exists in the UI but
// has no audible effect yet. Wiring true oversampling around the notch/
// harmonic stage is out of Priority 1's scope (stereo processing); flagged
// here for a future priority pass. This file has been fixed to actually
// compile against juce::dsp::Oversampling's real API, which differs from
// what the original source assumed (no prepare(ProcessSpec) overload; up/
// down sampling operate on the class's own internal buffer via AudioBlock,
// not raw pointers).

void OversamplingEngine::prepare(double sr, int maxBlockSize, int maxFactor) {
    sampleRate = sr;
    this->maxBlock = maxBlockSize;
    inputStorage.malloc((size_t) maxBlockSize);
    outputStorage.malloc((size_t) maxBlockSize * (size_t) juce::jmax(1, maxFactor));
    spec.sampleRate = sr;
    spec.maximumBlockSize = (juce::uint32) maxBlockSize;
    spec.numChannels = 1;
    setFactor(2); // default
}

void OversamplingEngine::setFactor(int f) {
    if (f <= 0) f = 1;
    // factor must be a power of two
    int stages = 0;
    int temp = f;
    while ((temp & 1) == 0 && temp > 1) { temp >>= 1; ++stages; }
    if (temp != 1) stages = 1; // fallback to 2x
    factor = 1 << stages;
    if (stages == 0) {
        juceOS.reset();
    } else {
        juceOS = std::make_unique<juce::dsp::Oversampling<float>>(
            1, (size_t) stages, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, false);
        juceOS->initProcessing((size_t) maxBlock);
    }
}

float* OversamplingEngine::upsample(const float* input, int numSamples, int& upsampledLength) {
    if (juceOS == nullptr || factor == 1) {
        upsampledLength = numSamples;
        std::copy(input, input + numSamples, inputStorage.get());
        return inputStorage.get();
    }

    // Oversampling::processSamplesUp() needs a block it can read from — copy
    // into our scratch buffer first since input may be const/foreign memory.
    std::copy(input, input + numSamples, inputStorage.get());
    float* chans[] = { inputStorage.get() };
    juce::dsp::AudioBlock<float> block(chans, 1, (size_t) numSamples);

    // processSamplesUp() returns a block over the Oversampling object's OWN
    // internal buffer (valid until the next up/down call) — copy it out into
    // outputStorage so callers get a stable pointer they can hold onto.
    auto upBlock = juceOS->processSamplesUp(juce::dsp::AudioBlock<const float>(block));
    upsampledLength = (int) upBlock.getNumSamples();
    std::copy(upBlock.getChannelPointer(0), upBlock.getChannelPointer(0) + upsampledLength,
              outputStorage.get());
    return outputStorage.get();
}

void OversamplingEngine::downsample(const float* upsampled, int upsampledLen,
                                    float* output, int numOutputSamples) {
    if (juceOS == nullptr || factor == 1) {
        std::copy(upsampled, upsampled + numOutputSamples, output);
        return;
    }

    // processSamplesDown() downsamples from whatever the LAST
    // processSamplesUp() call populated internally — it does not accept an
    // arbitrary external "upsampled" buffer. This overload is only valid
    // when called immediately after the matching upsample() call.
    juce::ignoreUnused(upsampled, upsampledLen);

    float* outChans[] = { output };
    juce::dsp::AudioBlock<float> outBlock(outChans, 1, (size_t) numOutputSamples);
    juceOS->processSamplesDown(outBlock);
}

// VERIFY: Upsampling and downsampling a sine wave yields original within -60dB
// when downsample() is called immediately after the matching upsample() call
// (see the internal-state caveat above).
