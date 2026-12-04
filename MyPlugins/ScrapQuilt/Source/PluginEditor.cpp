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
Segments::Segments (juce::RangedAudioParameter& p, const juce::StringArray& labels, const juce::String& t, bool titleLeft)
    : items (labels), title (t), left (titleLeft)
{
    att = std::make_unique<juce::ParameterAttachment> (p, [this] (float v)
    {
        index = juce::jlimit (0, items.size() - 1, (int) std::lround (v));
        repaint();
        if (onChange) onChange (index);
    }, nullptr);
    att->sendInitialUpdate();
}

Segments::Segments (const juce::StringArray& labels, const juce::String& t, bool titleLeft)
    : items (labels), title (t), left (titleLeft) {}

juce::Rectangle<float> Segments::cell (int i) const
{
    auto r = left ? getLocalBounds().toFloat().withTrimmedLeft ((float) titleW)
                  : getLocalBounds().toFloat().withTrimmedTop (20.0f).withHeight (26.0f);
    const float w = r.getWidth() / (float) juce::jmax (1, items.size());
    return { r.getX() + w * (float) i, r.getY(), w, r.getHeight() };
}

void Segments::paint (juce::Graphics& g)
{
    g.setColour (dim);
    g.setFont (font (10.5f, true, 0.12f));
    if (left) g.drawText (title, 0, 0, titleW - 6, getHeight(), juce::Justification::centredLeft);
    else      g.drawText (title, getLocalBounds().withHeight (16), juce::Justification::bottomLeft);
    if (items.isEmpty()) return;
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
        g.setFont (font (left ? 11.5f : 12.5f, i == index));
        g.drawText (items[i], c, juce::Justification::centred);
    }
}

void Segments::mouseDown (const juce::MouseEvent& e)
{
    for (int i = 0; i < items.size(); ++i)
        if (cell (i).contains (e.position))
        {
            if (att != nullptr) att->setValueAsCompleteGesture ((float) i);
            else { index = i; repaint(); if (onChange) onChange (i); }
            return;
        }
}

//==============================================================================
void LayerName::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    const bool hot = isMouseOver() && ! empty;
    juce::String t = (previewing ? juce::String::fromUTF8 ("\xe2\x96\xb8 ") : juce::String()) + text;
    float infoW = 0.0f;
    if (info.isNotEmpty())
    {
        g.setFont (font (9.5f, true, 0.08f));
        infoW = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), info) + 6.0f;
        g.setColour (dim);
        g.drawText (info, r.removeFromRight (infoW), juce::Justification::centredRight);
    }
    g.setColour (empty ? dim : (previewing ? accent : ink));
    g.setFont (font (12.5f, ! empty));
    g.drawFittedText (t, r.toNearestInt(), juce::Justification::centredLeft, 1, 0.7f);
    if (hot)
    {
        g.setColour (ink.withAlpha (0.35f));
        g.fillRect (r.getX(), r.getBottom() - 2.0f, juce::jmin (r.getWidth(), juce::GlyphArrangement::getStringWidth (font (12.5f, true), t)), 1.0f);
    }
}

bool LayerName::outsideAt (const juce::MouseEvent& e) const
{
    auto* top = getTopLevelComponent();
    if (top == nullptr) return false;
    return ! top->getLocalBounds().contains (e.getEventRelativeTo (top).getPosition());
}

void LayerName::mouseDrag (const juce::MouseEvent& e)
{
    if (empty || e.getDistanceFromDragStart() < 6) return;
    dragged = true;
    const bool out = outsideAt (e);
    setMouseCursor (out ? juce::MouseCursor::CopyingCursor : juce::MouseCursor::DraggingHandCursor);
    if (onDragging) onDragging (out);
}

void LayerName::mouseUp (const juce::MouseEvent& e)
{
    setMouseCursor (juce::MouseCursor::NormalCursor);
    if (dragged) { if (onDragOut) onDragOut (outsideAt (e)); dragged = false; return; }
    if (! empty && onClick) onClick();
}

//==============================================================================
QuiltView::QuiltView (ScrapQuiltProcessor& p) : proc (p)
{
    bar.setColour (juce::ScrollBar::thumbColourId, dim.withAlpha (0.55f));
    bar.setColour (juce::ScrollBar::trackColourId, hair.withAlpha (0.35f));
    bar.setAutoHide (false);
    bar.addListener (this);
    addChildComponent (bar);
    for (auto* b : { &vbar })
    {
        b->setColour (juce::ScrollBar::thumbColourId, dim.withAlpha (0.55f));
        b->setColour (juce::ScrollBar::trackColourId, hair.withAlpha (0.35f));
        b->setAutoHide (false);
        b->setSingleStepSize (1.0);
        b->addListener (this);
        addChildComponent (b);
    }
    syncBar();
}

double QuiltView::maxZoom() const
{
    // 1 小節が見えている幅いっぱいになるまで（1・2 小節のフレーズは半小節まで）
    auto ph = proc.shownPhrase();
    const int bars = ph != nullptr ? juce::jmax (1, ph->bars) : 1;
    return juce::jmax (2.0, (double) bars);
}

