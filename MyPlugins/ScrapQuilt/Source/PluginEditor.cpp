#include "PluginEditor.h"

using namespace sqcol;

//==============================================================================
QuiltLook::QuiltLook()
{
    setDefaultSansSerifTypefaceName ("Avenir Next");
    setColour (juce::Label::textColourId, ink);
    setColour (juce::TextButton::buttonColourId, paper);
    setColour (juce::TextButton::buttonOnColourId, ink);
    setColour (juce::TextButton::textColourOffId, ink);
    setColour (juce::TextButton::textColourOnId, paper);
    setColour (juce::ComboBox::backgroundColourId, paper);
    setColour (juce::ComboBox::outlineColourId, hair);
    setColour (juce::ComboBox::textColourId, ink);
    setColour (juce::ComboBox::arrowColourId, dim);
    setColour (juce::PopupMenu::backgroundColourId, paper);
    setColour (juce::PopupMenu::textColourId, ink);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, ink);
    setColour (juce::PopupMenu::highlightedTextColourId, paper);
    setColour (juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
    setColour (juce::ScrollBar::thumbColourId, hair);
    setColour (juce::TextEditor::backgroundColourId, paper);
    setColour (juce::TextEditor::textColourId, ink);
    setColour (juce::TextEditor::outlineColourId, hair);
    setColour (juce::TextEditor::focusedOutlineColourId, ink);
    setColour (juce::TooltipWindow::backgroundColourId, paper2);
    setColour (juce::TooltipWindow::textColourId, ink);
    setColour (juce::TooltipWindow::outlineColourId, hair);
    setColour (juce::AlertWindow::backgroundColourId, paper);
    setColour (juce::AlertWindow::textColourId, ink);
}

// ボタンの形: "solid" = 墨で塗る（ROLL）/ "plain" = 文字だけ / それ以外 = 細い枠。ON の間は buttonOnColourId で塗る
void QuiltLook::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    const auto style = b.getProperties()["sq"].toString();
    const float alpha = b.isEnabled() ? 1.0f : 0.35f;
    if (style == "solid")
    {
        g.setColour ((down ? ink.brighter (0.25f) : over ? ink.brighter (0.12f) : ink).withMultipliedAlpha (alpha));
        g.fillRoundedRectangle (r, 3.0f);
        return;
    }
    if (b.getToggleState())
    {
        g.setColour (b.findColour (juce::TextButton::buttonOnColourId).withMultipliedAlpha (alpha));
        g.fillRoundedRectangle (r, 3.0f);
        return;
    }
    if (b.isEnabled() && (over || down))
    {
        g.setColour (ink.withAlpha (down ? 0.10f : 0.05f));
        g.fillRoundedRectangle (r, 3.0f);
    }
    if (style != "plain")
    {
        g.setColour (hair.withMultipliedAlpha (alpha));
        g.drawRoundedRectangle (r, 3.0f, 1.0f);
    }
}

void QuiltLook::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box)
{
    auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h).reduced (0.5f);
    g.setColour (box.findColour (juce::ComboBox::backgroundColourId));
    g.fillRoundedRectangle (r, 3.0f);
    g.setColour (hair);
    g.drawRoundedRectangle (r, 3.0f, 1.0f);
    juce::Path p;
    const float cx = (float) w - 11.0f, cy = h * 0.5f;
    p.startNewSubPath (cx - 3.5f, cy - 1.5f);
    p.lineTo (cx, cy + 2.0f);
    p.lineTo (cx + 3.5f, cy - 1.5f);
    g.setColour (dim);
    g.strokePath (p, juce::PathStrokeType (1.2f));
}

//==============================================================================
LineSlider::LineSlider()
{
    setSliderStyle (juce::Slider::LinearHorizontal);
    setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    setSliderSnapsToMousePosition (false);
    setMouseDragSensitivity (220);
}

