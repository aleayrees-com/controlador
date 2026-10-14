#pragma once
#include <JuceHeader.h>
#include "PadCatalog.h"
#include "PadLayer.h"
#include <array>
#include <atomic>

namespace pads
{
class PadsWorshipProcessor final : public juce::AudioProcessor, private juce::Timer
{
    Catalog catalog;
public:
    PadsWorshipProcessor();
    ~PadsWorshipProcessor() override;
    juce::AudioProcessorValueTreeState parameters;
    const Catalog& getCatalog() const;
    juce::String getStatus() const;
    void stopAll();
    bool isLoadCurrent(int slot, uint64_t version) const;
    void installLoaded(int slot, uint64_t version, std::unique_ptr<PlaybackVoice> voice);
    void reportLoadError(const juce::String& message);
    juce::TimeSliceThread& getReaderThread();
    int getBlockSize() const;
    double getHostRate() const;

    const juce::String getName() const override;
    bool acceptsMidi() const override;
    bool producesMidi() const override;
    bool isMidiEffect() const override;
    double getTailLengthSeconds() const override;
    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram(int index) override;
    const juce::String getProgramName(int index) override;
    void changeProgramName(int index, const juce::String& name) override;
    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) override;
    bool hasEditor() const override;
    juce::AudioProcessorEditor* createEditor() override;
    void getStateInformation(juce::MemoryBlock& data) override;
    void setStateInformation(const void* data, int size) override;

private:
    juce::TimeSliceThread readerThread { "Pads MP3 buffer" };
    juce::ThreadPool loadPool { 2 };
    std::array<Layer, 4> layers;
    std::array<std::atomic<float>*, 4> gainParameters {};
    std::array<std::atomic<uint64_t>, 4> loadVersions {};
    std::array<int, 4> lastFamilies { -1, -1, -1, -1 };
    std::array<bool, 4> lastPlay { false, false, false, false };
    int lastTone = -1;
    std::atomic<double> hostRate { 44100 };
    std::atomic<int> blockSize { 512 };
    std::atomic<bool> prepared { false };
    std::atomic<bool> reloadNeeded { false };
    mutable std::mutex statusMutex;
    juce::String statusMessage;

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout(const Catalog& catalog);
    void timerCallback() override;
    void requestLoad(int slot, int family, int tone);
    int parameterIndex(const juce::String& id) const;
    bool parameterEnabled(const juce::String& id) const;
};
}
