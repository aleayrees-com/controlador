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
    bool setLoop(int slot, bool enabled);
    /** Removes one assignment without deleting its source file; e.g. clear(0). */
    bool clear(int slot);
    /** Resolves a stored sound inside the bank; e.g. fileFor(0). */
    juce::File fileFor(int slot) const;
    /** Serializes the selected sounds; e.g. saveState(). */
    juce::ValueTree saveState() const;
    /** Restores sound assignments; e.g. restoreState(saved). */
    void restoreState(const juce::ValueTree& saved);
    /** Exports the selected sounds and assignments; e.g. exportKit(zip, error). */
    bool exportKit(const juce::File& zip, juce::String& error) const;
    /** Imports a previously exported kit; e.g. importKit(zip, error). */
    bool importKit(const juce::File& zip, juce::String& error);

private:
    juce::File folder;
    mutable juce::CriticalSection sampleLock;
    std::array<DrumSample, slotCount> samples;
    static bool validName(const juce::String& fileName);
    bool extractSample(juce::ZipFile& archive, const juce::String& fileName,
        juce::String& error) const;
    juce::ValueTree readManifest(juce::ZipFile& archive,
        const juce::File& zip, juce::String& error) const;
    bool validateManifest(const juce::ValueTree& state,
        const juce::ZipFile& archive, juce::String& error) const;
};
}
