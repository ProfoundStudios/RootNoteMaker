#pragma once

#include "core/Generator.h"
#include "core/PatternPlayer.h"
#include "core/PianoSynth.h"

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>

#include <array>
#include <atomic>
#include <memory>

namespace ParamIDs
{
inline constexpr const char* key = "key";
inline constexpr const char* scale = "scale";
inline constexpr const char* style = "style";
inline constexpr const char* voicing = "voicing";
inline constexpr const char* bass = "bass";
inline constexpr const char* bars = "bars";
inline constexpr const char* snap = "snap";
inline constexpr const char* hearRoots = "hearRoots";
inline constexpr const char* hearChords = "hearChords";
inline constexpr const char* volume = "volume";
inline constexpr const char* reverb = "reverb";
inline constexpr const char* midiOut = "midiOut";
} // namespace ParamIDs

enum class Lane
{
    roots,
    chords
};

enum class ExportWhat
{
    chords,
    roots,
    both
};

struct ChordLabel
{
    double start, length;
    juce::String name;
};

// What the audio thread plays. Immutable once published.
struct PlaySnapshot
{
    std::vector<rnm::Note> notes;
    int version = 0;
};

// Workflow:
//   1. Enter root notes on the bottom grid (or play them in from a MIDI keyboard).
//   2. The scale is detected (or pick one), and chords are generated for every
//      root in the chosen style. Every style is previewed in the style list.
//   3. Edit the chord notes on the top grid if you like, then drag the MIDI
//      out into FL Studio and load any instrument on it.
// The pattern loops in sync with the host's tempo and position while it plays.
class RootNoteMakerProcessor : public juce::AudioProcessor,
                               public juce::ChangeBroadcaster,
                               private juce::AudioProcessorValueTreeState::Listener,
                               private juce::AsyncUpdater
{
public:
    RootNoteMakerProcessor();
    ~RootNoteMakerProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    using AudioProcessor::processBlock;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 2.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;

    // ---- Model (message thread) ---------------------------------------------
    const std::vector<rnm::Note>& getNotes (Lane lane) const { return lane == Lane::roots ? roots : chordNotes; }
    void setNotes (Lane lane, std::vector<rnm::Note> notes, bool undoable = true);
    void clearLane (Lane lane);
    void generate();                 // rebuild the chords from the roots (drops manual chord edits)
    bool areChordsEdited() const noexcept { return chordsEdited; }

    bool canUndo() const noexcept { return ! undoStack.empty(); }
    bool canRedo() const noexcept { return ! redoStack.empty(); }
    void undo();
    void redo();

    rnm::Key currentKey() const;     // the chosen scale, or the detected one in Auto mode
    bool isAutoScale() const;
    void chooseScale (const rnm::Key& k); // switches to that key and scale (manual)
    const std::vector<rnm::ScaleMatch>& getScaleMatches() const noexcept { return matches; }
    const std::vector<rnm::Progression>& getStylePreviews() const noexcept { return previews; }
    std::vector<ChordLabel> getChordLabels() const;

    double getPatternBeats() const;  // bars x beats per bar
    double getBeatsPerBar() const noexcept { return hostBeatsPerBar.load(); }
    double getSnapBeats() const;

    // ---- Transport ----------------------------------------------------------
    bool isHostPlaying() const noexcept { return hostPlaying.load(); }
    double getHostBpm() const noexcept { return hostBpm.load(); }
    void setPreviewPlaying (bool shouldPlay);
    bool isPreviewPlaying() const noexcept { return previewPlaying.load(); }
    double getPlayPositionBeats() const noexcept { return playPosition.load(); } // in the pattern, -1 if stopped

    void auditionNoteOn (int pitch, int velocity = 100);
    void auditionNoteOff (int pitch);
    void auditionChordAt (double beat); // plays the chord notes sounding at a beat, briefly

    // ---- Capture roots from the host's MIDI -----------------------------------
    // While armed and playing, notes arriving from the host (FL Studio's piano
    // roll or a keyboard) are recorded into the roots lane, on the grid.
    void setCaptureArmed (bool shouldCapture);
    bool isCaptureArmed() const noexcept { return captureArmed.load(); }
    int drainCapturedNotes(); // message thread; returns how many roots were added

    // ---- Export (message thread) --------------------------------------------
    juce::MidiFile buildMidiFile (ExportWhat what) const;
    juce::File writeMidiToTempFile (ExportWhat what) const;
    bool saveMidi (const juce::File& f, ExportWhat what) const;

    static juce::String styleSummary (const rnm::Progression& p);

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void parameterChanged (const juce::String& id, float) override;
    void handleAsyncUpdate() override;
    void rebuild (bool regenerateChords);
    void publishSnapshot();
    void pushUndo();
    int paramIndex (const char* id) const;

    // Model (message thread)
    std::vector<rnm::Note> roots, chordNotes;
    bool chordsEdited = false;
    std::vector<rnm::ScaleMatch> matches;
    std::vector<rnm::Progression> previews;
    struct Snapshot
    {
        std::vector<rnm::Note> roots, chords;
        bool edited;
    };
    std::vector<Snapshot> undoStack, redoStack;
    std::atomic<bool> regenerateOnUpdate { false };

    // Audio
    juce::SpinLock snapLock;
    std::shared_ptr<const PlaySnapshot> snapshot;
    int snapshotVersion = 0, playedVersion = -1;
    rnm::PatternPlayer player;
    rnm::PianoSynth piano;
    juce::Reverb reverbFx;
    juce::MidiMessageCollector auditionQueue;
    std::vector<rnm::PlayEvent> events;
    juce::MidiBuffer synthMidi;
    double currentSampleRate = 44100.0;
    double previewPpq = 0.0;
    juce::SmoothedValue<float> gainSmoothed;
    std::vector<float> rightScratch;
    std::shared_ptr<bool> alive = std::make_shared<bool> (true);

    std::atomic<bool> hostPlaying { false }, previewPlaying { false }, captureArmed { false };

    struct CapturedNote
    {
        int pitch;
        double start, end; // host PPQ
    };
    static constexpr int captureFifoSize = 512;
    juce::AbstractFifo captureFifo { captureFifoSize };
    std::array<CapturedNote, captureFifoSize> captureBuffer {};
    std::array<double, 128> captureNoteStart {}; // audio thread: -1 = not held
    bool captureUndoPushed = false;
    std::atomic<double> hostBpm { 120.0 }, hostBeatsPerBar { 4.0 }, playPosition { -1.0 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RootNoteMakerProcessor)
};
