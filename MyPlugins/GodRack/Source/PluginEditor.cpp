#include "PluginEditor.h"

juce::Colour grui::slotColour (int i)
{
    static const juce::uint32 c[] = { 0xffe879f9, 0xfff59e0b, 0xff38bdf8, 0xfff87171, 0xff34d399, 0xffa78bfa, 0xfffacc15, 0xff60a5fa };
    return juce::Colour (c[(size_t) ((i % 8) + 8) % 8]);
}

static void styleButton (juce::TextButton& b, juce::Colour on = grui::accent)
{
    b.setColour (juce::TextButton::buttonColourId, grui::panel.brighter (0.12f));
    b.setColour (juce::TextButton::buttonOnColourId, on);
    b.setColour (juce::TextButton::textColourOffId, grui::text);
    b.setColour (juce::TextButton::textColourOnId, grui::bg);
    b.setColour (juce::ComboBox::outlineColourId, grui::dim.withAlpha (0.4f));
}

// ───────────────────────── SlotCard ─────────────────────────

SlotCard::SlotCard (GodRackEditor& e, int u) : uid (u), ed (e)
{
    for (auto* b : { &onBtn, &leftBtn, &rightBtn, &closeBtn, &foldBtn }) { styleButton (*b); addChildComponent (b); }
    onBtn.setButtonText ("ON"); onBtn.setClickingTogglesState (false);
    leftBtn.setButtonText (juce::String::fromUTF8 ("◀")); rightBtn.setButtonText (juce::String::fromUTF8 ("▶"));
    closeBtn.setButtonText (juce::String::fromUTF8 ("×")); foldBtn.setButtonText ("FOLD");
    onBtn.setTooltip ("On / bypass (latency stays the same)");
    leftBtn.setTooltip ("Move left"); rightBtn.setTooltip ("Move right");
    closeBtn.setTooltip ("Remove this effect"); foldBtn.setTooltip ("Fold to a thin strip");
    onBtn.onClick = [this] { if (auto* s = ed.proc.slot (index())) ed.proc.setBypass (index(), ! s->bypass.load()); };
    leftBtn.onClick = [this] { ed.proc.moveSlot (index(), -1); };
    rightBtn.onClick = [this] { ed.proc.moveSlot (index(), +1); };
    closeBtn.onClick = [this]
    {
        const int i = index();
        juce::MessageManager::callAsync ([&p = ed.proc, i, safe = juce::Component::SafePointer<GodRackEditor> (&ed)]
                                         { if (safe != nullptr) p.removeSlot (i); });
    };
    foldBtn.onClick = [this] { setOpen (false); };
    clip = gr::clipCreate();
    addChildComponent (vbar);
    vbar.addListener (this);
    vbar.setAutoHide (false);
    vbar.setColour (juce::ScrollBar::thumbColourId, grui::dim);
    if (auto* s = ed.proc.slotByUid (uid)) open = s->open;
    if (open) makeHosted();
    refresh();
}

SlotCard::~SlotCard() { dropHosted(); gr::clipDestroy (clip); }

int SlotCard::index() const
{
    for (int i = 0; i < ed.proc.numSlots(); ++i) if (ed.proc.slot (i)->uid == uid) return i;
    return -1;
}

void SlotCard::dropHosted()
{
    if (hosted != nullptr) { hosted->removeComponentListener (this); hosted.reset(); }
}

void SlotCard::makeHosted()
{
    if (hosted != nullptr) return;
    auto* s = ed.proc.slotByUid (uid);
    if (s == nullptr || s->inst == nullptr) return;
    auto* e = s->inst->createEditorAndMakeActive();
    if (e == nullptr) e = new juce::GenericAudioProcessorEditor (*s->inst);
    hosted.reset (e);
    natural = { hosted->getWidth(), hosted->getHeight() };
    lastRequest = natural;
    lastTry = { -1, -1 };
    fixedSize = false;
    addChildComponent (*hosted);
    hosted->addComponentListener (this);
}

void SlotCard::setOpen (bool o)
{
    open = o;
    ed.proc.setOpen (index(), o);
    if (open) makeHosted(); else dropHosted();
    refresh();
    ed.updateSize();
    if (open) ed.rack.scrollToShow (*this);
}

void SlotCard::refresh()
{
    auto* s = ed.proc.slotByUid (uid);
    if (open && hosted == nullptr) makeHosted();   // 読み込みが終わった
    const bool on = s != nullptr && ! s->bypass.load();
    onBtn.setToggleState (on, juce::dontSendNotification);
    onBtn.setColour (juce::TextButton::buttonOnColourId, grui::slotColour (juce::jmax (0, index())));
    for (auto* b : { &onBtn, &leftBtn, &rightBtn, &closeBtn, &foldBtn }) b->setVisible (open);
    leftBtn.setEnabled (index() > 0);
    rightBtn.setEnabled (index() < ed.proc.numSlots() - 1);
    resized();
    repaint();
}

