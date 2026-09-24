using NAudio.Wave;
using NAudio.Wave.SampleProviders;

namespace PadsWorshipPlayer;

internal sealed class LoopingPadChannel(int sampleRate) : ISampleProvider, IDisposable
{
    private const double LoopStartSeconds = 10;
    private const double FadeSeconds = 3;
    private readonly object _sync = new();
    private AudioFileReader? _reader;
    private ISampleProvider? _source;
    private float _volume = 0.75f;
    private float _fadeFactor = 1;
    private int _fadeFramesLeft;
    private bool _playing;

    public WaveFormat WaveFormat { get; } = WaveFormat.CreateIeeeFloatWaveFormat(sampleRate, 2);
    public bool IsAudible { get { lock (_sync) return _playing; } }
    public double Position { get { lock (_sync) return _reader?.CurrentTime.TotalSeconds ?? 0; } }

    public void Load(string? path, double position = 0)
    {
        lock (_sync)
        {
            _playing = false;
            _source = null;
            _reader?.Dispose();
            _reader = path is null ? null : new AudioFileReader(path);
            if (_reader is not null)
                _reader.CurrentTime = TimeSpan.FromSeconds(Math.Clamp(position, 0, Math.Max(0, _reader.TotalTime.TotalSeconds - 0.5)));
            _fadeFactor = 1;
            _fadeFramesLeft = 0;
        }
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
            if (_reader is null)
                throw new InvalidOperationException("Pad sem áudio MP3 selecionado; esperado arquivo para o tom e tipo atuais.");
            _source ??= CreateSource(_reader);
            _fadeFramesLeft = 0;
            _fadeFactor = 1;
            _playing = true;
        }
    }

    public void FadeOut()
    {
        lock (_sync)
            if (_playing && _fadeFramesLeft == 0)
                _fadeFramesLeft = (int)(FadeSeconds * WaveFormat.SampleRate);
    }

    public int Read(Span<float> buffer)
    {
        lock (_sync)
        {
            buffer.Clear();
            if (!_playing || _source is null)
                return buffer.Length;
            var read = _source.Read(buffer);
            ApplyGain(buffer[..read]);
            return buffer.Length;
        }
    }

    private ISampleProvider CreateSource(AudioFileReader reader)
    {
        ISampleProvider source = new LoopingFileSamples(reader, LoopStartSeconds);
        if (reader.WaveFormat.Channels == 1)
            source = new MonoToStereoSampleProvider(source);
        if (source.WaveFormat.Channels != 2)
            throw new InvalidOperationException($"MP3 com {reader.WaveFormat.Channels} canais; esperado mono ou estéreo.");
        return source.WaveFormat.SampleRate == WaveFormat.SampleRate
            ? source : new WdlResamplingSampleProvider(source, WaveFormat.SampleRate);
    }

    private void ApplyGain(Span<float> buffer)
    {
        for (var frame = 0; frame < buffer.Length / 2; frame++)
        {
            var gain = _volume * _fadeFactor;
            buffer[frame * 2] *= gain;
            buffer[frame * 2 + 1] *= gain;
            AdvanceFade();
        }
    }

    private void AdvanceFade()
    {
        if (_fadeFramesLeft == 0)
            return;
        _fadeFactor *= (float)(_fadeFramesLeft - 1) / _fadeFramesLeft;
        if (--_fadeFramesLeft > 0)
            return;
        _playing = false;
        _source = null;
        _reader!.CurrentTime = TimeSpan.Zero;
        _fadeFactor = 1;
    }

    public void Dispose()
    {
        lock (_sync)
        {
            _playing = false;
            _source = null;
            _reader?.Dispose();
            _reader = null;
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
