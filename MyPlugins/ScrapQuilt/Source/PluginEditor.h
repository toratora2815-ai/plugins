#pragma once
#include <JuceHeader.h>
#include "PluginProcessor.h"

// 1.1.0 から: 生成りの地に墨色、線は細く、色は層の布の色と朱色 1 つだけ（すっきり見せる）
namespace sqcol
{
    const juce::Colour paper (0xfff3f0e9), paper2 (0xffe9e5dc), hair (0xffd5cfc4), ink (0xff1f1d1b), dim (0xff7a756d);
    const juce::Colour accent (0xffc4553c);   // 朱色: 再生位置・ミュート・落とす所・お知らせだけ
    // 層ごとの「布」の色（くすませた色）
    // 1.6.0: 層 9〜32 は同じ 8 色を、周ごとに少し暗く・明るくして使う
    inline std::array<juce::Colour, sq::maxLayers> makePatch()
    {
        const juce::Colour base[8] = { juce::Colour (0xffc98066), juce::Colour (0xffcaa85a), juce::Colour (0xff6e9a8c), juce::Colour (0xff8e85b6),
                                       juce::Colour (0xff98a768), juce::Colour (0xffc78598), juce::Colour (0xff6c8fb4), juce::Colour (0xffab9476) };
        std::array<juce::Colour, sq::maxLayers> out;
        for (int L = 0; L < sq::maxLayers; ++L)
        {
            const int round = L / 8;
            auto c = base[L % 8];
            if (round % 2 == 1) c = c.darker (0.28f * (float) ((round + 1) / 2)).withMultipliedSaturation (1.1f);
            else if (round > 0) c = c.brighter (0.18f * (float) (round / 2)).withMultipliedSaturation (0.85f);
            out[(size_t) L] = c;
        }
        return out;
    }
    inline const std::array<juce::Colour, sq::maxLayers> patch = makePatch();
    inline juce::Font font (float h, bool bold = false, float kern = 0.0f)
    {
        // 1.3.0: 本人「文字が見にくい」→ 全部の文字を 1.18 倍に
        return juce::Font (juce::FontOptions ("Avenir Next", bold ? "Demi Bold" : "Medium", h * 1.18f).withKerningFactor (kern));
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
    Segments (juce::RangedAudioParameter& p, const juce::StringArray& labels, const juce::String& title, bool titleLeft = false);
    Segments (const juce::StringArray& labels, const juce::String& title, bool titleLeft = false);   // つまみにつながない（表示の切り替え）
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void setItems (const juce::StringArray& labels) { if (labels != items) { items = labels; repaint(); } }
    int getIndex() const { return index; }
    void setIndex (int i) { index = juce::jlimit (0, items.size() - 1, i); repaint(); }
    std::function<void (int)> onChange;
    int titleW = 0;   // 名前を左に置くときの幅
private:
    juce::Rectangle<float> cell (int i) const;
    juce::StringArray items;
    juce::String title;
    bool left = false;
    int index = 0;
    std::unique_ptr<juce::ParameterAttachment> att;
};

// 層の素材の名前: クリック = その素材だけ試聴 / つかんでプラグインの外へ放す = 外す（1.5.0）
class LayerName : public juce::Component, public juce::SettableTooltipClient
{
public:
    juce::String text, info;
    bool empty = true, previewing = false, bassy = false;
    std::function<void()> onClick;
    std::function<void (bool outside)> onDragOut;   // 放したとき（外なら true）
    std::function<void (bool outside)> onDragging;
    void paint (juce::Graphics&) override;
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
    void mouseDown (const juce::MouseEvent&) override { dragged = false; }
    void mouseDrag (const juce::MouseEvent& e) override;
    void mouseUp (const juce::MouseEvent& e) override;
private:
    bool outsideAt (const juce::MouseEvent& e) const;
    bool dragged = false;
};

// 層ごとの行の左（名前・HOLD・引き直し・ミュート・音量）
struct LayerStrip
{
    LayerName name;
    juce::TextButton hold { "HOLD" }, reroll { juce::String::fromUTF8 ("\xe2\x86\xbb") }, solo { "S" }, mute { "M" }, remove { juce::String::fromUTF8 ("\xc3\x97") };
    LineSlider vol;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> muteAtt;
};

// 真ん中: 層ごとの升目と音の片
class QuiltView : public juce::Component, private juce::ScrollBar::Listener
{
public:
    explicit QuiltView (ScrapQuiltProcessor& p);
    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void mouseMagnify (const juce::MouseEvent&, float scale) override;
    void resized() override;
    int rows = 4;
    int stripW = 180;   // 1.4.0: 236 → 160（本人「層の左の欄は細く」）、1.5.0: S・× が増えたので 180
    int dropRow = -2;   // ファイルを持ってきている: -2 なし / -1 層の外（足すだけ）/ 0〜 その層へ
    int rowAt (juce::Point<int> pInQuilt) const;
    // 1.6.0: 層は 32 本まで。見えるのは 8 段、それより下は縦スクロール（firstRow = いちばん上に見えている層）
    static constexpr int visMax = 8, vbarW = 10;
    int firstRow = 0;
    int visRows() const { return juce::jmin (juce::jmax (1, rows), visMax); }
    bool scrollsRows() const { return rows > visMax; }
    float rowH() const { return gridH() / (float) visRows(); }
    float rowY (int L) const { return (float) (L - firstRow) * rowH(); }
    bool rowShown (int L) const { return L >= firstRow && L < firstRow + visRows() && L < juce::jmax (1, rows); }
    void setFirstRow (int r);
    void setRows (int n);
    void scrollRowsToShow (int L);
    std::function<void()> onRowsScrolled;
    // 1.4.0: 横スクロール＋ズーム（VIEW の代わり）。zoom 1 = 全部、start = 見えている頭（フレーズの割合 0〜1）
    double zoom = 1.0, start = 0.0;
    double maxZoom() const;
    void setZoom (double z, double anchorFrac = 0.0);   // anchorFrac: 画面の中のどこ（0〜1）を止めて拡大するか
    void follow (double beatFrac);                      // 再生位置が見えている所の外に出たら、ページをめくる
    static constexpr int scrollH = 10;
    float gridX() const { return (float) stripW + 12.0f; }
    float gridW() const { return (float) getWidth() - gridX() - (scrollsRows() ? (float) vbarW + 4.0f : 0.0f); }
    float gridH() const { return (float) getHeight() - (zoom > 1.0001 ? (float) scrollH + 4.0f : 0.0f); }
    std::function<void()> onZoomChanged;
private:
    void scrollBarMoved (juce::ScrollBar*, double newRangeStart) override;
    void syncBar();
    juce::ScrollBar bar { false }, vbar { true };
    float rowWheel = 0.0f;
    double lastUserScrollMs = -1.0e9;
    // 片の場所（paint と当たり判定で同じ計算）
    juce::Rectangle<float> patchRect (const sq::Phrase& ph, const sq::Event& e) const;
    bool tickRange (const sq::Phrase& ph, double& t0, double& t1) const;
    const sq::Event* hit (const sq::Phrase& ph, juce::Point<float> p) const;
    ScrapQuiltProcessor& proc;
    sq::PhrasePtr dragPhrase;
    int dragLayer = -1, dragOrig = 0;
    bool dragSrc = false;
    sq::Move dragStart;
    juce::String dragLabel;
    juce::Point<float> labelAt;
};

// ENDLESS のテイク: 鳴った周を左から順に小さな升で（幅は小節の数）
class TakeStrip : public juce::Component
{
public:
    explicit TakeStrip (ScrapQuiltProcessor& p) : proc (p) {}
    void paint (juce::Graphics&) override;
    int labelW = 160;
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
    void fileDragEnter (const juce::StringArray& f, int x, int y) override { fileDragMove (f, x, y); }
    void fileDragMove (const juce::StringArray&, int x, int y) override;
    void fileDragExit (const juce::StringArray&) override { quilt.dropRow = -2; quilt.repaint(); }
    void filesDropped (const juce::StringArray& files, int, int) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;   // 層の左の欄の上でも縦スクロール

private:
    void setupKnob (LineSlider&, const char* id, const char* name, const juce::String& tip, bool small);
    void timerCallback() override;
    void updateKeeps();
    void openChooser();

