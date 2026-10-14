using NAudio.CoreAudioApi;
using NAudio.Wave;
using NAudio.Wave.SampleProviders;

namespace PadsWorshipPlayer;

internal sealed class PadAudioEngine : IDisposable
{
    private readonly LoopingPadChannel[] _channels;
    private readonly MixingSampleProvider _mixer;
    private readonly MasterGainSampleProvider _masterGain;
    private WindowsMasterVolumeFollower? _volumeFollower;
    private WasapiPlayer? _windowsOutput;
    private AsioDevice? _asioOutput;
    private bool _disposed;
    private string? _faultMessage;

    private PadAudioEngine(int sampleRate)
    {
        _channels = Enumerable.Range(0, 4).Select(_ => new LoopingPadChannel(sampleRate)).ToArray();
        _mixer = new MixingSampleProvider(_channels) { ReadFully = true };
        _masterGain = new MasterGainSampleProvider(_mixer);
    }

    public event Action<string>? Faulted;
    public bool IsAudible => _channels.Any(channel => channel.IsAudible);
    public string? FaultMessage => _faultMessage;

    public static PadAudioEngine Open(AudioOutputChoice choice)
    {
        return choice.IsAsio ? OpenAsio(choice) : OpenWindows(choice);
    }

    private static PadAudioEngine OpenWindows(AudioOutputChoice choice)
    {
        using var devices = new MMDeviceEnumerator();
        var endpoint = choice.Id == AudioOutputChoice.DefaultId
            ? devices.GetDefaultAudioEndpoint(DataFlow.Render, Role.Multimedia)
            : devices.GetDevice(choice.Id);
        using var audioClient = endpoint.CreateAudioClient();
        var engine = new PadAudioEngine(audioClient.MixFormat.SampleRate);
        try
        {
            engine._windowsOutput = new WasapiPlayerBuilder()
                .WithDevice(endpoint).WithSharedMode().WithEventSync().WithLatency(100).Build();
            engine._windowsOutput.PlaybackStopped += (_, result) => engine.ReportFault(result.Exception);
            engine._windowsOutput.Init(engine._masterGain.ToWaveProvider());
            engine._windowsOutput.Play();
            if (choice.Id != AudioOutputChoice.DefaultId)
                engine._volumeFollower = new WindowsMasterVolumeFollower(choice, engine._masterGain.SetGain);
            return engine;
        }
        catch
        {
            engine.Dispose();
            throw;
        }
    }

    private static PadAudioEngine OpenAsio(AudioOutputChoice choice)
    {
        var driverName = choice.AsioDriverName;
        if (driverName is null)
            throw new InvalidOperationException("ReaRoute ASIO não instalado; esperado o componente opcional ReaRoute na instalação do REAPER.");
        var asio = AsioDevice.Open(driverName);
        var rate = Convert.ToInt32(asio.CurrentSampleRate);
        if (rate <= 0)
        {
            asio.Dispose();
            throw new InvalidOperationException($"Driver ASIO {driverName} informou frequência {rate} Hz; esperado valor positivo com a placa disponível.");
        }
        var engine = new PadAudioEngine(rate);
        engine._asioOutput = asio;
        try
        {
            asio.Stopped += (_, result) => engine.ReportFault(result.Exception);
            asio.InitPlayback(new AsioPlaybackOptions
            {
                Source = engine._masterGain.ToWaveProvider(),
                OutputChannels = [0, 1],
                AutoStopOnEndOfStream = false
            });
            asio.Start();
            engine._volumeFollower = new WindowsMasterVolumeFollower(choice, engine._masterGain.SetGain);
            return engine;
        }
        catch
        {
            engine.Dispose();
            throw;
        }
    }

    public void Load(int index, string? path, double position = 0) => _channels[index].Load(path, position);
    public Task TransitionToAsync(int index, string? path, double seconds) =>
        _channels[index].TransitionToAsync(path, seconds);
    public void Start(int index) => _channels[index].Start();
    public void FadeOut(int index) => _channels[index].FadeOut();
    public void SetVolume(int index, double volume) => _channels[index].SetVolume(volume);
    public double Position(int index) => _channels[index].Position;

    private void ReportFault(Exception? error)
    {
        if (_disposed)
            return;
        _faultMessage = error?.Message ?? "dispositivo interrompido; selecione a saída novamente";
        Faulted?.Invoke(_faultMessage);
    }

    public void Dispose()
    {
        if (_disposed)
            return;
        _disposed = true;
        _volumeFollower?.Dispose();
        _windowsOutput?.Stop();
        _asioOutput?.Stop();
        _windowsOutput?.Dispose();
        _asioOutput?.Dispose();
        foreach (var channel in _channels)
            channel.Dispose();
    }
}
