#pragma once
#include <JuceHeader.h>
#include "PluginLinkJuce.h"
#include "PresetBar.h"
#include "GainMatch.h"
#include "AuList.h"

// God Rack: Logic のトラックに 1 つ挿す入れ物。中に好きな AU エフェクトを何個でも直列に読み込み、
// 画面では横に並べて（細い帯 / 開いた本物の画面）管理する。
// オートメーションは「ラックのつまみ」に書く:
//   MACRO 1〜8 … LEARN で中のつまみに割り当てる（1 本で複数、範囲つき）
//   AUTO 1〜128 … AUTO が ON の間、中のプラグインの画面で動かしたつまみが空いている番号に自動で割り当たる。
//                  Logic のオートメーション欄には「プラグイン名: つまみ名」で出る
constexpr uint32_t kGodRackLinkKind = 29;   // Plugin Link の種類（PluginLink.h には足していない。LINK 欄だけ）

namespace gr
{
constexpr int maxSlots = 16;      // 中に入れられるエフェクトの数
constexpr int numMacros = 8;
constexpr int macroTargets = 8;   // 1 本の MACRO が動かせるつまみの数
constexpr int numAuto = 128;

// 名前を後から変えられるパラメーター（Logic のオートメーション欄の名前）
class NamedParam : public juce::AudioParameterFloat
{
public:
    NamedParam (const juce::String& id, const juce::String& initialName, int versionHint)
        : juce::AudioParameterFloat (juce::ParameterID { id, versionHint }, initialName,
                                     juce::NormalisableRange<float> (0.0f, 1.0f), 0.0f) , shown (initialName) {}
    juce::String getName (int maxLen) const override
    {
        const juce::SpinLock::ScopedLockType sl (lock);
        return shown.substring (0, maxLen);
    }
    bool setShownName (const juce::String& n)   // 変わったら true
    {
        const juce::SpinLock::ScopedLockType sl (lock);
        if (shown == n) return false;
        shown = n;
        return true;
    }
private:
    mutable juce::SpinLock lock;
    juce::String shown;
};

// 中の 1 個
struct Slot
{
    int uid = 0;                                     // ラックの中で一意（保存する。割り当ての目印）
    juce::PluginDescription desc;
    std::unique_ptr<juce::AudioPluginInstance> inst; // まだ読み込み中・見つからないときは nullptr
    std::unique_ptr<juce::XmlElement> savedXml;      // 読み込めていない間はこれをそのまま保存し直す
    bool loading = false;
    juce::String error;
    std::atomic<bool> bypass { false };
    std::atomic<bool> removing { false };            // 絞ってから外す途中
    bool open = false;                               // 画面で開いているか（保存する）

    // 音のスレッド用（入れ替えは hostLock の中）
    juce::AudioBuffer<float> buf;                    // 中のプラグインに渡す
    juce::AudioBuffer<float> ring;                   // BYPASS 中の遅れ合わせ（2ch）
    int ringPos = 0;
    float fade = 1.0f;                               // 1 = 中を通す、0 = 素通り（遅れは合わせる）
    int warm = 0;
    int drain = 0;                                   // BYPASS になったあと、この数だけ中に無音を流して空にする（戻したとき古い音が出ないように）
    std::atomic<double> tail { 0.0 };                                    // この数だけ中を回しながら素通りを出す（入れた直後・BYPASS から戻した直後）
    int ins = 2, outs = 2;
    std::atomic<int> latency { 0 };
    std::atomic<float> meter { 0.0f };

    // こちらが最後に入れた値（中のプラグインから返ってきた知らせを「人が動かした」と間違えないため）
    std::unique_ptr<std::atomic<float>[]> lastSet;
    std::unique_ptr<std::atomic<uint32_t>[]> lastSetMs;
    int numParams = 0;
};

struct Target { std::atomic<int> uid { -1 }, idx { -1 }; std::atomic<float> lo { 0.0f }, hi { 1.0f }; juce::String pname; };
struct AutoMap { std::atomic<int> uid { -1 }, idx { -1 }; juce::String pname; };
}

