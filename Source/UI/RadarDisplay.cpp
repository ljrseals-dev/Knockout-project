#include "RadarDisplay.h"
#include <cmath>

RadarDisplay::RadarDisplay(KnockoutEngine& e) : engine(e) {
    numBands = engine.getNumBands();
    // NOTE: RadarDisplay is a plain Component, not a juce::Timer — it does
    // not own its own refresh timer. KnockoutEditor drives update()/repaint()
    // at 30Hz. (Previous code called startTimerHz() here, which doesn't
    // compile: RadarDisplay never inherited juce::Timer.)
    update();
}

void RadarDisplay::resized() {
    // Precompute crossover angles (0..2π)
    for (int b = 0; b < numBands; ++b) {
        float angle = -M_PI + b * (2.0f * M_PI / numBands);
        crossoverAngles[b] = angle;
    }
}

void RadarDisplay::update() {
    // Thread-safe hand-off: read the engine's published snapshot rather than
    // its live bandStates, which the audio thread may be mutating right now.
    const auto snap = engine.getVisualSnapshot();
    numBands = snap.numBands;
    for (int b = 0; b < numBands; ++b) {
        float gr = -snap.gainReductionDB[b] / 36.0f; // 0..1
        float trans = snap.transientScore[b];
        float mask = snap.maskingScore[b];
        const float alpha = 0.15f;
        smoothedGR[b] += alpha * (gr - smoothedGR[b]);
        smoothedTransient[b] += alpha * (trans - smoothedTransient[b]);
        smoothedMasking[b] += alpha * (mask - smoothedMasking[b]);
    }
}

void RadarDisplay::paint(juce::Graphics& g) {
    auto bounds = getLocalBounds().toFloat();
    auto centre = bounds.getCentre();
    float radius = juce::jmin(bounds.getWidth(), bounds.getHeight()) * 0.45f;

    drawBackground(g, centre, radius);
    drawCrossoverLines(g, centre, radius);
    drawBandSegments(g, centre, radius);
    drawGainReductionRings(g, centre, radius);
    drawCentreLabel(g, centre);
}

void RadarDisplay::drawBackground(juce::Graphics& g, juce::Point<float> centre, float radius) {
    g.fillAll(bgColour);
    g.setColour(secondaryColour);
    for (int i = 1; i <= 4; ++i) {
        float r = radius * i / 4.0f;
        g.drawEllipse(centre.x - r, centre.y - r, 2.0f * r, 2.0f * r, 1.0f);
    }
}

void RadarDisplay::drawCrossoverLines(juce::Graphics& g, juce::Point<float> centre, float radius) {
    g.setColour(secondaryColour.brighter(0.3f));
    for (int b = 0; b < numBands; ++b) {
        float angle = -M_PI + b * (2.0f * M_PI / numBands);
        float endX = centre.x + radius * std::cos(angle);
        float endY = centre.y + radius * std::sin(angle);
        g.drawLine(centre.x, centre.y, endX, endY, 0.5f);
    }
}

void RadarDisplay::drawBandSegments(juce::Graphics& g, juce::Point<float> centre, float radius) {
    for (int b = 0; b < numBands; ++b) {
        float startAngle = -M_PI + b * (2.0f * M_PI / numBands);
        float endAngle = startAngle + 2.0f * M_PI / numBands;
        juce::Path pie;
        pie.addPieSegment(centre.x - radius, centre.y - radius,
                          2.0f * radius, 2.0f * radius,
                          startAngle, endAngle, 0.0f);
        float mask = smoothedMasking[b];
        juce::Colour fill = secondaryColour.interpolatedWith(accentColour, mask * 0.4f);
        g.setColour(fill);
        g.fillPath(pie);

        // Transient spike
        float trans = smoothedTransient[b];
        if (trans > 0.01f) {
            float midAngle = (startAngle + endAngle) * 0.5f;
            float spikeLen = radius * (0.3f + trans * 0.4f);
            float x1 = centre.x + radius * 0.3f * std::cos(midAngle);
            float y1 = centre.y + radius * 0.3f * std::sin(midAngle);
            float x2 = centre.x + (radius * 0.3f + spikeLen) * std::cos(midAngle);
            float y2 = centre.y + (radius * 0.3f + spikeLen) * std::sin(midAngle);
            g.setColour(accentColour);
            g.drawLine(x1, y1, x2, y2, 2.0f);
        }
    }
}

void RadarDisplay::drawGainReductionRings(juce::Graphics& g, juce::Point<float> centre, float radius) {
    for (int b = 0; b < numBands; ++b) {
        float gr = smoothedGR[b];
        if (gr < 0.01f) continue;
        float innerR = radius * (1.0f - gr * 0.7f);
        float startAngle = -M_PI + b * (2.0f * M_PI / numBands);
        float endAngle = startAngle + 2.0f * M_PI / numBands;
        juce::Path arc;
        arc.addCentredArc(centre.x, centre.y, innerR, innerR, 0.0f,
                          startAngle, endAngle, true);
        g.setColour(accentColour.withAlpha(0.8f));
        g.strokePath(arc, juce::PathStrokeType(3.0f));
    }
}

void RadarDisplay::drawCentreLabel(juce::Graphics& g, juce::Point<float> centre) {
    g.setColour(textColour);
    auto font = juce::Font(juce::Font::getDefaultMonospacedFontName(), 12.0f, 0);
    g.setFont(font);
    g.drawFittedText("KNOCKOUT", centre.x - 40, centre.y - 8, 80, 16,
                     juce::Justification::centred, 1);
}
