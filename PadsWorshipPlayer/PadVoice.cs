using NAudio.Wave;
using NAudio.Wave.SampleProviders;

namespace PadsWorshipPlayer;

internal sealed class PadVoice : IDisposable
{
    private readonly AudioFileReader _reader;
    private readonly int _outputSampleRate;
    private ISampleProvider _source;
    private float _startGain;
    private float _targetGain;
    private int _rampFrames;
    private int _rampPosition;

    private PadVoice(string path, AudioFileReader reader, int outputSampleRate)
    {
        Path = path;
        _reader = reader;
        _outputSampleRate = outputSampleRate;
        _source = CreateSource();
    }

    public string Path { get; }
    public double Position => _reader.CurrentTime.TotalSeconds;
    public float Gain { get; private set; }
    public bool IsSilent => _targetGain == 0 && Gain <= 0 && _rampPosition >= _rampFrames;

    public static PadVoice Open(string path, int outputSampleRate, double position)
    {
        var reader = new AudioFileReader(path);
        try
        {
            reader.CurrentTime = TimeSpan.FromSeconds(Math.Clamp(position, 0, Math.Max(0, reader.TotalTime.TotalSeconds - 0.5)));
            return new PadVoice(path, reader, outputSampleRate);
        }
        catch
        {
            reader.Dispose();
            throw;
        }
    }

    private ISampleProvider CreateSource()
    {
        ISampleProvider source = new LoopingFileSamples(_reader, 10);
        if (_reader.WaveFormat.Channels == 1)
            source = new MonoToStereoSampleProvider(source);
        if (source.WaveFormat.Channels != 2)
            throw new InvalidOperationException($"MP3 {Path} com {_reader.WaveFormat.Channels} canais; esperado mono ou estéreo.");
        return source.WaveFormat.SampleRate == _outputSampleRate
            ? source : new WdlResamplingSampleProvider(source, _outputSampleRate);
    }

    public int Read(Span<float> buffer) => _source.Read(buffer);

    public void SeekToStart()
    {
        _reader.CurrentTime = TimeSpan.Zero;
        _source = CreateSource();
        SetGain(0);
    }

    public void SetGain(float gain)
    {
        Gain = gain;
        _startGain = gain;
        _targetGain = gain;
        _rampFrames = 0;
        _rampPosition = 0;
    }

    public void RampTo(float gain, int frames)
    {
        _startGain = Gain;
        _targetGain = gain;
        _rampFrames = Math.Max(1, frames);
        _rampPosition = 0;
    }

    public float AdvanceGain()
    {
        if (_rampPosition >= _rampFrames)
            return Gain;
        _rampPosition++;
        Gain = _startGain + (_targetGain - _startGain) * _rampPosition / _rampFrames;
        return Gain;
    }

    public void Dispose() => _reader.Dispose();
}
