#include "PluginEditor.h"

namespace
{
const juce::Colour bg (0xff15171c), panel (0xff1d2027), gridBg (0xff1a1d23), rowDark (0xff16181d), lineFaint (0xff262a32),
    lineBeat (0xff323743), lineBar (0xff4a5162), textDim (0xff8a93a6), rootCol (0xffff9f43), chordCol (0xff4fc3f7),
    accent (0xff7c83ff);

bool isBlackKey (int pitch)
{
    const int pc = rnm::pitchClass (pitch);
    return pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10;
}
} // namespace

// ==== NoteGrid ===========================================================================

NoteGrid::NoteGrid (RootNoteMakerProcessor& p, Lane l, int lo, int hi) : proc (p), lane (l), lowPitch (lo), highPitch (hi)
{
    refresh();
}

void NoteGrid::refresh()
{
    if (drag == Drag::none)
        notes = proc.getNotes (lane);
    patternBeats = proc.getPatternBeats();
    snap = proc.getSnapBeats();
    beatsPerBar = proc.getBeatsPerBar();
    if (lane == Lane::chords)
        labels = proc.getChordLabels();
    repaint();
}

void NoteGrid::setPlayhead (double beats)
{
    if (std::abs (beats - playhead) > 1e-4)
    {
        playhead = beats;
        repaint();
    }
}

juce::Rectangle<int> NoteGrid::gridArea() const
{
    return getLocalBounds().withTrimmedLeft (keyboardWidth).withTrimmedTop (labelHeight());
}

float NoteGrid::xForBeat (double beat) const
{
    const auto g = gridArea();
    return (float) g.getX() + (float) (beat / patternBeats) * (float) g.getWidth();
}

float NoteGrid::yForPitch (int pitch) const
{
    const auto g = gridArea();
    const float rowH = (float) g.getHeight() / (float) (highPitch - lowPitch + 1);
    return (float) g.getY() + (float) (highPitch - pitch) * rowH;
}

double NoteGrid::beatAtX (float x) const
{
    const auto g = gridArea();
    return juce::jlimit (0.0, patternBeats, (double) (x - (float) g.getX()) / (double) g.getWidth() * patternBeats);
}

int NoteGrid::pitchAtY (float y) const
{
    const auto g = gridArea();
    const float rowH = (float) g.getHeight() / (float) (highPitch - lowPitch + 1);
    return juce::jlimit (lowPitch, highPitch, highPitch - (int) std::floor ((y - (float) g.getY()) / rowH));
}

juce::Rectangle<float> NoteGrid::noteBounds (const rnm::Note& n) const
{
    const auto g = gridArea();
    const float rowH = (float) g.getHeight() / (float) (highPitch - lowPitch + 1);
    const float x0 = xForBeat (n.start), x1 = xForBeat (std::min (n.end(), patternBeats));
    return { x0 + 0.5f, yForPitch (n.pitch) + 0.5f, std::max (3.0f, x1 - x0 - 1.0f), std::max (2.0f, rowH - 1.0f) };
}

int NoteGrid::hitNote (juce::Point<float> p, bool& onRightEdge) const
{
    onRightEdge = false;
    for (int i = (int) notes.size() - 1; i >= 0; --i)
    {
        const auto& n = notes[(size_t) i];
        if (n.pitch < lowPitch || n.pitch > highPitch || n.start >= patternBeats)
            continue;
        const auto r = noteBounds (n).expanded (0.0f, 0.5f);
        if (r.contains (p))
        {
            onRightEdge = p.x > r.getRight() - juce::jmin (7.0f, r.getWidth() * 0.35f);
            return i;
        }
    }
    return -1;
}

