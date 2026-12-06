#include "KnockoutEditor.h"
#include "Presets/FactoryPresets.h"

KnockoutEditor::KnockoutEditor(KnockoutProcessor& p)
    : AudioProcessorEditor(&p), processor(p),
      // Radar shows the "primary" channel (Left in LR mode, Mid in MS/Center
      // mode) — engineA. A dedicated dual-channel radar view is deferred to
      // the GUI-layout pass (Priority 2); this keeps things compiling and
      // functionally correct for Priority 1's stereo-engine work.
      radar(p.getEngineA()),
      freqArena(p.getEngineA(), p.getEngineB(), p.getEngineA().getCrossover()),
      bandMatrix(p.apvts)
{
    setSize(900, 600);
    startTimerHz(30);

    addAndMakeVisible(radar);
    addAndMakeVisible(freqArena);
    addAndMakeVisible(meter);
    addAndMakeVisible(bandMatrix);

    addChildComponent(mixCoach); // starts hidden
    addAndMakeVisible(mixCoachButton);
    mixCoachButton.setButtonText("Mix Coach");
    mixCoachButton.onClick = [this] { toggleMixCoach(); };

    setupGlobalControls();
    setupSelectors();

    addAndMakeVisible(bypassButton);
    bypassButton.setButtonText("Bypass");
    bypassAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        processor.apvts, "bypass", bypassButton);

    addAndMakeVisible(savePresetBtn);
    savePresetBtn.setButtonText("Save");
    savePresetBtn.onClick = [this] { savePreset(); };
    addAndMakeVisible(loadPresetBtn);
    loadPresetBtn.setButtonText("Load");
    loadPresetBtn.onClick = [this] { loadPreset(presetBox.getSelectedItemIndex()); };
}

KnockoutEditor::~KnockoutEditor() = default;

void KnockoutEditor::setupGlobalControls() {
    auto attachSlider = [this](juce::Slider& slider, const juce::String& id,
                               const juce::String& labelText,
                               std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>& att) {
        addAndMakeVisible(slider);
        slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 50, 16);
        slider.setLookAndFeel(&laf);
        att = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
            processor.apvts, id, slider);
        addAndMakeVisible(depthLabel);
        depthLabel.setText(labelText, juce::dontSendNotification);
        depthLabel.attachToComponent(&slider, false);
    };
    attachSlider(depthSlider, "depth", "Depth", depthAtt);
    attachSlider(mixSlider, "mix", "Mix", mixAtt);
    attachSlider(attackSlider, "attack", "Attack", attackAtt);
    attachSlider(releaseSlider, "release", "Release", releaseAtt);
    attachSlider(qSlider, "q", "Q", qAtt);
    attachSlider(outputSlider, "output", "Output", outputAtt);
}

void KnockoutEditor::setupSelectors() {
    auto attachCombo = [this](juce::ComboBox& box, const juce::String& id,
                              const juce::StringArray& choices,
                              std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment>& att) {
        box.addItemList(choices, 1);
        addAndMakeVisible(box);
        att = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
            processor.apvts, id, box);
    };
    attachCombo(stereoBox, "stereo", {"LR", "MS", "Center"}, stereoAtt);
    attachCombo(bandsBox, "bands", {"6", "8", "12"}, bandsAtt);
    attachCombo(xoverBox, "xover", {"LR4", "Butterworth", "Linear Phase"}, xoverAtt);
    attachCombo(osBox, "os", {"1x", "2x", "4x", "8x"}, osAtt);

    // Preset combo
    presetBox.addItemList({"Kick vs Bass","Vocal Clarity","Mastering","EDM Punch",
                           "Guitar Separation","Vocal Podcast","Cymbal Separation"}, 1);
    presetBox.addListener(this);
    addAndMakeVisible(presetBox);
}

void KnockoutEditor::comboBoxChanged(juce::ComboBox* box) {
    if (box == &presetBox) {
        loadPreset(box->getSelectedItemIndex());
    }
}

void KnockoutEditor::loadPreset(int index) {
    processor.loadPreset(index);
    presetBox.setSelectedItemIndex(index, juce::dontSendNotification);
}

void KnockoutEditor::savePreset() {
    // For simplicity, just show a message
    juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::InfoIcon,
                                      "Save Preset",
                                      "Preset saving via APVTS state is automatic.\n"
                                      "Use DAW's preset manager or 'Save' in the plugin window.");
}