void QuiltView::setZoom (double z, double anchorFrac)
{
    z = juce::jlimit (1.0, maxZoom(), z);
    const double anchor = start + anchorFrac / zoom;      // 止める所（フレーズの割合）
    zoom = z;
    start = juce::jlimit (0.0, 1.0 - 1.0 / zoom, anchor - anchorFrac / zoom);
    syncBar();
    resized();
    repaint();
    if (onZoomChanged) onZoomChanged();
}

void QuiltView::follow (double beatFrac)
{
    if (zoom <= 1.0001 || beatFrac < 0.0) return;
    if (juce::Time::getMillisecondCounterHiRes() - lastUserScrollMs < 2500.0) return;   // 自分でスクロールした直後は追わない
    const double span = 1.0 / zoom;
    if (beatFrac < start || beatFrac > start + span)
    {
        start = juce::jlimit (0.0, 1.0 - span, beatFrac - span * 0.05);
        syncBar();
    }
}

void QuiltView::syncBar()
{
    bar.setRangeLimits (0.0, 1.0, juce::dontSendNotification);
    bar.setCurrentRange (start, 1.0 / zoom, juce::dontSendNotification);
    bar.setVisible (zoom > 1.0001);
    vbar.setRangeLimits (0.0, (double) juce::jmax (1, rows), juce::dontSendNotification);
    vbar.setCurrentRange ((double) firstRow, (double) visRows(), juce::dontSendNotification);
    vbar.setVisible (scrollsRows());
}

void QuiltView::setFirstRow (int r)
{
    r = juce::jlimit (0, juce::jmax (0, juce::jmax (1, rows) - visRows()), r);
    if (r == firstRow) return;
    firstRow = r;
    syncBar();
    repaint();
    if (onRowsScrolled) onRowsScrolled();
}

void QuiltView::setRows (int n)
{
    if (n == rows) return;
    const bool was = scrollsRows();
    rows = n;
    firstRow = juce::jlimit (0, juce::jmax (0, juce::jmax (1, rows) - visRows()), firstRow);
    syncBar();
    if (was != scrollsRows()) resized();
    repaint();
}

void QuiltView::scrollRowsToShow (int L)
{
    if (L < firstRow) setFirstRow (L);
    else if (L >= firstRow + visRows()) setFirstRow (L - visRows() + 1);
}

void QuiltView::scrollBarMoved (juce::ScrollBar* sb, double newRangeStart)
{
    if (sb == &vbar) { setFirstRow ((int) std::lround (newRangeStart)); return; }
    start = juce::jlimit (0.0, 1.0 - 1.0 / zoom, newRangeStart);
    lastUserScrollMs = juce::Time::getMillisecondCounterHiRes();
    repaint();
}

void QuiltView::resized()
{
    bar.setBounds ((int) gridX(), getHeight() - scrollH, (int) gridW(), scrollH);
    vbar.setBounds (getWidth() - vbarW, 0, vbarW, (int) gridH());
}

void QuiltView::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    const bool vertical = std::abs (w.deltaY) >= std::abs (w.deltaX);
    const bool cmd = e.mods.isCommandDown() || e.mods.isCtrlDown();
    // 1.6.0: 層が 8 本より多いとき、縦のホイールは層を上下に（横のホイール・Shift ＋ ホイールは時間を横に）
    if (scrollsRows() && vertical && ! cmd)
    {
        rowWheel += -w.deltaY * 12.0f;
        int step = (int) rowWheel;
        if (step == 0 && ! w.isSmooth && w.deltaY != 0.0f) step = w.deltaY < 0 ? 1 : -1;   // マウスのホイール: 1 目盛りで 1 段
        if (step != 0) { rowWheel = 0.0f; setFirstRow (firstRow + step); }
        return;
    }
    if (e.position.x < gridX()) return;
    const double frac = juce::jlimit (0.0, 1.0, (double) ((e.position.x - gridX()) / juce::jmax (1.0f, gridW())));
    if (cmd)
    {
        setZoom (zoom * std::pow (2.0, w.deltaY * 2.0), frac);   // ⌘ ＋ ホイール = ズーム（マウスの所を止めて）
        lastUserScrollMs = juce::Time::getMillisecondCounterHiRes();
        return;
    }
    if (zoom <= 1.0001) return;
    const float d = std::abs (w.deltaX) > std::abs (w.deltaY) ? -w.deltaX : -w.deltaY;   // 横スクロール（縦のホイールでも横に動く）
    start = juce::jlimit (0.0, 1.0 - 1.0 / zoom, start + d * 0.5 / zoom);
    lastUserScrollMs = juce::Time::getMillisecondCounterHiRes();
    syncBar();
    repaint();
}

void QuiltView::mouseMagnify (const juce::MouseEvent& e, float scale)
{
    const double frac = juce::jlimit (0.0, 1.0, (double) ((e.position.x - gridX()) / juce::jmax (1.0f, gridW())));
    setZoom (zoom * scale, frac);                         // トラックパッドのピンチ
    lastUserScrollMs = juce::Time::getMillisecondCounterHiRes();
}

bool QuiltView::tickRange (const sq::Phrase& ph, double& t0, double& t1) const
{
    const double span = ph.ticks / juce::jmax (1.0, zoom);
    t0 = juce::jlimit (0.0, (double) ph.ticks - span, start * ph.ticks);
    t1 = t0 + span;
    return t1 > t0;
}