int SlotCard::preferredWidth() const
{
    if (! open) return stripW;
    const int bar = vbar.isVisible() ? 16 : 0;
    return juce::jmax (300, hosted != nullptr ? hosted->getWidth() + 16 + bar : 300);
}

void SlotCard::updateClip (juce::Rectangle<int> visibleInPeer)
{
    lastVisible = visibleInPeer;
    auto* peer = getPeer();
    if (peer == nullptr || clip == nullptr) return;
    // カードの本体（見出しの下）∩ ラックの見えている所
    auto body = peer->getAreaCoveredBy (*this).withTrimmedTop (headerH).withTrimmedBottom (8).reduced (8, 0);
    if (vbar.isVisible()) body = body.withTrimmedRight (8);
    const auto r = (open && hosted != nullptr && hostedShown) ? body.getIntersection (visibleInPeer) : juce::Rectangle<int>();
    gr::clipUpdate (clip, *this, r, hosted.get());
}

void SlotCard::showHosted (bool show)
{
    hostedShown = show;
    if (hosted != nullptr) hosted->setVisible (show);
    repaint();
}

void SlotCard::componentMovedOrResized (juce::Component& c, bool, bool wasResized)
{
    if (&c != hosted.get() || ! wasResized) return;
    const juce::Point<int> now { hosted->getWidth(), hosted->getHeight() };
    if (now != lastRequest) { natural = now; lastRequest = now; }   // 画面が自分で大きさを変えた（右下のつまみなど）
    ed.updateSizeLater();   // その場で呼ぶと、大きさの変更が入れ子になって止まらなくなる
}

void SlotCard::checkFollows()
{
    if (hosted == nullptr || fixedSize) return;
    juce::Point<int> inner;
    if (gr::pluginViewFollows (*hosted, inner)) return;
    // 枠だけ変わって中身がそのまま → 中身の大きさに戻して、もう変えない（切れて見えるのを防ぐ）
    fixedSize = true;
    natural = inner;
    lastRequest = inner;
    hosted->setSize (inner.x, inner.y);
    ed.updateSizeLater();
}

bool SlotCard::fitTo (int availW, int availH)
{
    if (hosted == nullptr || natural.x <= 0 || natural.y <= 0) { tooTall = false; return true; }
    if (fixedSize) { tooTall = hosted->getHeight() > availH; return true; }   // 高すぎる分は縦スクロール
    // 縦横の比を保って、カードの中いっぱいに（Pro-Q などは広がる。1 画面に 1 個でもよい＝横スクロールで見る）
    const double sc = juce::jmin (availW / (double) natural.x, availH / (double) natural.y);
    const juce::Point<int> want { juce::jmax (1, (int) std::floor (natural.x * sc)), juce::jmax (1, (int) std::floor (natural.y * sc)) };
    const juce::Point<int> now { hosted->getWidth(), hosted->getHeight() };
    if (now != want && lastTry != juce::Point<int> (availW, availH))
    {
        lastTry = { availW, availH };   // 同じ広さで 2 回は頼まない（大きさを変えられない画面と押し問答しない）
        lastRequest = want;
        hosted->setSize (want.x, want.y);
        // 中身がついてきたかは少し後で分かる
        juce::Timer::callAfterDelay (400, [safe = juce::Component::SafePointer<SlotCard> (this)] { if (safe != nullptr) safe->checkFollows(); });
    }
    tooTall = hosted->getHeight() > availH;
    return true;
}

void SlotCard::resized()
{
    if (! open) return;
    auto h = getLocalBounds().removeFromTop (headerH).reduced (6, 5);
    onBtn.setBounds (h.removeFromLeft (40));
    closeBtn.setBounds (h.removeFromRight (28)); h.removeFromRight (4);
    foldBtn.setBounds (h.removeFromRight (48)); h.removeFromRight (4);
    rightBtn.setBounds (h.removeFromRight (28)); h.removeFromRight (2);
    leftBtn.setBounds (h.removeFromRight (28));
    if (hosted != nullptr)
    {
        // 高すぎる画面は右の縦バーで送る（はみ出た所は切り抜いて隠す）
        const int bodyH = getHeight() - headerH - 8;
        const bool tall = hosted->getHeight() > bodyH + 1;
        vbar.setVisible (tall);
        if (tall)
        {
            vbar.setBounds (getWidth() - 14, headerH, 10, bodyH);
            vbar.setRangeLimits (0.0, (double) hosted->getHeight());
            vbar.setCurrentRange (juce::jlimit (0.0, (double) (hosted->getHeight() - bodyH), (double) vOff), (double) bodyH, juce::dontSendNotification);
            vOff = (int) vbar.getCurrentRangeStart();
        }
        else vOff = 0;
        hosted->setTopLeftPosition (8, headerH - vOff);
    }
}