void KnockoutEditor::timerCallback() {
    radar.update();
    freqArena.update();
    meter.update();

    if (mixCoachVisible) {
        const int flags = processor.getConditionFlags();
        juce::StringArray triggers;
        // Match the DATABASE'S OWN "trigger" field directly rather than
        // hand-picking one MIX-#### id per flag — several triggers (e.g.
        // kClipping: 398 entries, kPhaseIssue: 240, kStereoTooNarrow: 75)
        // have many matching advice entries, and picking just one would
        // arbitrarily hide the rest.
        if (flags & KnockoutEngine::kSubTooQuiet)          triggers.add("kSubTooQuiet");
        if (flags & KnockoutEngine::kSubTooLoud)           triggers.add("kSubTooLoud");
        if (flags & KnockoutEngine::kMudBuildUp)           triggers.add("kMudBuildUp");
        if (flags & KnockoutEngine::kClipping)             triggers.add("kClipping");
        if (flags & KnockoutEngine::kOverCompressed)       triggers.add("kOverCompressed");
        if (flags & KnockoutEngine::kPresenceDull)         triggers.add("kPresenceDull");
        if (flags & KnockoutEngine::kAirExcessive)         triggers.add("kAirExcessive");
        if (flags & KnockoutProcessor::kPhaseIssue)        triggers.add("kPhaseIssue");
        if (flags & KnockoutProcessor::kStereoTooNarrow)   triggers.add("kStereoTooNarrow");
        if (flags & KnockoutProcessor::kStereoTooWide)     triggers.add("kStereoTooWide");
        if (flags & KnockoutProcessor::kMasterClipping)    triggers.add("kMasterClipping");
        if (flags & KnockoutProcessor::kMidSideHollow)     triggers.add("kMidSideHollow");
        if (flags & KnockoutProcessor::kParallelPhase)     triggers.add("kParallelPhase");
        mixCoach.setRelevantConditions(triggers);
    }

    repaint();
}

void KnockoutEditor::paint(juce::Graphics& g) {
    g.fillAll(juce::Colour(0xFF0A0A0A));
    drawHeader(g);
    drawSectionBorders(g);
}

void KnockoutEditor::drawHeader(juce::Graphics& g) {
    g.setColour(juce::Colour(0xFFC0FF00));
    auto font = juce::Font(juce::Font::getDefaultMonospacedFontName(), 28.0f, 1);
    g.setFont(font);
    g.drawFittedText("KNOCKOUT DSP", 10, 10, 300, 40, juce::Justification::left, 1);
    font.setHeight(10.0f);
    g.setFont(font);
    g.setColour(juce::Colour(0xFF555555));
    g.drawFittedText("INTELLIGENT CONFLICT RESOLUTION", 15, 45, 300, 14, juce::Justification::left, 1);
}

void KnockoutEditor::drawSectionBorders(juce::Graphics& g) {
    g.setColour(juce::Colour(0xFF1A1A2E));
    g.drawRect(0, 60, 900, 540, 1);
}

void KnockoutEditor::resized() {
    auto area = getLocalBounds();

    // Header height 60
    auto header = area.removeFromTop(60);

    // Main layout: left radar (40%), right band matrix (30%), top-right meter + globals
    auto mainArea = area;
    auto leftArea = mainArea.removeFromLeft(450);
    auto rightArea = mainArea;

    // Radar: 450x400
    radar.setBounds(leftArea.removeFromTop(400));
    // FrequencyArena: full width below radar
    freqArena.setBounds(0, 460, 900, 60);

    // Right side: top meter (150x150)
    auto meterArea = rightArea.removeFromTop(150);
    meter.setBounds(meterArea.removeFromLeft(150));
    // Global knobs (6 knobs in 2 columns)
    auto globArea = rightArea.removeFromTop(200);
    const int knobSize = 70;
    int x = 10, y = 10;
    for (int i = 0; i < 6; ++i) {
        juce::Slider* sliders[] = {&depthSlider, &mixSlider, &attackSlider,
                                   &releaseSlider, &qSlider, &outputSlider};
        sliders[i]->setBounds(x, y, knobSize, knobSize);
        x += knobSize + 10;
        if ((i+1) % 3 == 0) { x = 10; y += knobSize + 10; }
    }

    // BandMatrix fills remaining right area
    bandMatrix.setBounds(rightArea);

    // Bottom bar: selectors and buttons
    auto bottom = area.removeFromBottom(40);
    int bx = 10;
    auto placeCombo = [&](juce::ComboBox& box, const juce::String& label) {
        box.setBounds(bx, bottom.getY()+5, 80, 25);
        bx += 90;
    };
    placeCombo(stereoBox, "Stereo");
    placeCombo(bandsBox, "Bands");
    placeCombo(xoverBox, "Xover");
    placeCombo(osBox, "OS");
    presetBox.setBounds(bx, bottom.getY()+5, 120, 25);
    bx += 130;
    savePresetBtn.setBounds(bx, bottom.getY()+5, 50, 25);
    bx += 60;
    loadPresetBtn.setBounds(bx, bottom.getY()+5, 50, 25);
    bx += 60;
    mixCoachButton.setBounds(bx, bottom.getY()+5, 80, 25);
    bx += 90;
    bypassButton.setBounds(bx, bottom.getY()+5, 60, 25);

    // Overlay, near-fullscreen when toggled on, sitting above everything else.
    mixCoach.setBounds(getLocalBounds().reduced(20));
}

void KnockoutEditor::toggleMixCoach() {
    mixCoachVisible = !mixCoachVisible;
    mixCoach.setVisible(mixCoachVisible);
    if (mixCoachVisible) mixCoach.toFront(true);
}
