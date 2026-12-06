#pragma once

#include <JuceHeader.h>
#include "../MixingErrorDatabase.h"
#include "../KnockoutProcessor.h"
/**
 * Searchable / filterable Mix Coach UI.
 * Shows the full error database, lets the user filter by category & severity,
 * and displays detailed advice for the selected entry.
 *
 * Optional: call setRelevantConditions() from the editor timer to highlight
 * rows that match currently detected DSP conditions.
 */
class MixCoachPanel : public juce::Component,
                      public juce::TextEditor::Listener,
                      public juce::ListBoxModel,
                      private juce::ComboBox::Listener
{
public:
    explicit MixCoachPanel(KnockoutProcessor& proc);
    ~MixCoachPanel() override;

    void resized() override;
    void paint (juce::Graphics& g) override;

    /** Refresh the list (optionally forcing a search string). */
    void updateList (const juce::String& forcedFilter = {});

    // TextEditor::Listener
    void textEditorTextChanged (juce::TextEditor&) override;

    // ListBoxModel
    int  getNumRows() override;
    void paintListBoxItem (int row, juce::Graphics& g,
                           int width, int height, bool rowIsSelected) override;
    void listBoxItemClicked (int row, const juce::MouseEvent&) override;
    void selectedRowsChanged (int lastRowSelected) override;

    /** Highlight entries whose "trigger" field (or id, for callers that pass
        literal ids) matches the supplied list. Call from the editor's timer
        when engine condition flags change. */
    void setRelevantConditions (const juce::StringArray& conditionIds);

private:
    // ComboBox::Listener
    void comboBoxChanged (juce::ComboBox*) override;

    void updateDetail (int row);
    juce::Colour getSeverityColour (const juce::String& severity) const;
    void populateFilters();
    void applySelectedCorrection();
    void undoLastCorrection();
    void updateFixButtonState();

    KnockoutProcessor& processor;

    juce::TextEditor searchBox;
    juce::ComboBox   categoryFilter;
    juce::ComboBox   severityFilter;
    juce::ListBox    listBox;
    juce::Label      detailLabel;
    juce::TextEditor detailArea;
    juce::TextButton applyFixButton { "Apply Fix" };
    juce::TextButton undoButton     { "Undo" };

    std::vector<MixingErrorDatabase::ErrorEntry> filteredEntries;
    juce::StringArray                            relevantConditionIds;
    int selectedRow = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MixCoachPanel)
};
