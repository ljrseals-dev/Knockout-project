#pragma once
#include <JuceHeader.h>
#include "MultibandCrossover.h"
#include "MaskingDetector.h"
#include "TransientDetector.h"
#include <array>

struct BandConfig {
    float threshold = -12.0f;
    float ratio     = 3.0f;
    float priority  = 50.0f;
    float depth     = -12.0f;
    float q         = 8.0f;
    float frequency = 200.0f;
    bool  enabled   = true;
    bool  autoDepth = true;
    bool  autoQ     = true;
};

struct BandRuntimeState {
    float gainReduction = 0.0f;
    float envelopeRms   = 0.0f;
    float transientScore= 0.0f;
    float maskingScore  = 0.0f;
    // Notch filter state
    float notch_s1 = 0.0f, notch_s2 = 0.0f;
    float notch_b0 = 1.0f, notch_b1 = 0.0f, notch_b2 = 0.0f;
    float notch_a1 = 0.0f, notch_a2 = 0.0f;
    bool  notchActive = false;
    float smoothedGR = 0.0f;
    // Harmonic filter states for 3,5,7
    float harm_s1[3] = {0,0,0};
    float harm_s2[3] = {0,0,0};
    float harm_b0[3] = {1,1,1}, harm_b1[3] = {0,0,0}, harm_b2[3] = {0,0,0};
    float harm_a1[3] = {0,0,0}, harm_a2[3] = {0,0,0};
};

// Snapshot of per-band visualiser data, published atomically (behind a SpinLock)
// once per processBlock() call so the GUI thread never reads torn/mid-update
// state directly out of bandStates. This is the sole sanctioned read path for
// UI components (FrequencyArena, RadarDisplay) — see Non-Negotiable Rule #2.
struct KnockoutVisualSnapshot {
    int   numBands = 6;
    std::array<float, 12> gainReductionDB {};
    std::array<float, 12> maskingScore    {};
    std::array<float, 12> transientScore  {};
};

class KnockoutEngine {
public:
    static constexpr int MAX_BANDS  = 12;
    static constexpr int BLOCK_SIZE = 1024;
    static constexpr int HOP_SIZE   = 512;

    // maxBlockSize is the largest numSamples this engine will ever be asked to
    // process in a single processBlock() call. All working buffers are sized
    // here, on the message thread, so processBlock() never allocates.
    void prepare(double sampleRate, int maxBlockSize);
    void processBlock(const float* input, float* output, int numSamples,
                      const float* sidechain = nullptr);

    void setDepth(float dB)              { globalDepth.store(dB);     }
    void setAttack(float ms)             { attackMs.store(ms);        }
    void setRelease(float ms)            { releaseMs.store(ms);       }
    void setQ(float q)                   { globalQ.store(q);          }
    void setMix(float m)                 { mix.store(m);              }
    void setNumBands(int n);
    void setBandConfig(int band, BandConfig cfg);
    BandConfig getBandConfig(int band) const;
    int  getNumBands() const { return numBands; }

    // Direct (non-thread-safe) accessors retained for use ONLY from the audio
    // thread or from tests. GUI code must use getVisualSnapshot() instead.
    float getGainReductionDB(int band) const { return bandStates[band].smoothedGR; }
    float getMaskingScore(int band)    const { return bandStates[band].maskingScore; }
    float getTransientScore(int band)  const { return bandStates[band].transientScore; }

    const MultibandCrossover& getCrossover() const { return crossover; }

    // Thread-safe hand-off for the GUI/message thread.
    KnockoutVisualSnapshot getVisualSnapshot() const {
        const juce::SpinLock::ScopedLockType sl(snapshotLock);
        return snapshot;
    }

    // --- Mix Coach condition flags -------------------------------------
    // Coarse, cheap-to-compute signal-health flags derived from data this
    // engine already has on hand each block (band buffers, gain-reduction
    // state). Written from the audio thread as a single atomic int, read
    // from the message thread by the editor to drive MixCoachPanel
    // highlighting. No allocation, no lock — satisfies the audio-thread
    // contract the same way the visualiser snapshot does.
    //
    // Bit layout: engine-level flags occupy bits 0-9; KnockoutProcessor's
    // own flags (things that need both channels at once, like stereo width)
    // start at bit 10 — see StereoMode-adjacent flags in KnockoutProcessor.h.
    // Keep the two ranges disjoint since getConditionFlags() ORs them.
    enum ConditionFlag {
        kSubTooQuiet    = 1 << 0,
        kSubTooLoud     = 1 << 1,
        kMudBuildUp     = 1 << 2,
        kClipping       = 1 << 3,
        kOverCompressed = 1 << 4,
        kPresenceDull   = 1 << 5, // presence band energy well below the band average
        kAirExcessive   = 1 << 6, // top band energy well above the band average
    };
    int getConditionFlags() const noexcept { return conditionFlags.load(std::memory_order_relaxed); }

private:
    double sampleRate = 48000.0;
    int    numBands   = 6;
    int    maxBlock   = BLOCK_SIZE;

    std::atomic<float> globalDepth{-12.0f}, attackMs{5.0f}, releaseMs{50.0f};
    std::atomic<float> globalQ{8.0f}, mix{0.85f};

    MultibandCrossover crossover;
    MaskingDetector    maskDetector;
    TransientDetector  transDetector;

    std::array<BandConfig,      MAX_BANDS> bandConfigs;
    std::array<BandRuntimeState,MAX_BANDS> bandStates;
    std::array<std::vector<float>, MAX_BANDS> bandBuffers;

    // Pre-allocated scratch space for processBlock() — sized in prepare()/
    // setNumBands(), never resized on the audio thread (Non-Negotiable Rule #1).
    std::vector<float> scratchInput;
    std::vector<float> scratchSidechain;
    std::array<std::vector<float>, MAX_BANDS> scScratch;
    std::array<std::vector<float>, MAX_BANDS> processedScratch;

    mutable juce::SpinLock  snapshotLock;
    KnockoutVisualSnapshot  snapshot;

    std::atomic<int> conditionFlags{0};
    int conditionCounter = 0;
    void updateConditionFlags(const float* input, int numSamples);

    int analysisCounter = 0;

    void rebuildNotchFilter(int band);
    void rebuildHarmonicFilters(int band);
    float computeGainReduction(int band);
    void  applyNotch(int band, const float* input, float* output, int numSamples);
    void  addHarmonics(int band, float* signal, int numSamples);
    void  updateEnvelope(int band, float sample);
    void  publishSnapshot();
    static void designNotch(float fc, float Q, double sr,
                             float& b0, float& b1, float& b2,
                             float& a1, float& a2);
    static void designPeak(float fc, float Q, double sr,
                            float& b0, float& b1, float& b2,
                            float& a1, float& a2);
};
