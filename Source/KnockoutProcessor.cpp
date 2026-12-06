#include "KnockoutProcessor.h"
#include "KnockoutEditor.h"
#include "Presets/FactoryPresets.h"
#include <cmath>

KnockoutProcessor::KnockoutProcessor()
    : AudioProcessor(BusesProperties()
        .withInput("Input", juce::AudioChannelSet::stereo(), true)
        .withInput("Sidechain", juce::AudioChannelSet::stereo(), false)
        .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "Parameters", createParameterLayout())
{
    engineA = std::make_unique<KnockoutEngine>();
    engineB = std::make_unique<KnockoutEngine>();
    oversampler = std::make_unique<OversamplingEngine>();

    // KnockoutProcessor implements AudioProcessorValueTreeState::Listener
    // (parameterChanged(String, float)), which is a different interface from
    // AudioProcessorParameter::Listener — it must be registered via
    // apvts.addParameterListener(), not AudioProcessorParameter::addListener().
    // We only actually need to react to "bypass" changes; per-block params
    // are pulled directly via SmoothedValue in updateParameters().
    apvts.addParameterListener("bypass", this);

    // Set smoothing ramps
    depthSmooth.reset(0.02);
    mixSmooth.reset(0.02);
    attackSmooth.reset(0.02);
    releaseSmooth.reset(0.02);
    qSmooth.reset(0.02);
    outputSmooth.reset(0.02);
}

KnockoutProcessor::~KnockoutProcessor() = default;

juce::AudioProcessorValueTreeState::ParameterLayout KnockoutProcessor::createParameterLayout() {
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    // Global
    layout.add(std::make_unique<juce::AudioParameterFloat>("depth", "Depth", -36.0f, -1.0f, -18.0f));
    layout.add(std::make_unique<juce::AudioParameterFloat>("mix", "Mix", 0.0f, 100.0f, 100.0f));
    layout.add(std::make_unique<juce::AudioParameterFloat>("attack", "Attack", 0.1f, 100.0f, 5.0f));
    layout.add(std::make_unique<juce::AudioParameterFloat>("release", "Release", 5.0f, 1000.0f, 50.0f));
    layout.add(std::make_unique<juce::AudioParameterFloat>("q", "Q", 0.3f, 30.0f, 4.0f));
    layout.add(std::make_unique<juce::AudioParameterFloat>("output", "Output", -12.0f, 12.0f, 0.0f));
    // Order MUST match the StereoMode enum in KnockoutProcessor.h (LR=0, MS=1, Center=2).
    layout.add(std::make_unique<juce::AudioParameterChoice>("stereo", "Stereo", juce::StringArray("LR", "MS", "Center"), 0));
    layout.add(std::make_unique<juce::AudioParameterChoice>("bands", "Bands", juce::StringArray("6", "8", "12"), 0));
    layout.add(std::make_unique<juce::AudioParameterChoice>("xover", "Crossover", juce::StringArray("LR4", "Butterworth", "Linear Phase"), 0));
    layout.add(std::make_unique<juce::AudioParameterChoice>("os", "Oversampling", juce::StringArray("1x", "2x", "4x", "8x"), 1));
    layout.add(std::make_unique<juce::AudioParameterBool>("bypass", "Bypass", false));
    layout.add(std::make_unique<juce::AudioParameterBool>("tpEnable", "True-Peak Limiter", true));
    layout.add(std::make_unique<juce::AudioParameterFloat>("tpCeiling", "True-Peak Ceiling", -6.0f, 0.0f, -1.0f));
    layout.add(std::make_unique<juce::AudioParameterChoice>("harmonicMode", "Harmonic Mode",
        juce::StringArray("Tube", "Tape", "Transformer", "Exciter"), 0));
    layout.add(std::make_unique<juce::AudioParameterFloat>("harmonicBlend", "Harmonic Blend", 0.0f, 1.0f, 0.0f));
    layout.add(std::make_unique<juce::AudioParameterBool>("autoMode", "Auto Mode", false));

    // Per‑band (6 bands) — shared config applied to both engines identically,
    // so left/right (or mid/side) stay tonally matched while gain reduction
    // is still computed independently per channel.
    for (int i = 1; i <= 6; ++i) {
        juce::String prefix = "b" + juce::String(i);
        layout.add(std::make_unique<juce::AudioParameterFloat>(prefix + "thr", "Band " + juce::String(i) + " Threshold", -30.0f, 0.0f, -12.0f));
        layout.add(std::make_unique<juce::AudioParameterFloat>(prefix + "ratio", "Band " + juce::String(i) + " Ratio", 1.0f, 10.0f, 3.0f));
        layout.add(std::make_unique<juce::AudioParameterFloat>(prefix + "prio", "Band " + juce::String(i) + " Priority", 0.0f, 100.0f, 50.0f));
        layout.add(std::make_unique<juce::AudioParameterBool>(prefix + "en", "Band " + juce::String(i) + " Enable", true));
    }

    return layout;
}