void NoteGrid::paint (juce::Graphics& g)
{
    const auto area = gridArea();
    const float rowH = (float) area.getHeight() / (float) (highPitch - lowPitch + 1);
    const auto colour = lane == Lane::roots ? rootCol : chordCol;

    g.setColour (gridBg);
    g.fillRect (area);

    // Rows and keyboard
    for (int p = lowPitch; p <= highPitch; ++p)
    {
        const float y = yForPitch (p);
        if (isBlackKey (p))
        {
            g.setColour (rowDark);
            g.fillRect ((float) area.getX(), y, (float) area.getWidth(), rowH);
        }
        g.setColour (isBlackKey (p) ? juce::Colour (0xff2a2d34) : juce::Colour (0xffd9dce3));
        g.fillRect (0.0f, y, (float) keyboardWidth - 1.0f, rowH - (isBlackKey (p) ? 0.0f : 0.6f));
        if (rnm::pitchClass (p) == 0)
        {
            g.setColour (juce::Colour (0xff4b5262));
            g.drawText (rnm::midiNoteName (p), juce::Rectangle<float> (2.0f, y, keyboardWidth - 6.0f, rowH), juce::Justification::centredRight);
            g.setColour (lineBeat);
            g.drawHorizontalLine ((int) (y + rowH), (float) area.getX(), (float) area.getRight());
        }
    }

    // Columns: grid steps, beats, bars
    for (double b = 0.0; b <= patternBeats + 1e-9; b += snap)
    {
        const float x = xForBeat (b);
        const bool bar = std::fmod (b + 1e-9, beatsPerBar) < 1e-6;
        const bool beat = std::fmod (b + 1e-9, 1.0) < 1e-6;
        g.setColour (bar ? lineBar : (beat ? lineBeat : lineFaint));
        g.drawVerticalLine ((int) x, (float) area.getY(), (float) area.getBottom());
    }
    if (snap > 1.0)
        for (double b = 0.0; b <= patternBeats + 1e-9; b += 1.0)
        {
            g.setColour (lineFaint);
            g.drawVerticalLine ((int) xForBeat (b), (float) area.getY(), (float) area.getBottom());
        }
    // Bar numbers
    if (lane == Lane::roots)
    {
        g.setFont (juce::FontOptions (10.0f));
        for (double b = 0.0; b < patternBeats - 1e-9; b += beatsPerBar)
        {
            g.setColour (textDim);
            g.drawText (juce::String ((int) (b / beatsPerBar) + 1), juce::Rectangle<float> (xForBeat (b) + 3.0f, (float) area.getY() + 1.0f, 30.0f, 12.0f),
                        juce::Justification::topLeft);
        }
    }

    // Chord names strip
    if (lane == Lane::chords)
    {
        auto strip = getLocalBounds().withTrimmedLeft (keyboardWidth).withHeight (labelHeight()).toFloat();
        g.setColour (panel);
        g.fillRect (strip);
        g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
        for (const auto& l : labels)
        {
            if (l.start >= patternBeats)
                continue;
            juce::Rectangle<float> r (xForBeat (l.start) + 1.0f, strip.getY() + 2.0f,
                                      xForBeat (std::min (l.start + l.length, patternBeats)) - xForBeat (l.start) - 2.0f, strip.getHeight() - 4.0f);
            g.setColour (chordCol.withAlpha (0.18f));
            g.fillRoundedRectangle (r, 4.0f);
            g.setColour (juce::Colours::white);
            g.drawFittedText (l.name, r.toNearestInt().reduced (3, 0), juce::Justification::centredLeft, 1, 0.7f);
        }
    }

    // Notes
    g.setFont (juce::FontOptions (juce::jlimit (8.0f, 12.0f, rowH - 1.0f)));
    for (size_t i = 0; i < notes.size(); ++i)
    {
        const auto& n = notes[i];
        if (n.pitch < lowPitch || n.pitch > highPitch || n.start >= patternBeats)
            continue;
        const auto r = noteBounds (n);
        const bool active = std::find (dragIndices.begin(), dragIndices.end(), i) != dragIndices.end() || (int) i == hoverIndex;
        g.setColour (colour.withMultipliedBrightness (active ? 1.15f : 0.9f).withAlpha (0.4f + 0.6f * (float) n.velocity / 127.0f));
        g.fillRoundedRectangle (r, 2.5f);
        g.setColour (colour.brighter (0.6f));
        g.drawRoundedRectangle (r, 2.5f, active ? 1.4f : 0.8f);
        if (r.getWidth() > 26.0f && rowH >= 8.0f)
        {
            g.setColour (juce::Colours::black.withAlpha (0.75f));
            g.drawText (rnm::midiNoteName (n.pitch), r.reduced (3.0f, 0.0f), juce::Justification::centredLeft);
        }
    }

    // Playhead
    if (playhead >= 0.0 && playhead <= patternBeats)
    {
        g.setColour (juce::Colours::white.withAlpha (0.85f));
        const float x = xForBeat (playhead);
        g.fillRect (x - 0.5f, (float) area.getY(), 1.5f, (float) area.getHeight());
    }

    if (overlay.isNotEmpty())
    {
        g.setColour (textDim);
        g.setFont (juce::FontOptions (14.0f));
        g.drawFittedText (overlay, area.reduced (40), juce::Justification::centred, 3);
    }

    g.setColour (lineBar);
    g.drawRect (getLocalBounds());
}

void NoteGrid::mouseMove (const juce::MouseEvent& e)
{
    bool edge = false;
    const int i = hitNote (e.position, edge);
    if (i != hoverIndex)
    {
        hoverIndex = i;
        repaint();
    }
    setMouseCursor (i >= 0 ? (edge ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::DraggingHandCursor)
                           : juce::MouseCursor::NormalCursor);
}