juce::Rectangle<float> QuiltView::patchRect (const sq::Phrase& ph, const sq::Event& e) const
{
    double t0, t1;
    tickRange (ph, t0, t1);
    const float rowH = this->rowH();
    const float gx = gridX(), gw = gridW();
    const float x0 = gx + gw * (float) ((e.tick - t0) / (t1 - t0));
    const float w = juce::jmax (2.0f, gw * (float) (e.lenTicks / (t1 - t0)) - 2.0f);
    const float rh = rowH - 16.0f;
    const float h = juce::jlimit (5.0f, 22.0f, rh * 0.38f);
    const float cy = rowY (e.layer) + rowH * 0.5f - juce::jlimit (-1.0f, 1.0f, e.semis / 12.0f) * (rh - h) * 0.5f;
    return { x0 + 1.0f, cy - h * 0.5f, w, h };
}

const sq::Event* QuiltView::hit (const sq::Phrase& ph, juce::Point<float> p) const
{
    if (p.x < gridX() || p.x > gridX() + gridW() || p.y > gridH()) return nullptr;
    const sq::Event* best = nullptr;
    for (const auto& e : ph.events)
    {
        if (! rowShown (e.layer)) continue;
        auto b = patchRect (ph, e);
        if (b.getWidth() < 6.0f) b = b.withSizeKeepingCentre (6.0f, b.getHeight());
        if (b.expanded (1.0f, 4.0f).contains (p)) best = &e;   // 重なっていたら後ろ（右）の片
    }
    return best;
}

void QuiltView::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    auto ph = proc.shownPhrase();
    const int n = visRows();
    const float rowH = this->rowH();
    const float gx = gridX(), gw = gridW();

    // 行の区切り（細い線）と、層の色の印（8 本より多いときは層の番号も）
    for (int i = 0; i < n; ++i)
    {
        const int L = firstRow + i;
        const float y = (float) i * rowH;
        g.setColour (hair.withAlpha (0.8f));
        if (i > 0) g.fillRect (0.0f, y, gx + gw, 1.0f);
        g.setColour (patch[(size_t) L]);
        g.fillRect (0.0f, y + 12.0f, 2.0f, juce::jmin (16.0f, rowH - 24.0f));
        if (scrollsRows() && rowH >= 30.0f)
        {
            g.setFont (font (8.5f, true));
            g.drawText (juce::String (L + 1), 3, (int) y + 1, 14, 11, juce::Justification::centredLeft);
        }
    }
    // ファイルを持ってきている: 落とすとその層へ
    if (dropRow >= 0 && rowShown (dropRow))
    {
        auto rr = juce::Rectangle<float> (0.0f, rowY (dropRow), gx + gw, rowH).reduced (0.0f, 1.0f);
        g.setColour (accent.withAlpha (0.07f));
        g.fillRect (rr);
        g.setColour (accent);
        g.drawRect (rr, 1.5f);
        g.setFont (font (11.0f, true));
        g.drawText ("drop: put this sound in layer " + juce::String (dropRow + 1), rr.withTrimmedLeft (gx + 8.0f).removeFromTop (18.0f), juce::Justification::centredLeft);
    }
    if (ph == nullptr || ph->ticks <= 0 || ph->events.empty())
    {
        g.setColour (dim);
        g.setFont (font (13.0f));
        g.drawText ("Drop sounds here (from Splice, Finder or Logic), then press ROLL. Drop on a layer to put a sound there", juce::Rectangle<float> (gx, 0, gw, gridH()), juce::Justification::centred);
        if (ph == nullptr || ph->ticks <= 0) return;
    }
    double t0, t1;
    tickRange (*ph, t0, t1);
    juce::Graphics::ScopedSaveState clipAll (g);
    g.reduceClipRegion (juce::Rectangle<float> (gx - 1.0f, 0.0f, gw + 1.0f, gridH()).toNearestInt());   // 縦のバーの所には描かない

    // 拍・小節の線
    const int steps = ph->steps();
    const double pxPerStep = gw / ((t1 - t0) / sq::ticksPerStep);
    for (int st = 0; st <= steps; ++st)
    {
        const double tk = (double) st * sq::ticksPerStep;
        if (tk < t0 - 0.5 || tk > t1 + 0.5) continue;
        const float x = gx + gw * (float) ((tk - t0) / (t1 - t0));
        const bool bar = st % (ph->stepsPerBeat * 4) == 0, beat = st % ph->stepsPerBeat == 0;
        if (! bar && ! beat && pxPerStep < 9.0) continue;
        g.setColour (bar ? dim.withAlpha (0.55f) : (beat ? hair : hair.withAlpha (0.4f)));
        g.fillRect (x - 0.5f, 0.0f, 1.0f, n * rowH);
        if (bar && st < steps)
        {
            g.setFont (font (9.5f));
            g.setColour (dim);
            g.drawText (juce::String (st / (ph->stepsPerBeat * 4) + 1), (int) x + 4, 2, 24, 14, juce::Justification::centredLeft);
        }
    }

    // 片（布の切れ端）: 平らに塗る。逆再生は斜線、繰り返しは薄く、動かした片は下に墨の線
    for (const auto& e : ph->events)
    {
        if (! rowShown (e.layer)) continue;
        auto b = patchRect (*ph, e);
        if (b.getRight() < gx || b.getX() > gx + gw) continue;
        const auto c = patch[(size_t) e.layer];
        const bool grabbed = e.layer == dragLayer && e.origTick == dragOrig;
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
        if (e.edited || grabbed)
        {
            g.setColour (ink);
            g.fillRect (b.getX(), b.getBottom() + 2.0f, juce::jmax (3.0f, b.getWidth()), 1.5f);
        }
        if (grabbed)
        {
            g.setColour (ink);
            g.drawRoundedRectangle (b.expanded (1.0f), 2.5f, 1.2f);
        }
    }

    const double beat = proc.playBeat.load();
    if (beat >= 0.0)
    {
        const double tk = beat / ph->beats() * ph->ticks;
        if (tk >= t0 && tk <= t1)
        {
            const float x = gx + gw * (float) ((tk - t0) / (t1 - t0));
            g.setColour (accent);
            g.fillRect (x - 0.75f, 0.0f, 1.5f, n * rowH);
        }
    }
    if (dragLabel.isNotEmpty())
    {
        g.setFont (font (11.0f, true));
        const int w = (int) juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), dragLabel) + 14;
        auto lb = juce::Rectangle<float> (labelAt.x - w * 0.5f, labelAt.y - 30.0f, (float) w, 20.0f);
        lb = lb.withX (juce::jlimit (gx, gx + gw - (float) w, lb.getX())).withY (juce::jmax (0.0f, lb.getY()));
        g.setColour (ink);
        g.fillRoundedRectangle (lb, 3.0f);
        g.setColour (paper);
        g.drawText (dragLabel, lb, juce::Justification::centred);
    }
}

