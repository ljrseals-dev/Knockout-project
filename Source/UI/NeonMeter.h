#pragma once
#include <JuceHeader.h>

class NeonMeter : public juce::Component {
public:
    void paint(juce::Graphics& g) override;
    void setValue(float dB);
    void update();

private:
    float smoothedDB = 0.0f;
    float targetDB = 0.0f;
    juce::Colour arcColour { 0xFFC0FF00 };
    juce::Colour bgColour { 0xFF1A1A2E };
    juce::Colour textColour { 0xFFE0E0E0 };
};
