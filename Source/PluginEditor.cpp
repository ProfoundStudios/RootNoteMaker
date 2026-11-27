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
    showNames = l != Lane::roots;
    refresh();
}

void NoteGrid::setLane (Lane l, int lo, int hi)
{
    lane = l;
    lowPitch = lo;
    highPitch = hi;
    topPitch = -1.0f;
    drag = Drag::none;
    dragIndices.clear();
    hoverIndex = -1;
    refresh();
}

juce::Colour NoteGrid::laneColour (Lane l)
{
    switch (l)
    {
        case Lane::roots: return rootCol;
        case Lane::chords: return chordCol;
        case Lane::melody: return juce::Colour (0xffff6fb5);
        case Lane::counter: return juce::Colour (0xff8be28b);
    }
    return chordCol;
}

void NoteGrid::refresh()
{
    if (drag == Drag::none)
        notes = proc.getNotes (lane);
    patternBeats = proc.getPatternBeats();
    snap = proc.getSnapBeats();
    beatsPerBar = proc.getBeatsPerBar();
    ghost = (lane == Lane::melody || lane == Lane::counter) ? proc.getNotes (Lane::chords) : std::vector<rnm::Note>();
    if (showNames)
        labels = proc.getChordLabels();
    clampScroll();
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

float NoteGrid::rowHeight() const
{
    static const float levels[] { 0.0f, 9.0f, 11.0f, 13.0f, 16.0f, 19.0f, 23.0f, 28.0f, 34.0f };
    const auto g = gridArea();
    const float fit = juce::jmax (1.0f, (float) g.getHeight() / (float) (highPitch - lowPitch + 1));
    return zoom <= 0 ? fit : juce::jmax (fit, levels[juce::jlimit (0, maxZoom, zoom)]);
}

float NoteGrid::visibleRows() const
{
    return (float) gridArea().getHeight() / rowHeight();
}

void NoteGrid::clampScroll()
{
    if (gridArea().getHeight() <= 0)
        return; // not laid out yet
    const float rows = visibleRows();
    const float minTop = (float) lowPitch + rows - 1.0f;
    if (topPitch < 0.0f)
    {
        // Start centred on the notes, or the middle of the range.
        float lo = 1e9f, hi = -1e9f;
        for (const auto& n : notes)
        {
            lo = juce::jmin (lo, (float) n.pitch);
            hi = juce::jmax (hi, (float) n.pitch);
        }
        const float c = lo <= hi ? (lo + hi) * 0.5f : (lowPitch + highPitch) * 0.5f;
        topPitch = c + rows * 0.5f;
    }
    topPitch = juce::jlimit (juce::jmin (minTop, (float) highPitch), (float) highPitch, topPitch);
}

void NoteGrid::centreOn (float pitch)
{
    topPitch = pitch + visibleRows() * 0.5f;
    clampScroll();
    repaint();
}

void NoteGrid::setZoom (int level)
{
    level = juce::jlimit (0, maxZoom, level);
    if (level == zoom)
        return;
    if (topPitch < 0.0f || gridArea().getHeight() <= 0)
    {
        zoom = level; // not laid out yet: resized() centres it
    }
    else
    {
        const float centre = topPitch - visibleRows() * 0.5f;
        zoom = level;
        topPitch = centre + visibleRows() * 0.5f;
        clampScroll();
    }
    repaint();
    if (onViewChanged)
        onViewChanged();
}

void NoteGrid::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    if (e.mods.isCommandDown() || e.mods.isCtrlDown())
    {
        zoomBy (w.deltaY > 0 ? 1 : -1);
        return;
    }
    topPitch += w.deltaY * 12.0f;
    clampScroll();
    repaint();
    if (onViewChanged)
        onViewChanged();
}

float NoteGrid::yForPitch (int pitch) const
{
    const auto g = gridArea();
    const float top = topPitch < 0.0f ? (float) highPitch : topPitch;
    return (float) g.getY() + (top - (float) pitch) * rowHeight();
}

double NoteGrid::beatAtX (float x) const
{
    const auto g = gridArea();
    return juce::jlimit (0.0, patternBeats, (double) (x - (float) g.getX()) / (double) g.getWidth() * patternBeats);
}

int NoteGrid::pitchAtY (float y) const
{
    const auto g = gridArea();
    const float top = topPitch < 0.0f ? (float) highPitch : topPitch;
    return juce::jlimit (lowPitch, highPitch, (int) std::ceil (top - (y - (float) g.getY()) / rowHeight() - 1e-4f));
}

juce::Rectangle<float> NoteGrid::noteBounds (const rnm::Note& n) const
{
    const float rowH = rowHeight();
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
    const float rowH = rowHeight();
    const auto colour = laneColour (lane);
    g.saveState();
    g.reduceClipRegion (juce::Rectangle<int> (0, area.getY(), getWidth(), area.getHeight()));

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
        if (rowH >= 13.0f && rnm::pitchClass (p) != 0)
        {
            g.setColour (isBlackKey (p) ? juce::Colour (0xff9aa3b5) : juce::Colour (0xff6b7282));
            g.setFont (juce::FontOptions (juce::jmin (11.0f, rowH - 3.0f)));
            g.drawText (rnm::midiNoteName (p), juce::Rectangle<float> (2.0f, y, keyboardWidth - 6.0f, rowH), juce::Justification::centredRight);
        }
        if (rnm::pitchClass (p) == 0)
        {
            g.setColour (juce::Colour (0xff4b5262));
            g.setFont (juce::FontOptions (juce::jlimit (10.0f, 12.0f, rowH - 2.0f), juce::Font::bold));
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

    // The chords, faintly, under a harmony lane
    for (const auto& n : ghost)
        if (n.pitch >= lowPitch && n.pitch <= highPitch && n.start < patternBeats)
        {
            g.setColour (chordCol.withAlpha (0.18f));
            g.fillRoundedRectangle (noteBounds (n), 2.0f);
        }

    g.restoreState();

    // Chord names strip (click a name for that chord's style menu)
    if (showNames)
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
            const bool own = l.rootStyle >= 0;
            g.setColour (own ? accent.withAlpha (0.35f) : chordCol.withAlpha (0.18f));
            g.fillRoundedRectangle (r, 4.0f);
            if (own)
            {
                g.setColour (accent);
                g.drawRoundedRectangle (r, 4.0f, 1.0f);
            }
            g.setColour (juce::Colours::white);
            g.drawFittedText (l.name + juce::String::fromUTF8 (" \xe2\x96\xbe"), r.toNearestInt().reduced (3, 0),
                              juce::Justification::centredLeft, 1, 0.7f);
        }
    }

    // Notes
    g.saveState();
    g.reduceClipRegion (area);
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

    // Scroll position when zoomed in
    if (visibleRows() < (float) (highPitch - lowPitch + 1) - 0.01f)
    {
        const float total = (float) (highPitch - lowPitch + 1);
        const float frac0 = ((float) highPitch - topPitch) / total, frac1 = frac0 + visibleRows() / total;
        g.setColour (juce::Colours::white.withAlpha (0.25f));
        g.fillRoundedRectangle ((float) area.getRight() - 5.0f, (float) area.getY() + frac0 * (float) area.getHeight(), 3.0f,
                                (frac1 - frac0) * (float) area.getHeight(), 1.5f);
    }
    g.restoreState();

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
        const double beat = beatAtX (e.position.x);
        proc.auditionChordAt (beat);
        for (const auto& l : labels)
            if (beat >= l.start - 1e-9 && beat < l.start + l.length - 1e-9)
            {
                showChordMenu (l);
                break;
            }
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
        if (lane != Lane::roots && e.mods.isShiftDown())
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

