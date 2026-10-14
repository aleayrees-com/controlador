using System.Windows.Threading;

namespace PadsWorshipPlayer;

internal sealed record ChannelAudioRequest(string? FilePath, double Volume);

internal sealed class AudioEngineHost : IDisposable
{
    private readonly TaskCompletionSource<AudioEngineHost> _ready =
        new(TaskCreationOptions.RunContinuationsAsynchronously);
    private readonly TaskCompletionSource _closedCompletion =
        new(TaskCreationOptions.RunContinuationsAsynchronously);
    private readonly AudioOutputChoice _output;
    private readonly ChannelAudioRequest[] _requests;
    private PadAudioEngine? _engine;
    private Dispatcher? _audioDispatcher;
    private int _closed;

    private AudioEngineHost(AudioOutputChoice output, ChannelAudioRequest[] requests)
    {
        _output = output;
        _requests = requests;
    }

    public event Action<string>? Faulted;
    public bool IsAudible => _engine?.IsAudible == true;
    public string? FaultMessage => _engine?.FaultMessage;
    public Task WhenClosed => _closedCompletion.Task;
    public string? InitialPath(int index) => _requests[index].FilePath;

    public static Task<AudioEngineHost> OpenAsync(AudioOutputChoice output, ChannelAudioRequest[] requests)
    {
        var host = new AudioEngineHost(output, requests);
        var thread = new Thread(host.Run) { IsBackground = true, Name = $"Pads audio: {output.Label}" };
        thread.SetApartmentState(ApartmentState.STA);
        thread.Start();
        return host._ready.Task;
    }

    private void Run()
    {
        _audioDispatcher = Dispatcher.CurrentDispatcher;
        SynchronizationContext.SetSynchronizationContext(new DispatcherSynchronizationContext(_audioDispatcher));
        try
        {
            InitializeEngine();
            _ready.TrySetResult(this);
            if (Volatile.Read(ref _closed) == 1)
                _audioDispatcher.BeginInvokeShutdown(DispatcherPriority.Normal);
            Dispatcher.Run();
        }
        catch (Exception error)
        {
            _ready.TrySetException(error);
        }
        finally
        {
            ShutdownEngine();
        }
    }

    private void InitializeEngine()
    {
        _engine = PadAudioEngine.Open(_output);
        for (var index = 0; index < _requests.Length; index++)
        {
            _engine.Load(index, _requests[index].FilePath);
            _engine.SetVolume(index, _requests[index].Volume);
        }
        _engine.Faulted += reason => Faulted?.Invoke(reason);
    }

    private void ShutdownEngine()
    {
        try { _engine?.Dispose(); }
        catch (Exception error)
        {
            try { Faulted?.Invoke($"Falha ao liberar {_output.Label}: {error.Message}"); }
            catch (Exception) { /* Evita interromper a finalizacao do host por falha da interface. */ }
        }
        _closedCompletion.TrySetResult();
    }

    public void Load(int index, string? path, double position = 0) => _engine!.Load(index, path, position);
    public Task TransitionToAsync(int index, string? path, double seconds) =>
        _engine!.TransitionToAsync(index, path, seconds);
    public void Start(int index) => _engine!.Start(index);
    public void FadeOut(int index) => _engine!.FadeOut(index);
    public void SetVolume(int index, double volume) => _engine!.SetVolume(index, volume);
    public double Position(int index) => _engine!.Position(index);

    public void Dispose()
    {
        if (Interlocked.Exchange(ref _closed, 1) == 0)
            _audioDispatcher?.BeginInvokeShutdown(DispatcherPriority.Normal);
    }
}