// 片をつかむ: 普通 = 鳴る位置（升の 1/12 ずつ、Shift で升に合わせる）/ Option = 素材の鳴らし始め（2 ms / 画素、Shift で細かく）
void QuiltView::mouseMove (const juce::MouseEvent& e)
{
    auto ph = proc.shownPhrase();
    setMouseCursor (ph != nullptr && hit (*ph, e.position) != nullptr ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::NormalCursor);
}

void QuiltView::mouseDown (const juce::MouseEvent& e)
{
    dragLayer = -1;
    dragPhrase = proc.shownPhrase();
    if (dragPhrase == nullptr) return;
    if (auto* ev = hit (*dragPhrase, e.position))
    {
        dragLayer = ev->layer;
        dragOrig = ev->origTick;
        dragSrc = e.mods.isAltDown();
        dragStart = proc.getMove (dragLayer, dragOrig);
        labelAt = e.position;
    }
}

void QuiltView::mouseDrag (const juce::MouseEvent& e)
{
    if (dragLayer < 0 || dragPhrase == nullptr) return;
    labelAt = e.position;
    const float dx = (float) e.getDistanceFromDragStartX();
    sq::Move m = dragStart;
    if (dragSrc)
    {
        m.ds = juce::jlimit (-2.0f, 2.0f, dragStart.ds + dx * (e.mods.isShiftDown() ? 0.0005f : 0.002f));
        dragLabel = juce::String::fromUTF8 ("START ") + (m.ds >= 0 ? "+" : "") + juce::String (m.ds * 1000.0f, 0) + " ms";
    }
    else
    {
        double t0, t1;
        tickRange (*dragPhrase, t0, t1);
        const double pxPerTick = gridW() / (t1 - t0);
        int dt = dragStart.dt + (int) std::lround (dx / pxPerTick);
        if (e.mods.isShiftDown()) dt = (int) std::lround ((dragOrig + dt) / (double) sq::ticksPerStep) * sq::ticksPerStep - dragOrig;
        dt = juce::jlimit (-dragOrig, dragPhrase->ticks - 1 - dragOrig, dt);
        m.dt = dt;
        const double msPerTick = 60000.0 / juce::jmax (20.0, proc.bpm()) / (dragPhrase->stepsPerBeat * sq::ticksPerStep);
        dragLabel = juce::String::fromUTF8 ("TIME ") + (dt >= 0 ? "+" : "") + juce::String (dt * msPerTick, 0) + " ms";
    }
    const auto now = proc.getMove (dragLayer, dragOrig);
    if (now.dt != m.dt || std::abs (now.ds - m.ds) > 1.0e-6f) proc.setMove (dragLayer, dragOrig, m);
    repaint();
}

void QuiltView::mouseUp (const juce::MouseEvent&)
{
    dragLayer = -1;
    dragLabel = {};
    dragPhrase = nullptr;
    repaint();
}

void QuiltView::mouseDoubleClick (const juce::MouseEvent& e)
{
    auto ph = proc.shownPhrase();
    if (ph == nullptr) return;
    if (auto* ev = hit (*ph, e.position))
        if (ev->edited) proc.setMove (ev->layer, ev->origTick, {});   // 元に戻す
}