class GodRackProcessor : public juce::AudioProcessor,
                         private juce::AudioProcessorListener,
                         private juce::AsyncUpdater,
                         private juce::Timer
{
public:
    GodRackProcessor();
    ~GodRackProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return tailSeconds.load(); }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;
    void updateTrackProperties (const TrackProperties& tp) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    juce::AudioProcessorValueTreeState apvts;
    myp::Presets myPresets { *this, apvts, "GodRack" };   // 取り消し・やり直し（ラックのプリセットは自前の RACK）
    myp::GainMatch gainMatch { *this, myPresets };
    plink::Link link { (plink::Kind) kGodRackLinkKind, apvts };

    // ── 中のエフェクト（画面のスレッドから） ──
    std::vector<gr::AuEntry> scanEffects() const;
    int numSlots() const { return (int) slots.size(); }
    gr::Slot* slot (int i) const { return i >= 0 && i < (int) slots.size() ? slots[(size_t) i].get() : nullptr; }
    gr::Slot* slotByUid (int uid) const;
    void addPlugin (const gr::AuEntry&, int insertAt = -1);
    void replacePlugin (int index, const gr::AuEntry&);
    void removeSlot (int index);
    void moveSlot (int index, int delta);
    void setBypass (int index, bool b);
    void setOpen (int index, bool o) { if (auto* s = slot (index)) { s->open = o; } }
    juce::String slotName (const gr::Slot&) const;
    int totalLatency() const { return getLatencySamples(); }

    // 画面は中身が変わる前後に知らせを受ける（直前に中の画面を消すため）
    struct Listener
    {
        virtual ~Listener() = default;
        virtual void rackAboutToChange (int uid) = 0;   // uid = -1 は全部
        virtual void rackChanged() = 0;
    };
    void addRackListener (Listener* l) { rackListeners.add (l); }
    void removeRackListener (Listener* l) { rackListeners.remove (l); }

    // ── MACRO ──
    gr::NamedParam* macroParam (int m) const { return macros[m]; }
    juce::String macroUserName (int m) const { return macroNames[m]; }
    void setMacroUserName (int m, const juce::String& n) { macroNames[m] = n.trim(); refreshNames(); }
    int numMacroTargets (int m) const;
    juce::String macroTargetText (int m, int t) const;
    void macroTargetRangeFromCurrent (int m, int t, bool setHigh);
    void invertMacroTarget (int m, int t);
    void removeMacroTarget (int m, int t);
    void clearMacro (int m);
    void startLearn (int m) { learnMacro = m; }
    void stopLearn() { learnMacro = -1; }
    int learning() const { return learnMacro.load(); }

    // ── AUTO ──
    bool autoAssignOn() const { return autoOnParam->load() > 0.5f; }
    int numAutoUsed() const;
    juce::String autoText (int k) const;   // 空きなら ""
    void clearAuto (int k);
    void clearAllAuto();

    // ── RACK のプリセット（中身ごと保存） ──
    juce::File rackFolder() const;
    bool saveRack (const juce::String& name);
    bool loadRack (const juce::File&);
    juce::String currentRackName() const { return rackName; }

    juce::String trackName() const { const juce::ScopedLock sl (nameLock); return track; }
    int editorWidth = 1300;   // 保存する（開き直したときの幅）
    bool fitScreen = true;    // 保存する: 窓を今の画面いっぱいに（MacBook / Sidecar の iPad）