void LineSlider::paint (juce::Graphics& g)
{
    const float x0 = (float) getPositionOfValue (getMinimum()), x1 = (float) getPositionOfValue (getMaximum());
    const float xv = (float) getPositionOfValue (getValue());
    const float ty = (float) getHeight() - (small ? 5.0f : 7.0f);
    const bool hot = isMouseOverOrDragging();

    // 名前と値
    const float textH = small ? 10.5f : 12.0f;
    auto top = juce::Rectangle<float> (x0, 0.0f, x1 - x0, ty - (small ? 3.0f : 6.0f));
    if (title.isNotEmpty())
    {
        g.setColour (dim);
        g.setFont (font (small ? 10.0f : 10.5f, true, 0.12f));
        g.drawText (title, top, juce::Justification::bottomLeft);
    }
    g.setColour (hot ? ink : ink.withAlpha (0.85f));
    g.setFont (font (small ? textH : 14.0f, ! small));
    g.drawText (getTextFromValue (getValue()), top, title.isNotEmpty() ? juce::Justification::bottomRight
                                                                       : juce::Justification::bottomRight);

    // 線
    g.setColour (hair);
    g.fillRect (x0, ty - 0.5f, x1 - x0, 1.0f);
    const float from = bipolar ? (x0 + x1) * 0.5f : x0;
    g.setColour (tint);
    g.fillRect (juce::jmin (from, xv), ty - 1.0f, std::abs (xv - from), 2.0f);
    if (bipolar) { g.setColour (dim); g.fillRect ((x0 + x1) * 0.5f - 0.5f, ty - 3.0f, 1.0f, 6.0f); }
    const float rad = (small ? 3.5f : 4.5f) + (hot ? 1.0f : 0.0f);
    g.setColour (paper);
    g.fillEllipse (xv - rad - 1.5f, ty - rad - 1.5f, (rad + 1.5f) * 2, (rad + 1.5f) * 2);
    g.setColour (tint);
    g.fillEllipse (xv - rad, ty - rad, rad * 2, rad * 2);
}

//==============================================================================
Segments::Segments (juce::RangedAudioParameter& p, const juce::StringArray& labels, const juce::String& t)
    : items (labels), title (t),
      att (p, [this] (float v) { index = juce::jlimit (0, items.size() - 1, (int) std::lround (v)); repaint(); }, nullptr)
{
    att.sendInitialUpdate();
}

juce::Rectangle<float> Segments::cell (int i) const
{
    auto r = getLocalBounds().toFloat().withTrimmedTop (20.0f).withHeight (26.0f);
    const float w = r.getWidth() / (float) items.size();
    return { r.getX() + w * (float) i, r.getY(), w, r.getHeight() };
}

void Segments::paint (juce::Graphics& g)
{
    g.setColour (dim);
    g.setFont (font (10.5f, true, 0.12f));
    g.drawText (title, getLocalBounds().withHeight (16), juce::Justification::bottomLeft);
    auto all = cell (0).getUnion (cell (items.size() - 1)).reduced (0.5f);
    g.setColour (hair);
    g.drawRoundedRectangle (all, 3.0f, 1.0f);
    for (int i = 0; i < items.size(); ++i)
    {
        auto c = cell (i);
        if (i == index)
        {
            g.setColour (ink);
            g.fillRoundedRectangle (c.reduced (2.0f), 2.0f);
        }
        else if (i > 0 && i != index + 1)
        {
            g.setColour (hair);
            g.fillRect (c.getX(), c.getY() + 6.0f, 1.0f, c.getHeight() - 12.0f);
        }
        g.setColour (i == index ? paper : ink.withAlpha (0.7f));
        g.setFont (font (12.5f, i == index));
        g.drawText (items[i], c, juce::Justification::centred);
    }
}

void Segments::mouseDown (const juce::MouseEvent& e)
{
    for (int i = 0; i < items.size(); ++i)
        if (cell (i).contains (e.position)) { att.setValueAsCompleteGesture ((float) i); return; }
}