void SlotCard::paint (juce::Graphics& g)
{
    auto* s = ed.proc.slotByUid (uid);
    const int i = juce::jmax (0, index());
    const auto col = grui::slotColour (i);
    const bool on = s != nullptr && ! s->bypass.load();
    auto r = getLocalBounds().toFloat().reduced (1.0f);
    g.setColour (grui::card);
    g.fillRoundedRectangle (r, 10.0f);
    g.setColour (col.withAlpha (open ? 1.0f : 0.6f));
    g.drawRoundedRectangle (r, 10.0f, open ? 2.0f : 1.0f);
    const auto name = s != nullptr ? ed.proc.slotName (*s) : juce::String ("?");

    if (! open)
    {
        // ON の点
        g.setColour (on ? col : grui::dim.withAlpha (0.5f));
        g.fillEllipse ((float) getWidth() / 2 - 7, 14, 14, 14);
        // 縦の名前
        g.saveState();
        g.addTransform (juce::AffineTransform::rotation (juce::MathConstants<float>::halfPi).translated ((float) getWidth() / 2 + 8, 40));
        g.setColour (on ? grui::text : grui::dim);
        g.setFont (juce::FontOptions (14.0f, juce::Font::bold));
        g.drawText (name, 0, 0, getHeight() - 180, 18, juce::Justification::centredLeft, true);
        g.restoreState();
        // メーター
        const float meter = s != nullptr ? juce::jlimit (0.0f, 1.0f, (juce::Decibels::gainToDecibels (s->meter.load(), -60.0f) + 60.0f) / 60.0f) : 0.0f;
        juce::Rectangle<float> m ((float) getWidth() / 2 - 6, (float) getHeight() - 130, 12, 110);
        g.setColour (grui::bg); g.fillRoundedRectangle (m, 3.0f);
        g.setColour (col.withAlpha (on ? 0.85f : 0.3f));
        g.fillRoundedRectangle (m.withTrimmedTop (m.getHeight() * (1.0f - meter)), 3.0f);
        if (s != nullptr && (s->loading || s->error.isNotEmpty()))
        {
            g.setColour (s->error.isNotEmpty() ? juce::Colours::orangered : grui::dim);
            g.setFont (juce::FontOptions (11.0f));
            g.drawText (s->error.isNotEmpty() ? "N/A" : "...", 0, getHeight() - 16, getWidth(), 14, juce::Justification::centred);
        }
        return;
    }

    // 見出し
    g.setColour (grui::text);
    g.setFont (juce::FontOptions (16.0f, juce::Font::bold));
    g.drawText (name, 54, 0, getWidth() - 54 - 150, headerH, juce::Justification::centredLeft, true);

    auto body = getLocalBounds().withTrimmedTop (headerH).reduced (8, 0).withTrimmedBottom (8);
    if (s == nullptr) return;
    juce::String msg;
    if (s->loading) msg = "Loading...";
    else if (s->error.isNotEmpty()) msg = "Could not open on this Mac: " + s->error + "\n(the saved settings are kept)";

    if (msg.isNotEmpty())
    {
        g.setColour (grui::bg);
        g.fillRoundedRectangle (body.toFloat(), 8.0f);
        g.setColour (grui::dim);
        g.setFont (juce::FontOptions (14.0f));
        g.drawFittedText (msg, body.reduced (16).withWidth (juce::jmin (body.getWidth() - 32, 380)), juce::Justification::topLeft, 4);
    }
}

void SlotCard::mouseUp (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu()) { showMenu(); return; }
    if (! open)
    {
        if (e.y < 34) { if (auto* s = ed.proc.slot (index())) ed.proc.setBypass (index(), ! s->bypass.load()); return; }   // ON の点
        setOpen (true);
        return;
    }
    if (e.y < headerH) ed.rack.scrollToShow (*this);
}

void SlotCard::showMenu()
{
    juce::PopupMenu m;
    m.addItem (1, open ? "Fold" : "Open");
    m.addItem (2, "Replace with...");
    m.addItem (3, "Move left", index() > 0);
    m.addItem (4, "Move right", index() < ed.proc.numSlots() - 1);
    m.addSeparator();
    m.addItem (5, "Remove");
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this),
        [safe = juce::Component::SafePointer<SlotCard> (this)] (int r)
        {
            if (safe == nullptr || r == 0) return;
            auto& c = *safe;
            const int i = c.index();
            auto& ed = c.ed;
            if (r == 1) c.setOpen (! c.open);
            else if (r == 2) ed.choosePlugin (c, [&ed, i] (const gr::AuEntry& e) { ed.proc.replacePlugin (i, e); });
            else if (r == 3) ed.proc.moveSlot (i, -1);
            else if (r == 4) ed.proc.moveSlot (i, +1);
            else if (r == 5) juce::MessageManager::callAsync ([&p = ed.proc, i, s = juce::Component::SafePointer<GodRackEditor> (&ed)] { if (s != nullptr) p.removeSlot (i); });
        });
}

// ───────────────────────── RackArea ─────────────────────────