void NoteGrid::showChordMenu (const ChordLabel& label)
{
    const auto options = proc.getChordOptions (label.start);
    if (options.empty())
        return;
    const int styleNow = (int) proc.apvts.getRawParameterValue (ParamIDs::style)->load();
    juce::PopupMenu m;
    m.addSectionHeader ("Style for this chord only");
    m.addItem (1000, "Follow the pattern's style (" + juce::String (rnm::styleLibrary()[(size_t) styleNow].name) + ")", true, label.rootStyle < 0);
    m.addSeparator();
    juce::StringArray seen;
    for (const auto& o : options)
    {
        juce::String text = o.chordName + "      " + juce::String (rnm::styleLibrary()[(size_t) o.style].name);
        m.addItem (1 + o.style, text, true, label.rootStyle == o.style);
    }
    const double start = label.start;
    juce::Component::SafePointer<NoteGrid> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withTargetScreenArea (
                         localAreaToGlobal (juce::Rectangle<int> ((int) xForBeat (start), 0, 160, labelHeight()))),
                     [safe, start] (int result) {
                         if (safe == nullptr || result == 0)
                             return;
                         safe->proc.setRootStyle (start, result == 1000 ? -1 : result - 1);
                         safe->proc.auditionChordAt (start);
                     });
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

// ==== Circle of fifths ======================================================================

namespace
{
constexpr float pi = juce::MathConstants<float>::pi;
}

juce::Point<float> CircleOfFifths::centreOf (const rnm::Key& k) const
{
    const auto b = getLocalBounds().toFloat();
    const float R = juce::jmin (b.getWidth(), b.getHeight()) * 0.5f - 4.0f;
    const bool minor = rnm::isMinorKey (k);
    const int major = minor ? rnm::pitchClass (k.tonic + 3) : k.tonic;
    const int i = rnm::circlePosition (major);
    const float a = -pi * 0.5f + (float) i * pi / 6.0f;
    const float rr = minor ? R * 0.54f : R * 0.84f;
    return b.getCentre() + juce::Point<float> (std::cos (a), std::sin (a)) * rr;
}

std::optional<rnm::Key> CircleOfFifths::keyAt (juce::Point<float> p) const
{
    const auto b = getLocalBounds().toFloat();
    const float R = juce::jmin (b.getWidth(), b.getHeight()) * 0.5f - 4.0f;
    const auto d = p - b.getCentre();
    const float r = std::hypot (d.x, d.y);
    if (r > R || r < R * 0.38f)
        return {};
    float a = std::atan2 (d.y, d.x) + pi * 0.5f;
    if (a < 0.0f)
        a += 2.0f * pi;
    const int i = (int) std::lround (a / (pi / 6.0f)) % 12;
    const int major = rnm::pitchClass (i * 7);
    if (r >= R * 0.68f)
        return rnm::Key { major, rnm::findScale ("Major (Ionian)") };
    return rnm::Key { rnm::pitchClass (major + 9), rnm::findScale ("Natural Minor (Aeolian)") };
}

void CircleOfFifths::paint (juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    const auto c = b.getCentre();
    const float R = juce::jmin (b.getWidth(), b.getHeight()) * 0.5f - 4.0f;
    const auto home = rnm::homeKey (proc.currentKey());
    const auto related = rnm::relatedKeys (home);
    const auto bridge = proc.getBridgeKey();
    auto same = [] (const rnm::Key& a, const rnm::Key& k) { return a.tonic == k.tonic && rnm::isMinorKey (a) == rnm::isMinorKey (k); };

    for (int ring = 0; ring < 2; ++ring)
    {
        const float r0 = ring == 0 ? R * 0.68f : R * 0.40f, r1 = ring == 0 ? R : R * 0.68f;
        for (int i = 0; i < 12; ++i)
        {
            const int major = rnm::pitchClass (i * 7);
            const rnm::Key k = ring == 0 ? rnm::Key { major, rnm::findScale ("Major (Ionian)") }
                                         : rnm::Key { rnm::pitchClass (major + 9), rnm::findScale ("Natural Minor (Aeolian)") };
            const float a0 = (float) i * pi / 6.0f - pi / 12.0f, a1 = a0 + pi / 6.0f;
            juce::Path seg;
            seg.addPieSegment (c.x - r1, c.y - r1, 2 * r1, 2 * r1, a0, a1, r0 / r1);

            juce::Colour fill = ring == 0 ? juce::Colour (0xff252932) : juce::Colour (0xff20242c);
            for (size_t j = 0; j < related.size(); ++j)
                if (same (related[j].key, k))
                    fill = chordCol.withAlpha (j < 5 ? 0.42f : 0.17f).overlaidWith (juce::Colours::transparentBlack);
            if (same (home, k))
                fill = accent;
            g.setColour (fill);
            g.fillPath (seg);
            g.setColour (bg);
            g.strokePath (seg, juce::PathStrokeType (1.5f));
            if (bridge && same (rnm::homeKey (*bridge), k))
            {
                g.setColour (rootCol);
                g.strokePath (seg, juce::PathStrokeType (3.0f));
            }
            if (selected && same (rnm::homeKey (*selected), k))
            {
                g.setColour (juce::Colours::white);
                g.strokePath (seg, juce::PathStrokeType (2.0f));
            }
            const float am = (a0 + a1) * 0.5f - pi * 0.5f, rm = (r0 + r1) * 0.5f;
            const auto tp = c + juce::Point<float> (std::cos (am), std::sin (am)) * rm;
            g.setColour (juce::Colours::white.withAlpha (same (home, k) ? 1.0f : 0.85f));
            g.setFont (juce::FontOptions (ring == 0 ? 14.0f : 11.5f, ring == 0 ? juce::Font::bold : juce::Font::plain));
            g.drawText (rnm::shortKeyName (k), juce::Rectangle<float> (60.0f, 18.0f).withCentre (tp), juce::Justification::centred);
        }
    }
    g.setColour (textDim);
    g.setFont (juce::FontOptions (11.0f));
    g.drawText ("majors outside", juce::Rectangle<float> (120.0f, 14.0f).withCentre (c.translated (0, -7)), juce::Justification::centred);
    g.drawText ("minors inside", juce::Rectangle<float> (120.0f, 14.0f).withCentre (c.translated (0, 7)), juce::Justification::centred);
}

