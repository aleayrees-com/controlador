using NAudio.Wave;
using NAudio.Wave.SampleProviders;

namespace PadsWorshipPlayer;

internal sealed class MasterGainSampleProvider(ISampleProvider source) : ISampleProvider
{
    private float _gain = 1;

    public WaveFormat WaveFormat => source.WaveFormat;

    public void SetGain(float gain) => Volatile.Write(ref _gain, Math.Clamp(gain, 0, 1));

    public int Read(Span<float> buffer)
    {
        var count = source.Read(buffer);
        var gain = Volatile.Read(ref _gain);
        for (var index = 0; index < count; index++)
            buffer[index] *= gain;
        return count;
    }
}
