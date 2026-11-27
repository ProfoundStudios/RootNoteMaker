#pragma once

#include "PluginProcessor.h"

#include <juce_gui_extra/juce_gui_extra.h>

// A piano-roll grid for one lane (root notes, chords, counter melody or counter
// chords), synced to the pattern length and snapped to the chosen grid.
//   click         add a note (drag to set its length)
//   drag          move (time and pitch); drag the right edge to resize
//   shift-drag    move every note that starts with it (a whole chord)
//   right-click / double-click   delete
// On the top grid, clicking a chord name opens that chord's style menu.
class NoteGrid : public juce::Component
{
public:
    NoteGrid (RootNoteMakerProcessor& p, Lane lane, int lowPitch, int highPitch);

    void setLane (Lane lane, int lowPitch, int highPitch);
    Lane getLane() const noexcept { return lane; }
    void refresh();
    void setPlayhead (double beats);
    void setOverlayText (const juce::String& t) { overlay = t; repaint(); }
    void setShowsChordNames (bool b) { showNames = b; repaint(); }

    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void resized() override { clampScroll(); }

    // Zoom: 0 fits every row; higher levels make the rows (keys) taller and the grid scrolls.
    static constexpr int maxZoom = 8;
    void setZoom (int level);
    void zoomBy (int delta) { setZoom (zoom + delta); }
    int getZoom() const noexcept { return zoom; }
    float getTopPitch() const noexcept { return topPitch; }
    void setTopPitch (float p) { topPitch = p; clampScroll(); repaint(); }
    void centreOn (float pitch);
    float rowHeight() const;
    std::function<void()> onViewChanged;

    static constexpr int keyboardWidth = 42;
    int labelHeight() const noexcept { return showNames ? 24 : 0; }

    // Geometry (public for tests)
    juce::Rectangle<int> gridArea() const;
    float xForBeat (double beat) const;
    float yForPitch (int pitch) const; // top of the row
    double beatAtX (float x) const;
    int pitchAtY (float y) const;

    static juce::Colour laneColour (Lane l);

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
    void showChordMenu (const ChordLabel& label);
    void clampScroll();
    float visibleRows() const;
    int zoom = 0;
    float topPitch = -1.0f; // pitch of the top row (fractional while scrolling)

    RootNoteMakerProcessor& proc;
    Lane lane;
    int lowPitch, highPitch;
    bool showNames = false;
    std::vector<rnm::Note> notes;   // shown (a working copy while dragging)
    std::vector<rnm::Note> ghost;   // the chords, faintly, under the harmony lanes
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
    void setLabel (const juce::String& l) { label = l; repaint(); }

private:
    juce::String label;
    std::function<juce::File()> makeFile;
    bool dragging = false, enabledState = false;
};

// The circle of fifths: majors outside, relative minors inside. Shows the home
// key, its closely related (sister) keys and the bridge key; click to explore.
class CircleOfFifths : public juce::Component
{
public:
    explicit CircleOfFifths (RootNoteMakerProcessor& p) : proc (p) {}
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    std::optional<rnm::Key> keyAt (juce::Point<float> p) const;
    juce::Point<float> centreOf (const rnm::Key& k) const; // for tests
    std::optional<rnm::Key> selected;
    std::function<void()> onSelect;

private:
    RootNoteMakerProcessor& proc;
};