RackArea::RackArea (GodRackEditor& e) : ed (e)
{
    addAndMakeVisible (bar);
    bar.addListener (this);
    bar.setAutoHide (false);
    bar.setColour (juce::ScrollBar::thumbColourId, grui::dim);
    styleButton (addBtn);
    addBtn.setTooltip ("Add an effect (AU) at the end");
    addBtn.onClick = [this] { ed.choosePlugin (addBtn, [this] (const gr::AuEntry& en) { ed.proc.addPlugin (en); }); };
    addAndMakeVisible (addBtn);
}

void RackArea::rebuild()
{
    std::vector<std::unique_ptr<SlotCard>> next;
    for (int i = 0; i < ed.proc.numSlots(); ++i)
    {
        const int uid = ed.proc.slot (i)->uid;
        std::unique_ptr<SlotCard> c;
        for (auto& old : cards) if (old != nullptr && old->uid == uid) { c = std::move (old); break; }
        if (c == nullptr) { c = std::make_unique<SlotCard> (ed, uid); addAndMakeVisible (*c); }
        next.push_back (std::move (c));
    }
    cards.clear();   // 残りは外されたもの
    cards = std::move (next);
    for (auto& c : cards) c->refresh();
    layout();
}

int RackArea::contentHeight() const
{
    int h = 0;
    for (auto& c : cards) if (c->isOpen()) h = juce::jmax (h, c->editorHeight());
    return juce::jmax (300, h + SlotCard::headerH + 8 + 8 + GodRackEditor::barH + 6);
}

void RackArea::layout()
{
    const int gap = 10, pad = 8;
    const int viewW = getWidth();
    const int cardH = getHeight() - GodRackEditor::barH - 6 - pad;
    int total = pad;
    for (auto& c : cards) total += c->preferredWidth() + gap;
    total += 90 + pad;

    bar.setRangeLimits (0.0, (double) juce::jmax (viewW, total));
    bar.setCurrentRange (juce::jlimit (0.0, (double) juce::jmax (0, total - viewW), bar.getCurrentRangeStart()), (double) viewW, juce::dontSendNotification);
    offset = bar.getCurrentRangeStart();
    bar.setBounds (pad, getHeight() - GodRackEditor::barH, viewW - pad * 2, GodRackEditor::barH - 2);

    int x = pad - (int) offset;
    for (auto& c : cards)
    {
        const bool fits = ! c->isOpen() || c->fitTo (viewW - 2 * pad - 16, cardH - SlotCard::headerH - 8);
        const int w = c->preferredWidth();
        c->setBounds (x, pad, w, cardH);
        c->showHosted (fits);   // 一部だけ見えていても出す（見えない所は切り抜く）
        x += w + gap;
    }
    addBtn.setBounds (x, pad, 90, cardH);
    if (auto* peer = getPeer())
    {
        const auto vis = peer->getAreaCoveredBy (*this).withTrimmedBottom (GodRackEditor::barH + 4);
        for (auto& c : cards) c->updateClip (vis);
    }
    repaint();
}

void RackArea::scrollToShow (SlotCard& c)
{
    const int viewW = getWidth();
    int x = 8 + (int) offset;   // 中身の上での左端
    for (auto& k : cards) { if (k.get() == &c) break; x += k->preferredWidth() + 10; }
    const int w = c.preferredWidth();
    double start = bar.getCurrentRangeStart();
    if (x < start || w > viewW) start = x - 8;
    else if (x + w > start + viewW) start = x + w - viewW + 8;
    bar.setCurrentRangeStart (juce::jmax (0.0, start));
    layout();
}

void RackArea::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w)
{
    const float d = std::abs (w.deltaX) > std::abs (w.deltaY) ? w.deltaX : w.deltaY;
    bar.setCurrentRangeStart (bar.getCurrentRangeStart() - d * 400.0);
}

void RackArea::paint (juce::Graphics& g)
{
    g.setColour (juce::Colour (0xff1a1d23));
    g.fillRoundedRectangle (getLocalBounds().toFloat(), 12.0f);
    if (cards.empty())
    {
        g.setColour (grui::dim);
        g.setFont (juce::FontOptions (15.0f));
        g.drawText ("Press + ADD to load your effects (AU). Click a strip to open / fold it.", getLocalBounds().withTrimmedLeft (110),
                    juce::Justification::centredLeft);
    }
}

// ───────────────────────── MacroKnob ─────────────────────────