//==============================================================================
ScrapBin::ScrapBin (ScrapQuiltProcessor& p) : proc (p)
{
    list.setModel (this);
    list.setRowHeight (30);
    list.setColour (juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
    list.getViewport()->setScrollBarThickness (6);
    addAndMakeVisible (list);
    addAndMakeVisible (addButton);
    addAndMakeVisible (clearButton);
    addButton.setTooltip ("Pick sounds or folders to put in the scrap bin");
    clearButton.setTooltip ("Empty the scrap bin");
    clearButton.getProperties().set ("sq", "plain");
    addButton.onClick = [this] { if (onAdd) onAdd(); };
    clearButton.onClick = [this] { proc.clearPool(); };
}

void ScrapBin::refresh()
{
    items = proc.poolSnapshot();
    playing = proc.previewing();
    list.updateContent();
    list.repaint();
    clearButton.setEnabled (! items.empty());
    repaint();
}

void ScrapBin::resized()
{
    auto r = getLocalBounds();
    auto top = r.removeFromTop (30);
    clearButton.setBounds (top.removeFromRight (56).reduced (0, 3));
    top.removeFromRight (4);
    addButton.setBounds (top.removeFromRight (60).reduced (0, 3));
    r.removeFromTop (8);
    list.setBounds (r);
}

void ScrapBin::paint (juce::Graphics& g)
{
    if (dropHot)
    {
        g.setColour (accent.withAlpha (0.06f));
        g.fillRoundedRectangle (getLocalBounds().toFloat().withTrimmedTop (36.0f), 4.0f);
    }
    g.setColour (ink);
    g.setFont (font (13.0f, true, 0.12f));
    g.drawText ("SCRAPS", 0, 0, 80, 30, juce::Justification::centredLeft);
    g.setColour (dim);
    g.setFont (font (12.0f));
    g.drawText (juce::String ((int) items.size()) + " / " + juce::String (ScrapQuiltProcessor::maxPool), 70, 0, 60, 30, juce::Justification::centredLeft);
    g.setColour (dropHot ? accent : ink);
    g.fillRect (0.0f, 35.0f, (float) getWidth(), dropHot ? 1.5f : 1.0f);

    if (items.empty())
    {
        auto box = getLocalBounds().withTrimmedTop (52).reduced (0, 4).toFloat();
        juce::Path p;
        p.addRoundedRectangle (box, 6.0f);
        juce::Path dashed;
        const float dash[] = { 4.0f, 4.0f };
        juce::PathStrokeType (1.0f).createDashedStroke (dashed, p, dash, 2);
        g.setColour (dropHot ? accent : hair.darker (0.1f));
        g.fillPath (dashed);
        g.setColour (dropHot ? accent : dim);
        g.setFont (font (13.0f));
        g.drawFittedText ("Drag sounds here\nfrom Splice, Finder or Logic.\nFolders work too.\n\nThen press ROLL.",
                          box.reduced (16).toNearestInt(), juce::Justification::centred, 8);
    }
}

void ScrapBin::paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool)
{
    if (! juce::isPositiveAndBelow (row, (int) items.size())) return;
    const auto& it = items[(size_t) row];
    const bool isPlaying = it.path == playing;
    if (isPlaying)
    {
        g.setColour (ink.withAlpha (0.06f));
        g.fillRect (0, 0, w, h - 1);
    }
    g.setColour (hair.withAlpha (0.7f));
    g.fillRect (0, h - 1, w, 1);

    // 使っている層の色（小さな四角）
    float x = 2.0f;
    for (int L = 0; L < sq::maxLayers; ++L)
        if (it.usedBy & (1 << L)) { g.setColour (patch[L]); g.fillRoundedRectangle (x, h * 0.5f - 3.0f, 6.0f, 6.0f, 1.0f); x += 8.0f; }
    x = juce::jmax (x, 2.0f) + (x > 2.0f ? 4.0f : 0.0f);

    const float right = (float) w - 24.0f;
    juce::String info = it.state == 0 ? "loading" : (it.state == 2 ? "can't read" : juce::String (it.seconds, it.seconds < 10 ? 1 : 0) + " s");
    g.setColour (it.state == 2 ? accent : (it.state == 0 ? dim : ink));
    g.setFont (font (12.5f));
    g.drawText ((isPlaying ? juce::String::fromUTF8 ("\xe2\x96\xb8 ") : juce::String()) + it.name,
                (int) x, 0, (int) (right - x - 68), h, juce::Justification::centredLeft, true);
    g.setColour (dim);
    g.setFont (font (10.5f));
    g.drawText (info, (int) right - 46, 0, 44, h, juce::Justification::centredRight);
    if (it.bassy)
    {
        g.setFont (font (9.5f, true, 0.1f));
        g.drawText ("BASS", (int) right - 82, 0, 34, h, juce::Justification::centredRight);
    }
    g.setColour (dim.withAlpha (0.8f));
    g.setFont (font (14.0f));
    g.drawText (juce::String::fromUTF8 ("\xc3\x97"), (int) right, 0, 24, h, juce::Justification::centred);
}

