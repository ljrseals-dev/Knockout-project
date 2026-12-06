#include "KnockoutEngine.h"
#include <cmath>

void KnockoutEngine::prepare(double sr, int maxBlockSize) {
    sampleRate = sr;
    // Buffers must cover the largest block the host will ever send us, not
    // just our internal analysis BLOCK_SIZE, or processBlock() will overrun
    // bandBuffers when the host uses a larger block (e.g. offline bounce).
    maxBlock = juce::jmax(BLOCK_SIZE, maxBlockSize);

    crossover.prepare(sr, maxBlockSize);
    maskDetector.prepare(sr, maxBlockSize);
    transDetector.prepare(sr, maxBlockSize);

    scratchInput.assign((size_t) maxBlock, 0.0f);
    scratchSidechain.assign((size_t) maxBlock, 0.0f);
    for (int i = 0; i < MAX_BANDS; ++i) {
        scScratch[i].assign((size_t) maxBlock, 0.0f);
        processedScratch[i].assign((size_t) maxBlock, 0.0f);
    }

    setNumBands(numBands);
    for (auto& b : bandStates) {
        b.smoothedGR = 0.0f;
        b.envelopeRms = 0.0f;
        b.notchActive = false;
    }
    publishSnapshot();
}

void KnockoutEngine::setNumBands(int n) {
    numBands = juce::jlimit(2, MAX_BANDS, n);
    crossover.setNumBands(numBands);
    // Allocate band buffers to the full prepared block size (message-thread only).
    for (int i = 0; i < MAX_BANDS; ++i)
        bandBuffers[i].assign((size_t) maxBlock, 0.0f);
    // Init band configs
    const auto& freqs = crossover.getCrossoverFreqs();
    for (int i = 0; i < numBands; ++i) {
        auto& cfg = bandConfigs[i];
        cfg.frequency = std::sqrt(freqs[i] * freqs[i+1]);
        cfg.enabled = true;
        cfg.depth = -12.0f - (float)i / numBands * 6.0f;
        cfg.q = 8.0f - (float)i / numBands * 4.0f;
        cfg.priority = 50.0f + (float)i / numBands * 30.0f;
        cfg.autoDepth = true;
        cfg.autoQ = true;
        rebuildNotchFilter(i);
        rebuildHarmonicFilters(i);
    }
}

void KnockoutEngine::setBandConfig(int band, BandConfig cfg) {
    if (band < numBands) {
        bandConfigs[band] = cfg;
        rebuildNotchFilter(band);
        rebuildHarmonicFilters(band);
    }
}

BandConfig KnockoutEngine::getBandConfig(int band) const {
    return bandConfigs[band];
}

void KnockoutEngine::rebuildNotchFilter(int band) {
    auto& cfg = bandConfigs[band];
    float q = cfg.autoQ ? cfg.q * (1.0f + std::abs(cfg.depth)/20.0f) : cfg.q;
    q = juce::jlimit(0.5f, 30.0f, q);
    designNotch(cfg.frequency, q, sampleRate,
                bandStates[band].notch_b0,
                bandStates[band].notch_b1,
                bandStates[band].notch_b2,
                bandStates[band].notch_a1,
                bandStates[band].notch_a2);
    bandStates[band].notchActive = (cfg.depth < -0.5f);
}

void KnockoutEngine::rebuildHarmonicFilters(int band) {
    auto& cfg = bandConfigs[band];
    for (int hIdx = 0, harm = 3; harm <= 7 && hIdx < 3; harm += 2, ++hIdx) {
        float fc = cfg.frequency * harm;
        if (fc > sampleRate / 3.0f) {
            bandStates[band].harm_b0[hIdx] = 1.0f;
            bandStates[band].harm_b1[hIdx] = 0.0f;
            bandStates[band].harm_b2[hIdx] = 0.0f;
            bandStates[band].harm_a1[hIdx] = 0.0f;
            bandStates[band].harm_a2[hIdx] = 0.0f;
            continue;
        }
        designPeak(fc, 6.0f, sampleRate,
                   bandStates[band].harm_b0[hIdx],
                   bandStates[band].harm_b1[hIdx],
                   bandStates[band].harm_b2[hIdx],
                   bandStates[band].harm_a1[hIdx],
                   bandStates[band].harm_a2[hIdx]);
    }
}