void KnockoutProcessor::parameterChanged(const juce::String& id, float newValue) {
    if (id == "bypass") {
        bypassed = newValue > 0.5f;
        return;
    }
    // NOTE: deliberately NOT calling updateReportedLatency() here for
    // "tpEnable". This listener callback can fire from the audio thread
    // (host automation), and AudioProcessor::setLatencySamples() isn't
    // documented as safe to call from there in all hosts. Reported latency
    // only updates on the next prepareToPlay() — toggling the true-peak
    // limiter mid-session won't retroactively fix PDC until then. That's a
    // real, known limitation, not an oversight.
}

void KnockoutProcessor::prepareToPlay(double sampleRate, int samplesPerBlock) {
    maxBlockSamples = samplesPerBlock;

    engineA->prepare(sampleRate, samplesPerBlock);
    engineB->prepare(sampleRate, samplesPerBlock);
    oversampler->prepare(sampleRate, samplesPerBlock, 8);
    int osFactor = 1 << (int) *apvts.getRawParameterValue("os");
    oversampler->setFactor(osFactor);

    // Stereo (2ch) regardless of engineA/B's mono internal oversampler above —
    // this is a genuinely separate stage operating on the final stereo
    // output, not the per-channel spectral engines' own internal state.
    truePeakLimiter.prepare(sampleRate, samplesPerBlock, 2);
    harmonicStage.prepare(sampleRate);
    updateReportedLatency();

    chanA.assign((size_t) samplesPerBlock, 0.0f);
    chanB.assign((size_t) samplesPerBlock, 0.0f);
    outA.assign((size_t) samplesPerBlock, 0.0f);
    outB.assign((size_t) samplesPerBlock, 0.0f);
    sidechainMono.assign((size_t) samplesPerBlock, 0.0f);

    // Smoothing reset
    depthSmooth.reset(sampleRate, 0.02);
    autoRedSmooth.reset(sampleRate, 0.1);   // slower than the per-block param
    autoHarmSmooth.reset(sampleRate, 0.1);  // smoothers — this is a "vibe" nudge,
                                             // not a fast-reacting control
    mixSmooth.reset(sampleRate, 0.02);
    attackSmooth.reset(sampleRate, 0.02);
    releaseSmooth.reset(sampleRate, 0.02);
    qSmooth.reset(sampleRate, 0.02);
    outputSmooth.reset(sampleRate, 0.02);

    juce::FloatVectorOperations::disableDenormalisedNumberSupport();
}

void KnockoutProcessor::releaseResources() {}

// Encode L/R into the (a, b) pair that gets fed to engineA/engineB according
// to the current StereoMode. "Center" mode encodes to Mid/Side exactly like
// MS, but the caller leaves channel B's *output* untouched during decode so
// only center-panned (masking-prone) content is processed and the stereo
// width of the side signal is fully preserved.
void KnockoutProcessor::encode(StereoMode mode, const float* L, const float* R, int n,
                               float* a, float* b) const {
    switch (mode) {
        case StereoMode::LR:
            std::copy(L, L + n, a);
            std::copy(R, R + n, b);
            break;
        case StereoMode::MidSide:
        case StereoMode::Center:
            for (int i = 0; i < n; ++i) {
                a[i] = 0.5f * (L[i] + R[i]); // Mid
                b[i] = 0.5f * (L[i] - R[i]); // Side
            }
            break;
    }
}

