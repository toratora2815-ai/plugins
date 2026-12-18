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
    if (auto* s = ed.proc.slotByUid (uid)) open = s->open;
    if (open) makeHosted();
    refresh();
}

SlotCard::~SlotCard() { dropHosted(); }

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
    return juce::jmax (300, hosted != nullptr ? hosted->getWidth() + 16 : 300);
}

void SlotCard::showHosted (bool show)
{
    hostedShown = show;
    if (hosted != nullptr) hosted->setVisible (show);
    repaint();
}

void SlotCard::componentMovedOrResized (juce::Component& c, bool, bool wasResized)
{
    if (&c == hosted.get() && wasResized) ed.updateSize();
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
    if (hosted != nullptr) hosted->setTopLeftPosition (8, headerH);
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
    else if (hosted != nullptr && ! hostedShown) msg = name + "\n(scroll to see the whole window)";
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
    return juce::jmax (380, h + SlotCard::headerH + 10);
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
        const int w = c->preferredWidth();
        c->setBounds (x, pad, w, cardH);
        // 本物の画面は、全部見えているときだけ出す（はみ出した分は Mac の画面部品が切り抜けないため）
        c->showHosted (x >= 0 && x + w <= viewW);
        x += w + gap;
    }
    addBtn.setBounds (x, pad, 90, cardH);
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
    learnBtn.setBounds (r.removeFromBottom (22).reduced (6, 0));
    r.removeFromBottom (3);
    nameBtn.setBounds (r.removeFromBottom (22).reduced (2, 0));
    knob.setBounds (r.reduced (4));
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
    addAndMakeVisible (surface);
    styleButton (restoreBtn);
    addChildComponent (restoreBtn);
    restoreBtn.onClick = screenBtn.onClick = [this] { toggleScreen(); };
    screen.setName ("God Rack");
    screen.setOpaque (true);
    screen.addAndMakeVisible (screen.view);
    screen.limits.setMinimumSize (720, 360);
    screen.view.setScrollBarsShown (true, false);
    screenBtn.setTooltip ("Open God Rack in a Mac window");
    screen.setWantsKeyboardFocus (true);
    screen.view.setScrollOnDragMode (juce::Viewport::ScrollOnDragMode::never);
    surface.setOpaque (true);
    surface.addAndMakeVisible (rack);
    for (auto* b : { &rackBtn, &autoBtn, &autoListBtn, &screenBtn }) { styleButton (*b); surface.addAndMakeVisible (b); }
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
        surface.addAndMakeVisible (*knobs.back());
    }
    surface.addAndMakeVisible (linkBar);
    surface.addAndMakeVisible (presetBar);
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
    screen.setVisible (false);
    screen.view.setViewedComponent (nullptr, false);
    screen.removeFromDesktop();
    proc.removeRackListener (this);
    proc.stopLearn();
    rack.cards.clear();   // 中の画面を先に消す
}

void GodRackEditor::Screen::resized()
{
    // 全画面で上端にマウスを置くとメニューとタイトルバーが降りてくる。
    view.setBounds (getLocalBounds().withTrimmedTop (full ? 72 : 0));
    if (view.getViewedComponent() != nullptr) owner.fitScreen();
}

bool GodRackEditor::Screen::keyPressed (const juce::KeyPress& key)
{
    if (key != juce::KeyPress::escapeKey) return false;
    if (auto* peer = getPeer(); peer != nullptr && peer->isFullScreen())
    {
        peer->setFullScreen (false);
        return true;
    }
    userTriedToCloseWindow();
    return true;
}

void GodRackEditor::Screen::userTriedToCloseWindow()
{
    owner.screenBtn.triggerClick();
}

void GodRackEditor::toggleScreen()
{
    if (screen.isOnDesktop())
    {
        screen.setVisible (false);
        screen.view.setViewedComponent (nullptr, false);
        screen.removeFromDesktop();
        addAndMakeVisible (surface);
        surface.setBounds (getLocalBounds());
        updateSize();
    }
    else
    {
        const auto* display = juce::Desktop::getInstance().getDisplays().getDisplayForRect (getScreenBounds());
        if (display == nullptr) return;
        // Logic の窓のスタイルは変えず、Mac 標準のタイトルバーを使う。
        const auto area = display->userBounds.toNearestInt().reduced (12).withTrimmedTop (40);
        screen.full = false;
        screen.setBounds (area);
        screen.setAlwaysOnTop (true);  // Logic のフローティング窓の後ろに隠れないようにする
        using Peer = juce::ComponentPeer;
        screen.addToDesktop (Peer::windowHasTitleBar | Peer::windowIsResizable
                             | Peer::windowHasCloseButton | Peer::windowHasMinimiseButton
                             | Peer::windowHasMaximiseButton | Peer::windowHasDropShadow);
        screen.getPeer()->setConstrainer (&screen.limits);
        screen.resized();
        screen.view.setViewedComponent (&surface, false);
        fitScreen();
        screen.setVisible (true);
        screen.toFront (true);
        screen.grabKeyboardFocus();
    }
    const bool expanded = screen.isOnDesktop();
    restoreBtn.setVisible (expanded);
    screenBtn.setButtonText (expanded ? "BACK" : "WINDOW");
    screenBtn.setTooltip (expanded ? "Return to Logic" : "Open God Rack in a Mac window");
    screenBtn.setToggleState (expanded, juce::dontSendNotification);
}

