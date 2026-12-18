#pragma once
#include "PluginProcessor.h"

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
class SlotCard : public juce::Component, private juce::ComponentListener
{
public:
    SlotCard (GodRackEditor& e, int uid);
    ~SlotCard() override;

    int uid;
    bool isOpen() const { return open; }
    void setOpen (bool o);
    int preferredWidth() const;
    int editorHeight() const { return hosted != nullptr ? hosted->getHeight() : 0; }
    void showHosted (bool show);   // はみ出している間は本物の画面を隠す（Mac の画面部品は切り抜けないため）
    void dropHosted();
    void refresh();

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseUp (const juce::MouseEvent&) override;

    static constexpr int stripW = 64, headerH = 34;

private:
    void componentMovedOrResized (juce::Component&, bool, bool wasResized) override;
    void makeHosted();
    int index() const;
    void showMenu();

    GodRackEditor& ed;
    bool open = false;
    bool hostedShown = true;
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
                      private juce::Timer
{
public:
    explicit GodRackEditor (GodRackProcessor&);
    ~GodRackEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void updateSize();
    void choosePlugin (juce::Component& target, std::function<void (const gr::AuEntry&)> onPick);

    GodRackProcessor& proc;
    RackArea rack { *this };

    static constexpr int topH = 48, macroH = 168, footerH = 46, barH = 14;

private:
    void rackAboutToChange (int uid) override;
    void rackChanged() override;
    void timerCallback() override;
    void showRackMenu();
    void showAutoMenu();

    // Logic が所有する AU エディターは残し、中身だけを別の窓に移す。
    struct Surface : juce::Component
    {
        explicit Surface (GodRackEditor& e) : owner (e) {}
        void paint (juce::Graphics&) override;
        void resized() override;
        GodRackEditor& owner;
    } surface { *this };

    struct Screen : juce::Component
    {
        explicit Screen (GodRackEditor& e) : owner (e) {}
        void resized() override;
        void paint (juce::Graphics& g) override { g.fillAll (grui::bg); }
        juce::Viewport view;
        juce::ComponentBoundsConstrainer limits;
        bool full = false;
        bool keyPressed (const juce::KeyPress&) override;
        void userTriedToCloseWindow() override;
        GodRackEditor& owner;
    } screen { *this };

    void toggleScreen();
    void fitScreen();
    int contentHeight() const;
    juce::TextButton screenBtn { "WINDOW" }, restoreBtn { "BACK TO LOGIC" };
    juce::TextButton rackBtn, autoBtn { "AUTO" }, autoListBtn;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> autoAtt;
    std::vector<std::unique_ptr<MacroKnob>> knobs;
    std::vector<gr::AuEntry> effectList;
    std::vector<gr::AuEntry> effectsSnapshot;

    plink::LinkBar linkBar { proc.apvts, grui::accent, grui::panel, grui::text };
    myp::PresetBar presetBar { proc.myPresets, grui::accent, grui::panel, grui::text, true };
    juce::TooltipWindow tips { &surface, 600 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GodRackEditor)
};