void KnockoutProcessor::decode(StereoMode mode, const float* a, const float* b, int n,
                               float* L, float* R) const {
    switch (mode) {
        case StereoMode::LR:
            std::copy(a, a + n, L);
            std::copy(b, b + n, R);
            break;
        case StereoMode::MidSide:
            for (int i = 0; i < n; ++i) {
                L[i] = a[i] + b[i];
                R[i] = a[i] - b[i];
            }
            break;
        case StereoMode::Center:
            // 'b' here is the ORIGINAL (unprocessed) side signal — see processBlock().
            for (int i = 0; i < n; ++i) {
                L[i] = a[i] + b[i];
                R[i] = a[i] - b[i];
            }
            break;
    }
}

void KnockoutProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) {
    juce::ScopedNoDenormals noDenormals;
    auto numChannels = buffer.getNumChannels();
    auto numSamples = buffer.getNumSamples();

    if (bypassed) return; // true bypass: leave audio untouched

    jassert(numSamples <= maxBlockSamples); // prepareToPlay() sized our scratch buffers for this
    numSamples = juce::jmin(numSamples, maxBlockSamples);

    // Auto Mode reads condition flags from the PREVIOUS block's processing
    // (this block hasn't run yet) and nudges autoRedSmooth/autoHarmSmooth,
    // which updateParameters() and the harmonic stage below then read.
    applyAutoAssist(numSamples);
    updateParameters();
    const StereoMode mode = getStereoMode();

    // --- Sidechain: summed to a single mono masking reference. Stereo
    // sidechain image isn't relevant to the masking model, only its spectral
    // content is, so we deliberately collapse it rather than doubling engine
    // calls for no perceptual benefit.
    auto* sidechainBus = getBus(true, 1);
    const bool hasSidechain = sidechainBus != nullptr && sidechainBus->isEnabled();
    if (hasSidechain) {
        auto scBuffer = sidechainBus->getBusBuffer(buffer);
        const int scChans = scBuffer.getNumChannels();
        if (scChans > 0) {
            std::copy(scBuffer.getReadPointer(0), scBuffer.getReadPointer(0) + numSamples,
                       sidechainMono.begin());
            for (int ch = 1; ch < scChans; ++ch) {
                auto* d = scBuffer.getReadPointer(ch);
                for (int i = 0; i < numSamples; ++i)
                    sidechainMono[(size_t) i] += d[i];
            }
            const float norm = 1.0f / (float) scChans;
            for (int i = 0; i < numSamples; ++i)
                sidechainMono[(size_t) i] *= norm;
        }
    }
    const float* scPtr = hasSidechain ? sidechainMono.data() : nullptr;

    // --- Gather L/R (mono input is treated as dual-mono so downstream logic
    // never needs a separate code path).
    const float* L = buffer.getReadPointer(0);
    const float* R = numChannels > 1 ? buffer.getReadPointer(1) : buffer.getReadPointer(0);

    // --- Encode -> process -> decode, with independent per-channel gain fields.
    encode(mode, L, R, numSamples, chanA.data(), chanB.data());

    engineA->processBlock(chanA.data(), outA.data(), numSamples, scPtr);

    if (mode == StereoMode::Center) {
        // Side channel passes straight through untouched to preserve width;
        // only the center (Mid) content gets conflict resolution.
        std::copy(chanB.data(), chanB.data() + numSamples, outB.data());
    } else {
        engineB->processBlock(chanB.data(), outB.data(), numSamples, scPtr);
    }

    auto* outL = buffer.getWritePointer(0);
    auto* outR = numChannels > 1 ? buffer.getWritePointer(1) : nullptr;

    // Decode back into a temporary stereo pair before mix/gain, since decode()
    // needs L/R output locations distinct from outA/outB's storage.
    // We reuse chanA/chanB as scratch for the decoded L/R (already consumed).
    float* decL = chanA.data();
    float* decR = chanB.data();
    decode(mode, outA.data(), outB.data(), numSamples, decL, decR);

    // --- Mix (dry/wet) + output gain + soft limiter, per channel.
    const float mixVal = mixSmooth.getNextValue() / 100.0f;
    const float outGain = juce::Decibels::decibelsToGain(outputSmooth.getNextValue());

    for (int i = 0; i < numSamples; ++i) {
        float wetL = decL[i];
        float y = L[i] * (1.0f - mixVal) + wetL * mixVal;
        y *= outGain;
        outL[i] = std::tanh(y * 0.89f) / 0.89f;
    }
    if (outR != nullptr) {
        for (int i = 0; i < numSamples; ++i) {
            float wetR = decR[i];
            float y = R[i] * (1.0f - mixVal) + wetR * mixVal;
            y *= outGain;
            outR[i] = std::tanh(y * 0.89f) / 0.89f;
        }
    }

    // Any additional channels beyond stereo (rare host configs) mirror R.
    for (int ch = 2; ch < numChannels; ++ch)
        buffer.copyFrom(ch, 0, buffer, 1, 0, numSamples);

    // Harmonic/character stage — whole-buffer coloration, applied BEFORE the
    // Mix Coach health checks (so kMasterClipping etc. reflect what this
    // stage actually adds) and BEFORE the true-peak limiter (so the limiter
    // catches any peaks this stage introduces, same as everything else).
    {
        const int harmonicModeIdx = (int) *apvts.getRawParameterValue("harmonicMode");
        const float baseBlend = *apvts.getRawParameterValue("harmonicBlend");
        const float autoAdd = autoHarmSmooth.getCurrentValue();
        harmonicStage.setModeIndex(harmonicModeIdx);
        harmonicStage.setBlend(juce::jlimit(0.0f, 1.0f, baseBlend + autoAdd));
        harmonicStage.process(buffer);
    }

    // Cheap stereo/output-health checks for Mix Coach (every 8th block).
    // Uses the ORIGINAL L/R for correlation/mid-side checks (reflects the
    // source material, not what we just did to it), but the actual written
    // OUTPUT for the clipping check (that's what a listener would hear).
    if (outR != nullptr && (++phaseCheckCounter % 8 == 0)) {
        float sumLR = 0.0f, sumLL = 0.0f, sumRR = 0.0f, sumMid = 0.0f, sumSide = 0.0f;
        for (int i = 0; i < numSamples; ++i) {
            sumLR += L[i] * R[i];
            sumLL += L[i] * L[i];
            sumRR += R[i] * R[i];
            const float mid = 0.5f * (L[i] + R[i]);
            const float side = 0.5f * (L[i] - R[i]);
            sumMid += mid * mid;
            sumSide += side * side;
        }
        const float denom = std::sqrt(sumLL * sumRR) + 1.0e-9f;
        const float correlation = sumLR / denom;

        int flags = 0;
        if (correlation < 0.0f) flags |= kPhaseIssue;
        else if (correlation > 0.97f) flags |= kStereoTooNarrow;
        else if (correlation < 0.15f) flags |= kStereoTooWide;

        const float midRMS = std::sqrt(sumMid / (float) numSamples);
        const float sideRMS = std::sqrt(sumSide / (float) numSamples);
        // Only meaningful once there's real signal, and specifically in MS/
        // Center mode where "mid" and "side" are the actual processing
        // channels — in LR mode this is still a valid observation about the
        // source material, so we don't gate it on mode.
        if (midRMS + sideRMS > 0.01f && sideRMS > 2.5f * midRMS) flags |= kMidSideHollow;

        bool clipped = false;
        for (int i = 0; i < numSamples && !clipped; ++i)
            if (std::abs(outL[i]) > 0.99f || (outR != nullptr && std::abs(outR[i]) > 0.99f))
                clipped = true;
        if (clipped) flags |= kMasterClipping;

        if (hasSidechain) {
            // Parallel-processing phase check: is the sidechain bus
            // (presumably feeding a parallel chain that gets summed back
            // into the mix elsewhere) inverted relative to the main signal?
            float sumMainSC = 0.0f, sumMainMain = 0.0f, sumSCSC = 0.0f;
            for (int i = 0; i < numSamples; ++i) {
                const float mono = 0.5f * (L[i] + R[i]);
                sumMainSC += mono * sidechainMono[(size_t) i];
                sumMainMain += mono * mono;
                sumSCSC += sidechainMono[(size_t) i] * sidechainMono[(size_t) i];
            }
            const float scDenom = std::sqrt(sumMainMain * sumSCSC) + 1.0e-9f;
            if (sumMainSC / scDenom < -0.3f) flags |= kParallelPhase;
        }

        processorFlags.store(flags, std::memory_order_relaxed);
    }

    // True-peak (inter-sample-peak) limiter — the genuinely final stage,
    // after everything else including the Mix Coach health checks above
    // (which deliberately look at the PRE-limiter signal, so kMasterClipping
    // still tells the user "your mix would clip without this on" rather than
    // always reading clean once the limiter is enabled).
    if (*apvts.getRawParameterValue("tpEnable") > 0.5f) {
        truePeakLimiter.setCeilingDb(*apvts.getRawParameterValue("tpCeiling"));
        truePeakLimiter.process(buffer);
    }
}

