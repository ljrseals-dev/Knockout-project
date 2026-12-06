#pragma once
#include <JuceHeader.h>
#include "MixingErrorDatabase.h"
#include <vector>

// Applies / reverts the "correction" recipes attached to MixingErrorDatabase
// entries against live APVTS parameters.
//
// Every apply captures a snapshot of the affected parameters' PRE-change
// normalized values, so undo restores them exactly. (An earlier draft of
// this class reverted by re-running the same step — e.g. undoing an
// "offset -3dB" by offsetting -3dB *again*, which is wrong; this version
// stores and restores the real prior value instead.)
class CorrectionEngine
{
public:
    explicit CorrectionEngine (juce::AudioProcessorValueTreeState& state) : apvts (state) {}

    // Looks up errorId in MixingErrorDatabase and applies its correction, if
    // any. Returns false (and does nothing) if the id isn't found, has no
    // correction, or none of its steps resolve to a real parameter — in that
    // last case nothing is pushed onto the undo history either, so canUndo()
    // never lies about there being something to revert.
    bool applyCorrection (const juce::String& errorId);

    bool canUndo() const noexcept { return ! history.empty(); }
    void undoLast();
    int  getHistorySize() const noexcept { return (int) history.size(); }

private:
    struct AppliedParam { juce::String paramID; float previousNormalized; };
    struct AppliedCorrection { juce::String errorId; std::vector<AppliedParam> params; };

    juce::AudioProcessorValueTreeState& apvts;
    std::vector<AppliedCorrection> history;
};