MacroKnob::MacroKnob (GodRackEditor& e, int mm) : ed (e), m (mm)
{
    knob.setSliderStyle (juce::Slider::RotaryVerticalDrag);
    knob.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    knob.setColour (juce::Slider::rotarySliderFillColourId, grui::accent);
    knob.setColour (juce::Slider::rotarySliderOutlineColourId, grui::card.brighter (0.2f));
    knob.setColour (juce::Slider::thumbColourId, grui::text);
    addAndMakeVisible (knob);
    att = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (ed.proc.apvts, "macro" + juce::String (m + 1), knob);
    for (auto* b : { &nameBtn, &learnBtn }) { styleButton (*b); addAndMakeVisible (b); }
    learnBtn.setClickingTogglesState (false);
    learnBtn.setTooltip ("LEARN: press, then move a knob in an effect window. Press again on the same macro to add more knobs");
    learnBtn.onClick = [this] { if (ed.proc.learning() == m) ed.proc.stopLearn(); else ed.proc.startLearn (m); refresh(); };
    nameBtn.setTooltip ("Name / connected knobs / range");
    nameBtn.onClick = [this] { showMenu(); };
    refresh();
}

void MacroKnob::refresh()
{
    const int n = ed.proc.numMacroTargets (m);
    auto name = ed.proc.macroParam (m)->getName (40);
    nameBtn.setButtonText (name);
    learnBtn.setToggleState (ed.proc.learning() == m, juce::dontSendNotification);
    learnBtn.setButtonText (ed.proc.learning() == m ? "MOVE A KNOB" : "LEARN");
    knob.setColour (juce::Slider::rotarySliderFillColourId, n > 0 ? grui::accent : grui::dim.withAlpha (0.4f));
    repaint();
}

void MacroKnob::resized()
{
    auto r = getLocalBounds();
    knob.setBounds (r.removeFromLeft (juce::jmin (r.getHeight(), r.getWidth() / 2)).reduced (2));
    r.removeFromLeft (4);
    r = r.withSizeKeepingCentre (r.getWidth(), juce::jmin (r.getHeight(), 50));
    nameBtn.setBounds (r.removeFromTop (23));
    r.removeFromTop (4);
    learnBtn.setBounds (r.removeFromTop (23));
}

void MacroKnob::paint (juce::Graphics&) {}

void MacroKnob::showMenu()
{
    juce::PopupMenu menu;
    menu.addItem (1, "Rename...");
    menu.addSeparator();
    bool any = false;
    for (int t = 0; t < gr::macroTargets; ++t)
    {
        const auto txt = ed.proc.macroTargetText (m, t);
        if (txt.isEmpty()) continue;
        any = true;
        juce::PopupMenu sub;
        sub.addItem (100 + t * 10 + 1, "Set MIN to the knob's current position");
        sub.addItem (100 + t * 10 + 2, "Set MAX to the knob's current position");
        sub.addItem (100 + t * 10 + 3, "Invert");
        sub.addItem (100 + t * 10 + 4, "Disconnect");
        menu.addSubMenu (txt, sub);
    }
    if (! any) menu.addItem (2, "No knobs yet: press LEARN, then move a knob in an effect", false, false);
    menu.addSeparator();
    menu.addItem (3, "Clear this macro", any || ed.proc.macroUserName (m).isNotEmpty());
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&nameBtn),
        [safe = juce::Component::SafePointer<MacroKnob> (this)] (int r)
        {
            if (safe == nullptr || r == 0) return;
            auto& k = *safe;
            auto& p = k.ed.proc;
            if (r == 1)
            {
                auto* w = new juce::AlertWindow ("Macro name", "", juce::MessageBoxIconType::NoIcon, &k);
                w->addTextEditor ("name", p.macroUserName (k.m));
                w->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
                w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
                w->enterModalState (true, juce::ModalCallbackFunction::create ([safe, w] (int res)
                {
                    if (res == 1 && safe != nullptr) { safe->ed.proc.setMacroUserName (safe->m, w->getTextEditorContents ("name")); safe->refresh(); }
                }), true);
                return;
            }
            if (r == 3) { p.clearMacro (k.m); k.refresh(); return; }
            if (r >= 100)
            {
                const int t = (r - 100) / 10, what = (r - 100) % 10;
                if (what == 1) p.macroTargetRangeFromCurrent (k.m, t, false);
                else if (what == 2) p.macroTargetRangeFromCurrent (k.m, t, true);
                else if (what == 3) p.invertMacroTarget (k.m, t);
                else if (what == 4) p.removeMacroTarget (k.m, t);
                k.refresh();
            }
        });
}

// ───────────────────────── GodRackEditor ─────────────────────────

