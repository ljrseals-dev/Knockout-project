#pragma once
#include <JuceHeader.h>
#include "../KnockoutLookAndFeel.h"

class BandMatrix : public juce::Component {
public:
    explicit BandMatrix(juce::AudioProcessorValueTreeState& apvts);
    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    static constexpr int NUM_BANDS = 6;
    struct BandRow {
        juce::Slider threshold, ratio, priority;
        juce::ToggleButton enable;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> thrAtt, ratioAtt, prioAtt;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> enAtt;
        juce::Label thrLabel, ratioLabel, prioLabel, bandLabel;
    };
    std::array<BandRow, NUM_BANDS> rows;
    KnockoutLookAndFeel laf;

    void setupRow(int band, juce::AudioProcessorValueTreeState& apvts);
};
