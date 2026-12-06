#pragma once
#include <JuceHeader.h>
#include <cmath>

/**
 * Character / harmonic restoration stage — a whole-buffer "coloration" pass,
 * distinct from KnockoutEngine's own per-band harmonic fill (addHarmonics()),
 * which only ever adds subtle fill in bands that got gain-reduced. This
 * stage is a broader, user-selectable tone-shaping layer (Tube/Tape/
 * Transformer/Exciter), applied post-mix on the final stereo output.
 *
 * Ported from a separate session's design (VibeCore/Laila handoff), with one
 * correctness fix: the original Transformer mode's cubic shaper
 * (x + 0.35*x^3) had no ceiling — for hot input it grows without bound
 * rather than saturating (e.g. x=2 -> 4.8). Added a tanh-based soft clamp so
 * every mode actually saturates instead of just one of the four.
 */
class HarmonicStage {
public:
    enum class Mode { Tube = 0, Tape, Transformer, Exciter };

    void prepare(double sampleRate) {
        sr = sampleRate > 0.0 ? sampleRate : 48000.0;
        const float hpHz = 3000.0f;
        hpCoeff = std::exp(-2.0f * juce::MathConstants<float>::pi * hpHz / (float) sr);
        reset();
    }

    void reset() { hpStateL = hpStateR = 0.0f; }

    void setBlend(float b) { blend = juce::jlimit(0.0f, 1.0f, b); }
    void setMode(Mode m) { mode = m; }
    void setModeIndex(int idx) { mode = static_cast<Mode>(juce::jlimit(0, 3, idx)); }

    /** In-place on the buffer (processes up to the first two channels). */
    void process(juce::AudioBuffer<float>& buffer) {
        if (blend <= 1.0e-6f) return;
        const int n = buffer.getNumSamples();
        const int chs = buffer.getNumChannels();
        if (n <= 0 || chs <= 0) return;

        for (int ch = 0; ch < juce::jmin(chs, 2); ++ch) {
            float* data = buffer.getWritePointer(ch);
            float& hpState = (ch == 0 ? hpStateL : hpStateR);
            for (int i = 0; i < n; ++i) {
                const float x = data[i];
                const float y = processSample(x, hpState);
                data[i] = x + blend * (y - x);
            }
        }
    }

private:
    float processSample(float x, float& hpState) noexcept {
        switch (mode) {
            case Mode::Tube: {
                const float drive = 1.4f;
                const float biased = x + 0.02f;
                return std::tanh(biased * drive) - std::tanh(0.02f * drive);
            }
            case Mode::Tape: {
                const float drive = 1.6f;
                float s = x * drive;
                s = (s >= 0.0f) ? s / (1.0f + s) : s / (1.0f - 0.7f * s);
                return s / drive;
            }
            case Mode::Transformer: {
                // Cubic odd-harmonic push, soft-clamped — see class docstring
                // for why the clamp was added.
                const float a = 0.35f;
                const float raw = x + a * x * x * x;
                return std::tanh(raw * 0.8f) / 0.8f;
            }
            case Mode::Exciter:
            default: {
                const float hp = x - hpState;
                hpState = x * (1.0f - hpCoeff) + hpState * hpCoeff;
                const float sat = std::tanh(hp * 2.5f);
                return x + 0.45f * sat;
            }
        }
    }

    double sr = 48000.0;
    float blend = 0.0f;
    Mode mode = Mode::Tube;
    float hpCoeff = 0.9f;
    float hpStateL = 0.0f;
    float hpStateR = 0.0f;
};
