#pragma once
#include <JuceHeader.h>
#include "PadCatalog.h"
#include "PadLayer.h"
#include "DrumSampleBank.h"
#include "DrumPlayback.h"
#include "DrumKeyboardCapture.h"
#include "LoopTiming.h"
#include <array>
#include <atomic>

namespace pads
{
class RemoteLink;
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
    /** Shows the latest operation in the footer; e.g. reportStatus("Kit exportado"). */
    void reportStatus(const juce::String& message);
    juce::TimeSliceThread& getReaderThread();
    int getBlockSize() const;
    double getHostRate() const;
    /** Reads a block label; e.g. getDrumSample(0). */
    DrumSample getDrumSample(int slot) const;
    /** Imports one selected sound; e.g. assignDrumSample(0, kick, error). */
    bool assignDrumSample(int slot, const juce::File& file, juce::String& error);
    /** Clears one block while preserving source audio; e.g. removeDrumSample(0). */
    bool removeDrumSample(int slot);
    /** Creates a shareable kit with selected sounds; e.g. exportDrumKit(zip, error). */
    bool exportDrumKit(const juce::File& zip, juce::String& error) const;
    /** Restores a shareable kit; e.g. importDrumKit(zip, error). */
    bool importDrumKit(const juce::File& zip, juce::String& error);
    /** Starts a drum sample from zero; e.g. triggerDrum(0). */
    void triggerDrum(int slot);
    /** Sets one block's repeat assignment; e.g. setDrumLoop(0, true). */
    bool setDrumLoop(int slot, bool enabled);
    /** Corrects the detected BPM for one loop; e.g. setDrumOriginalBpm(5, 108). */
    bool setDrumOriginalBpm(int slot, float bpm);
    /** Arms or locks all drums; e.g. setDrumArmed(false). */
    void setDrumArmed(bool enabled);
    /** Reads the safety lock; e.g. isDrumArmed(). */
    bool isDrumArmed() const;
    /** Reports whether a block should glow; e.g. isDrumPlaying(0). */
    bool isDrumPlaying(int slot) const;
    /** Reports remote controls to the phone bridge; e.g. remoteSnapshot(). */
    juce::var remoteSnapshot() const;
    /** Queues a validated phone command off the audio thread; e.g. enqueueRemoteCommand(json). */
    void enqueueRemoteCommand(const juce::var& command);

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
    DrumSampleBank drumBank;
    DrumPlayback drumPlayback;
    WindowsDrumKeySource drumKeys;
    DrumKeyboardCapture drumCapture;
    std::array<std::atomic<float>*, 4> gainParameters {};
    std::atomic<float>* drumGainParameter = nullptr;
    std::array<std::atomic<uint32_t>, DrumSampleBank::slotCount> pendingDrumTriggers {};
    std::array<std::atomic<bool>, DrumSampleBank::slotCount> pendingLoopLaunch {};
    std::array<std::atomic<uint64_t>, 4> loadVersions {};
    std::array<int, 4> lastFamilies { -1, -1, -1, -1 };
    std::array<bool, 4> lastPlay { false, false, false, false };
    int lastTone = -1;
    std::atomic<double> hostRate { 44100 };
    std::atomic<int> blockSize { 512 };
    std::atomic<bool> prepared { false };
    std::atomic<bool> reloadNeeded { false };
    std::atomic<float> notebookVolume { 1.0f };
    std::atomic<double> hostBpm { 0.0 };
    std::unique_ptr<RemoteLink> remoteLink;
    mutable std::mutex remoteMutex;
    std::vector<juce::var> remoteCommands;
    juce::SmoothedValue<float> notebookGainSmoother;
    uint32_t lastVolumePoll = 0;
    mutable std::mutex statusMutex;
    juce::String statusMessage;

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout(const Catalog& catalog);
    void timerCallback() override;
    void requestLoad(int slot, int family, int tone);
    int parameterIndex(const juce::String& id) const;
    bool parameterEnabled(const juce::String& id) const;
    void loadDrumSounds();
    std::array<int, DrumSampleBank::slotCount> dispatchDrumTriggers(
        const HostLoopClock& clock, int blockSamples);
    void queueLoopLaunch(int slot, uint32_t presses);
    void launchPendingLoops(const HostLoopClock& clock, int blockSamples,
        std::array<int, DrumSampleBank::slotCount>& offsets);
    bool canAlignLoop(const DrumSample& sample, const HostLoopClock& clock) const;
    void clearDrumTriggers();
    HostLoopClock currentHostClock() const;
    void refreshNotebookVolume();
    void dispatchRemoteCommands();
    void applyRemoteCommand(const juce::var& command);
    void setRemoteParameter(const juce::String& id, float value);
    juce::var remoteLayerSnapshot(int slot) const;
    juce::var remoteDrumSnapshot(int slot) const;
};
}
