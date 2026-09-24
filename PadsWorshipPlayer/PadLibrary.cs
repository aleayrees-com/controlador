using System.Collections.Immutable;
using System.IO;

namespace PadsWorshipPlayer;

internal sealed class PadLibrary
{
    private static readonly ImmutableArray<PadTone> Tones =
    [
        new("C", "C"), new("C#", "Csus"), new("D", "D"), new("D#", "Dsus"),
        new("E", "E"), new("F", "F"), new("F#", "Fsus"), new("G", "G"),
        new("G#", "Gsus"), new("A", "A"), new("A#", "Asus"), new("B", "B")
    ];

    private readonly ImmutableArray<PadFamily> _families;

    private PadLibrary(ImmutableArray<PadFamily> families) => _families = families;

    public static ImmutableArray<PadTone> AllTones => Tones;
    public ImmutableArray<PadFamily> Families => _families;

    public static PadLibrary Scan(string root)
    {
        if (!Directory.Exists(root))
            return new PadLibrary([]);

        var families = Directory.EnumerateFiles(root, "*.mp3", SearchOption.AllDirectories)
            .Select(CreateToneFile)
            .Where(item => item is not null)
            .GroupBy(item => item!.FamilyName, StringComparer.OrdinalIgnoreCase)
            .Select(CreateCompleteFamily)
            .Where(family => family is not null)
            .OrderBy(family => family!.Name, StringComparer.CurrentCultureIgnoreCase)
            .Select(family => family!)
            .ToImmutableArray();
        return new PadLibrary(families);
    }

    public string? FindFile(PadFamily family, int toneIndex)
    {
        if (toneIndex < 0 || toneIndex >= Tones.Length)
            return null;
        return family.Files[toneIndex];
    }

    private static ToneFile? CreateToneFile(string path)
    {
        var familyName = Path.GetFileName(Path.GetDirectoryName(path));
        var stem = Path.GetFileNameWithoutExtension(path);
        if (string.Equals(familyName, "Shimmer Drone", StringComparison.OrdinalIgnoreCase))
            stem = stem[(stem.LastIndexOf('-') + 1)..].Trim();

        for (var toneIndex = 0; toneIndex < Tones.Length; toneIndex++)
        {
            var tone = Tones[toneIndex];
            if (string.Equals(stem, tone.Label, StringComparison.OrdinalIgnoreCase) ||
                string.Equals(stem, tone.FileStem, StringComparison.OrdinalIgnoreCase))
                return new ToneFile(familyName!, toneIndex, path);
        }
        return null;
    }

    private static PadFamily? CreateCompleteFamily(IGrouping<string, ToneFile?> group)
    {
        var toneFiles = group.Where(item => item is not null).ToArray();
        if (toneFiles.Length != Tones.Length || toneFiles.Select(item => item!.ToneIndex).Distinct().Count() != Tones.Length)
            return null;
        return new PadFamily(group.Key, toneFiles.OrderBy(item => item!.ToneIndex)
            .Select(item => item!.Path).ToImmutableArray());
    }

    private sealed record ToneFile(string FamilyName, int ToneIndex, string Path);
}

internal sealed record PadFamily(string Name, ImmutableArray<string> Files);
