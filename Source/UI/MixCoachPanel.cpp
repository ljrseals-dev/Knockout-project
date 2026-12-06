#include "MixCoachPanel.h"

// Optional: if you have a project-wide LookAndFeel, include it here.
// #include "KnockoutLookAndFeel.h"

namespace
{
    // Fallback colours so the panel compiles even without a custom L&F
    const juce::Colour kBg          { 0xff0a0a0a };
    const juce::Colour kSecondary   { 0xff1a1a2e };
    const juce::Colour kAccent      { 0xff00d4ff };
    const juce::Colour kText        { 0xffe0e0e0 };
}

//==============================================================================
MixCoachPanel::MixCoachPanel(KnockoutProcessor& proc) : processor(proc)
{
    addAndMakeVisible (searchBox);
    searchBox.addListener (this);
    searchBox.setTextToShowWhenEmpty ("Search mixing errors…", juce::Colours::grey);
    searchBox.setColour (juce::TextEditor::backgroundColourId,       juce::Colours::black);
    searchBox.setColour (juce::TextEditor::textColourId,             kText);
    searchBox.setColour (juce::TextEditor::outlineColourId,          kSecondary);
    searchBox.setColour (juce::TextEditor::focusedOutlineColourId,   kAccent);

    addAndMakeVisible (categoryFilter);
    categoryFilter.addListener (this);
    categoryFilter.addItem ("All Categories", 1);
    categoryFilter.addItemList ({
        "sub_bass", "mud_zone", "midrange", "presence", "air",
        "stereo", "phase", "mono", "dynamics", "loudness",
        "eq", "compression", "saturation", "reverb", "delay",
        "arrangement", "monitoring", "mastering", "sidechain",
        "multiband", "parallel", "mid_side", "spatial_audio",
        "ai_assisted_mixing", "stem_separation", "next_gen_daw",
        "cloud_collaboration", "mastering_stem"
    }, 2);
    categoryFilter.setSelectedId (1, juce::dontSendNotification);

    addAndMakeVisible (severityFilter);
    severityFilter.addListener (this);
    severityFilter.addItem ("All Severities", 1);
    severityFilter.addItemList ({ "critical", "warning", "tip" }, 2);
    severityFilter.setSelectedId (1, juce::dontSendNotification);

    addAndMakeVisible (listBox);
    listBox.setModel (this);
    listBox.setRowHeight (22);
    listBox.setColour (juce::ListBox::backgroundColourId, kBg);
    listBox.setColour (juce::ListBox::textColourId,       kText);

    addAndMakeVisible (detailLabel);
    detailLabel.setText ("Advice", juce::dontSendNotification);
    detailLabel.setJustificationType (juce::Justification::centredLeft);
    detailLabel.setColour (juce::Label::textColourId, kAccent);

    addAndMakeVisible (detailArea);
    detailArea.setMultiLine (true, true);
    detailArea.setReadOnly (true);
    detailArea.setScrollbarsShown (true);
    detailArea.setColour (juce::TextEditor::backgroundColourId, juce::Colour (0xff111111));
    detailArea.setColour (juce::TextEditor::textColourId,       kText);
    detailArea.setColour (juce::TextEditor::outlineColourId,    kSecondary);

    addAndMakeVisible (applyFixButton);
    applyFixButton.onClick = [this] { applySelectedCorrection(); };

    addAndMakeVisible (undoButton);
    undoButton.onClick = [this] { undoLastCorrection(); };

    // Load the embedded database
    auto& db = MixingErrorDatabase::getInstance();
    if (! db.loadFromResource())
    {
        // Database failed to load – list will stay empty.
        // In a real product you might show a toast / log here.
        DBG ("MixCoach: failed to load mixing_errors.json from BinaryData");
    }

    updateList();
    updateFixButtonState();
}

MixCoachPanel::~MixCoachPanel() = default;

//==============================================================================
void MixCoachPanel::resized()
{
    auto area = getLocalBounds().reduced (8);

    auto top = area.removeFromTop (30);
    searchBox.setBounds      (top.removeFromLeft (area.getWidth() / 2).reduced (2));
    categoryFilter.setBounds (top.removeFromLeft (140).reduced (2));
    severityFilter.setBounds (top.removeFromLeft (120).reduced (2));

    auto bottom = area.removeFromBottom (160);
    detailLabel.setBounds (bottom.removeFromTop (20));
    auto fixRow = bottom.removeFromBottom (28);
    applyFixButton.setBounds (fixRow.removeFromLeft (100).reduced (2));
    undoButton.setBounds     (fixRow.removeFromLeft (80).reduced (2));
    detailArea.setBounds  (bottom);

    listBox.setBounds (area);
}

void MixCoachPanel::paint (juce::Graphics& g)
{
    g.fillAll (kBg);
    g.setColour (kSecondary);
    g.drawRect (getLocalBounds(), 1);
}

//==============================================================================
void MixCoachPanel::textEditorTextChanged (juce::TextEditor&)
{
    updateList();
}

void MixCoachPanel::comboBoxChanged (juce::ComboBox*)
{
    updateList();
}

