#pragma once
#include <JuceHeader.h>

/**
 * True-peak (inter-sample-peak) limiter.
 *
 * "True peak" means: the reconstruction filter a DAC/streaming codec applies
 * on playback can produce a peak BETWEEN two adjacent samples that's higher
 * than either sample's own value. A limiter that only looks at the sample
 * values themselves (like this project's existing soft-clip / PeakLimiter in
 * the Python reference) can pass audio that measures under 0 dBFS in the
 * plugin but overs on playback. Oversampling before peak-detecting
 * approximates what that reconstruction filter would see, catching those
 * inter-sample peaks.
 *
 * This is a genuinely separate concern from KnockoutEngine's own internal
 * soft-clip safety net — that operates per-channel, pre-oversampling, on the
 * spectral engine's own output. TruePeakLimiter is meant to sit at the very
 * end of the chain, post-mix, post-output-gain, operating on the real
 * stereo output the host will receive.
 *
 * Real-time safety: prepare() does all allocation (oversampler init,
 * internal buffers sized to worst case). process() allocates nothing.
 *
 * Reports real added latency via getLatencySamples() (the oversampler's
 * FIR/IIR group delay) — callers MUST add this into
 * AudioProcessor::setLatencySamples() or the host's delay compensation will
 * be wrong. The earlier pasted sketch of this class had a getLatencySamples()
 * that would only have been correct if actually wired into
 * updateReportedLatency(); this header documents that requirement explicitly
 * so it isn't silently dropped again.
 */
class TruePeakLimiter
{
public:
    TruePeakLimiter();
    ~TruePeakLimiter() = default;

    /** Allocates the oversampler and internal scratch buffers for up to
        maxBlockSize samples per channel, at numChannels channels. Must be
        called before process(); safe to call again to re-prepare. */
    void prepare(double sampleRate, int maxBlockSize, int numChannels);

    /** Processes buffer in place. buffer's channel/sample count must be
        <= what was passed to prepare(). */
    void process(juce::AudioBuffer<float>& buffer);

    /** Ceiling in dBFS, e.g. -1.0. Safe to change while running (smoothed
        internally, not applied as a hard jump). */
    void setCeilingDb(float db) noexcept { ceilingDb.store(db); }

    /** Release time in ms — how fast gain reduction eases back off once the
        signal drops back under ceiling. Attack is intentionally NOT
        configurable: it's instantaneous, which is what actually guarantees
        the ceiling is never exceeded (see process() for why). */
    void setReleaseMs(float ms) noexcept { releaseMs.store(juce::jmax(1.0f, ms)); }

    void reset();

    /** Samples of latency this stage adds — the oversampler's own group
        delay. Callers must fold this into AudioProcessor::setLatencySamples(). */
    int getLatencySamples() const noexcept {
        return oversampler != nullptr ? (int) std::ceil(oversampler->getLatencyInSamples()) : 0;
    }

    /** Current applied gain reduction in dB, for metering (0 = no reduction). */
    float getCurrentGainReductionDb() const noexcept {
        return juce::Decibels::gainToDecibels(juce::jmax(1.0e-6f, currentGain.load()), -60.0f) * -1.0f;
    }

private:
    std::unique_ptr<juce::dsp::Oversampling<float>> oversampler;
    std::atomic<float> ceilingDb{-1.0f};
    std::atomic<float> releaseMs{50.0f};
    std::atomic<float> currentGain{1.0f}; // last-applied gain, for metering only

    double sampleRate = 48000.0;
    int preparedChannels = 2;
    int preparedMaxBlock = 512;
    float releaseCoeff = 0.0f; // recomputed when releaseMs or sampleRate changes
    float lastReleaseMsUsed = -1.0f;
    float gain = 1.0f; // audio-thread-owned running gain state

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(TruePeakLimiter)
};
