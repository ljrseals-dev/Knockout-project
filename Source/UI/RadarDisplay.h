#pragma once
#include <JuceHeader.h>
#include "../DSP/KnockoutEngine.h"

class RadarDisplay : public juce::Component {
public:
    explicit RadarDisplay(KnockoutEngine& e);
    void paint(juce::Graphics& g) override;
    void resized() override;
    void update();

private:
    KnockoutEngine& engine;
    int numBands = 6;
    std::array<float, 12> smoothedGR{}, smoothedTransient{}, smoothedMasking{};
    std::array<float, 12> crossoverAngles{};
    juce::Colour accentColour    { 0xFFC0FF00 };
    juce::Colour bgColour        { 0xFF0A0A0A };
    juce::Colour secondaryColour { 0xFF1A1A2E };
    juce::Colour textColour      { 0xFFE0E0E0 };

    void drawBackground(juce::Graphics& g, juce::Point<float> centre, float radius);
    void drawBandSegments(juce::Graphics& g, juce::Point<float> centre, float radius);
    void drawGainReductionRings(juce::Graphics& g, juce::Point<float> centre, float radius);
    void drawCrossoverLines(juce::Graphics& g, juce::Point<float> centre, float radius);
    void drawCentreLabel(juce::Graphics& g, juce::Point<float> centre);
};