void CircleOfFifths::mouseDown (const juce::MouseEvent& e)
{
    if (auto k = keyAt (e.position))
    {
        selected = k;
        // Hear its tonic chord
        const auto ch = rnm::diatonicChord (*k, k->tonic, rnm::Extension::triad);
        for (int iv : ch.intervals)
            proc.auditionNoteOn (60 + rnm::pitchClass (ch.root - 0) % 12 + iv - (ch.root > 6 ? 12 : 0), 85);
        juce::Component::SafePointer<CircleOfFifths> safe (this);
        const auto pitches = ch.intervals;
        const int root = ch.root;
        juce::Timer::callAfterDelay (600, [safe, pitches, root] {
            if (safe != nullptr)
                for (int iv : pitches)
                    safe->proc.auditionNoteOff (60 + root % 12 + iv - (root > 6 ? 12 : 0));
        });
        repaint();
        if (onSelect)
            onSelect();
    }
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
    if (match.key.tonic == cur.tonic && match.key.scale == cur.scale)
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
    return juce::isPositiveAndBelow (row, (int) styles.size())
               ? juce::String (styles[(size_t) row].description) + " Click a chord name on the grid to give one chord its own style."
               : juce::String();
}

int RootNoteMakerEditor::SectionListModel::getNumRows() { return (int) proc.getSections().size(); }

void RootNoteMakerEditor::SectionListModel::paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected)
{
    const auto& secs = proc.getSections();
    if (! juce::isPositiveAndBelow (row, (int) secs.size()))
        return;
    const auto& s = secs[(size_t) row];
    if (selected)
    {
        g.setColour (accent.withAlpha (0.3f));
        g.fillRect (0, 0, w, h);
        g.setColour (accent);
        g.fillRect (0, 0, 3, h);
    }
    g.setColour (juce::Colours::white);
    g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
    g.drawText (s.name, 8, 2, w - 70, 16, juce::Justification::centredLeft, true);
    g.setColour (textDim);
    g.setFont (juce::FontOptions (11.0f));
    g.drawText (juce::String (rnm::shortKeyName (s.key)) + "  " + juce::String (s.lengthBeats() / proc.getBeatsPerBar(), 0) + " bars", w - 90, 2, 84, 16,
                juce::Justification::centredRight);
    g.setFont (juce::FontOptions (12.0f));
    g.drawText (proc.sectionProgression (row).summary(), 8, 19, w - 12, 16, juce::Justification::centredLeft, true);
}

void RootNoteMakerEditor::SectionListModel::listBoxItemDoubleClicked (int row, const juce::MouseEvent&) { proc.loadSection (row); }

juce::String RootNoteMakerEditor::SectionListModel::getTooltipForRow (int row)
{
    const auto& secs = proc.getSections();
    return juce::isPositiveAndBelow (row, (int) secs.size()) ? juce::String (secs[(size_t) row].description) + " Double-click to load it." : juce::String();
}

// ==== Editor ===============================================================================

