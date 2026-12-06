#include "NeonMeter.h"
#include <cmath>

void NeonMeter::setValue(float dB) {
    targetDB = juce::jlimit(-36.0f, 0.0f, dB);
}

void NeonMeter::update() {
    const float alpha = 0.15f;
    smoothedDB += alpha * (targetDB - smoothedDB);
}

void NeonMeter::paint(juce::Graphics& g) {
    auto bounds = getLocalBounds().toFloat();
    juce::Point<float> centre = bounds.getCentre();
    float radius = juce::jmin(bounds.getWidth(), bounds.getHeight()) * 0.4f;

    // Background
    g.setColour(bgColour);
    g.fillEllipse(centre.x - radius, centre.y - radius, 2.0f*radius, 2.0f*radius);

    // Arc: 225° (7 o'clock) to 495° (5 o'clock) = 270°
    float startAngle = juce::MathConstants<float>::pi * 1.25f;
    float endAngle = startAngle + juce::MathConstants<float>::pi * 1.5f;
    float frac = juce::jlimit(0.0f, 1.0f, std::abs(smoothedDB) / 36.0f);
    float activeAngle = startAngle + frac * (endAngle - startAngle);

    juce::Path arc;
    arc.addCentredArc(centre.x, centre.y, radius, radius,
                      0.0f, startAngle, activeAngle, true);
    g.setColour(arcColour);
    g.strokePath(arc, juce::PathStrokeType(5.0f));

    // Glow
    g.setColour(arcColour.withAlpha(0.2f));
    g.strokePath(arc, juce::PathStrokeType(12.0f));

    // Value text
    g.setColour(textColour);
    auto font = juce::Font(juce::Font::getDefaultMonospacedFontName(), 16.0f, 1);
    g.setFont(font);
    juce::String text = juce::String::formatted("%.1f", smoothedDB);
    g.drawFittedText(text, centre.x - 30, centre.y - 12, 60, 20,
                     juce::Justification::centred, 1);
    font = juce::Font(juce::Font::getDefaultMonospacedFontName(), 10.0f, 0);
    g.setFont(font);
    g.drawFittedText("dB GR", centre.x - 20, centre.y + 12, 40, 12,
                     juce::Justification::centred, 1);
}