//==============================================================================
void TakeStrip::paint (juce::Graphics& g)
{
    const auto lay = proc.takeLayout();
    int total = 0;
    for (int b : lay) total += b;
    auto r = getLocalBounds().toFloat();
    auto lab = r.removeFromLeft ((float) labelW);
    g.setColour (dim);
    g.setFont (font (10.5f, true, 0.12f));
    g.drawText ("TAKE", lab.withTrimmedLeft (12.0f), juce::Justification::centredLeft);
    g.setColour (ink);
    g.setFont (font (11.0f, true));
    g.drawText (total > 0 ? juce::String (total) + (total == 1 ? " BAR" : " BARS") : juce::String ("-"),
                lab.withTrimmedLeft (52.0f), juce::Justification::centredLeft);
    if (total <= 0)
    {
        g.setColour (dim);
        g.setFont (font (10.5f));
        g.drawText ("every loop ENDLESS plays is kept here (DRAG WAV takes all of it)", r, juce::Justification::centredLeft);
        return;
    }
    // 周ごとの升。幅は小節の数（256 小節まで）、いちばん右 = 今・次に鳴るもの
    const float unit = r.getWidth() / (float) juce::jmax (total, 32);
    float x = r.getX();
    for (size_t i = 0; i < lay.size(); ++i)
    {
        const float w = unit * (float) lay[i];
        auto cell = juce::Rectangle<float> (x, r.getY() + 3.0f, juce::jmax (1.0f, w - 2.0f), r.getHeight() - 6.0f);
        const bool newest = i + 1 == lay.size();
        g.setColour (newest ? ink : ink.withAlpha (i % 2 == 0 ? 0.22f : 0.32f));
        g.fillRoundedRectangle (cell, 1.5f);
        if (cell.getWidth() > 22.0f)
        {
            g.setColour (newest ? paper : ink.withAlpha (0.75f));
            g.setFont (font (9.5f, true));
            g.drawText (juce::String (lay[i]), cell, juce::Justification::centred);
        }
        x += w;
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
      barsSeg (*p.apvts.getParameter ("bars"), { "1", "2", "4", "8" }, "BARS"),
      gridSeg (*p.apvts.getParameter ("grid"), { "1/8", "1/16" }, "GRID"),
      modeSeg (*p.apvts.getParameter ("mode"), { "LOOP", "ENDLESS" }, "MODE", true),
      everySeg (*p.apvts.getParameter ("every"), { "1", "2", "4" }, "EVERY", true),
      evolveSeg (*p.apvts.getParameter ("evolve"), { "1 LAYER", "ALL" }, "CHANGE", true)
{
    setLookAndFeel (&look);

    for (auto* b : { &addButton, &clearButton }) { b->getProperties().set ("sq", "plain"); addAndMakeVisible (b); }
    addButton.setTooltip ("Add sounds (as many as you like). You can also drop files anywhere, or onto a layer to put the sound there");
    clearButton.setTooltip ("Take all sounds out");
    addButton.onClick = [this] { openChooser(); };
    clearButton.onClick = [this] { processor.clearPool(); };
    addAndMakeVisible (quilt);
    quilt.onRowsScrolled = [this] { resized(); };

    for (int L = 0; L < sq::maxLayers; ++L)
    {
        auto& s = strips[L];
        s.name.onClick = [this, L] { processor.previewPool (processor.layerPath (L)); };
        s.name.onDragging = [this] (bool out) { status = out ? "Release to take this sound out" : "Drag outside the plugin to take it out"; statusTicks = 30; };
        s.name.onDragOut = [this, L] (bool out)
        {
            if (! out) { status = {}; return; }
            const auto nm = processor.layerName (L);
            processor.removeLayerSample (L);
            status = "Took out " + nm; statusTicks = 90;
        };
        for (auto* b : { &s.hold, &s.reroll, &s.solo, &s.mute, &s.remove }) b->getProperties().set ("sq", "plain");
        s.solo.setClickingTogglesState (true);
        s.solo.setColour (juce::TextButton::buttonOnColourId, ink);
        s.solo.setTooltip ("Solo: hear only the layers with S on");
        s.solo.onClick = [this, L]
        {
            const uint64_t bit = ScrapQuiltProcessor::bit (L);
            if (strips[L].solo.getToggleState()) processor.soloMask.fetch_or (bit); else processor.soloMask.fetch_and (~bit);
        };
        s.remove.setTooltip ("Take this sound out (or drag its name outside the plugin)");
        s.remove.onClick = [this, L] { const auto nm = processor.layerName (L); processor.removeLayerSample (L); status = "Took out " + nm; statusTicks = 90; };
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
        s.vol.setScrollWheelEnabled (false);              // ホイールは層のスクロールに使う
        for (juce::Component* c : { (juce::Component*) &s.name, (juce::Component*) &s.hold, (juce::Component*) &s.reroll, (juce::Component*) &s.solo, (juce::Component*) &s.mute, (juce::Component*) &s.remove, (juce::Component*) &s.vol })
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
    newTakeButton.getProperties().set ("sq", "plain");
    newTakeButton.setTooltip ("ENDLESS keeps every loop it played as one take (DRAG WAV exports all of it). Start a new, empty take.");
    newTakeButton.onClick = [this] { processor.newTake(); status = "New take"; statusTicks = 60; };
    addChildComponent (newTakeButton);

    dragTile.sub = "drag onto a track";
    dragTile.onDragOut = [this]
    {
        auto f = processor.exportWav();
        if (! f.existsAsFile()) { status = "Nothing to drag yet"; statusTicks = 90; return; }
        status = "Dragging " + f.getFileName() + "  (saved in Music / New Phrase)";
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
    modeSeg.titleW = 46; everySeg.titleW = 50; evolveSeg.titleW = 58;
    modeSeg.setTooltip ("LOOP: repeat this phrase.  ENDLESS: keep rolling new ones at the top of the loop (layers on HOLD stay). Every roll goes into the history (back arrow).");
    everySeg.setTooltip ("ENDLESS: roll again every 1, 2 or 4 loops");
    evolveSeg.setTooltip ("ENDLESS: change one layer at a time (in turn), or all layers not on HOLD");
    for (auto* sg : { &modeSeg, &everySeg, &evolveSeg }) addAndMakeVisible (sg);
    // 1.4.0: ズーム（− ＋ ALL、⌘＋ホイール・ピンチでも）と横スクロール
    zoomOutButton.setTooltip ("Zoom out (also: Cmd + mouse wheel, or pinch)");
    zoomInButton.setTooltip ("Zoom in (also: Cmd + mouse wheel, or pinch). Scroll sideways with the wheel or the bar under the layers");
    zoomAllButton.setTooltip ("Show the whole phrase");
    zoomOutButton.onClick = [this] { quilt.setZoom (quilt.zoom / 2.0, 0.5); };
    zoomInButton.onClick = [this] { quilt.setZoom (quilt.zoom * 2.0, 0.5); };
    zoomAllButton.onClick = [this] { quilt.setZoom (1.0); };
    for (auto* b : { &zoomOutButton, &zoomInButton, &zoomAllButton }) { b->getProperties().set ("sq", "plain"); addAndMakeVisible (b); }
    quilt.onZoomChanged = [this] { resized(); };
    addChildComponent (takeStrip);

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
    chooser = std::make_unique<juce::FileChooser> ("Add sounds",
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

int QuiltView::rowAt (juce::Point<int> p) const
{
    if (! getLocalBounds().contains (p) || (float) p.y >= gridH()) return -1;
    return juce::jlimit (0, juce::jmax (1, rows) - 1, firstRow + (int) ((float) p.y / rowH()));
}

void ScrapQuiltEditor::fileDragMove (const juce::StringArray& files, int x, int y)
{
    // 1 つのファイルを層の行に持ってきたら、その層に入れる（それ以外は足すだけ）
    const auto qp = quilt.getLocalPoint (this, juce::Point<int> (x, y));
    // 1.6.0: 層が 8 本より多いとき、持ってきたまま上下の端に寄せると層がスクロールする
    if (quilt.scrollsRows() && quilt.getLocalBounds().contains (qp))
    {
        const double now = juce::Time::getMillisecondCounterHiRes();
        const int edge = 16;
        if (now - lastDragScrollMs > 220.0)
        {
            if (qp.y < edge) { quilt.setFirstRow (quilt.firstRow - 1); lastDragScrollMs = now; }
            else if ((float) qp.y > quilt.gridH() - (float) edge && (float) qp.y < quilt.gridH()) { quilt.setFirstRow (quilt.firstRow + 1); lastDragScrollMs = now; }
        }
    }
    int r = files.size() == 1 && ! juce::File (files[0]).isDirectory() ? quilt.rowAt (qp) : -1;
    if (r != quilt.dropRow) { quilt.dropRow = r; quilt.repaint(); }
}

void ScrapQuiltEditor::filesDropped (const juce::StringArray& files, int x, int y)
{
    fileDragMove (files, x, y);
    const int r = quilt.dropRow;
    quilt.dropRow = -2;
    quilt.repaint();
    if (r >= 0) processor.addFileToLayer (r, files[0]);
    else processor.addFiles (files);
}

void ScrapQuiltEditor::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    // 層の左の欄（ボタンの上）でホイールを回したとき: 層の表示に渡して縦スクロール
    auto inQuilt = e.getEventRelativeTo (&quilt);
    if (quilt.getLocalBounds().contains (inQuilt.getPosition())) quilt.mouseWheelMove (inQuilt, w);
}

void ScrapQuiltEditor::updateKeeps()
{
    for (int i = 0; i < ScrapQuiltProcessor::numKeeps; ++i)
        keepButtons[i].setToggleState (processor.keepUsed (i), juce::dontSendNotification);
}

void ScrapQuiltEditor::timerCallback()
{
    if (processor.previewing() != seenPreview) { seenPreview = processor.previewing(); seenVersion = -1; }
    const int v = processor.version.load();
    const int cnt = juce::jlimit (1, sq::maxLayers, (int) std::lround (processor.apvts.getRawParameterValue ("count")->load()));
    if (v != seenVersion || cnt != seenCount)
    {
        const bool countChanged = cnt != seenCount;
        seenVersion = v; seenCount = cnt;
        if (countChanged) processor.soloMask.fetch_and (ScrapQuiltProcessor::bit (cnt) - 1);   // 見えない層の S は外す
        clearButton.setEnabled (processor.poolSize() > 0);
        const auto pool = processor.poolSnapshot();
        const auto prev = processor.previewing();
        for (int L = 0; L < sq::maxLayers; ++L)
        {
            auto& s = strips[L];
            const auto nm = processor.layerName (L);
            const auto lp = processor.layerPath (L);
            s.name.empty = nm.isEmpty();
            s.name.text = nm.isEmpty() ? juce::String ("(empty) drop a sound here") : nm;
            s.name.previewing = lp.isNotEmpty() && lp == prev;
            s.name.info = {};
            for (auto& it : pool)
                if (it.path == lp) s.name.info = it.state == 0 ? "loading" : (it.state == 2 ? "can't read" : (it.bassy ? "BASS  " : "") + juce::String (it.seconds, it.seconds < 10 ? 1 : 0) + " s");
            s.name.setTooltip (lp.isEmpty() ? juce::String ("Drop a sound on this row") : lp + "\nClick: listen / stop    Drag outside the plugin: take it out");
            s.name.repaint();
            s.remove.setEnabled (lp.isNotEmpty());
            s.hold.setToggleState (processor.hold (L), juce::dontSendNotification);
            s.hold.setTooltip ("HOLD: keep this layer when you press ROLL" + (nm.isEmpty() ? juce::String() : "\n" + nm));
            s.solo.setToggleState (((processor.soloMask.load() >> L) & 1) != 0, juce::dontSendNotification);   // 名前は resized で（行が低いと出さない）
        }
        quilt.setRows (cnt);
        if (countChanged) resized();
        updateKeeps();
        backButton.setEnabled (processor.canBack());
        fwdButton.setEnabled (processor.canForward());
    }
    {
        const bool endless = std::lround (processor.apvts.getRawParameterValue ("mode")->load()) == 1;
        everySeg.setVisible (endless);
        evolveSeg.setVisible (endless);
        if (endless != takeStrip.isVisible()) { takeStrip.setVisible (endless); resized(); }
        if (endless) takeStrip.repaint();
        if (quilt.zoom > quilt.maxZoom()) quilt.setZoom (quilt.maxZoom());
        zoomInButton.setEnabled (quilt.zoom < quilt.maxZoom() - 1.0e-6);
        zoomOutButton.setEnabled (quilt.zoom > 1.0001);
        zoomAllButton.setEnabled (quilt.zoom > 1.0001);
    }
    if (auto shownNow = processor.shownPhrase())
    {
        const double b = processor.playBeat.load();
        if (b >= 0.0 && shownNow->beats() > 0.0) quilt.follow (b / shownNow->beats());
    }
    auto ph = processor.shownPhrase();
    dragTile.enabled = ph != nullptr && ! ph->events.empty();
    {
        const bool endless = processor.endless();
        const int tb = endless ? processor.takeBars() : 0;
        newTakeButton.setVisible (endless);
        newTakeButton.setEnabled (tb > 0);
        const int bars = tb > 0 ? tb : (ph != nullptr ? ph->bars : 0);
        if (ph != nullptr) dragTile.title = "DRAG WAV  " + juce::String (bars) + (bars == 1 ? " BAR" : " BARS");
        dragTile.sub = tb > 0 ? "the whole endless take" : "drag onto a track";
    }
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
    g.drawText ("New Phrase", 24, 12, 200, 26, juce::Justification::centredLeft);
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
    g.drawText ("ZOOM", zoomLabel, juce::Justification::centredLeft);

    // 細い区切り線
    g.setColour (hair);
    g.fillRect (0, headerH, getWidth(), 1);
    g.fillRect (24, controlsArea.getY() - 12, getWidth() - 48, 1);
    g.setColour (dim);
    g.setFont (font (10.5f, true, 0.12f));
    g.drawText ("SOUNDS  " + juce::String (processor.poolSize()), scrapsLabel, juce::Justification::centredLeft);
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
    auditionButton.setBounds (top.removeFromRight (172).reduced (0, 3));
    top.removeFromRight (4);
    newTakeButton.setBounds (top.removeFromRight (96).reduced (0, 3));

    const int bodyTop = headerH + 16, bodyBottom = getHeight() - footerH - 16;
    // 1.5.0（Figma で本人と）: 素材入れの欄をなくし（層の左で扱う）、つまみは下に 1 列、層は横いっぱい・縦も広く
    controlsArea = { 24, bodyBottom - 52, getWidth() - 48, 52 };
    const int upperBottom = controlsArea.getY() - 26;
    const int qx = 24, qw = getWidth() - qx - 24;
    // 層の表示の上の帯: MODE（と ENDLESS の設定）・ZOOM
    {
        auto bar = juce::Rectangle<int> (qx, bodyTop, qw, 26);
        modeSeg.setBounds (bar.removeFromLeft (46 + 140)); bar.removeFromLeft (18);
        everySeg.setBounds (bar.removeFromLeft (50 + 90)); bar.removeFromLeft (18);
        evolveSeg.setBounds (bar.removeFromLeft (58 + 124));
        zoomAllButton.setBounds (bar.removeFromRight (44)); bar.removeFromRight (4);
        zoomInButton.setBounds (bar.removeFromRight (28)); bar.removeFromRight (2);
        zoomOutButton.setBounds (bar.removeFromRight (28));
        zoomLabel = bar.removeFromRight (44);
    }
    const int quiltTop = bodyTop + 40;
    int quiltBottom = upperBottom;
    if (takeStrip.isVisible())
    {
        takeStrip.labelW = quilt.stripW + 12;
        takeStrip.setBounds (qx, quiltBottom - 22, qw, 22);
        quiltBottom -= 30;
    }
    quilt.setBounds (qx, quiltTop, qw, quiltBottom - quiltTop);

    // 層ごとの行（1.4.0: 細い欄。高ければ 名前 / 音量 / ボタンの 3 段、低ければ名前を省いて 1 段）
    // 1.6.0: 見えている 8 段だけ置く（それより下の層は縦スクロールで）
    const float rowH = quilt.rowH();
    for (int L = 0; L < sq::maxLayers; ++L)
    {
        auto& s = strips[L];
        const bool shown = quilt.rowShown (L);
        for (juce::Component* c : { (juce::Component*) &s.hold, (juce::Component*) &s.reroll, (juce::Component*) &s.solo, (juce::Component*) &s.mute, (juce::Component*) &s.remove, (juce::Component*) &s.vol })
            c->setVisible (shown);
        auto row = juce::Rectangle<int> (qx + 12, quiltTop + (int) quilt.rowY (L), quilt.stripW - 12, (int) rowH).reduced (0, 5);
        const bool showName = row.getHeight() >= 40;
        s.name.setVisible (showName && shown);
        if (! shown) continue;
        if (row.getHeight() >= 62)
        {
            auto top = row.removeFromTop (18);
            s.remove.setBounds (top.removeFromRight (18)); top.removeFromRight (2);
            s.name.setBounds (top);
            auto lower = row.removeFromBottom (22);
            s.hold.setBounds (lower.removeFromLeft (42)); lower.removeFromLeft (2);
            s.reroll.setBounds (lower.removeFromLeft (24)); lower.removeFromLeft (2);
            s.solo.setBounds (lower.removeFromLeft (24)); lower.removeFromLeft (2);
            s.mute.setBounds (lower.removeFromLeft (24));
            s.vol.setBounds (row.withSizeKeepingCentre (row.getWidth(), juce::jmin (22, row.getHeight())));
        }
        else if (showName)
        {
            auto top = row.removeFromTop (16);
            s.remove.setBounds (top.removeFromRight (18)); top.removeFromRight (2);
            s.name.setBounds (top);
            auto line = row.withSizeKeepingCentre (row.getWidth(), juce::jmin (22, row.getHeight()));
            s.hold.setBounds (line.removeFromLeft (38)); line.removeFromLeft (1);
            s.reroll.setBounds (line.removeFromLeft (20)); line.removeFromLeft (1);
            s.solo.setBounds (line.removeFromLeft (22)); line.removeFromLeft (1);
            s.mute.setBounds (line.removeFromLeft (24)); line.removeFromLeft (4);
            s.vol.setBounds (line);
        }
        else
        {
            auto line = row.withSizeKeepingCentre (row.getWidth(), juce::jmin (22, row.getHeight()));
            s.hold.setBounds (line.removeFromLeft (36)); line.removeFromLeft (1);
            s.reroll.setBounds (line.removeFromLeft (18)); line.removeFromLeft (1);
            s.solo.setBounds (line.removeFromLeft (20)); line.removeFromLeft (1);
            s.mute.setBounds (line.removeFromLeft (22)); line.removeFromLeft (1);
            s.remove.setBounds (line.removeFromLeft (16)); line.removeFromLeft (3);
            s.vol.setBounds (line);
        }
    }

    // つまみ: 1 列（大きい 4 本・小さい 3 本・BARS・GRID）
    {
        auto c = controlsArea;
        const int gap = 14;
        const int barsW = 132, gridW = 96;
        const int kW = (c.getWidth() - barsW - gridW - gap * 8) / 7;
        for (auto* k : { &density, &chop, &pitch, &chaos, &count, &transpose, &level })
        {
            k->small = true;                                    // 1 列に並べるので、どれも小さい形
            k->setBounds (c.removeFromLeft (kW).withSizeKeepingCentre (kW, 40).withY (c.getY() + 10));
            c.removeFromLeft (gap);
        }
        barsSeg.setBounds (c.removeFromLeft (barsW)); c.removeFromLeft (gap);
        gridSeg.setBounds (c.removeFromLeft (gridW));
    }

    auto f = getLocalBounds().removeFromBottom (footerH).reduced (16, 5);
    presetBar.setBounds (f.removeFromRight (presetBar.preferredWidth()).withSizeKeepingCentre (presetBar.preferredWidth(), myp::PresetBar::height));
    f.removeFromRight (6);
    // LINK の横の空き: 素材の数・+ ADD・CLEAR
    clearButton.setBounds (f.removeFromRight (60).reduced (0, 3)); f.removeFromRight (4);
    addButton.setBounds (f.removeFromRight (64).reduced (0, 3)); f.removeFromRight (4);
    scrapsLabel = f.removeFromRight (96);
    f.removeFromRight (12);
    linkBar.setBounds (f.withSizeKeepingCentre (f.getWidth(), plink::LinkBar::height));
}
