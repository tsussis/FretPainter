#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "model/Song.h"
#include "dsp/GuitarEngine.h"
#include "dsp/AmpSim.h"

class FretPainterProcessor : public juce::AudioProcessor,
                             private juce::Timer
{
public:
    FretPainterProcessor();
    ~FretPainterProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "FretPainter"; }
    bool acceptsMidi() const override  { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 4.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // ---- used by the editor (message thread only) -------------------------
    const fp::Song& getSong() const noexcept { return editSong; }
    void setSong (const fp::Song& s);
    void pushUndo();
    bool undo();
    bool redo();
    bool canUndo() const noexcept { return ! undoStack.empty(); }
    bool canRedo() const noexcept { return ! redoStack.empty(); }

    void audition (const fp::AuditionMessage& m) { auditionQueue.push (m); }

    void   setInternalPlaying (bool shouldPlay, double fromBeat);
    bool   isInternalPlaying() const noexcept { return internalPlaying.load(); }
    bool   isHostPlaying() const noexcept     { return hostPlaying.load(); }
    double getCurrentBpm() const noexcept     { return currentBpm.load(); }
    bool   hasHostTempo() const noexcept      { return hostTempoKnown.load(); }
    void   setInternalBpm (double bpm)        { internalBpm = juce::jlimit (30.0, 300.0, bpm); }

    fp::GuitarEngine& getEngine() noexcept { return engine; }
    juce::AudioProcessorValueTreeState apvts;

    // remembered editor state, saved with the project
    juce::ValueTree uiState { "UI" };

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void publishSong();
    void timerCallback() override;

    fp::Song editSong;
    std::vector<fp::Song> undoStack, redoStack;

    juce::SpinLock songLock;
    std::shared_ptr<const fp::Song> liveSong, audioSong;
    std::vector<std::shared_ptr<const fp::Song>> retired;

    fp::GuitarEngine engine;
    fp::AmpSim amp;
    fp::AuditionQueue auditionQueue;

    std::atomic<bool>   internalPlaying { false }, hostPlaying { false }, hostTempoKnown { false };
    std::atomic<double> internalPpq { 0.0 }, internalBpm { 120.0 }, currentBpm { 120.0 };

    std::atomic<float>* pGain {}, *pBass {}, *pMids {}, *pTreble {}, *pEcho {}, *pReverb {}, *pMaster {},
                       *pPickup {}, *pGuitar {}, *pSound {}, *pTone {}, *pHumanize {}, *pSustain {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FretPainterProcessor)
};
