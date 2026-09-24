using NAudio.CoreAudioApi;

namespace PadsWorshipPlayer;

internal sealed class WindowsMasterVolumeFollower : IDisposable
{
    private readonly AudioOutputChoice _output;
    private readonly Action<float> _setGain;
    private readonly Thread _thread;
    private bool _stopped;

    public WindowsMasterVolumeFollower(AudioOutputChoice output, Action<float> setGain)
    {
        _output = output;
        _setGain = setGain;
        _thread = new Thread(Follow) { IsBackground = true, Name = "Pads: volume Windows" };
        _thread.Start();
    }

    private void Follow()
    {
        while (!Volatile.Read(ref _stopped))
        {
            try { RefreshGain(); }
            catch (Exception) { _setGain(1); /* Sem endpoint padrão, mantém a saída utilizável. */ }
            Thread.Sleep(250);
        }
    }

    private void RefreshGain()
    {
        using var devices = new MMDeviceEnumerator();
        using var endpoint = devices.GetDefaultAudioEndpoint(DataFlow.Render, Role.Multimedia);
        if (!_output.IsAsio && _output.Id == endpoint.ID)
        {
            _setGain(1); // O mixer do Windows já aplica este volume à própria saída.
            return;
        }
        var volume = endpoint.AudioEndpointVolume;
        _setGain(volume.Mute ? 0 : volume.MasterVolumeLevelScalar);
    }

    public void Dispose() => Volatile.Write(ref _stopped, true);
}