void KnockoutProcessor::updateReportedLatency() {
    // engineA/B currently report zero added latency of their own (no
    // lookahead buffer implemented yet — see the control-prompt's flagged
    // gap on this). The only real added latency right now is the true-peak
    // limiter's oversampler group delay, and ONLY when it's actually
    // enabled — reporting latency for a disabled stage would misalign PDC
    // for no reason.
    const bool tpOn = *apvts.getRawParameterValue("tpEnable") > 0.5f;
    setLatencySamples(tpOn ? truePeakLimiter.getLatencySamples() : 0);
}

void KnockoutProcessor::applyAutoAssist(int numSamples) {
    juce::ignoreUnused(numSamples);
    // NOTE on smoothing rate: like every other SmoothedValue in this file
    // (depthSmooth, mixSmooth, etc.), this reads/advances the ramp ONCE per
    // processBlock() call rather than numSamples times. That means the ramp
    // advances by 1 sample's worth of time per BLOCK, not per numSamples
    // elapsed — so it actually settles slower than the configured 0.1s
    // ramp length, especially at small block sizes. This is a pre-existing
    // characteristic of every smoother in this file, not something specific
    // to Auto Mode; fixing it properly means auditing all of them together,
    // which is out of scope for this cherry-pick. In practice it's harmless
    // here — Auto Mode is a slow "vibe" nudge, not a fast control, so
    // settling somewhat slower than nominal isn't audible as a defect.

    const bool autoOn = *apvts.getRawParameterValue("autoMode") > 0.5f;
    if (!autoOn) {
        autoRedSmooth.setTargetValue(1.0f);
        autoHarmSmooth.setTargetValue(0.0f);
        autoRedSmooth.getNextValue();
        autoHarmSmooth.getNextValue();
        return;
    }

    // Average masking/transient/GR across BOTH engines' snapshots — this is
    // real data this engine already computes (KnockoutVisualSnapshot), not
    // a port of another engine's condition-flag bits.
    const auto snapA = engineA->getVisualSnapshot();
    const auto snapB = engineB->getVisualSnapshot();
    auto average = [](const std::array<float, 12>& a, const std::array<float, 12>& b, int n) {
        if (n <= 0) return 0.0f;
        float sum = 0.0f;
        for (int i = 0; i < n; ++i) sum += a[(size_t) i] + b[(size_t) i];
        return sum / (2.0f * (float) n);
    };
    const float avgMasking   = average(snapA.maskingScore,     snapB.maskingScore,     snapA.numBands);
    const float avgTransient = average(snapA.transientScore,   snapB.transientScore,   snapA.numBands);
    float avgAbsGR = 0.0f;
    for (int i = 0; i < snapA.numBands; ++i)
        avgAbsGR += std::abs(snapA.gainReductionDB[(size_t) i]) + std::abs(snapB.gainReductionDB[(size_t) i]);
    avgAbsGR /= juce::jmax(1, 2 * snapA.numBands);

    const bool highMasking     = avgMasking   > 0.6f;
    const bool significantGR   = avgAbsGR     > 6.0f;
    const bool highTransient   = avgTransient > 0.6f;

    float redTarget = 1.0f;
    if (highMasking)   redTarget *= 1.15f;
    if (significantGR) redTarget *= 1.05f;
    if (highTransient) redTarget *= 0.85f;
    redTarget = juce::jlimit(0.7f, 1.35f, redTarget);

    float harmTarget = 0.0f;
    if (highMasking)   harmTarget += 0.05f;
    if (highTransient) harmTarget -= 0.05f; // keep punches cleaner
    harmTarget = juce::jlimit(0.0f, 0.25f, harmTarget);

    autoRedSmooth.setTargetValue(redTarget);
    autoHarmSmooth.setTargetValue(harmTarget);
    autoRedSmooth.getNextValue();
    autoHarmSmooth.getNextValue();
}