void ScrapBin::listBoxItemClicked (int row, const juce::MouseEvent& e)
{
    if (! juce::isPositiveAndBelow (row, (int) items.size())) return;
    const auto path = items[(size_t) row].path;
    if (e.x > list.getVisibleRowWidth() - 28) proc.removeFromPool (path);
    else proc.previewPool (path);
    refresh();
}

juce::String ScrapBin::getTooltipForRow (int row)
{
    if (! juce::isPositiveAndBelow (row, (int) items.size())) return {};
    return items[(size_t) row].path + "\nClick: listen / stop    x: take it out of the bin";
}

//==============================================================================
void QuiltView::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    auto ph = proc.shownPhrase();
    const int n = juce::jmax (1, rows);
    const float rowH = r.getHeight() / n;
    const float gx = (float) stripW + 12.0f, gw = r.getWidth() - gx;

    // 行の区切り（細い線）と、層の色の印
    for (int L = 0; L < n; ++L)
    {
        const float y = L * rowH;
        g.setColour (hair.withAlpha (0.8f));
        if (L > 0) g.fillRect (0.0f, y, r.getWidth(), 1.0f);
        g.setColour (patch[L]);
        g.fillRect (0.0f, y + 12.0f, 2.0f, juce::jmin (16.0f, rowH - 24.0f));
    }
    if (ph == nullptr || ph->ticks <= 0 || ph->events.empty())
    {
        g.setColour (dim);
        g.setFont (font (13.0f));
        g.drawText ("Drop sounds on the left, then press ROLL", juce::Rectangle<float> (gx, 0, gw, r.getHeight()), juce::Justification::centred);
        if (ph == nullptr || ph->ticks <= 0) return;
    }

    // 拍・小節の線
    const int steps = ph->steps();
    for (int s = 0; s <= steps; ++s)
    {
        const float x = gx + gw * (float) s / (float) steps;
        const bool bar = s % (ph->stepsPerBeat * 4) == 0, beat = s % ph->stepsPerBeat == 0;
        if (! bar && ! beat && gw / steps < 9.0f) continue;
        g.setColour (bar ? dim.withAlpha (0.55f) : (beat ? hair : hair.withAlpha (0.4f)));
        g.fillRect (x - 0.5f, 0.0f, 1.0f, n * rowH);
        if (bar && s < steps)
        {
            g.setFont (font (9.5f));
            g.setColour (dim);
            g.drawText (juce::String (s / (ph->stepsPerBeat * 4) + 1), (int) x + 4, 2, 20, 12, juce::Justification::centredLeft);
        }
    }

    // 片（布の切れ端）: 平らに塗る。逆再生は斜線、繰り返しは薄く
    for (const auto& e : ph->events)
    {
        if (e.layer >= n) continue;
        const float x0 = gx + gw * (float) e.tick / (float) ph->ticks;
        const float w = juce::jmax (2.0f, gw * (float) e.lenTicks / (float) ph->ticks - 2.0f);
        const float rh = rowH - 16.0f;
        const float h = juce::jlimit (5.0f, 22.0f, rh * 0.38f);
        const float cy = e.layer * rowH + rowH * 0.5f - juce::jlimit (-1.0f, 1.0f, e.semis / 12.0f) * (rh - h) * 0.5f;
        auto b = juce::Rectangle<float> (x0 + 1.0f, cy - h * 0.5f, w, h);
        const auto c = patch[e.layer];
        if (e.reverse)
        {
            g.setColour (c.withAlpha (0.18f));
            g.fillRoundedRectangle (b, 2.0f);
            juce::Graphics::ScopedSaveState ss (g);
            g.reduceClipRegion (b.toNearestInt());
            g.setColour (c);
            for (float hx = b.getX() - b.getHeight(); hx < b.getRight(); hx += 4.0f)
                g.drawLine (hx, b.getBottom(), hx + b.getHeight(), b.getY(), 1.0f);
        }
        else
        {
            g.setColour (c.withAlpha (e.repeat ? 0.5f : 1.0f));
            g.fillRoundedRectangle (b, 2.0f);
        }
    }

    const double beat = proc.playBeat.load();
    if (beat >= 0.0)
    {
        const float x = gx + gw * (float) (beat / ph->beats());
        g.setColour (accent);
        g.fillRect (x - 0.75f, 0.0f, 1.5f, n * rowH);
    }
}