GodRackEditor::GodRackEditor (GodRackProcessor& p) : AudioProcessorEditor (p), proc (p)
{
    addAndMakeVisible (rack);
    screenBtn.onClick = [this] { showScreenMenu(); };
    screenBtn.setTooltip ("Fit the window to the screen, and choose the screen (MacBook / iPad with Sidecar)");
    for (auto* b : { &rackBtn, &autoBtn, &autoListBtn, &screenBtn }) { styleButton (*b); addAndMakeVisible (b); }
    rackBtn.setTooltip ("Save / load the whole rack (effects, their settings, macros)");
    rackBtn.onClick = [this] { showRackMenu(); };
    autoBtn.setClickingTogglesState (true);
    autoBtn.setTooltip ("AUTO assign: a knob you move in an effect window gets its own automation lane "
                        "(Logic shows it as \"Effect: Knob\"). Set Logic's automation to Latch or Touch to record");
    autoAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "autoOn", autoBtn);
    autoListBtn.setTooltip ("Knobs that have their own automation lane");
    autoListBtn.onClick = [this] { showAutoMenu(); };

    for (int m = 0; m < gr::numMacros; ++m)
    {
        knobs.push_back (std::make_unique<MacroKnob> (*this, m));
        addAndMakeVisible (*knobs.back());
    }
    addAndMakeVisible (linkBar);
    addAndMakeVisible (presetBar);
    linkBar.status = [this] (bool& lit) -> juce::String { lit = proc.link.on(); return lit ? juce::String ("on this LINK") : juce::String ("Plugin Link OFF"); };
    presetBar.showGainMatch (myp::GainMatch::paramId, [this] { return proc.gainMatch.readout(); });

    proc.addRackListener (this);
    rack.rebuild();
    setResizable (true, false);
    updateSize();
    startTimerHz (20);
}

GodRackEditor::~GodRackEditor()
{
    stopTimer();
    proc.removeRackListener (this);
    proc.stopLearn();
    rack.cards.clear();   // 中の画面を先に消す
}

bool GodRackEditor::measureRoom()
{
    if (! isShowing()) return false;
    const auto sb = getScreenBounds();
    const auto* d = juce::Desktop::getInstance().getDisplays().getDisplayForRect (sb);
    if (d == nullptr) return false;
    const auto u = d->userBounds.toNearestInt();
    // 実際に画面に出ている位置で測る（Logic の窓枠・上の欄の高さを推測しない）
    roomW = getWidth() + (u.getRight() - sb.getRight());
    roomH = getHeight() + (u.getBottom() - sb.getBottom());
    return roomW > 300 && roomH > 300;
}

void GodRackEditor::showScreenMenu()
{
    juce::PopupMenu m;
    m.addItem (1, "Fit to the screen", true, proc.fitScreen);
    m.addSeparator();
    m.addSectionHeader ("Show on");
    const auto names = gr::screenNames();
    const int here = gr::hostScreenIndex (*this);
    for (int i = 0; i < names.size(); ++i) m.addItem (100 + i, names[i], true, i == here);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&screenBtn),
        [safe = juce::Component::SafePointer<GodRackEditor> (this)] (int r)
        {
            if (safe == nullptr || r == 0) return;
            auto& e = *safe;
            if (r == 1) e.proc.fitScreen = ! e.proc.fitScreen;
            else { e.proc.fitScreen = true; gr::moveHostWindowToScreen (e, r - 100); }
            if (e.proc.fitScreen) gr::moveHostWindowToScreen (e, gr::hostScreenIndex (e));   // その画面の左上へ
            // 窓が動いてから測って合わせる（2 回）
            for (int ms : { 120, 450 })
                juce::Timer::callAfterDelay (ms, [safe]
                {
                    if (safe == nullptr) return;
                    if (safe->proc.fitScreen) gr::moveHostWindowToScreen (*safe, gr::hostScreenIndex (*safe));
                    if (safe->measureRoom()) safe->updateSize();
                });
            e.updateSize();
        });
}

int GodRackEditor::contentHeight() const
{
    return topH + rack.contentHeight() + macroH + footerH;
}

void GodRackEditor::updateSize()
{
    if (inUpdate) { updateSizeLater(); return; }
    const juce::ScopedValueSetter<bool> guard (inUpdate, true);
    int w = juce::jlimit (700, 4000, proc.editorWidth), h = contentHeight();
    const bool room = roomW > 300 && roomH > 300;
    if (proc.fitScreen && room) { w = roomW; h = roomH; }   // 画面いっぱい
    else if (room) h = juce::jmin (h, roomH);               // 画面の下にはみ出さない（MACRO がいつも見える）
    h = juce::jmax (h, topH + 200 + macroH + footerH);
    setResizeLimits (700, h, juce::jmax (4000, w), h);
    if (getWidth() != w || getHeight() != h) setSize (w, h);
    else rack.layout();
}

void GodRackEditor::rackAboutToChange (int uid)
{
    for (auto& c : rack.cards)
        if (uid < 0 || c->uid == uid) c->dropHosted();
}

void GodRackEditor::rackChanged()
{
    rack.rebuild();
    for (auto& k : knobs) k->refresh();
    updateSize();
}

