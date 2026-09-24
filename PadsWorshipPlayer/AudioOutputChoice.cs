using NAudio.CoreAudioApi;
using NAudio.Wave;

namespace PadsWorshipPlayer;

internal sealed record AudioOutputChoice(string Id, string Label)
{
    public const string DefaultId = "windows-default";
    public const string ReaRouteId = "reaper-rearoute";
    public bool IsReaRoute => Id == ReaRouteId;
    public bool IsAsio => IsReaRoute || Id.StartsWith("asio:", StringComparison.Ordinal);
    public string? AsioDriverName => IsReaRoute ? FindReaRouteDriver() : IsAsio ? Id[5..] : null;

    public static AudioOutputChoice[] Discover()
    {
        var choices = new List<AudioOutputChoice>
        {
            new(DefaultId, "Windows · saída padrão"),
            new(ReaRouteId, "REAPER · ReaRoute ASIO")
        };
        using var devices = new MMDeviceEnumerator();
        choices.AddRange(devices.EnumerateAudioEndPoints(DataFlow.Render, DeviceState.Active)
            .Select(device => new AudioOutputChoice(device.ID, $"Placa · {device.FriendlyName}")));
        choices.AddRange(AsioOut.GetDriverNames()
            .Where(name => !name.Contains("ReaRoute", StringComparison.OrdinalIgnoreCase))
            .Select(name => new AudioOutputChoice($"asio:{name}", $"ASIO · {name}")));
        return [.. choices];
    }

    public static string? FindReaRouteDriver() => AsioOut.GetDriverNames()
        .FirstOrDefault(name => name.Contains("ReaRoute", StringComparison.OrdinalIgnoreCase));
}
