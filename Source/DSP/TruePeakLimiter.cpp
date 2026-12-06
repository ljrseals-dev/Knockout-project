#include "TruePeakLimiter.h"

TruePeakLimiter::TruePeakLimiter() {}

void TruePeakLimiter::prepare(double sr, int maxBlockSize, int numChannels) {
    sampleRate = sr;
    preparedChannels = juce::jmax(1, numChannels);
    preparedMaxBlock = juce::jmax(1, maxBlockSize);

    // 4x oversampling (2 stages), half-band polyphase IIR — matches the
    // factor implied by "true-peak limiter" in the surrounding project docs.
    oversampler = std::make_unique<juce::dsp::Oversampling<float>>(
        (size_t) preparedChannels, 2,
        juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR,
        true /* isMaximumQuality */);
    oversampler->initProcessing((size_t) preparedMaxBlock);

    reset();
}

void TruePeakLimiter::reset() {
    gain = 1.0f;
    currentGain.store(1.0f);
    if (oversampler != nullptr)
        oversampler->reset();
    lastReleaseMsUsed = -1.0f; // force releaseCoeff recompute on next process()
}

void TruePeakLimiter::process(juce::AudioBuffer<float>& buffer) {
    if (oversampler == nullptr) return;
    const int numSamples = buffer.getNumSamples();
    const int numChannels = juce::jmin(buffer.getNumChannels(), preparedChannels);
    if (numSamples == 0 || numChannels == 0) return;
    jassert(numSamples <= preparedMaxBlock);

    const float ceilingLinear = juce::Decibels::decibelsToGain(ceilingDb.load());

    // Recompute the release coefficient only when releaseMs actually changed
    // (avoids a std::exp() call every block for no reason) — coefficient is
    // computed at the OVERSAMPLED rate since gain smoothing happens there.
    const float releaseMsNow = releaseMs.load();
    if (releaseMsNow != lastReleaseMsUsed) {
        const double osRate = sampleRate * (double) oversampler->getOversamplingFactor();
        releaseCoeff = (float) std::exp(-1.0 / (osRate * (releaseMsNow / 1000.0)));
        lastReleaseMsUsed = releaseMsNow;
    }

    juce::dsp::AudioBlock<float> block(buffer);
    auto upBlock = oversampler->processSamplesUp(juce::dsp::AudioBlock<const float>(block));
    const size_t upSamples = upBlock.getNumSamples();
    const size_t upChannels = upBlock.getNumChannels();

    float localGain = gain;
    for (size_t i = 0; i < upSamples; ++i) {
        // Channel-linked: one shared gain per time-step across all channels,
        // driven by whichever channel is loudest at that instant. Per-
        // channel-independent gain would shift the stereo image on hot
        // transients; linking is standard practice for a stereo limiter.
        float peak = 1.0e-12f;
        for (size_t ch = 0; ch < upChannels; ++ch)
            peak = juce::jmax(peak, std::abs(upBlock.getChannelPointer(ch)[i]));

        const float target = juce::jmin(1.0f, ceilingLinear / peak);
        if (target < localGain) {
            // Instantaneous attack: this is what actually GUARANTEES the
            // ceiling with no additional lookahead beyond the oversampling
            // itself — smoothing the attack would let a hot inter-sample
            // peak leak through above ceiling before gain caught up (this
            // exact mistake was already made and fixed once this session,
            // in the Python PeakLimiter — same principle applies here).
            localGain = target;
        } else {
            // Release eases up FROM BELOW toward target, so it can never
            // overshoot past target — ceiling guarantee holds during
            // release too.
            localGain = target + (localGain - target) * releaseCoeff;
        }

        for (size_t ch = 0; ch < upChannels; ++ch)
            upBlock.getChannelPointer(ch)[i] *= localGain;
    }
    gain = localGain;
    currentGain.store(localGain, std::memory_order_relaxed);

    oversampler->processSamplesDown(block);
}