private:
    // juce::AudioProcessorListener（中のプラグインから）
    void audioProcessorParameterChanged (juce::AudioProcessor*, int index, float) override;
    void audioProcessorChanged (juce::AudioProcessor*, const ChangeDetails&) override;
    void audioProcessorParameterChangeGestureBegin (juce::AudioProcessor*, int index) override;
    void audioProcessorParameterChangeGestureEnd (juce::AudioProcessor*, int index) override;
    void handleAsyncUpdate() override;
    void timerCallback() override;

    gr::Slot* slotFor (juce::AudioProcessor*) const;
    void touched (gr::Slot&, int idx, float v, int kind);   // kind 0 = 値、1 = 触り始め、2 = 離した
    int findAuto (int uid, int idx) const;
    int assignAuto (gr::Slot&, int idx);
    void forgetUid (int uid);

    void loadInto (int uid, const juce::PluginDescription&, std::unique_ptr<juce::XmlElement> pstate);
    void prepareSlotLocked (gr::Slot&);
    static void allocSlot (gr::Slot&, juce::AudioPluginInstance*, int maxBlock);   // ロックの外で大きい確保
    void reallyRemove (int uid);
    void passDelayed (juce::AudioBuffer<float>&);   // 申告した遅れぶん遅らせた素通り（ロックが取れない時・Logic の BYPASS）
    void writeMainRing (const juce::AudioBuffer<float>&);
    void prepareInstance (juce::AudioPluginInstance&);
    void updateLatency();
    void refreshNames();
    void resolveTargets (gr::Slot&);
    juce::String paramNameOf (const gr::Slot&, int idx) const;
    void notifyChanged() { rackListeners.call ([] (Listener& l) { l.rackChanged(); }); }

    std::unique_ptr<juce::XmlElement> rackToXml (bool forPreset) const;
    void rackFromXml (const juce::XmlElement&);

    juce::AudioPluginFormatManager formats;
    std::vector<std::unique_ptr<gr::Slot>> slots;   // 並べ替え・増減は画面のスレッドで、hostLock を取って
    juce::CriticalSection hostLock;    // 音のスレッドと入れ替え
    juce::CriticalSection stateLock;   // 保存と入れ替え（音のスレッドは取らない）
    juce::CriticalSection mapLock;     // 割り当ての書き換え
    int nextUid = 1;
    std::shared_ptr<bool> aliveFlag = std::make_shared<bool> (true);
    juce::ListenerList<Listener> rackListeners;
    std::unique_ptr<juce::XmlElement> pendingState;   // setStateInformation から画面のスレッドへ
    std::unique_ptr<juce::XmlElement> inFlight;       // 組み立てている最中の状態（その間に保存を頼まれたらこれを返す）
    juce::CriticalSection pendingLock;

    gr::NamedParam* macros[gr::numMacros] {};
    gr::NamedParam* autos[gr::numAuto] {};
    std::atomic<float>* autoOnParam = nullptr;
    juce::String macroNames[gr::numMacros];
    gr::Target targets[gr::numMacros][gr::macroTargets];
    gr::AutoMap autoMaps[gr::numAuto];
    std::atomic<float> lastMacro[gr::numMacros];
    std::atomic<float> lastAuto[gr::numAuto];
    std::atomic<uint32_t> laneHostMs[gr::numAuto];   // Logic のオートメーションが最後にその欄を動かした時刻
    std::atomic<int> learnMacro { -1 };
    std::atomic<bool> namesDirty { false };

    // ジェスチャーのないプラグイン用: 同じつまみが短い間に 3 回動いたら「人が動かした」とみなす（プリセットの読み込みで割り当てが埋まらないように）
    struct Hit { juce::AudioProcessor* p = nullptr; int idx = -1; int count = 0; double t = 0; };
    Hit hits[16];
    struct Touch { juce::AudioProcessor* p = nullptr; int idx = -1; bool noAuto = false; };
    Touch touches[16];   // 今つかまれているつまみ（mapLock の中）
    Touch* touchOf (juce::AudioProcessor*, int idx);
    bool isMacroTarget (int uid, int idx) const;
    std::atomic<bool> latencyDirty { false };

    juce::AudioBuffer<float> io, dry;   // 2ch の作業場所
    juce::AudioBuffer<float> mainRing;  // ラック全体の遅れ合わせ
    int mainPos = 0;
    bool hostBypass = false;   // Logic 側でラックごと BYPASS 中（中は回し続け、出口だけ素通り）
    juce::MidiBuffer noMidi;
    static constexpr int ringSize = 1 << 17;   // BYPASS の遅れ合わせ（48 kHz で 2.7 秒まで）
    double rate = 48000.0;
    int maxBlock = 512;
    std::atomic<double> tailSeconds { 0.0 };
    juce::String rackName;
    juce::String track;
    juce::CriticalSection nameLock;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GodRackProcessor)
};
