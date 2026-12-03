#include "PluginEditor.h"

using namespace sqcol;

//==============================================================================
QuiltLook::QuiltLook()
{
    setColour (juce::Slider::textBoxTextColourId, text);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    setColour (juce::Label::textColourId, text);
    setColour (juce::TextButton::buttonColourId, panel.brighter (0.08f));
    setColour (juce::TextButton::buttonOnColourId, accent);
    setColour (juce::TextButton::textColourOffId, text);
    setColour (juce::TextButton::textColourOnId, bg);
    setColour (juce::ComboBox::backgroundColourId, panel.brighter (0.08f));
    setColour (juce::ComboBox::outlineColourId, line);
    setColour (juce::ComboBox::textColourId, text);
    setColour (juce::ComboBox::arrowColourId, accent);
    setColour (juce::PopupMenu::backgroundColourId, panel);
    setColour (juce::PopupMenu::textColourId, text);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, accent);
    setColour (juce::PopupMenu::highlightedTextColourId, bg);
    setColour (juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
    setColour (juce::TooltipWindow::backgroundColourId, panel.brighter (0.2f));
    setColour (juce::TooltipWindow::textColourId, text);
    setColour (juce::TooltipWindow::outlineColourId, line);
}

void QuiltLook::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float start, float end, juce::Slider& s)
{
    const auto c = s.findColour (juce::Slider::rotarySliderFillColourId);
    auto r = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (4.0f);
    const float size = juce::jmin (r.getWidth(), r.getHeight());
    r = r.withSizeKeepingCentre (size, size);
    const float th = juce::jmax (3.0f, size * 0.09f);
    const auto ctr = r.getCentre();
    const float rad = size * 0.5f - th * 0.5f;
    juce::Path bgArc, valArc;
    bgArc.addCentredArc (ctr.x, ctr.y, rad, rad, 0.0f, start, end, true);
    g.setColour (line);
    g.strokePath (bgArc, juce::PathStrokeType (th, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    const bool bip = s.getProperties()["bipolar"];
    const float a0 = bip ? (start + end) * 0.5f : start, a1 = start + pos * (end - start);
    valArc.addCentredArc (ctr.x, ctr.y, rad, rad, 0.0f, juce::jmin (a0, a1), juce::jmax (a0, a1), true);
    g.setColour (c);
    g.strokePath (valArc, juce::PathStrokeType (th, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    // 中: 布の丸い当て布
    g.setColour (panel.brighter (0.12f));
    g.fillEllipse (r.reduced (th * 1.8f));
    juce::Path stitch;
    stitch.addEllipse (r.reduced (th * 2.6f));
    juce::Path dashed;
    const float dash[] = { 3.0f, 3.0f };
    juce::PathStrokeType (1.0f).createDashedStroke (dashed, stitch, dash, 2);
    g.setColour (c.withAlpha (0.35f));
    g.fillPath (dashed);
    const float ang = a1 - juce::MathConstants<float>::halfPi;
    const float r0 = rad * 0.25f, r1 = rad - th * 1.6f;
    g.setColour (text);
    g.drawLine (ctr.x + r0 * std::cos (ang), ctr.y + r0 * std::sin (ang), ctr.x + r1 * std::cos (ang), ctr.y + r1 * std::sin (ang), 2.5f);
}

void QuiltLook::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& base, bool over, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    auto c = b.getToggleState() ? b.findColour (juce::TextButton::buttonOnColourId) : base;
    if (! b.isEnabled()) c = c.withAlpha (0.4f);
    if (down) c = c.darker (0.2f); else if (over) c = c.brighter (0.08f);
    g.setColour (c);
    g.fillRoundedRectangle (r, 5.0f);
    g.setColour (b.getToggleState() ? c.brighter (0.3f) : line);
    g.drawRoundedRectangle (r, 5.0f, 1.0f);
}

//==============================================================================
ScrapBin::ScrapBin (ScrapQuiltProcessor& p) : proc (p)
{
    list.setModel (this);
    list.setRowHeight (28);
    list.setColour (juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
    list.getViewport()->setScrollBarThickness (8);
    addAndMakeVisible (list);
    addAndMakeVisible (addButton);
    addAndMakeVisible (clearButton);
    addButton.setTooltip ("Pick sounds or folders to put in the scrap bin");
    clearButton.setTooltip ("Empty the scrap bin");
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
    auto r = getLocalBounds().reduced (8);
    auto top = r.removeFromTop (28);
    clearButton.setBounds (top.removeFromRight (62));
    top.removeFromRight (6);
    addButton.setBounds (top.removeFromRight (62));
    r.removeFromTop (6);
    list.setBounds (r);
}

void ScrapBin::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (panel);
    g.fillRoundedRectangle (r, 8.0f);
    g.setColour (dropHot ? accent : line);
    g.drawRoundedRectangle (r.reduced (0.5f), 8.0f, dropHot ? 2.5f : 1.0f);
    g.setColour (text);
    g.setFont (juce::FontOptions (15.0f, juce::Font::bold));
    g.drawText ("SCRAPS", 12, 8, 80, 28, juce::Justification::centredLeft);
    g.setColour (dim);
    g.setFont (juce::FontOptions (12.0f));
    g.drawText (juce::String ((int) items.size()) + " / " + juce::String (ScrapQuiltProcessor::maxPool), 78, 8, 60, 28, juce::Justification::centredLeft);
    if (items.empty())
    {
        auto t = getLocalBounds().reduced (24).withTrimmedTop (60).toFloat();
        g.setColour (dropHot ? accent : dim);
        g.setFont (juce::FontOptions (14.0f));
        g.drawFittedText ("Drag sounds here\nfrom Splice, Finder or Logic.\n\nFolders work too.\n\nThen press ROLL.", t.toNearestInt(), juce::Justification::centredTop, 8);
        juce::Path box;
        box.addRoundedRectangle (getLocalBounds().reduced (16).withTrimmedTop (44).toFloat(), 10.0f);
        juce::Path dashed;
        const float dash[] = { 6.0f, 5.0f };
        juce::PathStrokeType (1.5f).createDashedStroke (dashed, box, dash, 2);
        g.fillPath (dashed);
    }
}

void ScrapBin::paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool)
{
    if (! juce::isPositiveAndBelow (row, (int) items.size())) return;
    const auto& it = items[(size_t) row];
    const bool isPlaying = it.path == playing;
    auto r = juce::Rectangle<float> (0, 1, (float) w, (float) h - 2);
    g.setColour (isPlaying ? accent.withAlpha (0.25f) : (row % 2 ? panel.brighter (0.04f) : panel.brighter (0.07f)));
    g.fillRoundedRectangle (r, 4.0f);
    // 使っている層の色の点
    float x = 6.0f;
    for (int L = 0; L < sq::maxLayers; ++L)
        if (it.usedBy & (1 << L)) { g.setColour (patch[L]); g.fillEllipse (x, h * 0.5f - 3.5f, 7, 7); x += 9.0f; }
    if (x == 6.0f) x = 10.0f; else x += 3.0f;
    g.setColour (it.state == 2 ? juce::Colour (0xffd9534f) : (it.state == 0 ? dim : text));
    g.setFont (juce::FontOptions (13.0f));
    const float right = (float) w - 30.0f;
    juce::String info = it.state == 0 ? "loading" : (it.state == 2 ? "can't read" : juce::String (it.seconds, it.seconds < 10 ? 1 : 0) + "s");
    if (it.bassy) info = "BASS  " + info;
    g.drawText (it.name, (int) x, 0, (int) (right - x - 70), h, juce::Justification::centredLeft, true);
    g.setColour (dim);
    g.setFont (juce::FontOptions (11.0f));
    g.drawText (info, (int) right - 72, 0, 70, h, juce::Justification::centredRight);
    g.setColour (dim.brighter (0.2f));
    g.setFont (juce::FontOptions (15.0f));
    g.drawText (juce::String::fromUTF8 ("\xc3\x97"), (int) right, 0, 26, h, juce::Justification::centred);
}

void ScrapBin::listBoxItemClicked (int row, const juce::MouseEvent& e)
{
    if (! juce::isPositiveAndBelow (row, (int) items.size())) return;
    const auto path = items[(size_t) row].path;
    if (e.x > list.getVisibleRowWidth() - 32) proc.removeFromPool (path);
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
    g.setColour (panel);
    g.fillRoundedRectangle (r, 8.0f);
    auto ph = proc.shownPhrase();
    const int n = juce::jmax (1, rows);
    const float top = 8.0f, rowH = (r.getHeight() - 16.0f) / n;
    const float gx = (float) stripW + 10.0f, gw = r.getWidth() - gx - 10.0f;

    for (int L = 0; L < n; ++L)
    {
        auto row = juce::Rectangle<float> (6.0f, top + L * rowH + 1.0f, r.getWidth() - 12.0f, rowH - 2.0f);
        g.setColour (L % 2 ? bg.brighter (0.03f) : bg.brighter (0.06f));
        g.fillRoundedRectangle (row, 5.0f);
        g.setColour (patch[L]);
        g.fillRoundedRectangle (row.withWidth (4.0f), 2.0f);
    }
    if (ph == nullptr || ph->ticks <= 0) return;

    // 拍・小節の線
    const int steps = ph->steps();
    for (int s = 0; s <= steps; ++s)
    {
        const float x = gx + gw * (float) s / (float) steps;
        const bool bar = s % (ph->stepsPerBeat * 4) == 0, beat = s % ph->stepsPerBeat == 0;
        g.setColour (bar ? line.brighter (0.5f) : (beat ? line.brighter (0.15f) : line.withAlpha (0.5f)));
        g.drawVerticalLine ((int) x, top, top + n * rowH);
    }

    // 片（布の切れ端）
    for (const auto& e : ph->events)
    {
        if (e.layer >= n) continue;
        const float x0 = gx + gw * (float) e.tick / (float) ph->ticks;
        const float w = juce::jmax (2.0f, gw * (float) e.lenTicks / (float) ph->ticks - 1.5f);
        const float rh = rowH - 10.0f;
        const float h = juce::jmax (6.0f, rh * 0.62f);
        const float cy = top + e.layer * rowH + rowH * 0.5f - juce::jlimit (-1.0f, 1.0f, e.semis / 12.0f) * (rh - h) * 0.5f;
        auto b = juce::Rectangle<float> (x0, cy - h * 0.5f, w, h);
        auto c = patch[e.layer].withAlpha (e.repeat ? 0.55f : 0.95f);
        if (e.reverse)
            g.setGradientFill (juce::ColourGradient (c.withAlpha (0.25f), b.getX(), 0, c, b.getRight(), 0, false));
        else
            g.setGradientFill (juce::ColourGradient (c, b.getX(), 0, c.withAlpha (0.45f), b.getRight(), 0, false));
        g.fillRoundedRectangle (b, 3.0f);
        if (w > 8 && h > 8)
        {
            juce::Path st;
            st.addRoundedRectangle (b.reduced (2.0f), 2.0f);
            juce::Path d;
            const float dash[] = { 2.0f, 2.0f };
            juce::PathStrokeType (0.8f).createDashedStroke (d, st, dash, 2);
            g.setColour (bg.withAlpha (0.45f));
            g.fillPath (d);
        }
    }

    const double beat = proc.playBeat.load();
    if (beat >= 0.0)
    {
        const float x = gx + gw * (float) (beat / ph->beats());
        g.setColour (text);
        g.fillRect (x - 1.0f, top, 2.0f, n * rowH);
    }
}

//==============================================================================
void DragTile::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (1.0f);
    g.setColour (enabled ? accent.withAlpha (0.18f) : panel);
    g.fillRoundedRectangle (r, 6.0f);
    g.setColour (enabled ? accent : line);
    g.drawRoundedRectangle (r, 6.0f, 1.5f);
    g.setColour (enabled ? text : dim);
    g.setFont (juce::FontOptions (14.0f, juce::Font::bold));
    g.drawText (title, r.withTrimmedBottom (r.getHeight() * 0.45f), juce::Justification::centredBottom);
    g.setColour (dim);
    g.setFont (juce::FontOptions (11.0f));
    g.drawText (sub, r.withTrimmedTop (r.getHeight() * 0.55f), juce::Justification::centredTop);
}

//==============================================================================
ScrapQuiltEditor::ScrapQuiltEditor (ScrapQuiltProcessor& p) : AudioProcessorEditor (&p), processor (p)
{
    setLookAndFeel (&look);

    addAndMakeVisible (bin);
    bin.onAdd = [this] { openChooser(); };
    addAndMakeVisible (quilt);

    for (int L = 0; L < sq::maxLayers; ++L)
    {
        auto& s = strips[L];
        s.name.setFont (juce::FontOptions (12.5f));
        s.name.setColour (juce::Label::textColourId, text);
        s.name.setMinimumHorizontalScale (0.6f);
        s.hold.setClickingTogglesState (true);
        s.hold.setColour (juce::TextButton::buttonOnColourId, patch[L]);
        s.hold.setTooltip ("HOLD: keep this layer when you press ROLL");
        s.hold.onClick = [this, L] { processor.setHold (L, strips[L].hold.getToggleState()); };
        s.reroll.setTooltip ("Roll only this layer");
        s.reroll.onClick = [this, L] { processor.rollLayer (L); };
        s.mute.setClickingTogglesState (true);
        s.mute.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xffd9534f));
        s.mute.setTooltip ("Mute this layer");
        s.muteAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (processor.apvts, "mute" + juce::String (L + 1), s.mute);
        s.vol.setSliderStyle (juce::Slider::LinearBar);
        s.vol.setColour (juce::Slider::trackColourId, patch[L].withAlpha (0.5f));
        s.vol.setColour (juce::Slider::backgroundColourId, bg);
        s.vol.setTextBoxIsEditable (false);
        s.vol.setTooltip ("Layer volume (double-click: 0 dB)");
        s.volAtt = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (processor.apvts, "vol" + juce::String (L + 1), s.vol);
        s.vol.setDoubleClickReturnValue (true, 0.0);
        for (juce::Component* c : { (juce::Component*) &s.name, (juce::Component*) &s.hold, (juce::Component*) &s.reroll, (juce::Component*) &s.mute, (juce::Component*) &s.vol })
            addChildComponent (c);
    }

    rollButton.setColour (juce::TextButton::buttonColourId, accent);
    rollButton.setColour (juce::TextButton::textColourOffId, bg);
    rollButton.setTooltip ("Pull new scraps and cut a new quilt (layers on HOLD stay). MIDI: C1");
    rollButton.onClick = [this] { processor.roll(); };
    addAndMakeVisible (rollButton);
    backButton.setTooltip ("Back to the previous roll");
    fwdButton.setTooltip ("Forward again");
    backButton.onClick = [this] { processor.back(); };
    fwdButton.onClick = [this] { processor.forward(); };
    addAndMakeVisible (backButton);
    addAndMakeVisible (fwdButton);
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

    setupKnob (density, "density", "DENSITY", patch[0], "How many scraps play", true);
    setupKnob (chop, "chop", "CHOP", patch[1], "Left: long pieces   Right: short chops", true);
    setupKnob (pitch, "pitch", "PITCH", patch[2], "How often pieces jump in pitch (octaves, fifths ...)", true);
    setupKnob (chaos, "chaos", "CHAOS", patch[3], "Reverse, stutter and pieces taken from random places", true);
    setupKnob (count, "count", "LAYERS", dim.brighter (0.3f), "How many layers (sounds) play at once", false);
    setupKnob (transpose, "transpose", "TRANSPOSE", dim.brighter (0.3f), "Move everything up or down in semitones", false);
    setupKnob (level, "level", "LEVEL", dim.brighter (0.3f), "Output level", false);
    transpose.slider.getProperties().set ("bipolar", true);

    barsBox.addItemList ({ "1 BAR", "2 BARS", "4 BARS" }, 1);
    gridBox.addItemList ({ "1/8", "1/16" }, 1);
    barsAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (processor.apvts, "bars", barsBox);
    gridAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (processor.apvts, "grid", gridBox);
    barsBox.setTooltip ("Length of the quilt (follows Logic's tempo)");
    gridBox.setTooltip ("The grid the scraps snap to");
    for (auto* l : { &barsLabel, &gridLabel })
    {
        l->setFont (juce::FontOptions (11.5f, juce::Font::bold));
        l->setColour (juce::Label::textColourId, dim);
        l->setJustificationType (juce::Justification::centred);
        addAndMakeVisible (l);
    }
    barsLabel.setText ("LENGTH", juce::dontSendNotification);
    gridLabel.setText ("GRID", juce::dontSendNotification);
    addAndMakeVisible (barsBox);
    addAndMakeVisible (gridBox);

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