void NoteGrid::mouseExit (const juce::MouseEvent&)
{
    hoverIndex = -1;
    repaint();
}

void NoteGrid::auditionStart (int pitch)
{
    auditionStop();
    auditionPitch = pitch;
    proc.auditionNoteOn (pitch, 100);
}

void NoteGrid::auditionStop()
{
    if (auditionPitch >= 0)
        proc.auditionNoteOff (auditionPitch);
    auditionPitch = -1;
}

void NoteGrid::mouseDown (const juce::MouseEvent& e)
{
    notes = proc.getNotes (lane);
    downPos = e.position;
    changed = false;
    dragIndices.clear();

    if (e.x < keyboardWidth)
    {
        auditionStart (pitchAtY (e.position.y));
        return;
    }
    if (e.y < labelHeight())
    {
        proc.auditionChordAt (beatAtX (e.position.x));
        return;
    }

    bool edge = false;
    const int hit = hitNote (e.position, edge);
    if (e.mods.isPopupMenu())
    {
        if (hit >= 0)
        {
            notes.erase (notes.begin() + hit);
            proc.setNotes (lane, notes);
        }
        return;
    }

    if (hit >= 0)
    {
        drag = edge ? Drag::resize : Drag::move;
        dragIndices.push_back ((size_t) hit);
        if (lane == Lane::chords && e.mods.isShiftDown())
            for (size_t i = 0; i < notes.size(); ++i)
                if ((int) i != hit && std::abs (notes[i].start - notes[(size_t) hit].start) < 1e-6)
                    dragIndices.push_back (i);
        auditionStart (notes[(size_t) hit].pitch);
    }
    else
    {
        const double start = std::floor (beatAtX (e.position.x) / snap + 1e-9) * snap;
        if (start >= patternBeats)
            return;
        rnm::Note n { pitchAtY (e.position.y), start, std::min (snap, patternBeats - start), 100 };
        notes.push_back (n);
        dragIndices.push_back (notes.size() - 1);
        drag = Drag::create;
        changed = true;
        auditionStart (n.pitch);
    }
    dragOriginal = notes;
    repaint();
}

void NoteGrid::mouseDrag (const juce::MouseEvent& e)
{
    if (drag == Drag::none || dragIndices.empty())
        return;
    const double dBeats = beatAtX (e.position.x) - beatAtX (downPos.x);
    const auto& lead = dragOriginal[dragIndices.front()];

    if (drag == Drag::move)
    {
        if (e.getDistanceFromDragStart() < 3 && ! changed)
            return;
        double newStart = std::round ((lead.start + dBeats) / snap) * snap;
        double minStart = 1e9, maxEnd = 0.0;
        for (auto i : dragIndices)
        {
            minStart = std::min (minStart, dragOriginal[i].start);
            maxEnd = std::max (maxEnd, dragOriginal[i].end());
        }
        double shift = newStart - lead.start;
        shift = juce::jlimit (-minStart, std::max (0.0, patternBeats - maxEnd), shift);
        const int dp = pitchAtY (e.position.y) - pitchAtY (downPos.y);
        for (auto i : dragIndices)
        {
            notes[i].start = dragOriginal[i].start + shift;
            notes[i].pitch = juce::jlimit (0, 127, dragOriginal[i].pitch + dp);
        }
        if (notes[dragIndices.front()].pitch != auditionPitch)
            auditionStart (notes[dragIndices.front()].pitch);
        changed = true;
    }
    else
    {
        // resize / create: set the end on the grid
        for (auto i : dragIndices)
        {
            const auto& o = dragOriginal[i];
            double end = std::round ((beatAtX (e.position.x)) / snap) * snap;
            if (drag == Drag::resize)
                end = std::round ((o.end() + dBeats) / snap) * snap;
            end = juce::jlimit (o.start + snap, std::max (o.start + snap, patternBeats), end);
            notes[i].length = end - o.start;
        }
        changed = true;
    }
    repaint();
}

void NoteGrid::resolveMonoOverlaps (std::vector<rnm::Note>& ns, const std::vector<size_t>& edited) const
{
    // Root lane holds one root at a time: the edited note wins.
    std::vector<rnm::Note> keep;
    std::vector<rnm::Note> winners;
    for (auto i : edited)
        winners.push_back (ns[i]);
    for (size_t i = 0; i < ns.size(); ++i)
    {
        if (std::find (edited.begin(), edited.end(), i) != edited.end())
            continue;
        auto n = ns[i];
        bool removed = false;
        for (const auto& w : winners)
        {
            if (n.start < w.end() - 1e-9 && n.end() > w.start + 1e-9)
            {
                if (n.start < w.start - 1e-9)
                    n.length = w.start - n.start; // trim the earlier note
                else
                    removed = true;
            }
        }
        if (! removed)
            keep.push_back (n);
    }
    for (const auto& w : winners)
        keep.push_back (w);
    std::sort (keep.begin(), keep.end(), [] (const rnm::Note& a, const rnm::Note& b) { return a.start < b.start; });
    ns = keep;
}

