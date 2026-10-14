using NAudio.Wave;
using PadsWorshipPlayer;

var fixture = new SyntheticWaveFiles();
try
{
    var first = fixture.Create("first.wav", 0.2f, 0.2f);
    var second = fixture.Create("second.wav", 0.8f, 0.8f);
    var intro = fixture.Create("intro.wav", 0.05f, 0.8f);
    await VerifyCrossfade(first, second);
    VerifyStopAndRestart(first);
    VerifyIntroLoop(intro);
    Console.WriteLine("OK: crossfade, troca rápida, fade-out, reinício e loop após 10 s.");
}
finally
{
    fixture.Dispose();
}

static async Task VerifyCrossfade(string first, string second)
{
    using var channel = new LoopingPadChannel(1000);
    channel.Load(first);
    channel.Start();
    var start = Render(channel, 100);
    AssertNear(start, 0.15f, 0.02f, "volume inicial");
    await channel.TransitionToAsync(second, 1);
    var beginning = Render(channel, 100);
    for (var index = 0; index < 8; index++)
        Render(channel, 100);
    var end = Render(channel, 100);
    if (beginning < 0.15f || end < 0.5f || !channel.IsAudible)
        throw new InvalidOperationException($"Crossfade {beginning:F2}->{end:F2}; esperado áudio contínuo e novo tom audível.");
    await channel.TransitionToAsync(first, 1);
    await channel.TransitionToAsync(second, 1);
    if (Render(channel, 100) <= 0)
        throw new InvalidOperationException("Troca rápida causou silêncio; esperado áudio contínuo.");
}

static void VerifyStopAndRestart(string path)
{
    using var channel = new LoopingPadChannel(1000);
    channel.Load(path);
    channel.Start();
    channel.FadeOut();
    for (var index = 0; index < 31; index++)
        Render(channel, 100);
    if (channel.IsAudible)
        throw new InvalidOperationException("Fade-out não terminou em 3 s; esperado pad parado.");
    channel.Start();
    AssertNear(Render(channel, 100), 0.15f, 0.02f, "reinício");
}

static void VerifyIntroLoop(string path)
{
    using var channel = new LoopingPadChannel(1000);
    channel.Load(path);
    channel.Start();
    for (var index = 0; index < 112; index++)
        Render(channel, 100);
    var afterLoop = Render(channel, 100);
    if (afterLoop < 0.45f)
        throw new InvalidOperationException($"Loop retornou à introdução baixa: {afterLoop:F2}; esperado trecho após 10 s.");
}

static float Render(LoopingPadChannel channel, int frames)
{
    var buffer = new float[frames * 2];
    channel.Read(buffer);
    return buffer[buffer.Length / 2];
}

static void AssertNear(float actual, float expected, float tolerance, string label)
{
    if (Math.Abs(actual - expected) > tolerance)
        throw new InvalidOperationException($"{label}: {actual:F3}; esperado {expected:F3} ± {tolerance:F3}.");
}

internal sealed class SyntheticWaveFiles : IDisposable
{
    private readonly string _folder = Path.Combine(Path.GetTempPath(), "PadsWorshipTests-" + Guid.NewGuid());

    public string Create(string name, float intro, float sustained)
    {
        Directory.CreateDirectory(_folder);
        var path = Path.Combine(_folder, name);
        using var writer = new WaveFileWriter(path, WaveFormat.CreateIeeeFloatWaveFormat(1000, 2));
        var samples = new float[11000 * 2];
        for (var frame = 0; frame < 11000; frame++)
            samples[frame * 2] = samples[frame * 2 + 1] = frame < 10000 ? intro : sustained;
        writer.WriteSamples(samples, 0, samples.Length);
        return path;
    }

    public void Dispose()
    {
        if (Directory.Exists(_folder))
            Directory.Delete(_folder, recursive: true);
    }
}
