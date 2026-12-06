#pragma once
#include <JuceHeader.h>

class KnockoutLookAndFeel : public juce::LookAndFeel_V4
{
public:
    KnockoutLookAndFeel()
    {
        setColour(juce::Slider::thumbColourId,              accentColour);
        setColour(juce::Slider::rotarySliderFillColourId,   accentColour);
        setColour(juce::Slider::rotarySliderOutlineColourId, secondaryColour);
        setColour(juce::Label::textColourId,                textColour);
        setColour(juce::TextButton::buttonColourId,         secondaryColour);
        setColour(juce::TextButton::buttonOnColourId,       accentColour);
        setColour(juce::ComboBox::backgroundColourId,       bgColour);
        setColour(juce::ComboBox::arrowColourId,            accentColour);
        setColour(juce::ComboBox::textColourId,             textColour);
        setColour(juce::ComboBox::outlineColourId,          secondaryColour);
        setColour(juce::ToggleButton::textColourId,         textColour);
        setColour(juce::ToggleButton::tickColourId,         accentColour);
        setColour(juce::ToggleButton::tickDisabledColourId, dimColour);
    }

    // === Rotary Slider ===
    void drawRotarySlider(juce::Graphics& g, int x, int y, int width, int height,
                          float sliderPos, float rotaryStartAngle, float rotaryEndAngle,
                          juce::Slider& slider) override
    {
        auto bounds = juce::Rectangle<float>(x, y, width, height).reduced(4.0f);
        auto radius = juce::jmin(bounds.getWidth(), bounds.getHeight()) * 0.5f;
        auto centre = bounds.getCentre();

        // Background circle
        g.setColour(secondaryColour);
        g.fillEllipse(centre.x - radius, centre.y - radius, radius * 2.0f, radius * 2.0f);

        // Outline
        g.setColour(secondaryColour.brighter(0.2f));
        g.drawEllipse(centre.x - radius, centre.y - radius, radius * 2.0f, radius * 2.0f, 1.0f);

        // Value arc
        auto angle = rotaryStartAngle + sliderPos * (rotaryEndAngle - rotaryStartAngle);
        juce::Path arc;
        arc.addCentredArc(centre.x, centre.y, radius * 0.85f, radius * 0.85f,
                          0.0f, rotaryStartAngle, angle, true);
        g.setColour(accentColour);
        g.strokePath(arc, juce::PathStrokeType(3.0f));

        // Centre dot
        g.setColour(accentColour);
        g.fillEllipse(centre.x - 3.0f, centre.y - 3.0f, 6.0f, 6.0f);
    }

    // === Linear Slider ===
    void drawLinearSlider(juce::Graphics& g, int x, int y, int width, int height,
                          float sliderPos, float minSliderPos, float maxSliderPos,
                          const juce::Slider::SliderStyle style, juce::Slider& slider) override
    {
        auto trackRect = juce::Rectangle<float>(x + width * 0.1f, y + height * 0.2f,
                                                 width * 0.8f, height * 0.6f);
        g.setColour(secondaryColour);
        g.fillRoundedRectangle(trackRect, trackRect.getHeight() * 0.5f);

        // Thumb
        auto thumbPos = juce::jmap(sliderPos, 0.0f, 1.0f,
                                   trackRect.getX(), trackRect.getRight());
        auto thumbRect = juce::Rectangle<float>(thumbPos - 4.0f, trackRect.getY() - 2.0f,
                                                8.0f, trackRect.getHeight() + 4.0f);
        g.setColour(accentColour);
        g.fillRoundedRectangle(thumbRect, 4.0f);
    }

    // === Button ===
    void drawButtonBackground(juce::Graphics& g, juce::Button& button,
                              const juce::Colour& /*backgroundColour*/,
                              bool isMouseOverButton, bool isButtonDown) override
    {
        auto rect = button.getLocalBounds().toFloat().reduced(2.0f);
        juce::Colour col = button.getToggleState() ? accentColour : secondaryColour;
        if (isButtonDown) col = col.darker(0.3f);
        else if (isMouseOverButton) col = col.brighter(0.2f);
        g.setColour(col);
        g.fillRoundedRectangle(rect, 4.0f);
        g.setColour(bgColour);
        g.drawRoundedRectangle(rect, 4.0f, 1.0f);
    }

    // === ComboBox ===
    void drawComboBox(juce::Graphics& g, int width, int height, bool /*isButtonDown*/,
                      int /*buttonX*/, int /*buttonY*/, int /*buttonW*/, int /*buttonH*/,
                      juce::ComboBox& comboBox) override
    {
        auto rect = juce::Rectangle<float>(0, 0, (float)width, (float)height).reduced(2.0f);
        g.setColour(secondaryColour);
        g.fillRoundedRectangle(rect, 4.0f);
        g.setColour(accentColour);
        g.drawRoundedRectangle(rect, 4.0f, 1.0f);

        // Arrow
        juce::Path arrow;
        arrow.addTriangle(rect.getRight() - 15.0f, rect.getCentreY() - 4.0f,
                          rect.getRight() - 5.0f,  rect.getCentreY() - 4.0f,
                          rect.getRight() - 10.0f, rect.getCentreY() + 4.0f);
        g.fillPath(arrow);

        // Text
        g.setColour(textColour);
        auto font = juce::Font(juce::Font::getDefaultMonospacedFontName(), 12.0f, 0);
        g.setFont(font);
        auto textArea = rect.reduced(8.0f, 0.0f);
        g.drawFittedText(comboBox.getText(), textArea.toNearestInt(),
                         juce::Justification::centredLeft, 1);
    }

    // === Label ===
    void drawLabel(juce::Graphics& g, juce::Label& label) override
    {
        g.setColour(label.findColour(juce::Label::textColourId));
        auto font = juce::Font(juce::Font::getDefaultMonospacedFontName(), 12.0f, 0);
        g.setFont(font);
        auto area = label.getLocalBounds().toFloat();
        g.drawFittedText(label.getText(), area.toNearestInt(),
                         juce::Justification::centredLeft, 1);
    }

    // Colour palette
    inline static const juce::Colour bgColour        { 0xFF0A0A0A };
    inline static const juce::Colour accentColour    { 0xFFC0FF00 };
    inline static const juce::Colour secondaryColour { 0xFF1A1A2E };
    inline static const juce::Colour textColour      { 0xFFE0E0E0 };
    inline static const juce::Colour dimColour       { 0xFF555555 };
};

// VERIFY: All colours match spec; overrides all required methods.