//==============================================================================
void DragTile::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    const bool hot = enabled && isMouseOver();
    if (hot) { g.setColour (ink.withAlpha (0.05f)); g.fillRoundedRectangle (r, 3.0f); }
    juce::Path p;
    p.addRoundedRectangle (r, 3.0f);
    juce::Path dashed;
    const float dash[] = { 3.0f, 3.0f };
    juce::PathStrokeType (1.0f).createDashedStroke (dashed, p, dash, 2);
    g.setColour (enabled ? ink.withAlpha (0.6f) : hair);
    g.fillPath (dashed);
    g.setColour (enabled ? ink : dim);
    g.setFont (font (12.5f, true, 0.06f));
    g.drawText (title, r.withTrimmedBottom (r.getHeight() * 0.5f).withTrimmedTop (2.0f), juce::Justification::centredBottom);
    g.setColour (dim);
    g.setFont (font (10.5f));
    g.drawText (sub, r.withTrimmedTop (r.getHeight() * 0.52f), juce::Justification::centredTop);
}

//==============================================================================
ScrapQuiltEditor::ScrapQuiltEditor (ScrapQuiltProcessor& p)
    : AudioProcessorEditor (&p), processor (p),
      barsSeg (*p.apvts.getParameter ("bars"), { "1", "2", "4" }, "BARS"),
      gridSeg (*p.apvts.getParameter ("grid"), { "1/8", "1/16" }, "GRID")
{
    setLookAndFeel (&look);

    addAndMakeVisible (bin);
    bin.onAdd = [this] { openChooser(); };
    addAndMakeVisible (quilt);

    for (int L = 0; L < sq::maxLayers; ++L)
    {
        auto& s = strips[L];
        s.name.setFont (font (12.5f, true));
        s.name.setColour (juce::Label::textColourId, ink);
        s.name.setMinimumHorizontalScale (0.7f);
        s.name.setBorderSize ({ 0, 0, 0, 0 });
        for (auto* b : { &s.hold, &s.reroll, &s.mute }) b->getProperties().set ("sq", "plain");
        s.hold.setClickingTogglesState (true);
        s.hold.setColour (juce::TextButton::buttonOnColourId, ink);
        s.hold.setTooltip ("HOLD: keep this layer when you press ROLL");
        s.hold.onClick = [this, L] { processor.setHold (L, strips[L].hold.getToggleState()); };
        s.reroll.setTooltip ("Roll only this layer");
        s.reroll.onClick = [this, L] { processor.rollLayer (L); };
        s.mute.setClickingTogglesState (true);
        s.mute.setColour (juce::TextButton::buttonOnColourId, accent);
        s.mute.setTooltip ("Mute this layer");
        s.muteAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (processor.apvts, "mute" + juce::String (L + 1), s.mute);
        s.vol.small = true;
        s.vol.tint = patch[L].darker (0.15f);
        s.vol.setTooltip ("Layer volume (double-click: 0 dB)");
        s.vol.att = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (processor.apvts, "vol" + juce::String (L + 1), s.vol);
        s.vol.setDoubleClickReturnValue (true, 0.0);
        for (juce::Component* c : { (juce::Component*) &s.name, (juce::Component*) &s.hold, (juce::Component*) &s.reroll, (juce::Component*) &s.mute, (juce::Component*) &s.vol })
            addChildComponent (c);
    }

    rollButton.getProperties().set ("sq", "solid");
    rollButton.setColour (juce::TextButton::textColourOffId, paper);
    rollButton.setTooltip ("Pull new scraps and cut a new quilt (layers on HOLD stay). MIDI: C1");
    rollButton.onClick = [this] { processor.roll(); };
    addAndMakeVisible (rollButton);
    for (auto* b : { &backButton, &fwdButton }) { b->getProperties().set ("sq", "plain"); addAndMakeVisible (b); }
    backButton.setTooltip ("Back to the previous roll");
    fwdButton.setTooltip ("Forward again");
    backButton.onClick = [this] { processor.back(); };
    fwdButton.onClick = [this] { processor.forward(); };
    for (int i = 0; i < ScrapQuiltProcessor::numKeeps; ++i)
    {
        auto& b = keepButtons[i];
        b.setButtonText (juce::String (i + 1));
        b.setTooltip ("KEEP " + juce::String (i + 1) + ": click an empty one to keep this quilt, click a full one to bring it back.\nShift-click: empty it.  MIDI: "
                      + juce::MidiMessage::getMidiNoteName (ScrapQuiltProcessor::noteRoll + 1 + i, true, true, 3));
        b.onClick = [this, i]
        {
            if (juce::ModifierKeys::currentModifiers.isShiftDown()) processor.keepClear (i);
            else if (processor.keepUsed (i)) processor.keepRecall (i);
            else { processor.keepSave (i); status = "Kept in " + juce::String (i + 1); statusTicks = 60; }
            updateKeeps();
        };
        addAndMakeVisible (b);
    }
    auditionButton.setClickingTogglesState (true);
    auditionButton.setTooltip ("Play the quilt while Logic is stopped (it follows Logic when Logic plays)");
    auditionButton.onClick = [this] { processor.audition = auditionButton.getToggleState(); };
    auditionButton.setToggleState (processor.audition.load(), juce::dontSendNotification);
    addAndMakeVisible (auditionButton);

    dragTile.sub = "drag onto a track";
    dragTile.onDragOut = [this]
    {
        auto f = processor.exportWav();
        if (! f.existsAsFile()) { status = "Nothing to drag yet"; statusTicks = 90; return; }
        status = "Dragging " + f.getFileName() + "  (saved in Music / Scrap Quilt)";
        statusTicks = 150;
        juce::DragAndDropContainer::performExternalDragDropOfFiles ({ f.getFullPathName() }, false, &dragTile);
    };
    addAndMakeVisible (dragTile);

    setupKnob (density, "density", "DENSITY", "How many scraps play", false);
    setupKnob (chop, "chop", "CHOP", "Left: long pieces   Right: short chops", false);
    setupKnob (pitch, "pitch", "PITCH", "How often pieces jump in pitch (octaves, fifths ...)", false);
    setupKnob (chaos, "chaos", "CHAOS", "Reverse, stutter and pieces taken from random places", false);
    setupKnob (count, "count", "LAYERS", "How many layers (sounds) play at once", true);
    setupKnob (transpose, "transpose", "TRANSPOSE", "Move everything up or down in semitones", true);
    setupKnob (level, "level", "LEVEL", "Output level", true);
    transpose.bipolar = true;
    barsSeg.setTooltip ("Length of the quilt in bars (follows Logic's tempo)");
    gridSeg.setTooltip ("The grid the scraps snap to");
    addAndMakeVisible (barsSeg);
    addAndMakeVisible (gridSeg);

    addAndMakeVisible (linkBar);
    addAndMakeVisible (presetBar);
    linkBar.status = [this] (bool& lit) -> juce::String { lit = processor.link.on(); return lit ? juce::String ("on this LINK") : juce::String ("Plugin Link OFF"); };

    setSize (1120, 640 + footerH);
    timerCallback();
    startTimerHz (30);
}

