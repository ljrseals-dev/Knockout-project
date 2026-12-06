#include "FrequencyArena.h"
#include <cmath>

FrequencyArena::FrequencyArena(KnockoutEngine& a, KnockoutEngine& b,
                               const MultibandCrossover& crossoverForLayout)
    : engineA(a), engineB(b), crossover(crossoverForLayout) {
    update();
}

void FrequencyArena::update() {
    // Thread-safe hand-off from both engines — see KnockoutVisualSnapshot.
    const auto snapA = engineA.getVisualSnapshot();
    const auto snapB = engineB.getVisualSnapshot();
    numBands = snapA.numBands;
    for (int b = 0; b < numBands; ++b) {
        // Worse (more negative) gain reduction of the two channels — shows
        // whichever channel is fighting harder in that band.
        bandGR[b] = juce::jmin(snapA.gainReductionDB[b], snapB.gainReductionDB[b]);
        bandMasking[b] = 0.5f * (snapA.maskingScore[b] + snapB.maskingScore[b]);
    }
}

void FrequencyArena::resized() {
    // Pure log-frequency-axis layout is recomputed in paint() from the
    // component's current bounds; nothing needs to be cached on resize.
}

float FrequencyArena::hzToX(float hz, float width) const {
    const float fMin = 20.0f, fMax = 20000.0f;
    return width * std::log10(hz / fMin) / std::log10(fMax / fMin);
}

void FrequencyArena::paint(juce::Graphics& g) {
    auto bounds = getLocalBounds().toFloat();
    g.fillAll(juce::Colour(0xFF0A0A0A));

    drawFrequencyAxis(g);
    drawConflictBands(g);
    drawGainReductionBars(g);

    // Conflict threshold line
    g.setColour(accentColour.withAlpha(0.3f));
    float y = bounds.getHeight() * 0.3f;
    g.drawLine(0, y, bounds.getWidth(), y, 1.0f);
}

void FrequencyArena::drawFrequencyAxis(juce::Graphics& g) {
    auto bounds = getLocalBounds().toFloat();
    g.setColour(juce::Colours::grey);
    auto font = juce::Font(juce::Font::getDefaultMonospacedFontName(), 10.0f, 0);
    g.setFont(font);
    const float freqs[] = {20,50,100,200,500,1000,2000,5000,10000,20000};
    for (float f : freqs) {
        float x = hzToX(f, bounds.getWidth());
        g.drawLine(x, bounds.getHeight()-10, x, bounds.getHeight(), 1.0f);
        g.drawFittedText(juce::String(f), x-15, bounds.getHeight()-25, 30, 15,
                         juce::Justification::centred, 1);
    }
}

void FrequencyArena::drawConflictBands(juce::Graphics& g) {
    auto bounds = getLocalBounds().toFloat();
    const auto& freqs = crossover.getCrossoverFreqs();
    for (int b = 0; b < numBands; ++b) {
        float x1 = hzToX(freqs[b], bounds.getWidth());
        float x2 = hzToX(freqs[b+1], bounds.getWidth());
        float w = x2 - x1;
        float h = bounds.getHeight() * 0.8f * bandMasking[b];
        juce::Colour col = accentColour.withAlpha(0.4f * bandMasking[b]);
        g.setColour(col);
        g.fillRoundedRectangle(x1, bounds.getHeight() - h, w, h, 2.0f);
    }
}

void FrequencyArena::drawGainReductionBars(juce::Graphics& g) {
    auto bounds = getLocalBounds().toFloat();
    const auto& freqs = crossover.getCrossoverFreqs();
    for (int b = 0; b < numBands; ++b) {
        float gr = bandGR[b];
        if (gr > -0.5f) continue;
        float x1 = hzToX(freqs[b], bounds.getWidth());
        float x2 = hzToX(freqs[b+1], bounds.getWidth());
        float w = x2 - x1;
        float h = (std::abs(gr) / 36.0f) * bounds.getHeight() * 0.6f;
        g.setColour(juce::Colours::black.withAlpha(0.5f));
        g.fillRoundedRectangle(x1, bounds.getHeight() - h, w, h, 2.0f);
    }
}