void NoteGrid::mouseUp (const juce::MouseEvent&)
{
    auditionStop();
    if (drag != Drag::none && changed)
    {
        auto result = notes;
        if (lane == Lane::roots)
            resolveMonoOverlaps (result, dragIndices);
        drag = Drag::none;
        dragIndices.clear();
        proc.setNotes (lane, result);
    }
    drag = Drag::none;
    dragIndices.clear();
    refresh();
}

void NoteGrid::mouseDoubleClick (const juce::MouseEvent& e)
{
    bool edge = false;
    notes = proc.getNotes (lane);
    const int hit = hitNote (e.position, edge);
    if (hit >= 0)
    {
        notes.erase (notes.begin() + hit);
        proc.setNotes (lane, notes);
    }
}

// ==== FileDragSource ======================================================================

FileDragSource::FileDragSource (juce::String l, std::function<juce::File()> f) : label (std::move (l)), makeFile (std::move (f))
{
    setMouseCursor (juce::MouseCursor::DraggingHandCursor);
}

void FileDragSource::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (1.0f);
    g.setColour (enabledState ? accent.withAlpha (isMouseOver() ? 0.35f : 0.22f) : lineFaint);
    g.fillRoundedRectangle (r, 5.0f);
    g.setColour (enabledState ? accent : juce::Colours::grey);
    const float dashes[] { 4.0f, 3.0f };
    juce::Path outline;
    outline.addRoundedRectangle (r, 5.0f);
    juce::Path dashed;
    juce::PathStrokeType (1.2f).createDashedStroke (dashed, outline, dashes, 2);
    g.fillPath (dashed);
    g.setColour (enabledState ? juce::Colours::white : juce::Colours::grey);
    g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
    g.drawText (juce::String::fromUTF8 ("\xe2\x87\xb2 ") + label, getLocalBounds(), juce::Justification::centred);
}

void FileDragSource::mouseDrag (const juce::MouseEvent& e)
{
    if (dragging || ! enabledState || e.getDistanceFromDragStart() < 5)
        return;
    const auto f = makeFile();
    if (! f.existsAsFile())
        return;
    dragging = true;
    juce::DragAndDropContainer::performExternalDragDropOfFiles ({ f.getFullPathName() }, false, this, [this] { dragging = false; });
}

// ==== List models =========================================================================

int RootNoteMakerEditor::ScaleListModel::getNumRows() { return (int) proc.getScaleMatches().size(); }

void RootNoteMakerEditor::ScaleListModel::paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool)
{
    const auto& m = proc.getScaleMatches();
    if (! juce::isPositiveAndBelow (row, (int) m.size()))
        return;
    const auto& match = m[(size_t) row];
    const auto cur = proc.currentKey();
    const bool isCurrent = match.key.tonic == cur.tonic && match.key.scale == cur.scale;
    if (isCurrent)
    {
        g.setColour (accent.withAlpha (0.3f));
        g.fillRect (0, 0, w, h);
    }
    g.setColour (match.fitsAll ? juce::Colour (0xff6ee7a0) : textDim);
    g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
    g.drawText (match.fitsAll ? juce::String::fromUTF8 ("\xe2\x9c\x93") : juce::String (juce::roundToInt (match.coverage * 100)) + "%",
                4, 0, 34, h, juce::Justification::centredLeft);
    g.setColour (juce::Colours::white.withAlpha (match.fitsAll ? 0.95f : 0.6f));
    g.setFont (juce::FontOptions (13.0f));
    g.drawText (match.key.name(), 40, 0, w - 44, h, juce::Justification::centredLeft, true);
}

void RootNoteMakerEditor::ScaleListModel::listBoxItemClicked (int row, const juce::MouseEvent&)
{
    const auto& m = proc.getScaleMatches();
    if (juce::isPositiveAndBelow (row, (int) m.size()))
        proc.chooseScale (m[(size_t) row].key);
}

int RootNoteMakerEditor::StyleListModel::getNumRows() { return (int) rnm::styleLibrary().size(); }

