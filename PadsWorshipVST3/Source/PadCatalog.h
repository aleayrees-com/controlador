#pragma once
#include <JuceHeader.h>
#include <array>

namespace pads
{
struct Family
{
    juce::String name;
    std::array<juce::File, 12> tones;
};

class Catalog
{
public:
    Catalog();
    int getFamilyCount() const;
    juce::StringArray getFamilyNames() const;
    juce::File getFile(int familyIndex, int toneIndex) const;
    juce::File getRoot() const;
    static juce::StringArray getToneNames();

private:
    juce::File root;
    std::vector<Family> families;
    static juce::File locateLibrary();
    static int toneForFile(const juce::File& file);
};
}