void KnockoutEngine::designNotch(float fc, float Q, double sr,
                                 float& b0, float& b1, float& b2,
                                 float& a1, float& a2) {
    const double w0 = 2.0 * M_PI * fc / sr;
    const double alpha = std::sin(w0) / (2.0 * Q);
    const double a0 = 1.0 + alpha;
    b0 = float(1.0 / a0);
    b1 = float(-2.0 * std::cos(w0) / a0);
    b2 = float(1.0 / a0);
    a1 = float(-2.0 * std::cos(w0) / a0);
    a2 = float((1.0 - alpha) / a0);
}

void KnockoutEngine::designPeak(float fc, float Q, double sr,
                                float& b0, float& b1, float& b2,
                                float& a1, float& a2) {
    const double w0 = 2.0 * M_PI * fc / sr;
    const double alpha = std::sin(w0) / (2.0 * Q);
    const double a0 = 1.0 + alpha;
    b0 = float(alpha / a0);
    b1 = 0.0f;
    b2 = float(-alpha / a0);
    a1 = float(-2.0 * std::cos(w0) / a0);
    a2 = float((1.0 - alpha) / a0);
}

float KnockoutEngine::computeGainReduction(int band) {
    auto& cfg = bandConfigs[band];
    auto& st = bandStates[band];
    float priority = cfg.priority / 100.0f;
    float transient = st.transientScore;
    float masking = st.maskingScore;
    float effective = priority * (0.5f + 0.5f * transient) * (0.6f + 0.4f * masking);
    float depth = cfg.autoDepth ? cfg.depth * (0.5f + 0.5f * masking) : cfg.depth;
    float gr = depth * effective;
    return juce::jlimit(-36.0f, 0.0f, gr);
}

void KnockoutEngine::updateEnvelope(int band, float sample) {
    auto& st = bandStates[band];
    float absVal = std::abs(sample);
    float attack = 1.0f - std::exp(-1.0f / (attackMs.load() * sampleRate / 1000.0f));
    float release = 1.0f - std::exp(-1.0f / (releaseMs.load() * sampleRate / 1000.0f));
    if (absVal > st.envelopeRms)
        st.envelopeRms += attack * (absVal - st.envelopeRms);
    else
        st.envelopeRms += release * (absVal - st.envelopeRms);
}

void KnockoutEngine::applyNotch(int band, const float* input, float* output, int numSamples) {
    auto& st = bandStates[band];
    if (!st.notchActive) {
        std::copy(input, input + numSamples, output);
        return;
    }
    float b0 = st.notch_b0, b1 = st.notch_b1, b2 = st.notch_b2;
    float a1 = st.notch_a1, a2 = st.notch_a2;
    float s1 = st.notch_s1, s2 = st.notch_s2;
    for (int i = 0; i < numSamples; ++i) {
        float x = input[i];
        float y = b0 * x + s1;
        s1 = b1 * x - a1 * y + s2;
        s2 = b2 * x - a2 * y;
        output[i] = y;
    }
    st.notch_s1 = s1; st.notch_s2 = s2;
}

