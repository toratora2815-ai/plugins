#pragma once
#include <JuceHeader.h>
#include "PluginLinkJuce.h"
#include "PresetBar.h"
#include "QuiltEngine.h"

// Plugin Link の種類番号。PluginLink.h の Kind にはまだ足していない（Shared を変えると全部ビルドになるため）
constexpr uint32_t kScrapQuiltLinkKind = 28;

class ScrapQuiltProcessor : public juce::AudioProcessor,
                            private juce::AudioProcessorValueTreeState::Listener,
                            private juce::Thread
{
public:
    ScrapQuiltProcessor();
    ~ScrapQuiltProcessor() override;

    static constexpr int maxPool = 48;          // 素材入れに入れられる数
    static constexpr double maxSeconds = 20.0;  // 1 つの素材の頭から読む長さ
    static constexpr int numKeeps = 4;
    static constexpr int noteRoll = 36;         // C1 = ROLL、C#1〜E1 = KEEP 1〜4 を呼ぶ

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>& b, juce::MidiBuffer&) override;
    void reset() override { killReq = true; }
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.2; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    juce::AudioProcessorValueTreeState apvts;
    myp::Presets myPresets { *this, apvts, "ScrapQuilt" };
    plink::Link link { (plink::Kind) kScrapQuiltLinkKind, apvts };
    void updateTrackProperties (const TrackProperties& tp) override { if (tp.name.has_value()) link.setTrackName (*tp.name); }

    //== 素材入れ（画面から）==
    struct PoolItem
    {
        juce::String path, name;
        int state = 0;              // 0 読み込み中 / 1 OK / 2 読めない
        double seconds = 0.0;
        bool bassy = false;
        int usedBy = 0;             // 使っている層（ビット）
    };
    void addFiles (const juce::StringArray& paths);       // フォルダなら中の音を全部
    void removeFromPool (const juce::String& path);
    void clearPool();
    std::vector<PoolItem> poolSnapshot() const;
    void previewPool (const juce::String& path);           // 空なら止める
    juce::String previewing() const { const juce::ScopedLock sl (stateLock); return previewPath; }

    //== 引く ==
    void roll (juce::int64 seed = 0);                      // HOLD 以外の層を引き直す（seed 0 = でたらめ。MIDI からは位置で決まる種）
    void rollLayer (int layer);
    void setHold (int layer, bool on);
    bool hold (int layer) const { const juce::ScopedLock sl (stateLock); return holds[(size_t) layer]; }
    juce::String layerName (int layer) const;
    bool canBack() const, canForward() const;
    void back(), forward();
    bool keepUsed (int i) const;
    void keepSave (int i), keepRecall (int i), keepClear (int i);

    //== 画面の表示 ==
    sq::PhrasePtr shownPhrase() const { const juce::SpinLock::ScopedLockType l (shownLock); return shown; }
    std::atomic<double> playBeat { -1.0 };                 // フレーズの中の位置（拍）。止まっている間 -1
    std::atomic<int> version { 0 };                        // 素材入れ・層・KEEP が変わったら増える
    std::atomic<bool> audition { false };                  // 止まっている間も自分の時計で鳴らす
    juce::String takeMessage();

    //== 書き出し（~/Music/Scrap Quilt）==
    juce::File exportWav();

    static const juce::StringArray& structIds();           // 変えるとフレーズを作り直す

private:
    void parameterChanged (const juce::String&, float) override;
    void run() override;

    struct LayerState { juce::String path; uint32_t seed = 1; };
    using Roll = std::array<LayerState, sq::maxLayers>;
    struct Keep { bool used = false; Roll roll; std::array<float, 7> values {}; };

    sq::Params currentParams() const;
    void rebuild();                                        // stateLock の中で呼ぶ
    void publish (sq::PhrasePtr);
    juce::String pickPath (int layer, juce::Random&) const;
    void pushHistory();
    void applyRoll (const Roll&);
    void loadOne (const juce::String& path);
    void addMessage (const juce::String&);
    void purge();
    void sendPreview (sq::SamplePtr, int cmd);
    void expandAdds();
    void waitForWork();

    // 素材入れ・層・履歴・KEEP（メッセージと裏のスレッド。オーディオは触らない）
    mutable juce::CriticalSection stateLock;
    juce::StringArray poolPaths;
    std::map<juce::String, sq::SamplePtr> loaded;
    juce::StringArray failed;
    juce::StringArray loadQueue;
    std::vector<sq::SamplePtr> sampleGrave;                // 外した素材（鳴り終わるまで持つ）
    Roll layers;
    std::array<bool, sq::maxLayers> holds {};
    int autoMask = 0;                                      // 素材が入ったときに自動で入れた層（ビット）
    std::vector<Roll> history;
    int histPos = 0;
    std::array<Keep, numKeeps> keeps;
    juce::Random rng;
    juce::String previewPath, message;
    juce::StringArray addQueue;                            // 画面から入れたパス（フォルダの中を探すのは裏のスレッド）
    juce::int64 midiSeedBase = 0;                          // MIDI の ROLL の種の元（曲に保存。同じ位置の C1 は同じ結果）
    std::shared_ptr<std::atomic<bool>> alive { std::make_shared<std::atomic<bool>> (true) };
    std::atomic<bool> dirty { true }, building { false }, paramsPending { false };

    // できたフレーズの受け渡し（オーディオは tryLock だけ。古いものは裏のスレッドで捨てる）
    juce::SpinLock pubLock;
    sq::PhrasePtr pending, retired;
    bool hasPending = false;
    sq::SamplePtr previewPending, audioPreview, retiredPreview;   // 試聴の素材も同じ受け渡し
    int previewPendingCmd = 0;                                    // 1 鳴らす / 2 止める
    sq::PhrasePtr audioPhrase;
    mutable juce::SpinLock shownLock;
    sq::PhrasePtr shown;

    // オーディオ
    sq::Player player;
    double hostFs = 48000.0;
    std::atomic<double> lastBpm { 120.0 };
    double expectPpq = -1e9, auditionPpq = 0.0;
    bool wasRunning = false, wasAudition = false;
    std::atomic<bool> killReq { false };
    std::atomic<double> rollReqPpq { -1.0e9 };             // MIDI の ROLL（その拍の位置。なければ -1e9）
    std::atomic<int> recallReq { -1 };
    juce::SmoothedValue<float> masterSm;
    std::vector<float> bufL, bufR;
    std::atomic<float>* pVol[sq::maxLayers] {};
    std::atomic<float>* pMute[sq::maxLayers] {};
    std::atomic<float>* pLevel = nullptr;
    std::atomic<float>* pTranspose = nullptr;
    std::atomic<float>* pCount = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ScrapQuiltProcessor)
};
