#include "DrumTempo.h"
#if JUCE_WINDOWS
#define NOMINMAX
#include <Windows.h>
#endif
#include <cmath>

namespace pads
{
namespace
{
void locationAnchor() {}

juce::File moduleFolder()
{
#if JUCE_WINDOWS
    HMODULE module = nullptr;
    const auto address = reinterpret_cast<LPCWSTR>(&locationAnchor);
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS
            | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, address, &module))
        return {};
    std::array<wchar_t, MAX_PATH> path {};
    if (GetModuleFileNameW(module, path.data(), static_cast<DWORD>(path.size())) == 0)
        return {};
    return juce::File(juce::String(path.data())).getParentDirectory();
#else
    return {};
#endif
}
}

struct DrumTempo::Api
{
    juce::DynamicLibrary library;
    using Create = void* (__cdecl*)();
    using Destroy = void (__cdecl*)(void*);
    using Configure = int (__cdecl*)(void*, unsigned int);
    using SetTempo = void (__cdecl*)(void*, float);
    using Put = int (__cdecl*)(void*, const float*, unsigned int);
    using Receive = unsigned int (__cdecl*)(void*, float*, unsigned int);
    using Clear = void (__cdecl*)(void*);
    using BpmCreate = void* (__cdecl*)(int, int);
    using BpmDestroy = void (__cdecl*)(void*);
    using BpmPut = void (__cdecl*)(void*, const float*, unsigned int);
    using BpmGet = float (__cdecl*)(void*);
    Create create = nullptr;
    Destroy destroy = nullptr;
    Configure channels = nullptr;
    Configure sampleRate = nullptr;
    SetTempo tempo = nullptr;
    Put put = nullptr;
    Receive receive = nullptr;
    Clear clear = nullptr;
    BpmCreate bpmCreate = nullptr;
    BpmDestroy bpmDestroy = nullptr;
    BpmPut bpmPut = nullptr;
    BpmGet bpmGet = nullptr;

    Api()
    {
        if (!library.open(moduleFolder().getChildFile("SoundTouchDLL.dll").getFullPathName()))
            return;
        create = reinterpret_cast<Create>(library.getFunction("soundtouch_createInstance"));
        destroy = reinterpret_cast<Destroy>(library.getFunction("soundtouch_destroyInstance"));
        channels = reinterpret_cast<Configure>(library.getFunction("soundtouch_setChannels"));
        sampleRate = reinterpret_cast<Configure>(library.getFunction("soundtouch_setSampleRate"));
        tempo = reinterpret_cast<SetTempo>(library.getFunction("soundtouch_setTempo"));
        put = reinterpret_cast<Put>(library.getFunction("soundtouch_putSamples"));
        receive = reinterpret_cast<Receive>(library.getFunction("soundtouch_receiveSamples"));
        clear = reinterpret_cast<Clear>(library.getFunction("soundtouch_clear"));
        bpmCreate = reinterpret_cast<BpmCreate>(library.getFunction("bpm_createInstance"));
        bpmDestroy = reinterpret_cast<BpmDestroy>(library.getFunction("bpm_destroyInstance"));
        bpmPut = reinterpret_cast<BpmPut>(library.getFunction("bpm_putSamples"));
        bpmGet = reinterpret_cast<BpmGet>(library.getFunction("bpm_getBpm"));
    }

    bool valid() const
    {
        return create && destroy && channels && sampleRate && tempo && put
            && receive && clear && bpmCreate && bpmDestroy && bpmPut && bpmGet;
    }
};

DrumTempo::DrumTempo() : api(std::make_unique<Api>())
{
    if (api->valid())
        processor = api->create();
}

DrumTempo::~DrumTempo()
{
    if (processor != nullptr)
        api->destroy(processor);
}

bool DrumTempo::available() const { return processor != nullptr; }

void DrumTempo::prepare(double sampleRate)
{
    if (!available())
        return;
    api->channels(processor, 2);
    api->sampleRate(processor, static_cast<unsigned int>(std::lround(sampleRate)));
    reset();
}

void DrumTempo::reset()
{
    if (available())
        api->clear(processor);
}

void DrumTempo::feed(juce::AudioTransportSource& source)
{
    input.clear();
    source.getNextAudioBlock({ &input, 0, input.getNumSamples() });
    for (int frame = 0; frame < input.getNumSamples(); ++frame)
        for (int channel = 0; channel < 2; ++channel)
            interleavedInput[static_cast<size_t>(frame * 2 + channel)] = input.getSample(channel, frame);
    api->put(processor, interleavedInput.data(), static_cast<unsigned int>(input.getNumSamples()));
}

void DrumTempo::render(juce::AudioTransportSource& source,
    juce::AudioBuffer<float>& output, int samples, double ratio)
{
    output.clear(0, samples);
    if (!available())
        return;
    api->tempo(processor, static_cast<float>(juce::jlimit(0.25, 4.0, ratio)));
    unsigned int written = 0;
    for (int attempt = 0; written < static_cast<unsigned int>(samples) && attempt < 16; ++attempt)
    {
        const auto needed = static_cast<unsigned int>(samples) - written;
        const auto got = api->receive(processor, interleavedOutput.data(), needed);
        for (unsigned int frame = 0; frame < got; ++frame)
            for (int channel = 0; channel < 2; ++channel)
                output.setSample(channel, static_cast<int>(written + frame),
                    interleavedOutput[static_cast<size_t>(frame * 2 + channel)]);
        written += got;
        if (written < static_cast<unsigned int>(samples))
            feed(source);
    }
}

float DrumTempo::detectBpm(const juce::File& file) const
{
    if (!api->valid())
        return 0;
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(file));
    if (reader == nullptr)
        return 0;
    void* detector = api->bpmCreate(2, static_cast<int>(std::lround(reader->sampleRate)));
    if (detector == nullptr)
        return 0;
    juce::AudioBuffer<float> frames(2, 4096);
    std::array<float, 8192> interleaved {};
    const auto limit = std::min(reader->lengthInSamples,
        static_cast<juce::int64>(reader->sampleRate * 40));
    for (juce::int64 position = 0; position < limit; position += 4096)
    {
        const auto count = static_cast<int>(std::min<juce::int64>(4096, limit - position));
        reader->read(&frames, 0, count, position, true, true);
        for (int frame = 0; frame < count; ++frame)
            for (int channel = 0; channel < 2; ++channel)
                interleaved[static_cast<size_t>(frame * 2 + channel)] = frames.getSample(channel, frame);
        api->bpmPut(detector, interleaved.data(), static_cast<unsigned int>(count));
    }
    const auto bpm = api->bpmGet(detector);
    api->bpmDestroy(detector);
    return bpm;
}
}