void KnockoutEngine::addHarmonics(int band, float* signal, int numSamples) {
    auto& st = bandStates[band];
    float gr = st.gainReduction;
    float blend = juce::jlimit(0.0f, 0.3f, std::abs(gr) / 36.0f * 0.4f);
    if (blend < 0.001f) return;

    std::array<float, 3> harmBuffer; // accumulate
    harmBuffer.fill(0.0f);

    for (int hIdx = 0; hIdx < 3; ++hIdx) {
        float b0 = st.harm_b0[hIdx], b1 = st.harm_b1[hIdx], b2 = st.harm_b2[hIdx];
        float a1 = st.harm_a1[hIdx], a2 = st.harm_a2[hIdx];
        float s1 = st.harm_s1[hIdx], s2 = st.harm_s2[hIdx];
        float gain = 0.08f / std::pow(3.0f + 2.0f * hIdx, 0.5f); // 3,5,7

        for (int i = 0; i < numSamples; ++i) {
            float x = signal[i];
            float y = b0 * x + s1;
            s1 = b1 * x - a1 * y + s2;
            s2 = b2 * x - a2 * y;
            harmBuffer[hIdx] += y * gain;
        }
        st.harm_s1[hIdx] = s1; st.harm_s2[hIdx] = s2;
    }

    for (int i = 0; i < numSamples; ++i) {
        signal[i] += (harmBuffer[0] + harmBuffer[1] + harmBuffer[2]) * blend / numSamples;
    }
}

void KnockoutEngine::updateConditionFlags(const float* input, int numSamples) {
    int flags = 0;

    // Per-band RMS, computed once and reused below (sub/mud thresholds keep
    // their original absolute-level heuristic; presence/air use a
    // relative-to-average comparison instead, since "dull" or "excessive"
    // is inherently about a band's balance against the rest of the mix, not
    // a fixed loudness).
    float bandRMS[MAX_BANDS] = {0};
    float sumRMS = 0.0f;
    for (int b = 0; b < numBands; ++b) {
        float e = 0.0f;
        const float* bb = bandBuffers[b].data();
        for (int i = 0; i < numSamples; ++i) e += bb[i] * bb[i];
        bandRMS[b] = std::sqrt(e / (float) numSamples);
        sumRMS += bandRMS[b];
    }
    const float avgRMS = numBands > 0 ? sumRMS / (float) numBands : 0.0f;

    // Sub energy = lowest processed band.
    if (numBands > 0) {
        if (bandRMS[0] < 0.001f) flags |= kSubTooQuiet;
        else if (bandRMS[0] > 0.5f) flags |= kSubTooLoud;
    }

    // Mud = bands 1..2 (approx 100-400 Hz for a 6-band default split).
    if (numBands > 2) {
        float mud = bandRMS[1] + bandRMS[2];
        if (mud > 0.3f) flags |= kMudBuildUp;
    }

    // Presence = second-highest band (approx 2-6 kHz on a 6-band split);
    // Air = top band (approx 6-20 kHz). Only meaningful once there's some
    // signal at all (avgRMS above a noise floor) — otherwise silence would
    // trivially read as "dull" in every band.
    if (numBands >= 2 && avgRMS > 0.005f) {
        const float presence = bandRMS[numBands - 2];
        const float air = bandRMS[numBands - 1];
        if (presence < 0.3f * avgRMS) flags |= kPresenceDull;
        if (air > 1.8f * avgRMS) flags |= kAirExcessive;
    }

    // Clipping on the pre-processing input.
    for (int i = 0; i < numSamples; ++i) {
        if (std::abs(input[i]) > 0.99f) { flags |= kClipping; break; }
    }

    // Over-compression = average |gain reduction| across bands.
    if (numBands > 0) {
        float avgGR = 0.0f;
        for (int b = 0; b < numBands; ++b) avgGR += std::abs(bandStates[b].smoothedGR);
        avgGR /= (float) numBands;
        if (avgGR > 12.0f) flags |= kOverCompressed;
    }

    conditionFlags.store(flags, std::memory_order_relaxed);
}

void KnockoutEngine::publishSnapshot() {
    KnockoutVisualSnapshot s;
    s.numBands = numBands;
    for (int b = 0; b < numBands; ++b) {
        s.gainReductionDB[b] = bandStates[b].smoothedGR;
        s.maskingScore[b]    = bandStates[b].maskingScore;
        s.transientScore[b]  = bandStates[b].transientScore;
    }
    const juce::SpinLock::ScopedLockType sl(snapshotLock);
    snapshot = s;
}