void RootNoteMakerEditor::StyleListModel::paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool)
{
    const auto& styles = rnm::styleLibrary();
    if (! juce::isPositiveAndBelow (row, (int) styles.size()))
        return;
    const int current = (int) proc.apvts.getRawParameterValue (ParamIDs::style)->load();
    if (row == current)
    {
        g.setColour (accent.withAlpha (0.3f));
        g.fillRect (0, 0, w, h);
        g.setColour (accent);
        g.fillRect (0, 0, 3, h);
    }
    // Complexity dots
    const int level = 1 + row * 4 / (int) styles.size();
    for (int i = 0; i < 5; ++i)
    {
        g.setColour (i < level ? chordCol : lineBeat);
        g.fillEllipse ((float) (w - 52 + i * 9), 7.0f, 6.0f, 6.0f);
    }
    g.setColour (juce::Colours::white);
    g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
    g.drawText (styles[(size_t) row].name, 8, 2, w - 64, 16, juce::Justification::centredLeft, true);
    const auto& previews = proc.getStylePreviews();
    juce::String summary = juce::isPositiveAndBelow (row, (int) previews.size()) ? RootNoteMakerProcessor::styleSummary (previews[(size_t) row]) : juce::String();
    if (summary.isEmpty())
        summary = styles[(size_t) row].description;
    g.setColour (textDim);
    g.setFont (juce::FontOptions (12.0f));
    g.drawText (summary, 8, 19, w - 12, 16, juce::Justification::centredLeft, true);
}

void RootNoteMakerEditor::StyleListModel::listBoxItemClicked (int row, const juce::MouseEvent&)
{
    auto* p = proc.apvts.getParameter (ParamIDs::style);
    p->beginChangeGesture();
    p->setValueNotifyingHost (p->convertTo0to1 ((float) row));
    p->endChangeGesture();
}

juce::String RootNoteMakerEditor::StyleListModel::getTooltipForRow (int row)
{
    const auto& styles = rnm::styleLibrary();
    return juce::isPositiveAndBelow (row, (int) styles.size()) ? juce::String (styles[(size_t) row].description) : juce::String();
}

// ==== Editor ===============================================================================