ScrapQuiltEditor::~ScrapQuiltEditor()
{
    setLookAndFeel (nullptr);
}

void ScrapQuiltEditor::setupKnob (LineSlider& k, const char* id, const char* name, const juce::String& tip, bool small)
{
    k.title = name;
    k.small = small;
    k.tint = ink;
    k.setTooltip (tip);
    k.att = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (processor.apvts, id, k);
    if (auto* prm = processor.apvts.getParameter (id))
        k.setDoubleClickReturnValue (true, prm->convertFrom0to1 (prm->getDefaultValue()));
    addAndMakeVisible (k);
}

void ScrapQuiltEditor::openChooser()
{
    chooser = std::make_unique<juce::FileChooser> ("Add sounds to the scrap bin",
                                                   juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("Splice/sounds"),
                                                   "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.m4a;*.ogg;*.caf");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles
                              | juce::FileBrowserComponent::canSelectDirectories | juce::FileBrowserComponent::canSelectMultipleItems,
                          [this] (const juce::FileChooser& fc)
                          {
                              juce::StringArray paths;
                              for (auto& f : fc.getResults()) paths.add (f.getFullPathName());
                              if (! paths.isEmpty()) processor.addFiles (paths);
                          });
}

void ScrapQuiltEditor::filesDropped (const juce::StringArray& files, int, int)
{
    bin.dropHot = false;
    processor.addFiles (files);
    bin.refresh();
}