class RootNoteMakerEditor : public juce::AudioProcessorEditor,
                            public juce::DragAndDropContainer,
                            public juce::FileDragAndDropTarget,
                            private juce::ChangeListener,
                            private juce::Timer
{
public:
    explicit RootNoteMakerEditor (RootNoteMakerProcessor&);
    ~RootNoteMakerEditor() override;

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;

    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void fileDragEnter (const juce::StringArray&, int, int) override { fileOver = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override { fileOver = false; repaint(); }
    void filesDropped (const juce::StringArray& files, int, int) override;

    enum Tab
    {
        chordsTab,
        harmonizerTab,
        songTab,
        circleTab
    };
    void showTab (int tab);
    void showLane (Lane lane);
    NoteGrid& getGrid (Lane l) { return l == Lane::roots ? rootGrid : topGrid; }
    CircleOfFifths& getCircle() { return circle; }
    juce::ListBox& getSectionList() { return sectionList; }
    void showMessage (const juce::String& m);
    void setUiScale (float s) { applyScale (s); }
    float getUiScale() const noexcept { return uiScale; }

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void timerCallback() override;
    void refreshAll();
    void updateCircleInfo();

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
    struct SectionListModel : juce::ListBoxModel
    {
        explicit SectionListModel (RootNoteMakerProcessor& p) : proc (p) {}
        int getNumRows() override;
        void paintListBoxItem (int row, juce::Graphics&, int w, int h, bool selected) override;
        void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override;
        juce::String getTooltipForRow (int row) override;
        RootNoteMakerProcessor& proc;
    };

    RootNoteMakerProcessor& proc;
    juce::LookAndFeel_V4 lnf;
    juce::TooltipWindow tooltips { this, 600 };

    // Everything lives in `content`, laid out at the unscaled size and scaled
    // by the overall plugin size setting.
    struct Content : juce::Component
    {
        std::function<void (juce::Graphics&)> paintFn;
        void paint (juce::Graphics& g) override
        {
            if (paintFn)
                paintFn (g);
        }
    };
    Content content;
    float uiScale = 1.0f;
    bool applyingScale = false;
    void applyScale (float newScale);
    juce::ComboBox sizeBox;
    juce::Label sizeLabel;
    juce::TextButton topZoomOut { "-" }, topZoomIn { "+" }, rootZoomOut { "-" }, rootZoomIn { "+" };
    juce::Label topZoomLabel, rootZoomLabel;

    using ComboAttachment = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;

    // Top bar and bottom bar
    juce::Label title, status;
    juce::Label barsLabel, snapLabel, volumeLabel, reverbLabel;
    juce::ComboBox barsBox, snapBox;
    juce::TextButton captureButton { "Capture MIDI" }, playButton { "Play" }, undoButton { "Undo" }, redoButton { "Redo" };
    juce::TextButton generateButton { "Generate chords" }, clearRootsButton { "Clear roots" }, clearChordsButton { "Clear lane" },
        saveButton { "Save MIDI..." };
    juce::ToggleButton hearRootsToggle { "Hear roots" }, hearChordsToggle { "Hear chords" }, midiOutToggle { "MIDI out" };
    juce::Slider volumeSlider, reverbSlider;
    FileDragSource dragChords, dragRoots, dragBoth;

    // Left panel tabs
    std::array<juce::TextButton, 4> tabButtons;
    int currentTab = chordsTab;

    // Chords tab
    juce::Label keyLabel, scaleLabel, detected, scalesHeading, stylesHeading, voicingLabel;
    juce::ComboBox keyBox, scaleBox, voicingBox;
    juce::ToggleButton bassToggle { "Root in bass" };
    ScaleListModel scaleModel { proc };
    StyleListModel styleModel { proc };
    juce::ListBox scaleList { "Scales", &scaleModel }, styleList { "Styles", &styleModel };

    // Harmonizer tab
    juce::Label melodyHeading, counterHeading, harmonyHelp;
    juce::ComboBox melodyStyleBox, counterStyleBox;
    juce::TextButton melodyGenButton { "Generate" }, melodyNewButton { "New idea" }, counterGenButton { "Generate" },
        counterNewButton { "New idea" };
    juce::ToggleButton hearMelodyToggle { "Hear" }, hearCounterToggle { "Hear" };
    FileDragSource dragMelody, dragCounter;

    // Song parts tab
    juce::Label songHeading, songSourceLabel, bridgeKeyLabel, songHelp;
    juce::TextButton useGridButton { "Use grid as the verse" }, loadSectionButton { "Load into grid" }, importButton { "Load MIDI file..." };
    SectionListModel sectionModel { proc };
    juce::ListBox sectionList { "Song parts", &sectionModel };
    FileDragSource dragSection;

    // Circle tab
    CircleOfFifths circle { proc };
    juce::Label circleHeading, circleInfo;
    juce::TextButton bridgeButton { "Use for the bridge" }, switchKeyButton { "Switch to this key" }, clearBridgeButton { "No bridge key" };

    // Grids
    std::array<juce::TextButton, 3> laneButtons;
    NoteGrid topGrid, rootGrid;
    juce::Label rootsHeading;

    std::unique_ptr<ComboAttachment> keyAtt, scaleAtt, barsAtt, snapAtt, voicingAtt;
    std::unique_ptr<ButtonAttachment> bassAtt, hearRootsAtt, hearChordsAtt, midiOutAtt, hearMelodyAtt, hearCounterAtt;
    std::unique_ptr<SliderAttachment> volumeAtt, reverbAtt;
    std::unique_ptr<juce::FileChooser> chooser;
    double gridBeatsCache = -1.0, snapCache = -1.0;
    bool fileOver = false;
    int lastSectionRow = -2;
    juce::String message;
    juce::uint32 messageUntil = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RootNoteMakerEditor)
};