RootNoteMakerEditor::RootNoteMakerEditor (RootNoteMakerProcessor& p)
    : AudioProcessorEditor (&p),
      proc (p),
      dragChords ("Drag chords", [&p] { return p.writeMidiToTempFile (ExportWhat::chords); }),
      dragRoots ("Drag roots", [&p] { return p.writeMidiToTempFile (ExportWhat::roots); }),
      dragBoth ("Drag both", [&p] { return p.writeMidiToTempFile (ExportWhat::both); }),
      chordGrid (p, Lane::chords, 36, 88),
      rootGrid (p, Lane::roots, 28, 64)
{
    lnf.setColourScheme (juce::LookAndFeel_V4::getMidnightColourScheme());
    lnf.setColour (juce::ComboBox::backgroundColourId, panel.brighter (0.08f));
    lnf.setColour (juce::ListBox::backgroundColourId, panel);
    lnf.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff2b2f3a));
    lnf.setColour (juce::Slider::thumbColourId, accent);
    lnf.setColour (juce::Slider::rotarySliderFillColourId, accent);
    setLookAndFeel (&lnf);

    auto setupLabel = [this] (juce::Label& l, const juce::String& text, float size = 13.0f, bool bold = false) {
        l.setText (text, juce::dontSendNotification);
        l.setFont (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain));
        l.setColour (juce::Label::textColourId, bold ? juce::Colours::white : textDim);
        addAndMakeVisible (l);
    };
    setupLabel (title, "RootNoteMaker", 20.0f, true);
    setupLabel (status, "");
    status.setJustificationType (juce::Justification::centredRight);
    setupLabel (detected, "");
    detected.setColour (juce::Label::textColourId, juce::Colours::white);
    setupLabel (scalesHeading, "Scales your roots fit", 13.0f, true);
    setupLabel (stylesHeading, "Chord styles (simple to complex)", 13.0f, true);
    setupLabel (chordsHeading, "CHORDS", 11.0f, true);
    chordsHeading.setColour (juce::Label::textColourId, chordCol);
    setupLabel (rootsHeading, "ROOT NOTES", 11.0f, true);
    rootsHeading.setColour (juce::Label::textColourId, rootCol);
    setupLabel (keyLabel, "Key");
    setupLabel (scaleLabel, "Scale");
    setupLabel (barsLabel, "Bars");
    setupLabel (snapLabel, "Grid");
    setupLabel (voicingLabel, "Voicing");
    setupLabel (volumeLabel, "Volume");
    setupLabel (reverbLabel, "Room");

    for (int i = 0; i < 12; ++i)
        keyBox.addItem (rnm::pitchClassName (i), i + 1);
    scaleBox.addItem ("Auto-detect", 1);
    {
        std::string family;
        const auto& lib = rnm::scaleLibrary();
        for (size_t i = 0; i < lib.size(); ++i)
        {
            if (lib[i].family != family)
            {
                family = lib[i].family;
                scaleBox.addSectionHeading (family);
            }
            scaleBox.addItem (lib[i].name + (lib[i].aka.empty() ? "" : "  (" + lib[i].aka + ")"), (int) i + 2);
        }
    }
    for (auto* b : { "1", "2", "4", "8", "16" })
        barsBox.addItem (b, barsBox.getNumItems() + 1);
    for (auto* s : { "1/1", "1/2", "1/4", "1/8" })
        snapBox.addItem (s, snapBox.getNumItems() + 1);
    for (const auto& v : rnm::voicingNames())
        voicingBox.addItem (v, voicingBox.getNumItems() + 1);
    for (auto* c : { &keyBox, &scaleBox, &barsBox, &snapBox, &voicingBox })
        addAndMakeVisible (c);

    keyAtt = std::make_unique<ComboAttachment> (proc.apvts, ParamIDs::key, keyBox);
    scaleAtt = std::make_unique<ComboAttachment> (proc.apvts, ParamIDs::scale, scaleBox);
    barsAtt = std::make_unique<ComboAttachment> (proc.apvts, ParamIDs::bars, barsBox);
    snapAtt = std::make_unique<ComboAttachment> (proc.apvts, ParamIDs::snap, snapBox);
    voicingAtt = std::make_unique<ComboAttachment> (proc.apvts, ParamIDs::voicing, voicingBox);

    for (auto* t : { &bassToggle, &hearRootsToggle, &hearChordsToggle, &midiOutToggle })
        addAndMakeVisible (t);
    bassAtt = std::make_unique<ButtonAttachment> (proc.apvts, ParamIDs::bass, bassToggle);
    hearRootsAtt = std::make_unique<ButtonAttachment> (proc.apvts, ParamIDs::hearRoots, hearRootsToggle);
    hearChordsAtt = std::make_unique<ButtonAttachment> (proc.apvts, ParamIDs::hearChords, hearChordsToggle);
    midiOutAtt = std::make_unique<ButtonAttachment> (proc.apvts, ParamIDs::midiOut, midiOutToggle);

    for (auto* s : { &volumeSlider, &reverbSlider })
    {
        s->setSliderStyle (juce::Slider::LinearHorizontal);
        s->setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        addAndMakeVisible (s);
    }
    volumeAtt = std::make_unique<SliderAttachment> (proc.apvts, ParamIDs::volume, volumeSlider);
    reverbAtt = std::make_unique<SliderAttachment> (proc.apvts, ParamIDs::reverb, reverbSlider);

    for (auto* b : { &captureButton, &playButton, &undoButton, &redoButton, &generateButton, &clearRootsButton, &clearChordsButton, &saveButton })
        addAndMakeVisible (b);
    generateButton.setColour (juce::TextButton::buttonColourId, accent.withAlpha (0.7f));
    playButton.setClickingTogglesState (false);
    playButton.onClick = [this] { proc.setPreviewPlaying (! proc.isPreviewPlaying()); };
    captureButton.onClick = [this] { proc.setCaptureArmed (! proc.isCaptureArmed()); };
    captureButton.setTooltip ("Record root notes from FL Studio: draw them in this channel's piano roll (or play a keyboard), "
                              "arm Capture MIDI and play the song. Notes land on the grid as roots.");
    undoButton.onClick = [this] { proc.undo(); };
    redoButton.onClick = [this] { proc.redo(); };
    generateButton.onClick = [this] { proc.generate(); };
    clearRootsButton.onClick = [this] { proc.clearLane (Lane::roots); };
    clearChordsButton.onClick = [this] { proc.clearLane (Lane::chords); };
    saveButton.onClick = [this] {
        chooser = std::make_unique<juce::FileChooser> ("Save chords as MIDI",
                                                       juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("RootNoteMaker.mid"),
                                                       "*.mid");
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting,
                              [this] (const juce::FileChooser& fc) {
                                  auto f = fc.getResult();
                                  if (f != juce::File())
                                      proc.saveMidi (f.withFileExtension ("mid"), ExportWhat::chords);
                              });
    };

    playButton.setTooltip ("Play the pattern on its own when the host is stopped. When FL Studio plays, the pattern follows its tempo and position.");
    generateButton.setTooltip ("Rebuild the chords from the root notes in the selected style (replaces manual chord edits; Undo brings them back).");
    dragChords.setTooltip ("Drag the chords into FL Studio's piano roll or playlist, then pick any instrument for them.");
    dragRoots.setTooltip ("Drag the root notes (bass line) into FL Studio.");
    dragBoth.setTooltip ("Drag chords and roots as one MIDI clip.");
    bassToggle.setTooltip ("Put the root note you entered under every chord, as its bass note.");
    midiOutToggle.setTooltip ("Also send the pattern as MIDI out of the plugin, so another FL Studio channel can play it live.");
    detected.setTooltip ("The scale the chords use. Pick another one from the list below, or from the Scale menu.");

    for (auto* d : { &dragChords, &dragRoots, &dragBoth })
        addAndMakeVisible (d);

    scaleList.setRowHeight (22);
    styleList.setRowHeight (38);
    for (auto* l : { &scaleList, &styleList })
    {
        l->setColour (juce::ListBox::backgroundColourId, panel);
        l->setColour (juce::ListBox::outlineColourId, lineBeat);
        l->setOutlineThickness (1);
        addAndMakeVisible (l);
    }
    addAndMakeVisible (chordGrid);
    addAndMakeVisible (rootGrid);

    setWantsKeyboardFocus (true);
    proc.addChangeListener (this);
    setResizable (true, true);
    setResizeLimits (980, 640, 2400, 1600);
    setSize (1200, 760);
    refreshAll();
    startTimerHz (30);
}