void ScrapQuiltEditor::updateKeeps()
{
    for (int i = 0; i < ScrapQuiltProcessor::numKeeps; ++i)
        keepButtons[i].setToggleState (processor.keepUsed (i), juce::dontSendNotification);
}

void ScrapQuiltEditor::timerCallback()
{
    const int v = processor.version.load();
    const int cnt = juce::jlimit (1, sq::maxLayers, (int) std::lround (processor.apvts.getRawParameterValue ("count")->load()));
    if (v != seenVersion || cnt != seenCount)
    {
        const bool countChanged = cnt != seenCount;
        seenVersion = v; seenCount = cnt;
        bin.refresh();
        for (int L = 0; L < sq::maxLayers; ++L)
        {
            auto& s = strips[L];
            const auto nm = processor.layerName (L);
            s.name.setText (nm.isEmpty() ? juce::String ("(empty)") : nm, juce::dontSendNotification);
            s.name.setColour (juce::Label::textColourId, nm.isEmpty() ? dim : ink);
            s.hold.setToggleState (processor.hold (L), juce::dontSendNotification);
            for (juce::Component* c : { (juce::Component*) &s.name, (juce::Component*) &s.hold, (juce::Component*) &s.reroll, (juce::Component*) &s.mute, (juce::Component*) &s.vol })
                c->setVisible (L < cnt);
        }
        quilt.rows = cnt;
        if (countChanged) resized();
        updateKeeps();
        backButton.setEnabled (processor.canBack());
        fwdButton.setEnabled (processor.canForward());
    }
    auto ph = processor.shownPhrase();
    dragTile.enabled = ph != nullptr && ! ph->events.empty();
    if (ph != nullptr) dragTile.title = "DRAG WAV  " + juce::String (ph->bars) + (ph->bars == 1 ? " BAR" : " BARS");
    dragTile.repaint();

    auto m = processor.takeMessage();
    if (m.isNotEmpty()) { status = m; statusTicks = 180; }
    if (statusTicks > 0 && --statusTicks == 0) status = {};
    if (auditionButton.getToggleState() != processor.audition.load()) auditionButton.setToggleState (processor.audition.load(), juce::dontSendNotification);
    quilt.repaint();
    repaint (0, 0, 250, headerH);
}

void ScrapQuiltEditor::paint (juce::Graphics& g)
{
    g.fillAll (paper);

    // 名前（布の継ぎ目の小さな印つき）
    g.setColour (ink);
    g.setFont (font (20.0f, true, 0.02f));
    g.drawText ("Scrap Quilt", 24, 12, 200, 26, juce::Justification::centredLeft);
    for (int i = 0; i < 4; ++i)
    {
        g.setColour (patch[i * 2]);
        g.fillRect (24 + i * 9, 41, 7, 2);
    }
    g.setColour (status.isNotEmpty() ? accent : dim);
    g.setFont (font (11.0f));
    g.drawText (status.isNotEmpty() ? status : juce::String ("random scraps, sewn to your tempo"), 64, 34, 400, 16, juce::Justification::centredLeft, true);

    g.setColour (dim);
    g.setFont (font (10.5f, true, 0.12f));
    auto kb = keepButtons[0].getBounds();
    g.drawText ("KEEP", kb.getX() - 46, kb.getY(), 40, kb.getHeight(), juce::Justification::centredRight);

    // 細い区切り線
    g.setColour (hair);
    g.fillRect (0, headerH, getWidth(), 1);
    g.fillRect (dividerX, headerH + 16, 1, getHeight() - footerH - headerH - 32);
    g.fillRect (controlsArea.getX(), controlsArea.getY() - 16, controlsArea.getWidth(), 1);
    g.fillRect (0, getHeight() - footerH, getWidth(), 1);
}

