#pragma once
#include "PluginProcessor.h"
#include "HostWindow.h"

namespace grui
{
    const juce::Colour bg     { 0xff15181d };
    const juce::Colour panel  { 0xff1c2027 };
    const juce::Colour card   { 0xff232832 };
    const juce::Colour text   { 0xffe8ecf2 };
    const juce::Colour dim    { 0xff8b94a3 };
    const juce::Colour accent { 0xfff5c542 };   // GOD の金色
    juce::Colour slotColour (int i);
}

class GodRackEditor;

// 中の 1 個: 閉じているときは細い帯、開いているときは本物の画面
class SlotCard : public juce::Component, private juce::ComponentListener, private juce::ScrollBar::Listener
{
public:
    SlotCard (GodRackEditor& e, int uid);
    ~SlotCard() override;

    int uid;
    bool isOpen() const { return open; }
    void setOpen (bool o);
    int preferredWidth() const;
    int editorHeight() const { return hosted != nullptr ? natural.y : 0; }   // 画面の本来の高さ（縮める前）
    bool fitTo (int availW, int availH);   // 大きさを変えられる画面は、場所いっぱいに広げる／縮める（変えられず入らない時は false）
    void showHosted (bool show);
    void updateClip (juce::Rectangle<int> visibleInPeer);   // 本物の画面を、カードの中で見えている所だけに切り抜く
    void dropHosted();
    void refresh();

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseUp (const juce::MouseEvent&) override;

    static constexpr int stripW = 64, headerH = 34;

private:
    void componentMovedOrResized (juce::Component&, bool, bool wasResized) override;
    void scrollBarMoved (juce::ScrollBar*, double v) override { vOff = (int) v; resized(); updateClip (lastVisible); }
    void makeHosted();
    int index() const;
    void showMenu();

    GodRackEditor& ed;
    bool open = false;
    bool hostedShown = true, tooTall = false;
    void* clip = nullptr;              // 切り抜きの入れ物（HostWindow.mm）
    juce::ScrollBar vbar { true };     // 中の画面が高すぎる時の縦スクロール
    int vOff = 0;
    juce::Rectangle<int> lastVisible;
    juce::Point<int> natural;          // 画面の本来の大きさ
    juce::Point<int> lastRequest;      // こちらから頼んだ大きさ
    juce::Point<int> lastTry { -1, -1 };
    bool fixedSize = false;   // 外から大きさを変えても中身がついてこないプラグイン（変えない）
    void checkFollows();
    std::unique_ptr<juce::AudioProcessorEditor> hosted;
    juce::TextButton onBtn, leftBtn, rightBtn, closeBtn, foldBtn;
};

// 帯と開いた画面を横に並べる場所（横にスクロール）
class RackArea : public juce::Component, private juce::ScrollBar::Listener
{
public:
    explicit RackArea (GodRackEditor& e);
    void rebuild();
    void layout();
    void scrollToShow (SlotCard&);
    int contentHeight() const;
    std::vector<std::unique_ptr<SlotCard>> cards;

    void paint (juce::Graphics&) override;
    void resized() override { layout(); }
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

private:
    void scrollBarMoved (juce::ScrollBar*, double) override { layout(); }
    GodRackEditor& ed;
    juce::ScrollBar bar { false };
    juce::TextButton addBtn { "+ ADD" };
    double offset = 0.0;
};

// MACRO 1 本
class MacroKnob : public juce::Component
{
public:
    MacroKnob (GodRackEditor& e, int m);
    void resized() override;
    void paint (juce::Graphics&) override;
    void refresh();
private:
    void showMenu();
    GodRackEditor& ed;
    int m;
    juce::Slider knob;
    juce::TextButton nameBtn, learnBtn { "LEARN" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> att;
};

class GodRackEditor : public juce::AudioProcessorEditor,
                      private GodRackProcessor::Listener,
                      private juce::Timer,
                      private juce::AsyncUpdater
{
public:
    explicit GodRackEditor (GodRackProcessor&);
    ~GodRackEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void updateSize();
    void updateSizeLater() { triggerAsyncUpdate(); }
    void choosePlugin (juce::Component& target, std::function<void (const gr::AuEntry&)> onPick);

    GodRackProcessor& proc;
    RackArea rack { *this };

    static constexpr int topH = 48, macroH = 96, footerH = 46, barH = 14;

private:
    void rackAboutToChange (int uid) override;
    void rackChanged() override;
    void timerCallback() override;
    void handleAsyncUpdate() override { updateSize(); }
    void showRackMenu();
    void showAutoMenu();

    // FIT: 窓を今いる画面（メニューバー・Dock を除く）にぴったり。SCREEN ▾ で MacBook / iPad（Sidecar）を選ぶ
    int roomW = 0, roomH = 0;   // 窓の今の左上から、画面の右下までに入るエディターの大きさ
    bool measureRoom();
    void showScreenMenu();
    bool inUpdate = false;
    int contentHeight() const;
    juce::TextButton screenBtn { "SCREEN" };
    juce::TextButton rackBtn, autoBtn { "AUTO" }, autoListBtn;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> autoAtt;
    std::vector<std::unique_ptr<MacroKnob>> knobs;
    std::vector<gr::AuEntry> effectList;
    std::vector<gr::AuEntry> effectsSnapshot;

    plink::LinkBar linkBar { proc.apvts, grui::accent, grui::panel, grui::text };
    myp::PresetBar presetBar { proc.myPresets, grui::accent, grui::panel, grui::text, true };
    juce::TooltipWindow tips { this, 600 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GodRackEditor)
};
