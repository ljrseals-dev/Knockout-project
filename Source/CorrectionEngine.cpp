#include "CorrectionEngine.h"

bool CorrectionEngine::applyCorrection (const juce::String& errorId)
{
    const auto* entry = MixingErrorDatabase::getInstance().findById (errorId);
    if (entry == nullptr || entry->correction.isEmpty())
        return false;

    AppliedCorrection applied;
    applied.errorId = errorId;

    for (const auto& step : entry->correction.steps)
    {
        auto* base = apvts.getParameter (step.paramID);
        auto* param = dynamic_cast<juce::RangedAudioParameter*> (base);
        if (param == nullptr)
        {
            // Unknown/mismatched parameter id in the data — skip it rather
            // than silently corrupting the undo entry with a partial
            // correction. All APVTS parameters created via
            // AudioParameterFloat/Bool/Choice ARE RangedAudioParameters, so
            // this only fires on a genuine id mismatch.
            DBG ("CorrectionEngine: unknown parameter id '" << step.paramID << "' referenced by " << errorId);
            continue;
        }

        // Snapshot BEFORE changing it — this is what makes undo exact rather
        // than a re-application of the same (possibly non-invertible) step.
        applied.params.push_back ({ step.paramID, param->getValue() });

        const float currentReal = param->convertFrom0to1 (param->getValue());
        const float targetReal = (step.operation == MixingErrorDatabase::CorrectionStep::Offset)
                                      ? currentReal + step.value
                                      : step.value;
        param->setValueNotifyingHost (param->convertTo0to1 (targetReal));
    }

    if (applied.params.empty())
        return false;

    history.push_back (std::move (applied));
    return true;
}

void CorrectionEngine::undoLast()
{
    if (history.empty())
        return;

    auto last = std::move (history.back());
    history.pop_back();

    for (const auto& p : last.params)
        if (auto* param = apvts.getParameter (p.paramID))
            param->setValueNotifyingHost (p.previousNormalized);
}