void ScrapQuiltEditor::resized()
{
    // 上の帯
    auto top = juce::Rectangle<int> (260, 14, getWidth() - 260 - 24, 36);
    rollButton.setBounds (top.removeFromLeft (108));
    top.removeFromLeft (8);
    backButton.setBounds (top.removeFromLeft (30));
    fwdButton.setBounds (top.removeFromLeft (30));
    top.removeFromLeft (64);
    for (auto& b : keepButtons) { b.setBounds (top.removeFromLeft (32).reduced (0, 3)); top.removeFromLeft (4); }
    dragTile.setBounds (top.removeFromRight (176));
    top.removeFromRight (10);
    auditionButton.setBounds (top.removeFromRight (156).reduced (0, 3));

    const int bodyTop = headerH + 16, bodyBottom = getHeight() - footerH - 16;
    bin.setBounds (24, bodyTop, 268, bodyBottom - bodyTop);
    dividerX = 308;
    const int qx = 324, qw = getWidth() - qx - 24;
    controlsArea = { qx, bodyBottom - 128, qw, 128 };
    quilt.setBounds (qx, bodyTop, qw, controlsArea.getY() - 32 - bodyTop);

    // 層ごとの行
    const int n = juce::jmax (1, quilt.rows);
    const float rowH = quilt.getHeight() / (float) n;
    for (int L = 0; L < sq::maxLayers; ++L)
    {
        auto& s = strips[L];
        auto row = juce::Rectangle<int> (qx + 12, bodyTop + (int) (L * rowH), quilt.stripW - 12, (int) rowH).reduced (0, 6);
        if (row.getHeight() >= 46)
        {
            s.name.setBounds (row.removeFromTop (20));
            auto lower = row.removeFromBottom (24);
            s.hold.setBounds (lower.removeFromLeft (44)); lower.removeFromLeft (2);
            s.reroll.setBounds (lower.removeFromLeft (26)); lower.removeFromLeft (2);
            s.mute.setBounds (lower.removeFromLeft (24)); lower.removeFromLeft (10);
            s.vol.setBounds (lower);
        }
        else
        {
            auto line1 = row.withSizeKeepingCentre (row.getWidth(), juce::jmin (24, row.getHeight()));
            s.vol.setBounds (line1.removeFromRight (64)); line1.removeFromRight (4);
            s.mute.setBounds (line1.removeFromRight (22));
            s.reroll.setBounds (line1.removeFromRight (24));
            s.hold.setBounds (line1.removeFromRight (40)); line1.removeFromRight (4);
            s.name.setBounds (line1);
        }
    }

    // つまみ: 大きい 4 本を 2 列、小さい 3 本を 1 列、切り替えを 1 列
    auto c = controlsArea;
    const int gap = 28;
    const int segW = 120, smallW = 170;
    const int bigW = (c.getWidth() - segW - smallW - gap * 3) / 2;
    auto colA = c.removeFromLeft (bigW); c.removeFromLeft (gap);
    auto colB = c.removeFromLeft (bigW); c.removeFromLeft (gap);
    auto colC = c.removeFromLeft (smallW); c.removeFromLeft (gap);
    auto colD = c;
    const int bigH = 50;
    density.setBounds (colA.removeFromTop (bigH)); colA.removeFromTop (c.getHeight() - bigH * 2);
    chop.setBounds (colA.removeFromTop (bigH));
    pitch.setBounds (colB.removeFromTop (bigH)); colB.removeFromTop (c.getHeight() - bigH * 2);
    chaos.setBounds (colB.removeFromTop (bigH));
    const int smH = 38, smGap = (colC.getHeight() - smH * 3) / 2;
    count.setBounds (colC.removeFromTop (smH)); colC.removeFromTop (smGap);
    transpose.setBounds (colC.removeFromTop (smH)); colC.removeFromTop (smGap);
    level.setBounds (colC.removeFromTop (smH));
    barsSeg.setBounds (colD.removeFromTop (50));
    colD.removeFromTop (colD.getHeight() - 50);
    gridSeg.setBounds (colD);

    auto f = getLocalBounds().removeFromBottom (footerH).reduced (16, 5);
    presetBar.setBounds (f.removeFromRight (presetBar.preferredWidth()).withSizeKeepingCentre (presetBar.preferredWidth(), myp::PresetBar::height));
    f.removeFromRight (6);
    linkBar.setBounds (f.withSizeKeepingCentre (f.getWidth(), plink::LinkBar::height));
}