void ScrapQuiltEditor::setupKnob (Knob& k, const char* id, const char* name, juce::Colour c, const juce::String& tip, bool big)
{
    k.slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    k.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 80, 18);
    k.slider.setColour (juce::Slider::rotarySliderFillColourId, c);
    k.slider.setTooltip (tip);
    k.att = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (processor.apvts, id, k.slider);
    k.label.setText (name, juce::dontSendNotification);
    k.label.setFont (juce::FontOptions (big ? 13.5f : 11.5f, juce::Font::bold));
    k.label.setColour (juce::Label::textColourId, big ? c : dim);
    k.label.setJustificationType (juce::Justification::centred);
    addAndMakeVisible (k.slider);
    addAndMakeVisible (k.label);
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
    {
        const bool used = processor.keepUsed (i);
        keepButtons[i].setColour (juce::TextButton::buttonColourId, used ? patch[(i * 2) % sq::maxLayers].withAlpha (0.85f) : panel.brighter (0.08f));
        keepButtons[i].setColour (juce::TextButton::textColourOffId, used ? bg : dim);
    }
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
            s.name.setText (juce::String (L + 1) + "  " + (nm.isEmpty() ? juce::String ("(empty)") : nm), juce::dontSendNotification);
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
    repaint (0, 0, 230, 70);
}

