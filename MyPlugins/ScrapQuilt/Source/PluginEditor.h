#pragma once
#include <JuceHeader.h>
#include "PluginProcessor.h"

// 1.1.0 から: 生成りの地に墨色、線は細く、色は層の布の色と朱色 1 つだけ（すっきり見せる）
namespace sqcol
{
    const juce::Colour paper (0xfff3f0e9), paper2 (0xffe9e5dc), hair (0xffd5cfc4), ink (0xff1f1d1b), dim (0xff7a756d);
    const juce::Colour accent (0xffc4553c);   // 朱色: 再生位置・ミュート・落とす所・お知らせだけ
    // 層ごとの「布」の色（くすませた色）
    const juce::Colour patch[sq::maxLayers] = { juce::Colour (0xffc98066), juce::Colour (0xffcaa85a), juce::Colour (0xff6e9a8c), juce::Colour (0xff8e85b6),
                                                juce::Colour (0xff98a768), juce::Colour (0xffc78598), juce::Colour (0xff6c8fb4), juce::Colour (0xffab9476) };
    inline juce::Font font (float h, bool bold = false, float kern = 0.0f)
    {
        return juce::Font (juce::FontOptions ("Avenir Next", bold ? "Demi Bold" : "Medium", h).withKerningFactor (kern));
    }
}

class QuiltLook : public juce::LookAndFeel_V4
{
public:
    QuiltLook();
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
    juce::Font getTextButtonFont (juce::TextButton&, int h) override { return sqcol::font (juce::jmin (13.0f, h * 0.48f), true, 0.04f); }
    void drawComboBox (juce::Graphics&, int w, int h, bool down, int bx, int by, int bw, int bh, juce::ComboBox&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override { return sqcol::font (12.5f); }
    juce::Font getPopupMenuFont() override { return sqcol::font (13.5f); }
};

// 細い線のつまみ（名前と値を上に、線を下に）
class LineSlider : public juce::Slider
{
public:
    LineSlider();
    juce::String title;
    juce::Colour tint { sqcol::ink };
    bool bipolar = false, small = false;
    void paint (juce::Graphics&) override;
    void mouseEnter (const juce::MouseEvent& e) override { Slider::mouseEnter (e); repaint(); }
    void mouseExit (const juce::MouseEvent& e) override { Slider::mouseExit (e); repaint(); }
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> att;
};

// 文字を並べた切り替え（LENGTH・GRID）
class Segments : public juce::Component, public juce::SettableTooltipClient
{
public:
    Segments (juce::RangedAudioParameter& p, const juce::StringArray& labels, const juce::String& title);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
private:
    juce::Rectangle<float> cell (int i) const;
    juce::StringArray items;
    juce::String title;
    int index = 0;
    juce::ParameterAttachment att;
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
    LineSlider vol;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> muteAtt;
};

// 真ん中: 層ごとの升目と音の片
class QuiltView : public juce::Component
{
public:
    explicit QuiltView (ScrapQuiltProcessor& p) : proc (p) {}
    void paint (juce::Graphics&) override;
    int rows = 4;
    int stripW = 236;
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
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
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
    void setupKnob (LineSlider&, const char* id, const char* name, const juce::String& tip, bool small);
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

    LineSlider density, chop, pitch, chaos, count, transpose, level;
    Segments barsSeg, gridSeg;

    plink::LinkBar linkBar { processor.apvts, sqcol::ink, sqcol::paper2, sqcol::ink };
    myp::PresetBar presetBar { processor.myPresets, sqcol::ink, sqcol::paper2, sqcol::ink };
    static constexpr int footerH = 40, headerH = 64;

    std::unique_ptr<juce::FileChooser> chooser;
    juce::Rectangle<int> controlsArea;
    int dividerX = 0;
    int seenVersion = -1, seenCount = -1;
    juce::String status;
    int statusTicks = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ScrapQuiltEditor)
};