RootNoteMakerEditor::RootNoteMakerEditor (RootNoteMakerProcessor& p)
    : AudioProcessorEditor (&p),
      proc (p),
      dragChords ("Drag chords", [&p] { return p.writeMidiToTempFile (ExportWhat::chords); }),
      dragRoots ("Drag roots", [&p] { return p.writeMidiToTempFile (ExportWhat::roots); }),
      dragBoth ("Drag both", [&p] { return p.writeMidiToTempFile (ExportWhat::both); }),
      dragMelody ("Drag counter melody", [&p] { return p.writeMidiToTempFile (ExportWhat::melody); }),
      dragCounter ("Drag counter chords", [&p] { return p.writeMidiToTempFile (ExportWhat::counter); }),
      dragSection ("Drag part", [this] { return proc.writeSectionMidiToTempFile (sectionList.getSelectedRow()); }),
      topGrid (p, Lane::chords, 36, 88),
      rootGrid (p, Lane::roots, 28, 64)
{
    lnf.setColourScheme (juce::LookAndFeel_V4::getMidnightColourScheme());
    lnf.setColour (juce::ComboBox::backgroundColourId, panel.brighter (0.08f));
    lnf.setColour (juce::ListBox::backgroundColourId, panel);
    lnf.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff2b2f3a));
    lnf.setColour (juce::TextButton::buttonOnColourId, accent.withAlpha (0.75f));
    lnf.setColour (juce::Slider::thumbColourId, accent);
    lnf.setColour (juce::Slider::rotarySliderFillColourId, accent);
    setLookAndFeel (&lnf);

    auto setupLabel = [this] (juce::Label& l, const juce::String& text, float size = 13.0f, bool bold = false) {
        l.setText (text, juce::dontSendNotification);
        l.setFont (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain));
        l.setColour (juce::Label::textColourId, bold ? juce::Colours::white : textDim);
        content.addAndMakeVisible (l);
    };
    setupLabel (title, "RootNoteMaker", 20.0f, true);
    setupLabel (status, "");
    status.setJustificationType (juce::Justification::centredRight);
    setupLabel (barsLabel, "Bars");
    setupLabel (snapLabel, "Grid");
    setupLabel (volumeLabel, "Volume");
    setupLabel (reverbLabel, "Room");
    setupLabel (rootsHeading, "ROOT NOTES", 11.0f, true);
    rootsHeading.setColour (juce::Label::textColourId, rootCol);

    // Chords tab
    setupLabel (keyLabel, "Key");
    setupLabel (scaleLabel, "Scale");
    setupLabel (detected, "");
    detected.setColour (juce::Label::textColourId, juce::Colours::white);
    setupLabel (scalesHeading, "Scales your roots fit", 13.0f, true);
    setupLabel (stylesHeading, "Chord styles (simple to complex)", 13.0f, true);
    setupLabel (voicingLabel, "Voicing");
    // Harmonizer tab
    setupLabel (melodyHeading, "Counter melody", 14.0f, true);
    setupLabel (counterHeading, "Counter chords", 14.0f, true);
    setupLabel (harmonyHelp, "Both follow your chords and key, and update when the chords change. "
                             "Edit them on the top grid (Counter melody / Counter chords tabs). "
                             "Load a song part or drop a MIDI file in, then harmonize it.");
    // Song tab
    setupLabel (songHeading, "Song parts", 14.0f, true);
    setupLabel (songSourceLabel, "");
    setupLabel (bridgeKeyLabel, "");
    setupLabel (songHelp, "Double-click a part (or Load into grid) to edit, harmonize and hear it; Undo brings the "
                          "previous grid back. Drop a .mid file anywhere on the plugin to load your own MIDI.");
    // Circle tab
    setupLabel (circleHeading, "Circle of fifths", 14.0f, true);
    setupLabel (circleInfo, "");
    circleInfo.setColour (juce::Label::textColourId, juce::Colours::white.withAlpha (0.85f));
    circleInfo.setJustificationType (juce::Justification::topLeft);
    for (auto* l : { &harmonyHelp, &songHelp, &songSourceLabel, &bridgeKeyLabel })
        l->setJustificationType (juce::Justification::topLeft);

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
    for (const auto& v : rnm::melodyStyleNames())
        melodyStyleBox.addItem (v, melodyStyleBox.getNumItems() + 1);
    for (const auto& v : rnm::counterChordStyleNames())
        counterStyleBox.addItem (v, counterStyleBox.getNumItems() + 1);
    for (auto* c : { &keyBox, &scaleBox, &barsBox, &snapBox, &voicingBox, &melodyStyleBox, &counterStyleBox })
        content.addAndMakeVisible (c);
    melodyStyleBox.setSelectedItemIndex (proc.getHarmonyStyle (Lane::melody), juce::dontSendNotification);
    counterStyleBox.setSelectedItemIndex (proc.getHarmonyStyle (Lane::counter), juce::dontSendNotification);
    melodyStyleBox.onChange = [this] {
        proc.setHarmonyStyle (Lane::melody, melodyStyleBox.getSelectedItemIndex());
        proc.generateHarmony (Lane::melody, false);
        showLane (Lane::melody);
    };
    counterStyleBox.onChange = [this] {
        proc.setHarmonyStyle (Lane::counter, counterStyleBox.getSelectedItemIndex());
        proc.generateHarmony (Lane::counter, false);
        showLane (Lane::counter);
    };

    keyAtt = std::make_unique<ComboAttachment> (proc.apvts, ParamIDs::key, keyBox);
    scaleAtt = std::make_unique<ComboAttachment> (proc.apvts, ParamIDs::scale, scaleBox);
    barsAtt = std::make_unique<ComboAttachment> (proc.apvts, ParamIDs::bars, barsBox);
    snapAtt = std::make_unique<ComboAttachment> (proc.apvts, ParamIDs::snap, snapBox);
    voicingAtt = std::make_unique<ComboAttachment> (proc.apvts, ParamIDs::voicing, voicingBox);

    for (auto* t : { &bassToggle, &hearRootsToggle, &hearChordsToggle, &midiOutToggle, &hearMelodyToggle, &hearCounterToggle })
        content.addAndMakeVisible (t);
    bassAtt = std::make_unique<ButtonAttachment> (proc.apvts, ParamIDs::bass, bassToggle);
    hearRootsAtt = std::make_unique<ButtonAttachment> (proc.apvts, ParamIDs::hearRoots, hearRootsToggle);
    hearChordsAtt = std::make_unique<ButtonAttachment> (proc.apvts, ParamIDs::hearChords, hearChordsToggle);
    midiOutAtt = std::make_unique<ButtonAttachment> (proc.apvts, ParamIDs::midiOut, midiOutToggle);
    hearMelodyAtt = std::make_unique<ButtonAttachment> (proc.apvts, ParamIDs::hearMelody, hearMelodyToggle);
    hearCounterAtt = std::make_unique<ButtonAttachment> (proc.apvts, ParamIDs::hearCounter, hearCounterToggle);

    for (auto* s : { &volumeSlider, &reverbSlider })
    {
        s->setSliderStyle (juce::Slider::LinearHorizontal);
        s->setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        content.addAndMakeVisible (s);
    }
    volumeAtt = std::make_unique<SliderAttachment> (proc.apvts, ParamIDs::volume, volumeSlider);
    reverbAtt = std::make_unique<SliderAttachment> (proc.apvts, ParamIDs::reverb, reverbSlider);

    for (auto* b : { &captureButton, &playButton, &undoButton, &redoButton, &generateButton, &clearRootsButton, &clearChordsButton,
                     &saveButton, &melodyGenButton, &melodyNewButton, &counterGenButton, &counterNewButton, &useGridButton,
                     &loadSectionButton, &importButton, &bridgeButton, &switchKeyButton, &clearBridgeButton })
        content.addAndMakeVisible (b);
    generateButton.setColour (juce::TextButton::buttonColourId, accent.withAlpha (0.7f));
    for (auto* b : { &melodyGenButton, &counterGenButton, &loadSectionButton })
        b->setColour (juce::TextButton::buttonColourId, accent.withAlpha (0.7f));

    playButton.onClick = [this] { proc.setPreviewPlaying (! proc.isPreviewPlaying()); };
    captureButton.onClick = [this] { proc.setCaptureArmed (! proc.isCaptureArmed()); };
    undoButton.onClick = [this] { proc.undo(); };
    redoButton.onClick = [this] { proc.redo(); };
    generateButton.onClick = [this] {
        proc.generate();
        showLane (Lane::chords);
    };
    clearRootsButton.onClick = [this] { proc.clearLane (Lane::roots); };
    clearChordsButton.onClick = [this] { proc.clearLane (topGrid.getLane()); };
    saveButton.onClick = [this] {
        const auto lane = topGrid.getLane();
        const auto what = lane == Lane::melody ? ExportWhat::melody : lane == Lane::counter ? ExportWhat::counter : ExportWhat::chords;
        chooser = std::make_unique<juce::FileChooser> ("Save as MIDI",
                                                       juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("RootNoteMaker.mid"),
                                                       "*.mid");
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting,
                              [this, what] (const juce::FileChooser& fc) {
                                  auto f = fc.getResult();
                                  if (f != juce::File())
                                      proc.saveMidi (f.withFileExtension ("mid"), what);
                              });
    };
    melodyGenButton.onClick = [this] {
        proc.generateHarmony (Lane::melody, false);
        showLane (Lane::melody);
    };
    melodyNewButton.onClick = [this] {
        proc.generateHarmony (Lane::melody, true);
        showLane (Lane::melody);
    };
    counterGenButton.onClick = [this] {
        proc.generateHarmony (Lane::counter, false);
        showLane (Lane::counter);
    };
    counterNewButton.onClick = [this] {
        proc.generateHarmony (Lane::counter, true);
        showLane (Lane::counter);
    };
    useGridButton.onClick = [this] { proc.useGridAsSongSource(); };
    loadSectionButton.onClick = [this] {
        if (sectionList.getSelectedRow() >= 0)
        {
            proc.loadSection (sectionList.getSelectedRow());
            showLane (Lane::chords);
        }
        else
            showMessage ("Pick a song part first.");
    };
    importButton.onClick = [this] {
        chooser = std::make_unique<juce::FileChooser> ("Load a MIDI file", juce::File::getSpecialLocation (juce::File::userDocumentsDirectory), "*.mid;*.midi");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this] (const juce::FileChooser& fc) {
            auto f = fc.getResult();
            if (f.existsAsFile())
                filesDropped ({ f.getFullPathName() }, 0, 0);
        });
    };
    bridgeButton.onClick = [this] {
        if (circle.selected)
        {
            proc.setBridgeKey (circle.selected);
            showMessage ("The bridge now visits " + juce::String (rnm::shortKeyName (*circle.selected)) + ". See Song parts.");
        }
    };
    switchKeyButton.onClick = [this] {
        if (circle.selected)
            proc.chooseScale (*circle.selected);
    };
    clearBridgeButton.onClick = [this] { proc.setBridgeKey ({}); };
    circle.onSelect = [this] { updateCircleInfo(); };
    content.addAndMakeVisible (circle);

    // Tabs
    const char* tabNames[] { "Chords", "Harmonizer", "Song parts", "Circle of 5ths" };
    for (int i = 0; i < 4; ++i)
    {
        tabButtons[(size_t) i].setButtonText (tabNames[i]);
        tabButtons[(size_t) i].setClickingTogglesState (false);
        tabButtons[(size_t) i].onClick = [this, i] { showTab (i); };
        content.addAndMakeVisible (tabButtons[(size_t) i]);
    }
    const char* laneNames[] { "Chords", "Counter melody", "Counter chords" };
    for (int i = 0; i < 3; ++i)
    {
        laneButtons[(size_t) i].setButtonText (laneNames[i]);
        laneButtons[(size_t) i].onClick = [this, i] { showLane (i == 0 ? Lane::chords : i == 1 ? Lane::melody : Lane::counter); };
        content.addAndMakeVisible (laneButtons[(size_t) i]);
    }

    playButton.setTooltip ("Play the pattern on its own when the host is stopped. When FL Studio plays, the pattern follows its tempo and position.");
    captureButton.setTooltip ("Record root notes from FL Studio: draw them in this channel's piano roll (or play a keyboard), "
                              "arm Capture MIDI and play the song. Notes land on the grid as roots.");
    generateButton.setTooltip ("Rebuild the chords from the root notes (replaces manual chord edits; Undo brings them back).");
    dragChords.setTooltip ("Drag the chords into FL Studio's piano roll or playlist, then pick any instrument for them.");
    dragRoots.setTooltip ("Drag the root notes (bass line) into FL Studio.");
    dragBoth.setTooltip ("Drag chords and roots as one MIDI clip.");
    dragSection.setTooltip ("Drag the selected song part (chords in the current style, with roots) into FL Studio.");
    bassToggle.setTooltip ("Put the root note you entered under every chord, as its bass note.");
    midiOutToggle.setTooltip ("Also send the pattern as MIDI out of the plugin, so another FL Studio channel can play it live.");
    useGridButton.setTooltip ("Build the song parts from what is on the grid now.");
    bridgeButton.setTooltip ("The Bridge song part moves to this key and comes back home on the V chord.");

    for (auto* d : { &dragChords, &dragRoots, &dragBoth, &dragMelody, &dragCounter, &dragSection })
        content.addAndMakeVisible (d);

    scaleList.setRowHeight (22);
    styleList.setRowHeight (38);
    sectionList.setRowHeight (40);
    for (auto* l : { &scaleList, &styleList, &sectionList })
    {
        l->setColour (juce::ListBox::backgroundColourId, panel);
        l->setColour (juce::ListBox::outlineColourId, lineBeat);
        l->setOutlineThickness (1);
        content.addAndMakeVisible (l);
    }
    sectionList.selectRow (0);
    content.addAndMakeVisible (topGrid);
    content.addAndMakeVisible (rootGrid);

    // Overall size and zoom
    sizeLabel.setText ("Size", juce::dontSendNotification);
    sizeLabel.setColour (juce::Label::textColourId, textDim);
    content.addAndMakeVisible (sizeLabel);
    for (int pct : { 75, 90, 100, 110, 125, 150, 175, 200 })
        sizeBox.addItem (juce::String (pct) + "%", pct);
    sizeBox.onChange = [this] { applyScale ((float) sizeBox.getSelectedId() / 100.0f); };
    sizeBox.setTooltip ("Overall plugin size. Remembered when you close and reopen the plugin, and saved with the project.");
    content.addAndMakeVisible (sizeBox);
    for (auto* zl : { &topZoomLabel, &rootZoomLabel })
    {
        zl->setText ("Zoom", juce::dontSendNotification);
        zl->setColour (juce::Label::textColourId, textDim);
        zl->setJustificationType (juce::Justification::centredRight);
        content.addAndMakeVisible (zl);
    }
    topZoomIn.onClick = [this] { topGrid.zoomBy (1); };
    topZoomOut.onClick = [this] { topGrid.zoomBy (-1); };
    rootZoomIn.onClick = [this] { rootGrid.zoomBy (1); };
    rootZoomOut.onClick = [this] { rootGrid.zoomBy (-1); };
    for (auto* b : { &topZoomIn, &topZoomOut, &rootZoomIn, &rootZoomOut })
    {
        b->setTooltip ("Zoom the piano roll in or out (taller keys). Ctrl + mouse wheel zooms, the mouse wheel scrolls.");
        content.addAndMakeVisible (b);
    }
    auto saveView = [this] {
        proc.ui.zoom[0] = topGrid.getZoom();
        proc.ui.zoom[1] = rootGrid.getZoom();
        proc.ui.topPitch[1] = rootGrid.getTopPitch();
        topZoomOut.setEnabled (topGrid.getZoom() > 0);
        topZoomIn.setEnabled (topGrid.getZoom() < NoteGrid::maxZoom);
        rootZoomOut.setEnabled (rootGrid.getZoom() > 0);
        rootZoomIn.setEnabled (rootGrid.getZoom() < NoteGrid::maxZoom);
    };
    topGrid.onViewChanged = saveView;
    rootGrid.onViewChanged = saveView;

    content.paintFn = [this] (juce::Graphics& g) {
        g.fillAll (bg);
        g.setColour (panel);
        g.fillRect (0, 0, content.getWidth(), 48);
        g.fillRect (0, content.getHeight() - 60, content.getWidth(), 60);
    };
    addAndMakeVisible (content);

    setWantsKeyboardFocus (true);
    proc.addChangeListener (this);
    setResizable (true, true);
    const auto saved = proc.ui; // setResizeLimits() below triggers resized(), which overwrites proc.ui
    uiScale = juce::jlimit (0.5f, 2.5f, saved.scale);
    sizeBox.setSelectedId (juce::roundToInt (uiScale * 100.0f), juce::dontSendNotification);
    setResizeLimits ((int) (1040 * uiScale), (int) (680 * uiScale), (int) (2400 * uiScale), (int) (1600 * uiScale));
    setSize (juce::roundToInt ((float) juce::jmax (1040, saved.width) * uiScale), juce::roundToInt ((float) juce::jmax (680, saved.height) * uiScale));
    topGrid.setZoom (saved.zoom[0]);
    rootGrid.setZoom (saved.zoom[1]);
    if (saved.topPitch[1] >= 0.0f)
        rootGrid.setTopPitch (saved.topPitch[1]);
    saveView();
    showTab (chordsTab);
    showLane (Lane::chords);
    refreshAll();
    startTimerHz (30);
}