void ScrapQuiltEditor::paint (juce::Graphics& g)
{
    g.fillAll (bg);
    g.setColour (text);
    g.setFont (juce::FontOptions (22.0f, juce::Font::bold));
    g.drawText ("SCRAP QUILT", 16, 8, 210, 30, juce::Justification::centredLeft);
    // 布の継ぎ目ふうの点線
    for (int i = 0; i < 8; ++i)
    {
        g.setColour (patch[i]);
        g.fillRect (16 + i * 24, 40, 20, 3);
    }
    g.setColour (status.isNotEmpty() ? accent : dim);
    g.setFont (juce::FontOptions (11.5f));
    g.drawText (status.isNotEmpty() ? status : juce::String ("random scraps, sewn to your tempo"), 16, 46, 600, 18, juce::Justification::centredLeft, true);

    g.setColour (dim);
    g.setFont (juce::FontOptions (11.5f, juce::Font::bold));
    auto kb = keepButtons[0].getBounds();
    g.drawText ("KEEP", kb.getX() - 44, kb.getY(), 40, kb.getHeight(), juce::Justification::centredRight);

    g.setColour (panel);
    g.fillRoundedRectangle (knobArea.toFloat(), 8.0f);
    g.setColour (line);
    g.drawHorizontalLine (getHeight() - footerH, 0.0f, (float) getWidth());
}