    ScrapQuiltProcessor& processor;
    QuiltLook look;
    juce::TooltipWindow tips { this, 500 };

    QuiltView quilt { processor };
    LayerStrip strips[sq::maxLayers];

    juce::TextButton rollButton { "ROLL" }, backButton { juce::String::fromUTF8 ("\xe2\x97\x80") }, fwdButton { juce::String::fromUTF8 ("\xe2\x96\xb6") };
    juce::TextButton keepButtons[ScrapQuiltProcessor::numKeeps];
    juce::TextButton auditionButton { "PLAY WHILE STOPPED" };
    juce::TextButton addButton { "+ ADD" }, clearButton { "CLEAR" };
    juce::Rectangle<int> scrapsLabel;
    juce::TextButton newTakeButton { "NEW TAKE" };
    juce::TextButton zoomOutButton { juce::String::fromUTF8 ("\xe2\x88\x92") }, zoomInButton { "+" }, zoomAllButton { "ALL" };
    TakeStrip takeStrip { processor };
    DragTile dragTile;

    LineSlider density, chop, pitch, chaos, count, transpose, level;
    Segments barsSeg, gridSeg, modeSeg, everySeg, evolveSeg;
    juce::Rectangle<int> zoomLabel;

    plink::LinkBar linkBar { processor.apvts, sqcol::ink, sqcol::paper2, sqcol::ink };
    myp::PresetBar presetBar { processor.myPresets, sqcol::ink, sqcol::paper2, sqcol::ink };
    static constexpr int footerH = 40, headerH = 64;

    std::unique_ptr<juce::FileChooser> chooser;
    juce::Rectangle<int> controlsArea;
    int seenVersion = -1, seenCount = -1;
    juce::String status, seenPreview;
    int statusTicks = 0;
    double lastDragScrollMs = 0.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ScrapQuiltEditor)
};