RootNoteMakerEditor::~RootNoteMakerEditor()
{
    proc.removeChangeListener (this);
    setLookAndFeel (nullptr);
}

void RootNoteMakerEditor::showTab (int tab)
{
    currentTab = juce::jlimit (0, 3, tab);
    for (int i = 0; i < 4; ++i)
        tabButtons[(size_t) i].setToggleState (i == currentTab, juce::dontSendNotification);
    const std::vector<juce::Component*> pages[4] {
        { &keyLabel, &keyBox, &scaleLabel, &scaleBox, &detected, &scalesHeading, &scaleList, &stylesHeading, &styleList, &voicingLabel,
          &voicingBox, &bassToggle },
        { &melodyHeading, &melodyStyleBox, &melodyGenButton, &melodyNewButton, &hearMelodyToggle, &dragMelody, &counterHeading,
          &counterStyleBox, &counterGenButton, &counterNewButton, &hearCounterToggle, &dragCounter, &harmonyHelp },
        { &songHeading, &songSourceLabel, &useGridButton, &sectionList, &loadSectionButton, &dragSection, &bridgeKeyLabel, &importButton,
          &songHelp },
        { &circleHeading, &circle, &circleInfo, &bridgeButton, &switchKeyButton, &clearBridgeButton },
    };
    for (int i = 0; i < 4; ++i)
        for (auto* c : pages[i])
            c->setVisible (i == currentTab);
    if (currentTab == harmonizerTab && topGrid.getLane() == Lane::chords)
        showLane (proc.getNotes (Lane::counter).empty() || ! proc.getNotes (Lane::melody).empty() ? Lane::melody : Lane::counter);
    if (currentTab == circleTab)
        updateCircleInfo();
    resized();
    refreshAll();
}