void ScrapQuiltEditor::resized()
{
    // 上の帯
    auto top = juce::Rectangle<int> (240, 12, getWidth() - 250, 44);
    rollButton.setBounds (top.removeFromLeft (120));
    top.removeFromLeft (8);
    backButton.setBounds (top.removeFromLeft (36).reduced (0, 4));
    top.removeFromLeft (4);
    fwdButton.setBounds (top.removeFromLeft (36).reduced (0, 4));
    top.removeFromLeft (56);
    for (auto& b : keepButtons) { b.setBounds (top.removeFromLeft (38).reduced (0, 4)); top.removeFromLeft (4); }
    dragTile.setBounds (top.removeFromRight (190));
    top.removeFromRight (10);
    auditionButton.setBounds (top.removeFromRight (160).reduced (0, 6));

    const int bodyTop = 70, bodyBottom = getHeight() - footerH - 10;
    bin.setBounds (10, bodyTop, 290, bodyBottom - bodyTop);
    const int qx = 310, qw = getWidth() - qx - 10;
    knobArea = { qx, bodyBottom - 170, qw, 170 };
    quilt.setBounds (qx, bodyTop, qw, knobArea.getY() - 10 - bodyTop);

    // 層ごとの行
    const int n = juce::jmax (1, quilt.rows);
    const float rowH = (quilt.getHeight() - 16.0f) / n;
    for (int L = 0; L < sq::maxLayers; ++L)
    {
        auto& s = strips[L];
        auto row = juce::Rectangle<int> (qx + 14, bodyTop + 8 + (int) (L * rowH), quilt.stripW - 10, (int) rowH).reduced (0, 3);
        if (row.getHeight() >= 46)
        {
            auto upper = row.removeFromTop (row.getHeight() / 2);
            s.name.setBounds (upper);
            auto lower = row.withSizeKeepingCentre (row.getWidth(), juce::jmin (24, row.getHeight()));
            s.hold.setBounds (lower.removeFromLeft (48)); lower.removeFromLeft (4);
            s.reroll.setBounds (lower.removeFromLeft (28)); lower.removeFromLeft (4);
            s.mute.setBounds (lower.removeFromLeft (26)); lower.removeFromLeft (6);
            s.vol.setBounds (lower);
        }
        else
        {
            auto line1 = row.withSizeKeepingCentre (row.getWidth(), juce::jmin (24, row.getHeight()));
            s.vol.setBounds (line1.removeFromRight (56)); line1.removeFromRight (4);
            s.mute.setBounds (line1.removeFromRight (24)); line1.removeFromRight (3);
            s.reroll.setBounds (line1.removeFromRight (26)); line1.removeFromRight (3);
            s.hold.setBounds (line1.removeFromRight (44)); line1.removeFromRight (4);
            s.name.setBounds (line1);
        }
    }

    // つまみ
    auto k = knobArea.reduced (12, 10);
    auto place = [] (Knob& kn, juce::Rectangle<int> r)
    {
        kn.label.setBounds (r.removeFromTop (18));
        kn.slider.setBounds (r);
    };
    // 右端の LENGTH・GRID の箱の幅を先に取ってから、残りをつまみで分ける（はみ出さないように）
    auto boxes = k.removeFromRight (92).withSizeKeepingCentre (92, 112);
    k.removeFromRight (6);
    for (auto* kn : { &density, &chop, &pitch, &chaos }) { place (*kn, k.removeFromLeft (106)); k.removeFromLeft (4); }
    k.removeFromLeft (10);
    auto small = k.reduced (0, 18);
    const int sw = juce::jmin (84, (small.getWidth() - 8) / 3);
    for (auto* kn : { &count, &transpose, &level }) { place (*kn, small.removeFromLeft (sw)); small.removeFromLeft (4); }
    barsLabel.setBounds (boxes.removeFromTop (18));
    barsBox.setBounds (boxes.removeFromTop (28));
    boxes.removeFromTop (12);
    gridLabel.setBounds (boxes.removeFromTop (18));
    gridBox.setBounds (boxes.removeFromTop (28));

    auto f = getLocalBounds().removeFromBottom (footerH).reduced (8, 5);
    presetBar.setBounds (f.removeFromRight (presetBar.preferredWidth()).withSizeKeepingCentre (presetBar.preferredWidth(), myp::PresetBar::height));
    f.removeFromRight (6);
    linkBar.setBounds (f.withSizeKeepingCentre (f.getWidth(), plink::LinkBar::height));
}
