#pragma once
#include <JuceHeader.h>
#include <array>

namespace pads
{
struct DrumSample
{
    juce::String fileName;
    juce::String label;
    bool loop = false;
    float originalBpm = 0.0f;
    int beatsPerBar = 4;
    int cycleBars = 0;
    bool needsTimingReview = false;
    bool bpmManual = false;
};

class DrumSampleBank final
{
public:
    static constexpr int slotCount = 12;
    explicit DrumSampleBank(juce::File folder);
    /** Copies one chosen sound into the local kit; e.g. assign(0, kick, error). */
    bool assign(int slot, const juce::File& source, juce::String& error);
    /** Returns the sound assigned to a block; e.g. sample(0). */
    DrumSample sample(int slot) const;
    /** Sets repeat mode for one block; e.g. setLoop(0, true). */
    bool setLoop(int slot, bool enabled, juce::String& error);
    /** Overrides the detected tempo for one loop; e.g. setOriginalBpm(5, 108, error). */
    bool setOriginalBpm(int slot, float bpm, juce::String& error);
    /** Removes one assignment without deleting its source file; e.g. clear(0). */
    bool clear(int slot, juce::String& error);
    /** Resolves a stored sound inside the bank; e.g. fileFor(0). */
    juce::File fileFor(int slot) const;
    /** Serializes the selected sounds; e.g. saveState(). */
    juce::ValueTree saveState() const;
    /** Restores sound assignments; e.g. restoreState(saved). */
    void restoreState(const juce::ValueTree& saved);
    /** Keeps a locally saved kit when an older project is opened; e.g. restoreProjectState(kit, error). */
    bool restoreProjectState(const juce::ValueTree& saved, juce::String& error);
    /** Exports the selected sounds and assignments; e.g. exportKit(zip, error). */
    bool exportKit(const juce::File& zip, juce::String& error) const;
    /** Imports a previously exported kit; e.g. importKit(zip, error). */
    bool importKit(const juce::File& zip, juce::String& error);

private:
    juce::File folder;
    mutable juce::CriticalSection sampleLock;
    std::array<DrumSample, slotCount> samples;
    bool localKitLoaded = false;
    juce::File localKitFile() const;
    void loadLocalKit();
    bool saveLocalKit(juce::String& error);
    bool updateSample(int slot, DrumSample next, juce::String& error);
    float estimateBpm(const juce::File& file) const;
    DrumSample withLoopTiming(DrumSample selected, const juce::File& file) const;
    void upgradeLoopTempos();
    static bool validName(const juce::String& fileName);
    bool extractSample(juce::ZipFile& archive, const juce::String& fileName,
        juce::String& error) const;
    juce::ValueTree readManifest(juce::ZipFile& archive,
        const juce::File& zip, juce::String& error) const;
    bool validateManifest(const juce::ValueTree& state,
        const juce::ZipFile& archive, juce::String& error) const;
};
}
