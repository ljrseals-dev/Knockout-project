#pragma once
#include <JuceHeader.h>
#include "../DSP/KnockoutEngine.h"
#include "../DSP/MultibandCrossover.h"

// Displays the combined spectral-conflict picture across BOTH processing
// channels (Left+Right in LR mode, Mid+Side in MS/Center mode). Per-band
// gain reduction is shown as the worse (more negative) of the two channels;
// masking score is averaged. This keeps the Arena meaningful regardless of
// which StereoMode is active without needing per-mode UI branches.
class FrequencyArena : public juce::Component {
public:
    FrequencyArena(KnockoutEngine& engineA, KnockoutEngine& engineB,
                    const MultibandCrossover& crossoverForLayout);
    void paint(juce::Graphics& g) override;
    void resized() override;
    void update();

private:
    KnockoutEngine& engineA;
    KnockoutEngine& engineB;
    const MultibandCrossover& crossover;

    std::array<float, 12> bandGR{}, bandMasking{};
    int numBands = 6;

    inline static const juce::Colour accentColour    { 0xFFC0FF00 };
    inline static const juce::Colour secondaryColour { 0xFF1A1A2E };

    float hzToX(float hz, float width) const;
    void drawFrequencyAxis(juce::Graphics& g);
    void drawConflictBands(juce::Graphics& g);
    void drawGainReductionBars(juce::Graphics& g);
};