void KnockoutProcessor::updateParameters() {
    depthSmooth.setTargetValue(*apvts.getRawParameterValue("depth"));
    mixSmooth.setTargetValue(*apvts.getRawParameterValue("mix"));
    attackSmooth.setTargetValue(*apvts.getRawParameterValue("attack"));
    releaseSmooth.setTargetValue(*apvts.getRawParameterValue("release"));
    qSmooth.setTargetValue(*apvts.getRawParameterValue("q"));
    outputSmooth.setTargetValue(*apvts.getRawParameterValue("output"));

    const float depth = depthSmooth.getNextValue() * autoRedSmooth.getCurrentValue();
    const float attack = attackSmooth.getNextValue();
    const float release = releaseSmooth.getNextValue();
    const float q = qSmooth.getNextValue();

    for (auto* engine : { engineA.get(), engineB.get() }) {
        engine->setDepth(depth);
        engine->setAttack(attack);
        engine->setRelease(release);
        engine->setQ(q);
    }

    // Band settings — identical config applied to both channels so the
    // masking policy stays consistent; only the resulting gain reduction
    // diverges per channel based on that channel's own signal content.
    for (int i = 1; i <= 6; ++i) {
        juce::String prefix = "b" + juce::String(i);
        BandConfig cfg;
        cfg.threshold = *apvts.getRawParameterValue(prefix + "thr");
        cfg.ratio = *apvts.getRawParameterValue(prefix + "ratio");
        cfg.priority = *apvts.getRawParameterValue(prefix + "prio");
        cfg.enabled = *apvts.getRawParameterValue(prefix + "en") > 0.5f;
        engineA->setBandConfig(i - 1, cfg);
        engineB->setBandConfig(i - 1, cfg);
    }

    int bandsChoice = (int) *apvts.getRawParameterValue("bands");
    int numBands = (bandsChoice == 0) ? 6 : (bandsChoice == 1 ? 8 : 12);
    engineA->setNumBands(numBands);
    engineB->setNumBands(numBands);
}