void KnockoutEngine::processBlock(const float* input, float* output, int numSamples,
                                  const float* sidechain) {
    if (numSamples == 0) return;
    jassert(numSamples <= maxBlock); // caller must respect the size given to prepare()
    numSamples = juce::jmin(numSamples, maxBlock);

    // Copy input into pre-allocated scratch (no heap allocation here).
    std::copy(input, input + numSamples, scratchInput.begin());

    // Split into bands via crossover (writes into pre-sized bandBuffers).
    float* bandPtrs[MAX_BANDS];
    for (int b = 0; b < numBands; ++b)
        bandPtrs[b] = bandBuffers[b].data();
    crossover.process(scratchInput.data(), bandPtrs, numBands, numSamples);

    // Split sidechain if present (reuses pre-allocated scScratch).
    const bool hasSidechain = (sidechain != nullptr);
    if (hasSidechain) {
        std::copy(sidechain, sidechain + numSamples, scratchSidechain.begin());
        float* scPtrs[MAX_BANDS];
        for (int b = 0; b < numBands; ++b)
            scPtrs[b] = scScratch[b].data();
        crossover.process(scratchSidechain.data(), scPtrs, numBands, numSamples);
    }

    for (int b = 0; b < numBands; ++b) {
        auto& cfg = bandConfigs[b];
        float* processed = processedScratch[b].data();

        if (!cfg.enabled) {
            std::copy(bandBuffers[b].data(), bandBuffers[b].data() + numSamples, processed);
            continue;
        }

        // Update envelope from input band (or sidechain if present)
        const float* source = hasSidechain ? scScratch[b].data() : bandBuffers[b].data();
        for (int i = 0; i < numSamples; ++i)
            updateEnvelope(b, source[i]);

        // Update transient and masking scores (every 4th block, decimated for CPU)
        if (++analysisCounter % 4 == 0) {
            float trans = transDetector.detect(source, numSamples);
            bandStates[b].transientScore = trans;
            if (hasSidechain)
                maskDetector.analyse(source, scScratch[b].data(), numSamples);
            else
                maskDetector.analyse(source, source, numSamples); // self-masking fallback
            bandStates[b].maskingScore = maskDetector.getMaskingScore(0);
            // NOTE: masking score is currently global-simplified (band 0 only).
            // Per-band Bark masking mapping is tracked as a follow-up (see
            // MaskingDetector); flagged, not part of Priority 1 scope.
        }

        // Compute gain reduction
        float targetGR = computeGainReduction(b);
        float& gr = bandStates[b].gainReduction;
        gr = gr * 0.92f + targetGR * 0.08f;
        bandStates[b].smoothedGR = gr;

        // Apply notch filter if reduction > -0.5 dB
        if (gr < -0.5f)
            applyNotch(b, bandBuffers[b].data(), processed, numSamples);
        else
            std::copy(bandBuffers[b].data(), bandBuffers[b].data() + numSamples, processed);

        // Add harmonics
        addHarmonics(b, processed, numSamples);
    }

    // Sum bands into output
    std::fill(output, output + numSamples, 0.0f);
    for (int b = 0; b < numBands; ++b) {
        const float* processed = processedScratch[b].data();
        for (int i = 0; i < numSamples; ++i)
            output[i] += processed[i];
    }

    // Soft clip
    for (int i = 0; i < numSamples; ++i)
        output[i] = std::tanh(output[i] * 0.8f) * 0.99f;

    if (++conditionCounter % 8 == 0)
        updateConditionFlags(scratchInput.data(), numSamples);

    publishSnapshot();
}

// VERIFY: Output RMS within 3 dB of input for 440 Hz sine.
// VERIFY: No heap allocation occurs inside processBlock() — confirmed via
//         scoped allocation-trapping in a debug build (see Priority 1 build-test notes).