void RootNoteMakerEditor::showLane (Lane lane)
{
    const int idx = lane == Lane::melody ? 1 : lane == Lane::counter ? 2 : 0;
    for (int i = 0; i < 3; ++i)
    {
        laneButtons[(size_t) i].setToggleState (i == idx, juce::dontSendNotification);
        laneButtons[(size_t) i].setColour (juce::TextButton::buttonOnColourId,
                                           NoteGrid::laneColour (i == 0 ? Lane::chords : i == 1 ? Lane::melody : Lane::counter).withAlpha (0.55f));
    }
    if (lane == Lane::roots)
        lane = Lane::chords;
    if (lane == Lane::chords)
        topGrid.setLane (lane, 36, 88);
    else if (lane == Lane::melody)
        topGrid.setLane (lane, 55, 96);
    else
        topGrid.setLane (lane, 48, 96);
    clearChordsButton.setButtonText (idx == 0 ? "Clear chords" : idx == 1 ? "Clear melody" : "Clear counter");
    refreshAll();
}

void RootNoteMakerEditor::showMessage (const juce::String& m)
{
    message = m;
    messageUntil = juce::Time::getMillisecondCounter() + 5000;
}

void RootNoteMakerEditor::paint (juce::Graphics& g)
{
    g.fillAll (bg);
}

void RootNoteMakerEditor::applyScale (float newScale)
{
    newScale = juce::jlimit (0.5f, 2.5f, newScale);
    if (std::abs (newScale - uiScale) < 1e-4f)
        return;
    const int baseW = juce::roundToInt ((float) getWidth() / uiScale), baseH = juce::roundToInt ((float) getHeight() / uiScale);
    uiScale = newScale;
    proc.ui.scale = newScale;
    sizeBox.setSelectedId (juce::roundToInt (newScale * 100.0f), juce::dontSendNotification);
    applyingScale = true;
    setResizeLimits ((int) (1040 * uiScale), (int) (680 * uiScale), (int) (2400 * uiScale), (int) (1600 * uiScale));
    setSize (juce::roundToInt ((float) baseW * uiScale), juce::roundToInt ((float) baseH * uiScale));
    applyingScale = false;
    resized();
}

void RootNoteMakerEditor::paintOverChildren (juce::Graphics& g)
{
    if (fileOver)
    {
        g.setColour (accent.withAlpha (0.18f));
        g.fillRect (getLocalBounds());
        g.setColour (juce::Colours::white);
        g.setFont (juce::FontOptions (22.0f, juce::Font::bold));
        g.drawText ("Drop MIDI to load it as roots (and chords)", getLocalBounds(), juce::Justification::centred);
    }
}