RootNoteMakerEditor::~RootNoteMakerEditor()
{
    proc.removeChangeListener (this);
    setLookAndFeel (nullptr);
}

void RootNoteMakerEditor::paint (juce::Graphics& g)
{
    g.fillAll (bg);
    g.setColour (panel);
    g.fillRect (0, 0, getWidth(), 48);
    g.fillRect (0, getHeight() - 60, getWidth(), 60);
}

void RootNoteMakerEditor::resized()
{
    auto r = getLocalBounds();
    auto top = r.removeFromTop (48).reduced (12, 9);
    title.setBounds (top.removeFromLeft (170));
    barsLabel.setBounds (top.removeFromLeft (36));
    barsBox.setBounds (top.removeFromLeft (62));
    top.removeFromLeft (14);
    snapLabel.setBounds (top.removeFromLeft (34));
    snapBox.setBounds (top.removeFromLeft (70));
    top.removeFromLeft (14);
    playButton.setBounds (top.removeFromLeft (70));
    top.removeFromLeft (8);
    captureButton.setBounds (top.removeFromLeft (110));
    top.removeFromLeft (14);
    undoButton.setBounds (top.removeFromLeft (60));
    top.removeFromLeft (6);
    redoButton.setBounds (top.removeFromLeft (60));
    status.setBounds (top);

    auto bottom = r.removeFromBottom (60).reduced (12, 12);
    generateButton.setBounds (bottom.removeFromLeft (140));
    bottom.removeFromLeft (8);
    clearRootsButton.setBounds (bottom.removeFromLeft (92));
    bottom.removeFromLeft (6);
    clearChordsButton.setBounds (bottom.removeFromLeft (98));
    bottom.removeFromLeft (14);
    auto toggles = bottom.removeFromLeft (110);
    hearRootsToggle.setBounds (toggles.removeFromTop (toggles.getHeight() / 2));
    hearChordsToggle.setBounds (toggles);
    auto mix = bottom.removeFromLeft (170);
    auto mixTop = mix.removeFromTop (mix.getHeight() / 2);
    volumeLabel.setBounds (mixTop.removeFromLeft (52));
    volumeSlider.setBounds (mixTop);
    reverbLabel.setBounds (mix.removeFromLeft (52));
    reverbSlider.setBounds (mix);
    bottom.removeFromLeft (8);
    midiOutToggle.setBounds (bottom.removeFromLeft (86));
    saveButton.setBounds (bottom.removeFromRight (100));
    bottom.removeFromRight (8);
    const int dw = juce::jmin (130, (bottom.getWidth() - 16) / 3);
    dragBoth.setBounds (bottom.removeFromRight (dw));
    bottom.removeFromRight (8);
    dragRoots.setBounds (bottom.removeFromRight (dw));
    bottom.removeFromRight (8);
    dragChords.setBounds (bottom.removeFromRight (dw));

    r.reduce (12, 10);
    auto left = r.removeFromLeft (310);
    r.removeFromLeft (12);
    auto row = left.removeFromTop (26);
    keyLabel.setBounds (row.removeFromLeft (40));
    keyBox.setBounds (row.removeFromLeft (70));
    row.removeFromLeft (8);
    scaleLabel.setBounds (row.removeFromLeft (42));
    scaleBox.setBounds (row);
    left.removeFromTop (6);
    detected.setBounds (left.removeFromTop (22));
    left.removeFromTop (4);
    scalesHeading.setBounds (left.removeFromTop (20));
    scaleList.setBounds (left.removeFromTop (juce::jmax (120, left.getHeight() / 3)));
    left.removeFromTop (8);
    auto opts = left.removeFromBottom (28);
    voicingLabel.setBounds (opts.removeFromLeft (56));
    voicingBox.setBounds (opts.removeFromLeft (130));
    opts.removeFromLeft (10);
    bassToggle.setBounds (opts);
    left.removeFromBottom (6);
    stylesHeading.setBounds (left.removeFromTop (20));
    styleList.setBounds (left);

    chordsHeading.setBounds (r.getX(), r.getY() - 2, 80, 14);
    r.removeFromTop (12);
    auto chordsArea = r.removeFromTop ((int) (r.getHeight() * 0.62f));
    chordGrid.setBounds (chordsArea);
    r.removeFromTop (16);
    rootsHeading.setBounds (r.getX(), r.getY() - 15, 120, 14);
    rootGrid.setBounds (r);
}