void GodRackEditor::timerCallback()
{
    for (auto& c : rack.cards) if (! c->isOpen()) c->repaint();   // メーター
    autoBtn.setButtonText (proc.autoAssignOn() ? "AUTO ON" : "AUTO OFF");
    autoListBtn.setButtonText ("LANES " + juce::String (proc.numAutoUsed()) + "/" + juce::String (gr::numAuto) + juce::String::fromUTF8 (" ▾"));
    rackBtn.setButtonText ((proc.currentRackName().isNotEmpty() ? proc.currentRackName() : juce::String ("RACK")) + juce::String::fromUTF8 (" ▾"));
    static int tick = 0;
    if (++tick % 4 == 0) for (auto& k : knobs) k->refresh();
    if (tick % 10 == 0)   // 0.5 秒ごと: 窓が別の画面へ動いたら、入る大きさを測り直す
    {
        const int oldW = roomW, oldH = roomH;
        if (measureRoom())
        {
            const bool fitting = proc.fitScreen;
            const bool changed = std::abs (roomH - oldH) > 2 || (fitting && std::abs (roomW - oldW) > 2);
            const bool overflow = getHeight() > roomH + 2 || (fitting && (getWidth() != roomW || getHeight() != roomH));
            if (changed || overflow) updateSize();
        }
    }
    repaint (0, 0, getWidth(), topH);
}

void GodRackEditor::paint (juce::Graphics& g)
{
    g.fillAll (grui::bg);
    g.setColour (grui::panel);
    g.fillRect (0, 0, getWidth(), topH);
    g.setColour (grui::accent);
    g.setFont (juce::FontOptions (20.0f, juce::Font::bold));
    g.drawText ("GOD RACK", 16, 0, 140, topH, juce::Justification::centredLeft);
    g.setColour (grui::text);
    g.setFont (juce::FontOptions (16.0f, juce::Font::bold));
    const int available = autoBtn.getX() - 158;
    const int trackWidth = juce::jlimit (0, 220, available >= 290 ? available - 190 : available);
    const auto tn = proc.trackName();
    g.drawText (tn.isNotEmpty() ? tn : juce::String ("-"), 150, 0, trackWidth, topH, juce::Justification::centredLeft, true);
    g.setColour (grui::dim);
    g.setFont (juce::FontOptions (13.0f));
    const double ms = proc.totalLatency() * 1000.0 / juce::jmax (1.0, proc.getSampleRate());
    if (available >= 290)
        g.drawText (juce::String (proc.numSlots()) + " effects  /  latency " + juce::String (ms, 1) + " ms",
                150 + trackWidth, 0, available - trackWidth, topH, juce::Justification::centredLeft);

    auto mr = getLocalBounds().withTrimmedBottom (footerH).removeFromBottom (macroH).reduced (8, 4);
    g.setColour (juce::Colour (0xff1a1d23));
    g.fillRoundedRectangle (mr.toFloat(), 12.0f);
    g.setColour (grui::dim);
    g.setFont (juce::FontOptions (12.0f));
    g.drawText ("MACRO", mr.getX() + 12, mr.getY() + 2, 80, 16, juce::Justification::centredLeft);
}

void GodRackEditor::resized()
{
    if (! proc.fitScreen) proc.editorWidth = getWidth();
    auto r = getLocalBounds();
    auto top = r.removeFromTop (topH).reduced (10, 9);
    screenBtn.setButtonText (juce::String (proc.fitScreen ? "FIT" : "SCREEN") + juce::String::fromUTF8 (" ▾"));
    screenBtn.setBounds (top.removeFromRight (114));
    top.removeFromRight (8);
    rackBtn.setBounds (top.removeFromRight (getWidth() < 840 ? 120 : 180));
    top.removeFromRight (8);
    autoListBtn.setBounds (top.removeFromRight (130));
    top.removeFromRight (6);
    autoBtn.setBounds (top.removeFromRight (90));

    auto f = r.removeFromBottom (footerH).reduced (8, 8);
    presetBar.setBounds (f.removeFromRight (presetBar.preferredWidth()));
    f.removeFromRight (10);
    linkBar.setBounds (f.withSizeKeepingCentre (f.getWidth(), plink::LinkBar::height));

    auto mr = r.removeFromBottom (macroH).reduced (8, 4);
    mr.removeFromTop (18);
    mr.reduce (10, 4);
    const int kw = juce::jmin (180, mr.getWidth() / gr::numMacros);
    for (auto& k : knobs) k->setBounds (mr.removeFromLeft (kw).reduced (4, 0));

    rack.setBounds (r.reduced (8, 6));
}