int GodRackEditor::contentHeight() const
{
    return topH + rack.contentHeight() + barH + 16 + macroH + footerH;
}

void GodRackEditor::fitScreen()
{
    const int h = juce::jmax (screen.view.getHeight(), contentHeight());
    const int scrollWidth = h > screen.view.getHeight() ? screen.view.getScrollBarThickness() : 0;
    surface.setSize (screen.view.getWidth() - scrollWidth, h);
    rack.layout();
}

void GodRackEditor::updateSize()
{
    if (screen.isOnDesktop()) { fitScreen(); return; }
    const int h = contentHeight();
    const int w = juce::jlimit (700, 4000, proc.editorWidth);
    setResizeLimits (700, h, 4000, h);
    if (getWidth() != w || getHeight() != h) setSize (w, h);
    else { rack.layout(); }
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
    if (auto* peer = screen.getPeer(); peer != nullptr && screen.full != peer->isFullScreen())
    {
        screen.full = peer->isFullScreen();
        screen.resized();
    }
    for (auto& c : rack.cards) if (! c->isOpen()) c->repaint();   // メーター
    autoBtn.setButtonText (proc.autoAssignOn() ? "AUTO ON" : "AUTO OFF");
    autoListBtn.setButtonText ("LANES " + juce::String (proc.numAutoUsed()) + "/" + juce::String (gr::numAuto) + juce::String::fromUTF8 (" ▾"));
    rackBtn.setButtonText ((proc.currentRackName().isNotEmpty() ? proc.currentRackName() : juce::String ("RACK")) + juce::String::fromUTF8 (" ▾"));
    static int tick = 0;
    if (++tick % 4 == 0) for (auto& k : knobs) k->refresh();
    surface.repaint (0, 0, surface.getWidth(), topH);
}

void GodRackEditor::paint (juce::Graphics& g)
{
    g.fillAll (grui::bg);
}

void GodRackEditor::Surface::paint (juce::Graphics& g)
{
    auto& proc = owner.proc;
    g.fillAll (grui::bg);
    g.setColour (grui::panel);
    g.fillRect (0, 0, getWidth(), topH);
    g.setColour (grui::accent);
    g.setFont (juce::FontOptions (20.0f, juce::Font::bold));
    g.drawText ("GOD RACK", 16, 0, 140, topH, juce::Justification::centredLeft);
    g.setColour (grui::text);
    g.setFont (juce::FontOptions (16.0f, juce::Font::bold));
    const int available = owner.autoBtn.getX() - 158;
    const int trackWidth = juce::jlimit (0, 220, available >= 290 ? available - 190 : available);
    const auto tn = proc.trackName();
    g.drawText (tn.isNotEmpty() ? tn : juce::String ("-"), 150, 0, trackWidth, topH, juce::Justification::centredLeft, true);
    g.setColour (grui::dim);
    g.setFont (juce::FontOptions (13.0f));
    const double ms = proc.totalLatency() * 1000.0 / juce::jmax (1.0, proc.getSampleRate());
    if (available >= 290)
        g.drawText (juce::String (proc.numSlots()) + " effects  /  latency " + juce::String (ms, 1) + " ms",
                150 + trackWidth, 0, available - trackWidth, topH, juce::Justification::centredLeft);

    auto mr = getLocalBounds().withTrimmedBottom (footerH).removeFromBottom (macroH).reduced (8, 6);
    g.setColour (juce::Colour (0xff1a1d23));
    g.fillRoundedRectangle (mr.toFloat(), 12.0f);
    g.setColour (grui::dim);
    g.setFont (juce::FontOptions (12.0f));
    g.drawText ("MACRO", mr.getX() + 12, mr.getY() + 4, 80, 16, juce::Justification::centredLeft);
}

void GodRackEditor::resized()
{
    proc.editorWidth = getWidth();
    restoreBtn.setBounds (getLocalBounds().withSizeKeepingCentre (180, 36));
    if (! screen.isOnDesktop()) surface.setBounds (getLocalBounds());
}

void GodRackEditor::Surface::resized()
{
    auto r = getLocalBounds();
    auto top = r.removeFromTop (topH).reduced (10, 9);
    owner.screenBtn.setBounds (top.removeFromRight (114));
    top.removeFromRight (8);
    owner.rackBtn.setBounds (top.removeFromRight (getWidth() < 840 ? 120 : 180));
    top.removeFromRight (8);
    owner.autoListBtn.setBounds (top.removeFromRight (130));
    top.removeFromRight (6);
    owner.autoBtn.setBounds (top.removeFromRight (90));

    auto f = r.removeFromBottom (footerH).reduced (8, 8);
    owner.presetBar.setBounds (f.removeFromRight (owner.presetBar.preferredWidth()));
    f.removeFromRight (10);
    owner.linkBar.setBounds (f.withSizeKeepingCentre (f.getWidth(), plink::LinkBar::height));

    auto mr = r.removeFromBottom (macroH).reduced (8, 6);
    mr.removeFromTop (20);
    mr.reduce (8, 0);
    const int kw = juce::jmin (150, mr.getWidth() / gr::numMacros);
    for (auto& k : owner.knobs) k->setBounds (mr.removeFromLeft (kw).reduced (4, 0));

    owner.rack.setBounds (r.reduced (8, 6));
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
            auto* w = new juce::AlertWindow ("Save rack", "Name:", juce::MessageBoxIconType::NoIcon, &surface);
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