void RootNoteMakerEditor::resized()
{
    // Lay out at the unscaled size, then scale the whole thing.
    const int baseW = juce::jmax (1040, juce::roundToInt ((float) getWidth() / uiScale));
    const int baseH = juce::jmax (680, juce::roundToInt ((float) getHeight() / uiScale));
    content.setTransform (juce::AffineTransform::scale (uiScale));
    content.setBounds (0, 0, baseW, baseH);
    proc.ui.width = baseW;
    proc.ui.height = baseH;

    auto r = content.getLocalBounds();
    auto top = r.removeFromTop (48).reduced (12, 9);
    title.setBounds (top.removeFromLeft (160));
    barsLabel.setBounds (top.removeFromLeft (36));
    barsBox.setBounds (top.removeFromLeft (62));
    top.removeFromLeft (12);
    snapLabel.setBounds (top.removeFromLeft (34));
    snapBox.setBounds (top.removeFromLeft (70));
    top.removeFromLeft (12);
    playButton.setBounds (top.removeFromLeft (64));
    top.removeFromLeft (6);
    captureButton.setBounds (top.removeFromLeft (110));
    top.removeFromLeft (12);
    undoButton.setBounds (top.removeFromLeft (56));
    top.removeFromLeft (6);
    redoButton.setBounds (top.removeFromLeft (56));
    sizeBox.setBounds (top.removeFromRight (84));
    sizeLabel.setBounds (top.removeFromRight (36));
    top.removeFromRight (10);
    status.setBounds (top);

    auto bottom = r.removeFromBottom (60).reduced (12, 12);
    generateButton.setBounds (bottom.removeFromLeft (132));
    bottom.removeFromLeft (8);
    clearRootsButton.setBounds (bottom.removeFromLeft (88));
    bottom.removeFromLeft (6);
    clearChordsButton.setBounds (bottom.removeFromLeft (100));
    bottom.removeFromLeft (12);
    auto toggles = bottom.removeFromLeft (106);
    hearRootsToggle.setBounds (toggles.removeFromTop (toggles.getHeight() / 2));
    hearChordsToggle.setBounds (toggles);
    auto mix = bottom.removeFromLeft (160);
    auto mixTop = mix.removeFromTop (mix.getHeight() / 2);
    volumeLabel.setBounds (mixTop.removeFromLeft (50));
    volumeSlider.setBounds (mixTop);
    reverbLabel.setBounds (mix.removeFromLeft (50));
    reverbSlider.setBounds (mix);
    bottom.removeFromLeft (8);
    midiOutToggle.setBounds (bottom.removeFromLeft (84));
    saveButton.setBounds (bottom.removeFromRight (100));
    bottom.removeFromRight (8);
    const int dw = juce::jmin (130, (bottom.getWidth() - 16) / 3);
    dragBoth.setBounds (bottom.removeFromRight (dw));
    bottom.removeFromRight (8);
    dragRoots.setBounds (bottom.removeFromRight (dw));
    bottom.removeFromRight (8);
    dragChords.setBounds (bottom.removeFromRight (dw));

    r.reduce (12, 10);
    auto left = r.removeFromLeft (330);
    r.removeFromLeft (12);

    // Left tabs
    auto tabRow = left.removeFromTop (28);
    const int tw = tabRow.getWidth() / 4;
    for (int i = 0; i < 4; ++i)
        tabButtons[(size_t) i].setBounds (i == 3 ? tabRow : tabRow.removeFromLeft (tw));
    left.removeFromTop (10);

    {
        // Chords
        auto a = left;
        auto row = a.removeFromTop (26);
        keyLabel.setBounds (row.removeFromLeft (36));
        keyBox.setBounds (row.removeFromLeft (70));
        row.removeFromLeft (8);
        scaleLabel.setBounds (row.removeFromLeft (42));
        scaleBox.setBounds (row);
        a.removeFromTop (4);
        detected.setBounds (a.removeFromTop (22));
        a.removeFromTop (2);
        scalesHeading.setBounds (a.removeFromTop (20));
        scaleList.setBounds (a.removeFromTop (juce::jmax (110, a.getHeight() / 3)));
        a.removeFromTop (8);
        auto opts = a.removeFromBottom (28);
        voicingLabel.setBounds (opts.removeFromLeft (56));
        voicingBox.setBounds (opts.removeFromLeft (130));
        opts.removeFromLeft (10);
        bassToggle.setBounds (opts);
        a.removeFromBottom (6);
        stylesHeading.setBounds (a.removeFromTop (20));
        styleList.setBounds (a);
    }
    {
        // Harmonizer
        auto a = left;
        auto block = [&a] (juce::Label& h, juce::ComboBox& box, juce::Button& gen, juce::Button& idea, juce::Button& hear, FileDragSource& drag) {
            h.setBounds (a.removeFromTop (22));
            a.removeFromTop (4);
            box.setBounds (a.removeFromTop (26));
            a.removeFromTop (6);
            auto row = a.removeFromTop (28);
            gen.setBounds (row.removeFromLeft (100));
            row.removeFromLeft (6);
            idea.setBounds (row.removeFromLeft (90));
            row.removeFromLeft (10);
            hear.setBounds (row);
            a.removeFromTop (6);
            drag.setBounds (a.removeFromTop (32));
            a.removeFromTop (20);
        };
        block (melodyHeading, melodyStyleBox, melodyGenButton, melodyNewButton, hearMelodyToggle, dragMelody);
        block (counterHeading, counterStyleBox, counterGenButton, counterNewButton, hearCounterToggle, dragCounter);
        harmonyHelp.setBounds (a.removeFromTop (90));
    }
    {
        // Song parts
        auto a = left;
        songHeading.setBounds (a.removeFromTop (22));
        songSourceLabel.setBounds (a.removeFromTop (20));
        a.removeFromTop (2);
        useGridButton.setBounds (a.removeFromTop (26).removeFromLeft (170));
        a.removeFromTop (8);
        sectionList.setBounds (a.removeFromTop (6 * 40 + 2));
        a.removeFromTop (8);
        auto row = a.removeFromTop (32);
        loadSectionButton.setBounds (row.removeFromLeft (130));
        row.removeFromLeft (8);
        dragSection.setBounds (row);
        a.removeFromTop (10);
        bridgeKeyLabel.setBounds (a.removeFromTop (36));
        a.removeFromTop (4);
        importButton.setBounds (a.removeFromTop (26).removeFromLeft (150));
        a.removeFromTop (8);
        songHelp.setBounds (a.removeFromTop (70));
    }
    {
        // Circle
        auto a = left;
        circleHeading.setBounds (a.removeFromTop (22));
        const int side = juce::jmin (a.getWidth(), a.getHeight() - 160);
        circle.setBounds (a.removeFromTop (side).withSizeKeepingCentre (side, side));
        a.removeFromTop (8);
        circleInfo.setBounds (a.removeFromTop (78));
        auto row = a.removeFromTop (28);
        bridgeButton.setBounds (row.removeFromLeft (row.getWidth() / 2 - 3));
        row.removeFromLeft (6);
        switchKeyButton.setBounds (row);
        a.removeFromTop (6);
        clearBridgeButton.setBounds (a.removeFromTop (26).removeFromLeft (150));
    }

    // Grids
    auto laneRow = r.removeFromTop (24);
    topZoomIn.setBounds (laneRow.removeFromRight (28));
    laneRow.removeFromRight (3);
    topZoomOut.setBounds (laneRow.removeFromRight (28));
    topZoomLabel.setBounds (laneRow.removeFromRight (48));
    for (int i = 0; i < 3; ++i)
    {
        laneButtons[(size_t) i].setBounds (laneRow.removeFromLeft (i == 0 ? 90 : 130));
        laneRow.removeFromLeft (4);
    }
    r.removeFromTop (6);
    auto topArea = r.removeFromTop ((int) (r.getHeight() * 0.62f));
    topGrid.setBounds (topArea);
    auto rootRow = r.removeFromTop (24).withTrimmedTop (4);
    rootZoomIn.setBounds (rootRow.removeFromRight (28));
    rootRow.removeFromRight (3);
    rootZoomOut.setBounds (rootRow.removeFromRight (28));
    rootZoomLabel.setBounds (rootRow.removeFromRight (48));
    rootsHeading.setBounds (rootRow.removeFromLeft (120));
    r.removeFromTop (2);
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

bool RootNoteMakerEditor::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (const auto& f : files)
        if (f.endsWithIgnoreCase (".mid") || f.endsWithIgnoreCase (".midi"))
            return true;
    return false;
}

