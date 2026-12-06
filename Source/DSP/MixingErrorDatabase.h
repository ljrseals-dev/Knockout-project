#pragma once

#include <JuceHeader.h>
#include <vector>
#include <unordered_map>

/**
 * Singleton database of mixing errors / Mix Coach advice entries.
 * Loaded once from the embedded BinaryData resource "mixing_errors.json".
 *
 * Expected JSON format: a top-level array of objects with keys:
 *   id, category, severity, impact, condition, message, advice, tags (array),
 *   trigger (string, may be null), correction (object, may be null):
 *     { "type": "parameter_adjustment",
 *       "steps": [ { "param": "output", "operation": "set"|"offset", "value": <float> }, ... ] }
 */
class MixingErrorDatabase
{
public:
    struct CorrectionStep
    {
        juce::String paramID;
        enum Operation { Set, Offset } operation = Set;
        float value = 0.0f;
    };

    struct Correction
    {
        juce::String type; // currently only "parameter_adjustment" appears in the data
        std::vector<CorrectionStep> steps;
        bool isEmpty() const { return type.isEmpty(); }
    };

    struct ErrorEntry
    {
        juce::String id;
        juce::String category;
        juce::String severity;
        juce::String impact;
        juce::String condition;
        juce::String message;
        juce::String advice;
        juce::StringArray tags;
        juce::String trigger;   // e.g. "kSubTooQuiet" — matches KnockoutEngine::ConditionFlag
                                 // names for the subset that's actually live-detected; most
                                 // entries' triggers are descriptive only (see class comment
                                 // in KnockoutProcessor.h about detector coverage).
        Correction correction;  // isEmpty() if this entry has no automatic fix
    };

    static MixingErrorDatabase& getInstance();

    /** Load (or re-load) from the embedded BinaryData resource.
        Returns true on success. */
    bool loadFromResource();

    const std::vector<ErrorEntry>& getAll() const noexcept { return entries; }

    /** O(1) lookup by id, or nullptr if not found. Pointer is stable for the
        lifetime of the database (entries vector is only rebuilt wholesale by
        loadFromResource(), never mutated element-wise afterwards). */
    const ErrorEntry* findById (const juce::String& id) const;

    std::vector<ErrorEntry> getByCategory (const juce::String& category) const;
    std::vector<ErrorEntry> getBySeverity (const juce::String& severity) const;
    std::vector<ErrorEntry> getByTag      (const juce::String& tag) const;

    /** Case-insensitive substring search across id, category, condition,
        message, advice and tags. Empty query returns all entries. */
    std::vector<ErrorEntry> search (const juce::String& query) const;

    int size() const noexcept { return (int) entries.size(); }

private:
    MixingErrorDatabase() = default;
    ~MixingErrorDatabase() = default;

    JUCE_DECLARE_NON_COPYABLE (MixingErrorDatabase)
    // Simple Meyer's singleton (no JUCE_DECLARE_SINGLETON needed)

    std::vector<ErrorEntry> entries;
    std::unordered_map<juce::String, size_t> idIndex; // id -> index into entries
};