void GodRackEditor::choosePlugin (juce::Component& target, std::function<void (const gr::AuEntry&)> onPick)
{
    // 開くたびに読み直す（Logic で入れたばかりのプラグイン・お気に入りに足したものもすぐ出る）
    effectList = proc.scanEffects();
    const auto tagNames = gr::readLogicTags (effectList);
    juce::PopupMenu menu;

    // Logic のプラグインマネージャのカテゴリ。名前に「お気に入り」「Favorite」があるものはいちばん上にそのまま並べる
    auto isFav = [] (const std::string& t) { const auto s = juce::String::fromUTF8 (t.c_str()); return s.contains (juce::String::fromUTF8 ("お気に入り")) || s.containsIgnoreCase ("favorite") || s.containsIgnoreCase ("favourite"); };
    auto itemsWithTag = [this] (const std::string& t)
    {
        juce::PopupMenu m;
        for (int i = 0; i < (int) effectList.size(); ++i)
        {
            const auto& e = effectList[(size_t) i];
            if (std::find (e.tags.begin(), e.tags.end(), t) != e.tags.end())
                m.addItem (i + 1, juce::String::fromUTF8 (e.name.c_str()) + "  (" + juce::String::fromUTF8 (e.manufacturer.c_str()) + ")");
        }
        return m;
    };
    bool anyFav = false;
    for (auto& t : tagNames)
        if (isFav (t))
        {
            menu.addSectionHeader (juce::String::fromUTF8 ("★ ") + juce::String::fromUTF8 (t.c_str()));
            auto m = itemsWithTag (t);
            for (juce::PopupMenu::MenuItemIterator it (m); it.next();) menu.addItem (it.getItem());
            anyFav = true;
        }
    juce::PopupMenu cats;
    for (auto& t : tagNames)
        if (! isFav (t)) cats.addSubMenu (juce::String::fromUTF8 (t.c_str()), itemsWithTag (t));
    if (anyFav || cats.getNumItems() > 0) menu.addSectionHeader ("All effects");
    if (cats.getNumItems() > 0) menu.addSubMenu ("Logic categories", cats);
    if (cats.getNumItems() > 0) menu.addSeparator();

    juce::String curManu;
    juce::PopupMenu sub;
    auto flush = [&] { if (curManu.isNotEmpty()) menu.addSubMenu (curManu, sub); sub = {}; };
    for (int i = 0; i < (int) effectList.size(); ++i)
    {
        const auto manu = juce::String::fromUTF8 (effectList[(size_t) i].manufacturer.c_str());
        if (manu != curManu) { flush(); curManu = manu; }
        sub.addItem (i + 1, juce::String::fromUTF8 (effectList[(size_t) i].name.c_str()));
    }
    flush();
    effectsSnapshot = effectList;   // 選んだ時に番号がずれないように
    if (effectList.empty()) menu.addItem (-1, "No AU effects found", false, false);
    if (proc.numSlots() >= gr::maxSlots) { menu = {}; menu.addItem (-1, "The rack is full (16)", false, false); }
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&target),
        [this, onPick, safe = juce::Component::SafePointer<GodRackEditor> (this)] (int r)
        {
            if (safe == nullptr || r <= 0 || r > (int) effectsSnapshot.size()) return;
            onPick (effectsSnapshot[(size_t) (r - 1)]);
        });
}

void GodRackEditor::showRackMenu()
{
    juce::PopupMenu m;
    m.addItem (1, "Save rack as...");
    auto files = proc.rackFolder().findChildFiles (juce::File::findFiles, false, "*.godrack");
    files.sort();
    if (! files.isEmpty()) m.addSeparator();
    for (int i = 0; i < files.size(); ++i) m.addItem (100 + i, files[i].getFileNameWithoutExtension());
    m.addSeparator();
    m.addItem (2, "Show rack folder in Finder");
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&rackBtn),
        [this, files, safe = juce::Component::SafePointer<GodRackEditor> (this)] (int r)
        {
            if (safe == nullptr || r == 0) return;
            if (r == 2) { proc.rackFolder().createDirectory(); proc.rackFolder().revealToUser(); return; }
            if (r >= 100 && r - 100 < files.size()) { proc.loadRack (files[r - 100]); return; }
            auto* w = new juce::AlertWindow ("Save rack", "Name:", juce::MessageBoxIconType::NoIcon, this);
            w->addTextEditor ("name", proc.currentRackName());
            w->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
            w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
            w->enterModalState (true, juce::ModalCallbackFunction::create ([safe, w] (int res)
            {
                if (res == 1 && safe != nullptr) safe->proc.saveRack (w->getTextEditorContents ("name"));
            }), true);
        });
}

void GodRackEditor::showAutoMenu()
{
    juce::PopupMenu m;
    int used = 0;
    for (int k = 0; k < gr::numAuto; ++k)
    {
        const auto t = proc.autoText (k);
        if (t.isEmpty()) continue;
        ++used;
        juce::PopupMenu sub;
        sub.addItem (1000 + k, "Free this lane (automation already written stays on lane " + juce::String (k + 1) + ")");
        m.addSubMenu (juce::String (k + 1) + ": " + t, sub);
    }
    if (used == 0) m.addItem (-1, "None yet. With AUTO ON, move a knob in an effect window", false, false);
    m.addSeparator();
    m.addItem (1, "Free all lanes", used > 0);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&autoListBtn),
        [this, safe = juce::Component::SafePointer<GodRackEditor> (this)] (int r)
        {
            if (safe == nullptr || r == 0) return;
            if (r == 1) proc.clearAllAuto();
            else if (r >= 1000) proc.clearAuto (r - 1000);
        });
}