void RootNoteMakerEditor::filesDropped (const juce::StringArray& files, int, int)
{
    fileOver = false;
    repaint();
    for (const auto& path : files)
        if (path.endsWithIgnoreCase (".mid") || path.endsWithIgnoreCase (".midi"))
        {
            juce::String err;
            if (proc.importMidiFile (juce::File (path), err))
            {
                showMessage ("Loaded " + juce::File (path).getFileName() + ": " + juce::String ((int) proc.getNotes (Lane::roots).size()) + " roots"
                             + (proc.areChordsEdited() ? " and its chords" : ""));
                showLane (Lane::chords);
            }
            else
                showMessage (err);
            return;
        }
}

void RootNoteMakerEditor::changeListenerCallback (juce::ChangeBroadcaster*) { refreshAll(); }

void RootNoteMakerEditor::updateCircleInfo()
{
    const auto home = rnm::homeKey (proc.currentKey());
    juce::String t;
    if (circle.selected)
    {
        const auto rel = rnm::describeRelation (home, *circle.selected);
        juce::StringArray piv;
        for (const auto& c : rel.pivotChords)
            piv.add (c);
        t << rnm::shortKeyName (rel.key) << ": " << rel.relation << ".\n"
          << "Shares " << rel.sharedNotes << " of 7 notes with " << rnm::shortKeyName (home) << ".\n"
          << (piv.isEmpty() ? juce::String ("No shared triads: change keys with a V chord.") : "Pivot chords: " + piv.joinIntoString ("  "));
    }
    else
        t << "Your key: " << rnm::shortKeyName (home) << ". Its sister keys are highlighted (bright: closely related, "
          << "dim: parallel and two steps away). Click a key to see what it shares with yours.";
    circleInfo.setText (t, juce::dontSendNotification);
    bridgeButton.setEnabled (circle.selected.has_value());
    switchKeyButton.setEnabled (circle.selected.has_value());
    clearBridgeButton.setEnabled (proc.getBridgeKey().has_value());
    circle.repaint();
}

void RootNoteMakerEditor::refreshAll()
{
    topGrid.refresh();
    rootGrid.refresh();
    for (auto* l : { &scaleList, &styleList, &sectionList })
    {
        l->updateContent();
        l->repaint();
    }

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
                                      : juce::String ("Click to add root notes. Drag to move, drag the right edge to change length, right-click to delete. "
                                                      "Or drop a MIDI file here."));
    const auto lane = topGrid.getLane();
    juce::String topHint;
    if (proc.getNotes (lane).empty())
    {
        if (lane == Lane::chords)
            topHint = hasRoots ? juce::String() : juce::String ("Chords appear here. Click a chord name to give that chord its own style.");
        else
            topHint = hasRoots ? juce::String ("Press Generate in the Harmonizer tab.") : juce::String ("Enter a progression first.");
    }
    topGrid.setOverlayText (topHint);

    const bool hasChords = ! proc.getNotes (Lane::chords).empty();
    dragChords.setEnabledState (hasChords);
    dragBoth.setEnabledState (hasChords || hasRoots);
    dragRoots.setEnabledState (hasRoots);
    dragMelody.setEnabledState (! proc.getNotes (Lane::melody).empty());
    dragCounter.setEnabledState (! proc.getNotes (Lane::counter).empty());
    dragSection.setEnabledState (! proc.getSections().empty());
    saveButton.setEnabled (! proc.getNotes (lane).empty());
    undoButton.setEnabled (proc.canUndo());
    redoButton.setEnabled (proc.canRedo());
    melodyGenButton.setEnabled (hasRoots);
    melodyNewButton.setEnabled (hasRoots);
    counterGenButton.setEnabled (hasRoots);
    counterNewButton.setEnabled (hasRoots);
    melodyStyleBox.setSelectedItemIndex (proc.getHarmonyStyle (Lane::melody), juce::dontSendNotification);
    counterStyleBox.setSelectedItemIndex (proc.getHarmonyStyle (Lane::counter), juce::dontSendNotification);

    songSourceLabel.setText (proc.getSongSourceSummary(), juce::dontSendNotification);
    const auto bk = proc.getBridgeKey();
    bridgeKeyLabel.setText (bk ? "Bridge visits " + juce::String (rnm::shortKeyName (*bk)) + " (" + juce::String (rnm::describeRelation (key, *bk).relation)
                                     + "). Change it in Circle of 5ths."
                               : juce::String ("Bridge uses borrowed chords. Pick a sister key in Circle of 5ths to modulate instead."),
                            juce::dontSendNotification);
    if (sectionList.getSelectedRow() < 0 && ! proc.getSections().empty())
        sectionList.selectRow (0);
    dragSection.setLabel (juce::isPositiveAndBelow (sectionList.getSelectedRow(), (int) proc.getSections().size())
                              ? "Drag " + juce::String (proc.getSections()[(size_t) sectionList.getSelectedRow()].name)
                              : juce::String ("Drag part"));
    if (currentTab == circleTab)
        updateCircleInfo();
}

void RootNoteMakerEditor::timerCallback()
{
    const double pos = proc.getPlayPositionBeats();
    topGrid.setPlayhead (pos);
    rootGrid.setPlayhead (pos);
    const bool host = proc.isHostPlaying();
    playButton.setButtonText (proc.isPreviewPlaying() ? "Stop" : "Play");
    proc.drainCapturedNotes();
    captureButton.setColour (juce::TextButton::buttonColourId, proc.isCaptureArmed() ? juce::Colour (0xffd9435a) : juce::Colour (0xff2b2f3a));
    captureButton.setButtonText (proc.isCaptureArmed() ? "Capturing..." : "Capture MIDI");
    if (message.isNotEmpty() && juce::Time::getMillisecondCounter() < messageUntil)
        status.setText (message, juce::dontSendNotification);
    else
        status.setText (juce::String (proc.getHostBpm(), 1) + " BPM   " + (host ? "host playing" : (proc.isPreviewPlaying() ? "preview" : "stopped")),
                        juce::dontSendNotification);
    if (std::abs (proc.getPatternBeats() - gridBeatsCache) > 1e-9 || std::abs (proc.getSnapBeats() - snapCache) > 1e-9)
    {
        gridBeatsCache = proc.getPatternBeats();
        snapCache = proc.getSnapBeats();
        topGrid.refresh();
        rootGrid.refresh();
    }
    // Keep the section drag label in step with the selection.
    if (sectionList.getSelectedRow() != lastSectionRow)
    {
        lastSectionRow = sectionList.getSelectedRow();
        refreshAll();
    }
}