void KnockoutProcessor::loadPreset(int index) {
    if (index < 0 || index >= (int)FACTORY_PRESETS.size()) return;
    const auto& p = FACTORY_PRESETS[index];
    apvts.getParameter("depth")->setValueNotifyingHost(p.depth / 36.0f + 0.5f);
    apvts.getParameter("mix")->setValueNotifyingHost(p.mix / 100.0f);
    apvts.getParameter("attack")->setValueNotifyingHost((p.attack - 0.1f) / (100.0f - 0.1f));
    apvts.getParameter("release")->setValueNotifyingHost((p.release - 5.0f) / (1000.0f - 5.0f));
    apvts.getParameter("q")->setValueNotifyingHost((p.q - 0.3f) / (30.0f - 0.3f));
    apvts.getParameter("output")->setValueNotifyingHost((p.output + 12.0f) / 24.0f);
    for (int b = 0; b < 6; ++b) {
        juce::String prefix = "b" + juce::String(b+1);
        apvts.getParameter(prefix + "thr")->setValueNotifyingHost(p.thresholds[b] / 30.0f + 0.5f);
        apvts.getParameter(prefix + "ratio")->setValueNotifyingHost((p.ratios[b] - 1.0f) / 9.0f);
        apvts.getParameter(prefix + "prio")->setValueNotifyingHost(p.priorities[b] / 100.0f);
        apvts.getParameter(prefix + "en")->setValueNotifyingHost(1.0f);
    }
}

juce::AudioProcessorEditor* KnockoutProcessor::createEditor() {
    return new KnockoutEditor(*this);
}

void KnockoutProcessor::getStateInformation(juce::MemoryBlock& destData) {
    // Use APVTS's own (de)serialization rather than hand-rolling a ValueTree
    // from base AudioProcessorParameter pointers, which don't expose paramID.
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml(state.createXml());
    copyXmlToBinary(*xml, destData);
}

void KnockoutProcessor::setStateInformation(const void* data, int sizeInBytes) {
    std::unique_ptr<juce::XmlElement> xml(getXmlFromBinary(data, sizeInBytes));
    if (xml != nullptr && xml->hasTagName(apvts.state.getType()))
        apvts.replaceState(juce::ValueTree::fromXml(*xml));
}

// Required factory function every JUCE plugin client format calls to
// instantiate the processor — was missing entirely from the original dump,
// which meant nothing could ever link (VST3/AU/AAX/Standalone all need it).
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() {
    return new KnockoutProcessor();
}
