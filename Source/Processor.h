#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "Engine.h"
#include <map>

struct Capture
{
    juce::AudioBuffer<float> audio;           // stereo
    std::vector<float> mono;
    std::vector<juce::Range<double>> words;
    std::vector<float> peaks;                 // one value per 256 samples
    double sr = 44100, bpm = 140, ppq = 0;    // ppq = song position of the first sample
    int beatsPerBar = 4;
    double beatsPerBarQ = 4;                  // bar length in quarter notes
    double seconds() const { return audio.getNumSamples() / sr; }
    void analyse();
};

struct Playlist                               // everything the audio thread needs, swapped in one go
{
    std::shared_ptr<const Capture> cap;
    std::vector<std::shared_ptr<brush::Clip>> clips;
    std::vector<juce::Range<juce::int64>> holes;   // where a painted word replaces the original
    float dryAt (juce::int64 pos) const;
};

class VoxProcessor : public juce::AudioProcessor, public juce::ChangeBroadcaster, private juce::Thread
{
public:
    static constexpr double maxSeconds = 180.0;
    enum State { idle, armed, recording };

    VoxProcessor();
    ~VoxProcessor() override;

    // message thread
    void arm();
    void stopCapture();
    void poll();                                        // finishes a capture the audio thread has ended
    void play (double fromSeconds, int soloId = -1);
    void stopPlay()                          { previewing = false; }
    bool isPlaying() const                   { return previewing; }
    double playhead() const                  { return previewPos.load() / currentRate(); }
    double songHead() const                  { return liveHead.load(); }
    State getState() const                   { return (State) state.load(); }
    double recordedSeconds() const           { return recPos.load() / recRate; }
    std::shared_ptr<const Capture> capture() const;
    void setCapture (std::shared_ptr<Capture>);
    bool isRendering() const                 { return pending.load() > 0; }
    double hostBpm() const                   { return bpm.load(); }
    double currentRate() const               { return rate.load(); }

    std::vector<brush::Region> regions() const;
    void setRegions (std::vector<brush::Region>, bool undoable);
    void undo(); void redo();
    bool canUndo() const { return ! undoStack.empty(); }
    bool canRedo() const { return ! redoStack.empty(); }
    int nextId() { return ++lastId; }
    std::array<std::array<float, 4>, brush::numFx> defaults;
    std::array<bool, brush::numFx> defaultReplace;

    // fx = -1 exports the vocal itself, with gaps where words were replaced
    juce::File exportStem (int fx, const juce::File& folder);
    juce::File newExportFolder() const;
    double exportBar() const;
    void renderNow();                                   // renders on the calling thread

    std::atomic<bool> live { false };
    std::atomic<float> recLevel { 0 };
    std::vector<float> recPeaks;                        // written while recording, read by the display
    std::atomic<int> recPeakCount { 0 };

    void prepareToPlay (double, int) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "DKC LAB Vox Effect"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

private:
    void run() override;
    std::shared_ptr<Playlist> build();
    void publish (std::shared_ptr<Playlist>);
    void requestRender();
    void matchRate();

    mutable juce::CriticalSection model;                // capture, regions, saved audio
    juce::CriticalSection renderLock;                   // one renderer at a time
    std::shared_ptr<const Capture> cap;
    std::vector<brush::Region> regs;
    std::vector<std::vector<brush::Region>> undoStack, redoStack;
    juce::MemoryBlock savedAudio;                       // FLAC copy of the capture for the project file
    std::map<juce::String, std::shared_ptr<brush::Clip>> cache;
    std::atomic<int> lastId { 0 }, pending { 0 };

    juce::SpinLock swap;
    std::shared_ptr<Playlist> list;

    std::atomic<double> rate { 44100 }, bpm { 140 }, liveHead { -1 };
    std::atomic<int> state { idle };
    std::atomic<bool> previewing { false };
    std::atomic<juce::int64> previewPos { 0 };
    std::atomic<int> solo { -1 };

    juce::AudioBuffer<float> rec;
    std::atomic<int> recPos { 0 };
    double recRate = 44100, recBpm = 140, recPpq = 0, expectPpq = 0, recBarQ = 4;
    int recBeats = 4; bool recHost = false; float peakHold = 0; int peakFill = 0;
    std::atomic<bool> captureDone { false };
    juce::int64 livePos = -1;
};
