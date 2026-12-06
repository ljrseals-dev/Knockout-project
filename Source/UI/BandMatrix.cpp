#include "BandMatrix.h"

BandMatrix::BandMatrix(juce::AudioProcessorValueTreeState& apvts) {
    for (int b = 0; b < NUM_BANDS; ++b)
        setupRow(b, apvts);
}

void BandMatrix::paint(juce::Graphics& g) {
    // paint() was declared in the header but never defined in the original
    // dump — that's a pure-virtual-left-unimplemented bug that silently
    // breaks the vtable and fails at link time, not compile time.
    auto bounds = getLocalBounds().toFloat();
    g.fillAll(juce::Colour(0xFF0A0A0A));

    float rowHeight = bounds.getHeight() / (float) NUM_BANDS;
    for (int b = 0; b < NUM_BANDS; ++b) {
        auto rowBounds = juce::Rectangle<float>(0.0f, b * rowHeight, bounds.getWidth(), rowHeight);
        g.setColour(juce::Colour(0xFF1A1A2E).withAlpha(b % 2 == 0 ? 0.5f : 0.25f));
        g.fillRect(rowBounds.reduced(2.0f, 1.0f));
    }
}

void BandMatrix::setupRow(int band, juce::AudioProcessorValueTreeState& apvts) {
    auto& row = rows[band];
    juce::String prefix = "b" + juce::String(band+1);

    addAndMakeVisible(row.threshold);
    row.threshold.setSliderStyle(juce::Slider::LinearHorizontal);
    row.threshold.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 50, 18);
    row.thrAtt = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        apvts, prefix + "thr", row.threshold);

    addAndMakeVisible(row.ratio);
    row.ratio.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    row.ratio.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 40, 18);
    row.ratioAtt = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        apvts, prefix + "ratio", row.ratio);

    addAndMakeVisible(row.priority);
    row.priority.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    row.priority.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 40, 18);
    row.prioAtt = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        apvts, prefix + "prio", row.priority);

    addAndMakeVisible(row.enable);
    row.enable.setButtonText("On");
    row.enAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        apvts, prefix + "en", row.enable);

    row.bandLabel.setText("B" + juce::String(band+1), juce::dontSendNotification);
    row.bandLabel.setJustificationType(juce::Justification::centred);
    addAndMakeVisible(row.bandLabel);

    row.thrLabel.setText("Thr", juce::dontSendNotification);
    row.thrLabel.setJustificationType(juce::Justification::centred);
    addAndMakeVisible(row.thrLabel);
    row.ratioLabel.setText("Ratio", juce::dontSendNotification);
    row.ratioLabel.setJustificationType(juce::Justification::centred);
    addAndMakeVisible(row.ratioLabel);
    row.prioLabel.setText("Priority", juce::dontSendNotification);
    row.prioLabel.setJustificationType(juce::Justification::centred);
    addAndMakeVisible(row.prioLabel);
}

void BandMatrix::resized() {
    auto bounds = getLocalBounds().toFloat();
    float rowHeight = bounds.getHeight() / NUM_BANDS;
    for (int b = 0; b < NUM_BANDS; ++b) {
        auto& row = rows[b];
        float y = b * rowHeight;
        // Col 0: band label
        row.bandLabel.setBounds(0, y, 40, rowHeight);
        // Col 1: threshold
        row.thrLabel.setBounds(40, y, 30, 20);
        row.threshold.setBounds(70, y, bounds.getWidth()*0.3f, rowHeight);
        // Col 2: ratio
        row.ratioLabel.setBounds(bounds.getWidth()*0.35f, y, 40, 20);
        row.ratio.setBounds(bounds.getWidth()*0.35f + 40, y, 80, rowHeight);
        // Col 3: priority
        row.prioLabel.setBounds(bounds.getWidth()*0.55f, y, 50, 20);
        row.priority.setBounds(bounds.getWidth()*0.55f + 50, y, 80, rowHeight);
        // Col 4: enable
        row.enable.setBounds(bounds.getWidth()*0.85f, y, 40, rowHeight);
    }
}
