#pragma once

#include "PluginProcessor.h"

#include <juce_gui_extra/juce_gui_extra.h>

// A piano-roll grid for one lane (root notes or chord notes), synced to the
// pattern length and snapped to the chosen grid (1/1 to 1/8 notes).
//   click         add a note (drag to set its length)
//   drag          move (time and pitch); drag the right edge to resize
//   shift-drag    on the chord lane, move the whole chord
//   right-click / double-click   delete
class NoteGrid : public juce::Component
{
public:
    NoteGrid (RootNoteMakerProcessor& p, Lane lane, int lowPitch, int highPitch);

    void refresh();
    void setPlayhead (double beats);
    void setOverlayText (const juce::String& t) { overlay = t; repaint(); }

    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;

    static constexpr int keyboardWidth = 42;
    int labelHeight() const noexcept { return lane == Lane::chords ? 24 : 0; }

    // Geometry (public for tests)
    juce::Rectangle<int> gridArea() const;
    float xForBeat (double beat) const;
    float yForPitch (int pitch) const; // top of the row
    double beatAtX (float x) const;
    int pitchAtY (float y) const;

private:
    enum class Drag
    {
        none,
        move,
        resize,
        create
    };
    int hitNote (juce::Point<float> p, bool& onRightEdge) const;
    juce::Rectangle<float> noteBounds (const rnm::Note& n) const;
    void resolveMonoOverlaps (std::vector<rnm::Note>& notes, const std::vector<size_t>& edited) const;
    void auditionStart (int pitch);
    void auditionStop();

    RootNoteMakerProcessor& proc;
    const Lane lane;
    const int lowPitch, highPitch;
    std::vector<rnm::Note> notes;   // shown (a working copy while dragging)
    std::vector<ChordLabel> labels;
    double patternBeats = 16.0, snap = 1.0, beatsPerBar = 4.0, playhead = -1.0;

    Drag drag = Drag::none;
    std::vector<size_t> dragIndices;
    std::vector<rnm::Note> dragOriginal;
    juce::Point<float> downPos;
    bool changed = false;
    int auditionPitch = -1;
    int hoverIndex = -1;
    juce::String overlay;
};

// A button-like area you drag out of the plugin to drop a MIDI file into FL Studio.
class FileDragSource : public juce::Component, public juce::SettableTooltipClient
{
public:
    FileDragSource (juce::String label, std::function<juce::File()> makeFile);
    void paint (juce::Graphics&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override { dragging = false; }
    void setEnabledState (bool e) { enabledState = e; repaint(); }

private:
    juce::String label;
    std::function<juce::File()> makeFile;
    bool dragging = false, enabledState = false;
};

class RootNoteMakerEditor : public juce::AudioProcessorEditor,
                            public juce::DragAndDropContainer,
                            private juce::ChangeListener,
                            private juce::Timer
{
public:
    explicit RootNoteMakerEditor (RootNoteMakerProcessor&);
    ~RootNoteMakerEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;

    NoteGrid& getGrid (Lane l) { return l == Lane::roots ? rootGrid : chordGrid; }

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void timerCallback() override;
    void refreshAll();

    struct ScaleListModel : juce::ListBoxModel
    {
        explicit ScaleListModel (RootNoteMakerProcessor& p) : proc (p) {}
        int getNumRows() override;
        void paintListBoxItem (int row, juce::Graphics&, int w, int h, bool selected) override;
        void listBoxItemClicked (int row, const juce::MouseEvent&) override;
        RootNoteMakerProcessor& proc;
    };
    struct StyleListModel : juce::ListBoxModel
    {
        explicit StyleListModel (RootNoteMakerProcessor& p) : proc (p) {}
        int getNumRows() override;
        void paintListBoxItem (int row, juce::Graphics&, int w, int h, bool selected) override;
        void listBoxItemClicked (int row, const juce::MouseEvent&) override;
        juce::String getTooltipForRow (int row) override;
        RootNoteMakerProcessor& proc;
    };

    RootNoteMakerProcessor& proc;
    juce::LookAndFeel_V4 lnf;
    juce::TooltipWindow tooltips { this, 600 };

    using ComboAttachment = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;

    juce::Label title, status, detected, scalesHeading, stylesHeading, chordsHeading, rootsHeading;
    juce::Label keyLabel, scaleLabel, barsLabel, snapLabel, voicingLabel, volumeLabel, reverbLabel;
    juce::ComboBox keyBox, scaleBox, barsBox, snapBox, voicingBox;
    juce::ToggleButton bassToggle { "Root in bass" }, hearRootsToggle { "Hear roots" }, hearChordsToggle { "Hear chords" },
        midiOutToggle { "MIDI out" };
    juce::Slider volumeSlider, reverbSlider;
    juce::TextButton captureButton { "Capture MIDI" }, playButton { "Play" }, undoButton { "Undo" }, redoButton { "Redo" };
    juce::TextButton generateButton { "Generate chords" }, clearRootsButton { "Clear roots" }, clearChordsButton { "Clear chords" },
        saveButton { "Save MIDI..." };
    FileDragSource dragChords, dragRoots, dragBoth;

    ScaleListModel scaleModel { proc };
    StyleListModel styleModel { proc };
    juce::ListBox scaleList { "Scales", &scaleModel }, styleList { "Styles", &styleModel };

    NoteGrid chordGrid, rootGrid;

    std::unique_ptr<ComboAttachment> keyAtt, scaleAtt, barsAtt, snapAtt, voicingAtt;
    std::unique_ptr<ButtonAttachment> bassAtt, hearRootsAtt, hearChordsAtt, midiOutAtt;
    std::unique_ptr<SliderAttachment> volumeAtt, reverbAtt;
    std::unique_ptr<juce::FileChooser> chooser;
    double chordGridBeatsCache = -1.0, snapCache = -1.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RootNoteMakerEditor)
};
