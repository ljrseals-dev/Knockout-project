#pragma once
#include <JuceHeader.h>
#include "DSP/KnockoutEngine.h"
#include "DSP/OversamplingEngine.h"
#include "DSP/TruePeakLimiter.h"
#include "DSP/HarmonicStage.h"
#include "Presets/FactoryPresets.h"
#include "CorrectionEngine.h"

// Stereo processing mode — must stay in sync with the "stereo" APVTS choice
// parameter order ("LR", "MS", "Center") defined in createParameterLayout().
enum class StereoMode { LR = 0, MidSide = 1, Center = 2 };

class KnockoutProcessor : public juce::AudioProcessor,
                          public juce::AudioProcessorValueTreeState::Listener
{
public:
    KnockoutProcessor();
    ~KnockoutProcessor() override;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    const juce::String getName() const override { return "KNOCKOUT DSP"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.1; }

    // Minimal program support — Knockout doesn't use host-managed "programs"
    // (presets are handled via APVTS state / the FactoryPresets browser),
    // but AudioProcessor requires these to be implemented.
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    void getStateInformation(juce::MemoryBlock&) override;
    void setStateInformation(const void*, int) override;

    juce::AudioProcessorValueTreeState apvts;

    // --- UI accessors -------------------------------------------------
    // Engine A carries Left (LR mode) or Mid (MS/Center mode).
    // Engine B carries Right (LR mode) or Side (MS/Center mode).
    // Each has fully independent per-band gain-reduction state ("per-channel
    // gain fields"), satisfying Priority 1's true-stereo requirement.
    KnockoutEngine& getEngineA() { return *engineA; }
    KnockoutEngine& getEngineB() { return *engineB; }

    // Combined Mix Coach condition flags: engine-level flags (sub/mud/clip/
    // over-compression/presence/air) OR'd across both channels, plus
    // processor-level flags that need both L and R visible at once (stereo
    // width, phase, mid/side balance) or the pre-mix vs post-mix signal
    // (master clipping).
    enum ProcessorConditionFlag {
        kPhaseIssue       = 1 << 10,
        kStereoTooNarrow  = 1 << 11, // L/R correlation near +1 (~mono)
        kStereoTooWide    = 1 << 12, // L/R correlation near 0 (decorrelated, not just wide)
        kMasterClipping   = 1 << 13, // POST-processing output exceeds 0 dBFS (vs engine's
                                      // kClipping, which flags the pre-processing input)
        kMidSideHollow    = 1 << 14, // Side energy far exceeds Mid — center content is missing
        kParallelPhase    = 1 << 15, // Sidechain bus is phase-inverted relative to the main mix
    };
    int getConditionFlags() const noexcept {
        return engineA->getConditionFlags() | engineB->getConditionFlags()
             | processorFlags.load(std::memory_order_relaxed);
    }
    StereoMode getStereoMode() const {
        return static_cast<StereoMode>((int) *apvts.getRawParameterValue("stereo"));
    }
    // Public so KnockoutEditor's preset browser can trigger a load.
    void loadPreset(int index);

    // Mix Coach "Apply Fix" / "Undo" — thin wrappers so the editor doesn't
    // need to reach into apvts directly. Both are message-thread only
    // (parameter changes go through setValueNotifyingHost, same as any other
    // UI-driven parameter edit — nothing here touches the audio thread).
    bool applyCorrection(const juce::String& errorId) { return correctionEngine.applyCorrection(errorId); }
    void undoLastCorrection() { correctionEngine.undoLast(); }
    bool canUndoCorrection() const { return correctionEngine.canUndo(); }

private:
    std::unique_ptr<KnockoutEngine> engineA, engineB;
    std::unique_ptr<OversamplingEngine> oversampler;
    CorrectionEngine correctionEngine { apvts }; // declared after apvts — construction order matters
    TruePeakLimiter truePeakLimiter;
    HarmonicStage harmonicStage;

    // Auto Mode: nudges gain-reduction depth and harmonic blend based on the
    // engines' OWN real-time masking/transient/GR averages, computed from
    // KnockoutVisualSnapshot — NOT a port of another session's condition
    // flags (kHighMasking/kSignificantGR/kHighTransient/kLowConfidence),
    // which don't exist anywhere in this engine. Those bits were invented
    // for a different, incompatible engine; this redesigns the same CONCEPT
    // (auto-assist scale + harmonic nudge) against data this engine actually
    // has. User APVTS values remain the baseline — auto only multiplies/adds
    // on top, smoothed so it can't zipper.
    juce::SmoothedValue<float> autoRedSmooth  { 1.0f }; // multiplies depth
    juce::SmoothedValue<float> autoHarmSmooth { 0.0f }; // adds to harmonicBlend
    void applyAutoAssist(int numSamples);

    static constexpr int OLA_BLOCK_SIZE = KnockoutEngine::BLOCK_SIZE;
    static constexpr int OLA_HOP_SIZE   = KnockoutEngine::HOP_SIZE;

    // Pre-allocated per-block scratch (message-thread sized in prepareToPlay,
    // never resized on the audio thread — Non-Negotiable Rule #1).
    std::vector<float> chanA, chanB;          // encoded (L/R or M/S) input to engines
    std::vector<float> outA, outB;            // engine outputs
    std::vector<float> sidechainMono;         // sidechain summed/encoded to mono reference
    int maxBlockSamples = 0;

    std::atomic<int> processorFlags{0};
    int phaseCheckCounter = 0;

    // Smoothing
    juce::SmoothedValue<float> depthSmooth, mixSmooth, attackSmooth, releaseSmooth, qSmooth, outputSmooth;
    bool bypassed = false;

    void updateParameters();
    void updateReportedLatency();
    void parameterChanged(const juce::String&, float) override;

    void encode(StereoMode mode, const float* L, const float* R, int n, float* a, float* b) const;
    void decode(StereoMode mode, const float* a, const float* b, int n, float* L, float* R) const;

    juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(KnockoutProcessor)
};