void MixCoachPanel::updateList (const juce::String& forcedFilter)
{
    auto& db = MixingErrorDatabase::getInstance();
    const juce::String searchText = forcedFilter.isEmpty()
                                        ? searchBox.getText()
                                        : forcedFilter;

    auto all = db.search (searchText);

    const juce::String category = categoryFilter.getText();
    if (category != "All Categories" && category.isNotEmpty())
    {
        all.erase (std::remove_if (all.begin(), all.end(),
                                   [&] (const auto& e) { return e.category != category; }),
                   all.end());
    }

    const juce::String severity = severityFilter.getText();
    if (severity != "All Severities" && severity.isNotEmpty())
    {
        all.erase (std::remove_if (all.begin(), all.end(),
                                   [&] (const auto& e) { return e.severity != severity; }),
                   all.end());
    }

    filteredEntries = std::move (all);
    listBox.updateContent();

    if (! filteredEntries.empty())
    {
        listBox.selectRow (0);
        selectedRow = 0;
        updateDetail (0);
    }
    else
    {
        selectedRow = -1;
        detailArea.clear();
    }
    updateFixButtonState();
}

//==============================================================================
int MixCoachPanel::getNumRows()
{
    return (int) filteredEntries.size();
}

void MixCoachPanel::paintListBoxItem (int row, juce::Graphics& g,
                                      int width, int height, bool rowIsSelected)
{
    if (! juce::isPositiveAndBelow (row, (int) filteredEntries.size()))
        return;

    const auto& e = filteredEntries[(size_t) row];

    // Background
    juce::Colour bg = rowIsSelected ? kSecondary.brighter (0.15f) : kBg;
    // Extra highlight if this entry matches a currently detected condition —
    // matched by the database's own "trigger" field (preferred: one flag can
    // legitimately map to many advice entries) or, for callers that pass
    // literal ids, by "id" directly.
    if (relevantConditionIds.contains (e.trigger) || relevantConditionIds.contains (e.id))
        bg = bg.interpolatedWith (juce::Colours::orange, 0.25f);

    g.setColour (bg);
    g.fillRect (0, 0, width, height);

    // Severity colour bar
    g.setColour (getSeverityColour (e.severity));
    g.fillRect (2, 2, 6, height - 4);

    // Text
    g.setColour (kText);
    g.setFont (12.0f);
    const juce::String display = e.id + " — " + e.condition;
    g.drawFittedText (display, 14, 0, width - 18, height,
                      juce::Justification::centredLeft, 1);
}

void MixCoachPanel::listBoxItemClicked (int row, const juce::MouseEvent&)
{
    selectedRow = row;
    updateDetail (row);
    updateFixButtonState();
}

void MixCoachPanel::selectedRowsChanged (int lastRowSelected)
{
    selectedRow = lastRowSelected;
    updateDetail (lastRowSelected);
    updateFixButtonState();
}

void MixCoachPanel::applySelectedCorrection()
{
    if (! juce::isPositiveAndBelow (selectedRow, (int) filteredEntries.size()))
        return;

    processor.applyCorrection (filteredEntries[(size_t) selectedRow].id);
    updateFixButtonState();
}

void MixCoachPanel::undoLastCorrection()
{
    processor.undoLastCorrection();
    updateFixButtonState();
}

void MixCoachPanel::updateFixButtonState()
{
    const bool hasCorrection = juce::isPositiveAndBelow (selectedRow, (int) filteredEntries.size())
                                && ! filteredEntries[(size_t) selectedRow].correction.isEmpty();
    applyFixButton.setEnabled (hasCorrection);
    undoButton.setEnabled (processor.canUndoCorrection());
}

void MixCoachPanel::updateDetail (int row)
{
    if (! juce::isPositiveAndBelow (row, (int) filteredEntries.size()))
    {
        detailArea.clear();
        return;
    }

    const auto& e = filteredEntries[(size_t) row];
    juce::String text;
    text << "ID: "        << e.id        << "\n"
         << "Category: "  << e.category  << "\n"
         << "Severity: "  << e.severity  << (e.impact.isNotEmpty() ? " (" + e.impact + " impact)" : "") << "\n\n"
         << "Condition:\n" << e.condition << "\n\n"
         << "Message:\n"   << e.message   << "\n\n"
         << "Advice:\n"    << e.advice    << "\n\n";
    if (! e.correction.isEmpty())
        text << "Auto-fix available — " << (int) e.correction.steps.size()
             << " parameter change(s). Click \"Apply Fix\" to try it.\n\n";
    text << "Tags: " << e.tags.joinIntoString (", ");
    detailArea.setText (text, juce::dontSendNotification);
}

juce::Colour MixCoachPanel::getSeverityColour (const juce::String& severity) const
{
    if (severity == "critical") return juce::Colours::red;
    if (severity == "warning")  return juce::Colours::orange;
    if (severity == "tip")      return juce::Colours::limegreen;
    return juce::Colours::grey;
}

void MixCoachPanel::setRelevantConditions (const juce::StringArray& conditionIds)
{
    relevantConditionIds = conditionIds;
    listBox.repaint();
}

void MixCoachPanel::populateFilters()
{
    // Static list is already populated in the constructor.
    // Extend here if you ever want fully dynamic categories from the DB.
}
