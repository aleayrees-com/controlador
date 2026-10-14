using NAudio.Wave;
using NAudio.Wave.SampleProviders;

namespace PadsWorshipPlayer;

internal sealed class LoopingPadChannel(int sampleRate) : ISampleProvider, IDisposable
{
    private const double StopFadeSeconds = 3;
    private readonly object _sync = new();
    private readonly List<PadVoice> _voices = [];
    private PadVoice? _stoppedVoice;
    private float[] _scratch = [];
    private string? _selectedPath;
    private float _volume = 0.75f;
    private int _selectionVersion;
    private bool _playing;
    private bool _stopping;

    public WaveFormat WaveFormat { get; } = WaveFormat.CreateIeeeFloatWaveFormat(sampleRate, 2);
    public bool IsAudible { get { lock (_sync) return _playing; } }
    public double Position { get { lock (_sync) return _voices.LastOrDefault()?.Position ?? 0; } }

    public void Load(string? path, double position = 0)
    {
        var prepared = path is null ? null : PadVoice.Open(path, sampleRate, position);
        lock (_sync)
        {
            _selectionVersion++;
            foreach (var voice in _voices)
                voice.Dispose();
            _voices.Clear();
            _stoppedVoice?.Dispose();
            _stoppedVoice = prepared;
            _selectedPath = path;
            _playing = false;
            _stopping = false;
        }
    }

    public async Task TransitionToAsync(string? path, double seconds)
    {
        if (path is null)
            throw new InvalidOperationException("Tom sem MP3: valor nulo; esperado arquivo da família e do tom selecionados.");
        int version;
        lock (_sync)
            version = ++_selectionVersion;
        var prepared = await Task.Run(() => PadVoice.Open(path, sampleRate, 10));
        lock (_sync)
            InstallPreparedVoice(prepared, path, version, seconds);
    }

    private void InstallPreparedVoice(PadVoice voice, string path, int version, double seconds)
    {
        if (version != _selectionVersion)
        {
            voice.Dispose();
            return;
        }
        _selectedPath = path;
        if (!_playing || _stopping)
        {
            voice.SeekToStart();
            _stoppedVoice?.Dispose();
            _stoppedVoice = voice;
            return;
        }
        BeginCrossfade(voice, seconds);
    }

    private void BeginCrossfade(PadVoice incoming, double seconds)
    {
        var frames = Math.Max(1, (int)(Math.Clamp(seconds, 1, 10) * sampleRate));
        foreach (var voice in _voices)
            voice.RampTo(0, frames);
        if (_voices.Count >= 6)
        {
            var quietest = _voices.MinBy(voice => voice.Gain)!;
            _voices.Remove(quietest);
            quietest.Dispose();
        }
        incoming.SetGain(0);
        incoming.RampTo(1, frames);
        _voices.Add(incoming);
    }

    public void SetVolume(double volume)
    {
        lock (_sync)
            _volume = (float)Math.Clamp(volume, 0, 1);
    }

    public void Start()
    {
        lock (_sync)
        {
            if (_playing && !_stopping)
                return;
            if (_playing)
            {
                ResumeDuringStop();
                return;
            }
            if (_stoppedVoice is null)
                throw new InvalidOperationException($"Pad sem MP3 selecionado: {_selectedPath ?? "nulo"}; esperado arquivo válido.");
            _stoppedVoice.SetGain(1);
            _voices.Add(_stoppedVoice);
            _stoppedVoice = null;
            _playing = true;
            _stopping = false;
        }
    }

    private void ResumeDuringStop()
    {
        _stopping = false;
        var preferred = _stoppedVoice ?? _voices.LastOrDefault();
        if (preferred is null)
            return;
        if (_stoppedVoice is not null)
        {
            preferred.SetGain(0);
            _voices.Add(preferred);
            _stoppedVoice = null;
        }
        var frames = Math.Max(1, sampleRate);
        foreach (var voice in _voices)
            voice.RampTo(ReferenceEquals(voice, preferred) ? 1 : 0, frames);
    }

    public void FadeOut()
    {
        lock (_sync)
        {
            if (!_playing || _stopping)
                return;
            _stopping = true;
            var frames = (int)(StopFadeSeconds * sampleRate);
            foreach (var voice in _voices)
                voice.RampTo(0, frames);
        }
    }

    public int Read(Span<float> buffer)
    {
        lock (_sync)
        {
            buffer.Clear();
            if (!_playing)
                return buffer.Length;
            if (_scratch.Length < buffer.Length)
                _scratch = new float[buffer.Length];
            foreach (var voice in _voices)
                MixVoice(voice, buffer);
            RemoveSilentVoices();
            return buffer.Length;
        }
    }

    private void MixVoice(PadVoice voice, Span<float> output)
    {
        var samples = voice.Read(_scratch.AsSpan(0, output.Length));
        for (var frame = 0; frame < samples / 2; frame++)
        {
            var gain = voice.AdvanceGain() * _volume;
            output[frame * 2] += _scratch[frame * 2] * gain;
            output[frame * 2 + 1] += _scratch[frame * 2 + 1] * gain;
        }
    }

    private void RemoveSilentVoices()
    {
        for (var index = _voices.Count - 1; index >= 0; index--)
        {
            var voice = _voices[index];
            if (!voice.IsSilent)
                continue;
            _voices.RemoveAt(index);
            if (_stopping && _stoppedVoice is null && voice.Path == _selectedPath)
            {
                voice.SeekToStart();
                _stoppedVoice = voice;
            }
            else
                voice.Dispose();
        }
        if (_stopping && _voices.Count == 0)
        {
            _playing = false;
            _stopping = false;
        }
    }

    public void Dispose()
    {
        lock (_sync)
        {
            _selectionVersion++;
            _playing = false;
            foreach (var voice in _voices)
                voice.Dispose();
            _voices.Clear();
            _stoppedVoice?.Dispose();
            _stoppedVoice = null;
        }
    }
}

internal sealed class LoopingFileSamples(AudioFileReader reader, double loopStartSeconds) : ISampleProvider
{
    public WaveFormat WaveFormat => reader.WaveFormat;

    public int Read(Span<float> buffer)
    {
        var filled = 0;
        var retries = 0;
        while (filled < buffer.Length && retries < 2)
        {
            var read = reader.Read(buffer[filled..]);
            if (read > 0)
            {
                filled += read;
                retries = 0;
                continue;
            }
            var start = Math.Min(loopStartSeconds, Math.Max(0, reader.TotalTime.TotalSeconds - 0.5));
            reader.CurrentTime = TimeSpan.FromSeconds(start);
            retries++;
        }
        return filled;
    }
}
