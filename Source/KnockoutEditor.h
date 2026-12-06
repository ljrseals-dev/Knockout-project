#pragma once
#include <JuceHeader.h>
#include "KnockoutProcessor.h"
#include "KnockoutLookAndFeel.h"
#include "UI/RadarDisplay.h"
#include "UI/FrequencyArena.h"
#include "UI/NeonMeter.h"
#include "UI/BandMatrix.h"
#include "UI/MixCoachPanel.h"

class KnockoutEditor : public juce::AudioProcessorEditor,
                       private juce::Timer,
                       private juce::ComboBox::Listener
{
public:
    explicit KnockoutEditor(KnockoutProcessor&);
    ~KnockoutEditor();

    void paint(juce::Graphics&) override;
    void resized() override;

private:
    KnockoutProcessor& processor;
    KnockoutLookAndFeel laf;

    RadarDisplay    radar;
    FrequencyArena  freqArena;
    NeonMeter       meter;
    BandMatrix      bandMatrix;

    // Mix Coach — shown as a toggleable overlay rather than folded into the
    // fixed 900x600 layout above, since that layout is explicitly slated
    // for a rework in the Priority 2 GUI pass; this keeps the integration
    // additive and low-risk instead of fighting the soon-to-change bounds.
    MixCoachPanel     mixCoach { processor };
    juce::TextButton  mixCoachButton;
    bool              mixCoachVisible = false;
    void toggleMixCoach();

    // Global controls
    juce::Slider depthSlider, mixSlider, attackSlider, releaseSlider, qSlider, outputSlider;
    juce::Label  depthLabel, mixLabel, attackLabel, releaseLabel, qLabel, outputLabel;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>
        depthAtt, mixAtt, attackAtt, releaseAtt, qAtt, outputAtt;

    // Selectors
    juce::ComboBox stereoBox, bandsBox, xoverBox, osBox, presetBox;
    juce::Label    stereoLabel, bandsLabel, xoverLabel, osLabel, presetLabel;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment>
        stereoAtt, bandsAtt, xoverAtt, osAtt;

    juce::TextButton bypassButton;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> bypassAtt;

    juce::TextButton savePresetBtn, loadPresetBtn;
    void comboBoxChanged(juce::ComboBox*) override;
    void loadPreset(int index);
    void savePreset();

    void timerCallback() override;
    void setupGlobalControls();
    void setupSelectors();
    void drawHeader(juce::Graphics& g);
    void drawSectionBorders(juce::Graphics& g);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(KnockoutEditor)
};
