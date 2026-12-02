#pragma once
#include <JuceHeader.h>
#include "PluginProcessor.h"

namespace sqcol
{
    const juce::Colour bg (0xff1c181d), panel (0xff272128), line (0xff3a3239), text (0xffefe6dc), dim (0xff9a8f88);
    const juce::Colour accent (0xffff8a5c);
    // 層ごとの「布」の色
    const juce::Colour patch[sq::maxLayers] = { juce::Colour (0xffff8a5c), juce::Colour (0xffe9c46a), juce::Colour (0xff4fb3a9), juce::Colour (0xffb79ced),
                                                juce::Colour (0xff8fbf6a), juce::Colour (0xffef7fa6), juce::Colour (0xff6aa9e9), juce::Colour (0xffd6b98c) };
}

class QuiltLook : public juce::LookAndFeel_V4
{
public:
    QuiltLook();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
};

// 左の素材入れ（ドロップ・試聴・✕ で外す）
class ScrapBin : public juce::Component, private juce::ListBoxModel
{
public:
    explicit ScrapBin (ScrapQuiltProcessor& p);
    void refresh();
    void paint (juce::Graphics&) override;
    void resized() override;
    bool dropHot = false;
    std::function<void()> onAdd;
private:
    int getNumRows() override { return (int) items.size(); }
    void paintListBoxItem (int row, juce::Graphics&, int w, int h, bool selected) override;
    void listBoxItemClicked (int row, const juce::MouseEvent&) override;
    juce::String getTooltipForRow (int row) override;
    ScrapQuiltProcessor& proc;
    juce::ListBox list;
    juce::TextButton addButton { "+ ADD" }, clearButton { "CLEAR" };
    std::vector<ScrapQuiltProcessor::PoolItem> items;
    juce::String playing;
};

// 層ごとの行の左（名前・HOLD・引き直し・ミュート・音量）
struct LayerStrip
{
    juce::Label name;
    juce::TextButton hold { "HOLD" }, reroll { juce::String::fromUTF8 ("\xe2\x86\xbb") }, mute { "M" };
    juce::Slider vol;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> volAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> muteAtt;
};

// 真ん中: 層ごとの升目と音の片
class QuiltView : public juce::Component
{
public:
    explicit QuiltView (ScrapQuiltProcessor& p) : proc (p) {}
    void paint (juce::Graphics&) override;
    int rows = 4;
    int stripW = 250;
private:
    ScrapQuiltProcessor& proc;
};

// ドラッグで Logic へ出すタイル
class DragTile : public juce::Component
{
public:
    std::function<void()> onDragOut;
    juce::String title { "DRAG WAV" }, sub;
    bool enabled = false;
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override { dragging = false; }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (enabled && ! dragging && e.getDistanceFromDragStart() > 6 && onDragOut) { dragging = true; onDragOut(); }
    }
private:
    bool dragging = false;
};

class ScrapQuiltEditor : public juce::AudioProcessorEditor,
                         public juce::FileDragAndDropTarget,
                         private juce::Timer
{
public:
    explicit ScrapQuiltEditor (ScrapQuiltProcessor&);
    ~ScrapQuiltEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

    bool isInterestedInFileDrag (const juce::StringArray&) override { return true; }
    void fileDragEnter (const juce::StringArray&, int, int) override { bin.dropHot = true; bin.repaint(); }
    void fileDragExit (const juce::StringArray&) override { bin.dropHot = false; bin.repaint(); }
    void filesDropped (const juce::StringArray& files, int, int) override;

private:
    struct Knob
    {
        juce::Slider slider;
        juce::Label label;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> att;
    };
    void setupKnob (Knob&, const char* id, const char* name, juce::Colour, const juce::String& tip, bool big);
    void timerCallback() override;
    void updateKeeps();
    void openChooser();

    ScrapQuiltProcessor& processor;
    QuiltLook look;
    juce::TooltipWindow tips { this, 500 };

    ScrapBin bin { processor };
    QuiltView quilt { processor };
    LayerStrip strips[sq::maxLayers];

    juce::TextButton rollButton { "ROLL" }, backButton { juce::String::fromUTF8 ("\xe2\x97\x80") }, fwdButton { juce::String::fromUTF8 ("\xe2\x96\xb6") };
    juce::TextButton keepButtons[ScrapQuiltProcessor::numKeeps];
    juce::TextButton auditionButton { "PLAY WHILE STOPPED" };
    DragTile dragTile;

    Knob density, chop, pitch, chaos, count, transpose, level;
    juce::ComboBox barsBox, gridBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> barsAtt, gridAtt;
    juce::Label barsLabel, gridLabel;

    plink::LinkBar linkBar { processor.apvts, sqcol::accent, sqcol::panel, sqcol::text };
    myp::PresetBar presetBar { processor.myPresets, sqcol::accent, sqcol::panel, sqcol::text };
    static constexpr int footerH = 40;

    std::unique_ptr<juce::FileChooser> chooser;
    juce::Rectangle<int> knobArea;
    int seenVersion = -1, seenCount = -1;
    juce::String status;
    int statusTicks = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ScrapQuiltEditor)
};
