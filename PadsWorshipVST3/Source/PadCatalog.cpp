#include "PadCatalog.h"
#include <windows.h>
#include <algorithm>

namespace pads
{
namespace
{
int moduleMarker = 0;
constexpr std::array<const char*, 12> fileStems {
    "C", "Csus", "D", "Dsus", "E", "F",
    "Fsus", "G", "Gsus", "A", "Asus", "B"
};
constexpr std::array<const char*, 12> toneLabels {
    "C", "C#", "D", "D#", "E", "F",
    "F#", "G", "G#", "A", "A#", "B"
};
}

juce::StringArray Catalog::getToneNames()
{
    return { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
}

juce::File Catalog::locateLibrary()
{
    const auto override = juce::SystemStats::getEnvironmentVariable("PADS_WORSHIP_LIBRARY", {});
    if (override.isNotEmpty() && juce::File(override).isDirectory())
        return juce::File(override);
    HMODULE module = nullptr;
    const auto marker = reinterpret_cast<LPCWSTR>(&moduleMarker);
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
        GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, marker, &module);
    wchar_t modulePath[MAX_PATH] {};
    GetModuleFileNameW(module, modulePath, MAX_PATH);
    auto folder = juce::File(juce::String(modulePath)).getParentDirectory();
    const auto bundled = folder.getParentDirectory().getChildFile("Resources").getChildFile("Pads");
    if (bundled.isDirectory())
        return bundled;
    for (int depth = 0; depth < 8; ++depth)
    {
        const auto candidate = folder.getChildFile("PadsWorshipPlayer").getChildFile("Pads");
        if (candidate.isDirectory())
            return candidate;
        folder = folder.getParentDirectory();
    }
    return {};
}

int Catalog::toneForFile(const juce::File& file)
{
    auto stem = file.getFileNameWithoutExtension();
    if (file.getParentDirectory().getFileName().equalsIgnoreCase("Shimmer Drone"))
        stem = stem.fromLastOccurrenceOf("-", false, false).trim();
    for (int index = 0; index < static_cast<int>(fileStems.size()); ++index)
        if (stem.equalsIgnoreCase(fileStems[static_cast<size_t>(index)])
            || stem.equalsIgnoreCase(toneLabels[static_cast<size_t>(index)]))
            return index;
    return -1;
}

Catalog::Catalog() : root(locateLibrary())
{
    if (!root.isDirectory())
        return;
    juce::Array<juce::File> files;
    root.findChildFiles(files, juce::File::findFiles, true, "*.mp3");
    for (const auto& file : files)
    {
        const auto tone = toneForFile(file);
        if (tone < 0)
            continue;
        const auto name = file.getParentDirectory().getFileName();
        auto found = std::find_if(families.begin(), families.end(),
            [&](const Family& family) { return family.name.equalsIgnoreCase(name); });
        if (found == families.end())
        {
            families.push_back(Family { name, {} });
            found = std::prev(families.end());
        }
        found->tones[static_cast<size_t>(tone)] = file;
    }
    std::erase_if(families, [](const Family& family) {
        return std::any_of(family.tones.begin(), family.tones.end(),
            [](const juce::File& file) { return !file.existsAsFile(); });
    });
    std::sort(families.begin(), families.end(), [](const Family& a, const Family& b) {
        return a.name.compareIgnoreCase(b.name) < 0;
    });
}

int Catalog::getFamilyCount() const { return static_cast<int>(families.size()); }

juce::StringArray Catalog::getFamilyNames() const
{
    juce::StringArray names;
    for (const auto& family : families)
        names.add(family.name);
    return names;
}

juce::File Catalog::getFile(int familyIndex, int toneIndex) const
{
    if (familyIndex < 0 || familyIndex >= getFamilyCount() || toneIndex < 0 || toneIndex >= 12)
        return {};
    return families[static_cast<size_t>(familyIndex)].tones[static_cast<size_t>(toneIndex)];
}

juce::File Catalog::getRoot() const { return root; }
}