bool RootNoteMakerEditor::keyPressed (const juce::KeyPress& k)
{
    if (k == juce::KeyPress ('z', juce::ModifierKeys::commandModifier, 0))
    {
        proc.undo();
        return true;
    }
    if (k == juce::KeyPress ('z', juce::ModifierKeys::commandModifier | juce::ModifierKeys::shiftModifier, 0)
        || k == juce::KeyPress ('y', juce::ModifierKeys::commandModifier, 0))
    {
        proc.redo();
        return true;
    }
    if (k == juce::KeyPress::spaceKey)
    {
        proc.setPreviewPlaying (! proc.isPreviewPlaying());
        return true;
    }
    return false;
}

void RootNoteMakerEditor::changeListenerCallback (juce::ChangeBroadcaster*) { refreshAll(); }

void RootNoteMakerEditor::refreshAll()
{
    chordGrid.refresh();
    rootGrid.refresh();
    scaleList.updateContent();
    scaleList.repaint();
    styleList.updateContent();
    styleList.repaint();

    const auto key = proc.currentKey();
    const bool hasRoots = ! proc.getNotes (Lane::roots).empty();
    juce::String d = (proc.isAutoScale() ? (hasRoots ? "Detected: " : "Auto-detect (default ") : "Scale: ") + juce::String (key.name());
    if (proc.isAutoScale() && ! hasRoots)
        d << ")";
    if (proc.areChordsEdited())
        d << "   (chords edited)";
    detected.setText (d, juce::dontSendNotification);
    keyBox.setEnabled (! proc.isAutoScale());

    rootGrid.setOverlayText (hasRoots ? juce::String()
                                      : juce::String ("Click to add root notes. Drag to move, drag the right edge to change length, right-click to delete."));
    chordGrid.setOverlayText (hasRoots || ! proc.getNotes (Lane::chords).empty() ? juce::String()
                                                                                   : juce::String ("Chords appear here. Shift-drag moves a whole chord."));
    const bool hasChords = ! proc.getNotes (Lane::chords).empty();
    dragChords.setEnabledState (hasChords);
    dragBoth.setEnabledState (hasChords || hasRoots);
    dragRoots.setEnabledState (hasRoots);
    saveButton.setEnabled (hasChords);
    undoButton.setEnabled (proc.canUndo());
    redoButton.setEnabled (proc.canRedo());
}

void RootNoteMakerEditor::timerCallback()
{
    const double pos = proc.getPlayPositionBeats();
    chordGrid.setPlayhead (pos);
    rootGrid.setPlayhead (pos);
    const bool host = proc.isHostPlaying();
    playButton.setButtonText (proc.isPreviewPlaying() ? "Stop" : "Play");
    proc.drainCapturedNotes();
    captureButton.setColour (juce::TextButton::buttonColourId, proc.isCaptureArmed() ? juce::Colour (0xffd9435a) : juce::Colour (0xff2b2f3a));
    captureButton.setButtonText (proc.isCaptureArmed() ? "Capturing..." : "Capture MIDI");
    status.setText (juce::String (proc.getHostBpm(), 1) + " BPM   " + (host ? "host playing" : (proc.isPreviewPlaying() ? "preview" : "stopped")),
                    juce::dontSendNotification);
    // The host's time signature can change the pattern length.
    if (std::abs (proc.getPatternBeats() - chordGridBeatsCache) > 1e-9 || std::abs (proc.getSnapBeats() - snapCache) > 1e-9)
    {
        chordGridBeatsCache = proc.getPatternBeats();
        snapCache = proc.getSnapBeats();
        chordGrid.refresh();
        rootGrid.refresh();
    }
}
