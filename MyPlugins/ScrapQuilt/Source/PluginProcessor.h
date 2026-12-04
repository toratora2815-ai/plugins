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

    // 1.6.0: 素材の数は無制限（本人「超えたくなった時に超えれないの不便すぎる」）。フォルダを落としたときだけ、1 つのフォルダから頭の 64 個
    static constexpr int maxFolderFiles = 64;
    static uint64_t bit (int L) { return (uint64_t) 1 << L; }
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
        uint64_t usedBy = 0;        // 使っている層（ビット）
    };
    void addFiles (const juce::StringArray& paths);       // フォルダなら中の音を全部
    void removeFromPool (const juce::String& path);
    void clearPool();
    std::vector<PoolItem> poolSnapshot() const;
    void previewPool (const juce::String& path);           // 空なら止める
    // 1.5.0: 層の行に落とした素材をその層へ。層の素材を出す
    void addFileToLayer (int layer, const juce::String& path);
    void removeLayerSample (int layer);
    juce::String layerPath (int layer) const { const juce::ScopedLock sl (stateLock); return layers[(size_t) juce::jlimit (0, sq::maxLayers - 1, layer)].path; }
    int poolSize() const { const juce::ScopedLock sl (stateLock); return poolPaths.size(); }
    std::atomic<uint64_t> soloMask { 0 };                        // S（ソロ）: 立っている層だけ鳴らす（曲には保存しない）
    juce::String previewing() const { const juce::ScopedLock sl (stateLock); return previewPath; }

    //== 引く ==
    void roll (juce::int64 seed = 0);                      // HOLD 以外の層を引き直す（seed 0 = でたらめ。MIDI からは位置で決まる種）
    void rollLayer (int layer);
    void setHold (int layer, bool on);
    // 片の編集（画面から）。動かした層は自動で HOLD にする（ROLL・ENDLESS で消えないように）
    void setMove (int layer, int origTick, sq::Move m);
    sq::Move getMove (int layer, int origTick) const;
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
    double bpm() const { return lastBpm.load(); }

    //== 書き出し（~/Music/New Phrase）==
    juce::File exportWav();                                // LOOP = 今のフレーズ 1 周 / ENDLESS = テイク全部

    //== ENDLESS のテイク（鳴った周を順番に全部残す。曲には保存しない）==
    bool endless() const { return std::lround (pMode->load()) == 1; }
    int takeBars() const;
    std::vector<int> takeLayout() const;                  // テイクの周ごとの小節数（画面のテイクの帯）
    void newTake();

    static const juce::StringArray& structIds();           // 変えるとフレーズを作り直す

private:
    void parameterChanged (const juce::String&, float) override;
    void run() override;

    struct LayerState { juce::String path; uint32_t seed = 1; sq::Moves moves; };
    using Roll = std::array<LayerState, sq::maxLayers>;
    struct Keep { bool used = false; Roll roll; std::array<float, 7> values {}; };

    sq::Params currentParams() const;
    void rebuild (double at = -1.0e9);                     // stateLock の中で呼ぶ。at = 切り替える拍（ENDLESS の周の頭）
    void publish (sq::PhrasePtr, double at = -1.0e9);
    void evolve (double at);                               // ENDLESS: 周の頭で HOLD 以外を引き直す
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
    uint64_t autoMask = 0;                                    // 素材が入ったときに自動で入れた層（ビット）
    std::vector<Roll> history;
    int histPos = 0;
    std::array<Keep, numKeeps> keeps;
    juce::Random rng;
    juce::String previewPath, message;
    std::map<juce::String, int> pendingAssign;            // 読み終わったらこの層へ（addFileToLayer）
    struct TakeEntry { sq::PhrasePtr ph; int loops = 1; };
    std::vector<TakeEntry> take;                           // ENDLESS で鳴った順（最後 = 今鳴っているもの）
    static constexpr int maxTakeBars = 256;
    // DRAG WAV の使い回し（メッセージスレッドだけで使う）
    juce::String lastExportKey;
    juce::File lastExportFile;
    std::vector<std::pair<std::weak_ptr<const sq::Phrase>, int>> lastExportSeq;
    juce::StringArray addQueue;                            // 画面から入れたパス（フォルダの中を探すのは裏のスレッド）
    juce::int64 midiSeedBase = 0;                          // MIDI の ROLL の種の元（曲に保存。同じ位置の C1 は同じ結果）
    std::shared_ptr<std::atomic<bool>> alive { std::make_shared<std::atomic<bool>> (true) };
    std::atomic<bool> dirty { true }, building { false }, paramsPending { false }, clearMovesReq { false }, clearTakeReq { false };

    // できたフレーズの受け渡し（オーディオは tryLock だけ。古いものは裏のスレッドで捨てる）
    juce::SpinLock pubLock;
    sq::PhrasePtr pending, retired;
    bool hasPending = false;
    double pendingAt = -1.0e9;                             // この拍で切り替える（-1e9 = すぐ）
    sq::PhrasePtr outgoing;                                // 外したフレーズ（オーディオで捨てないよう、次のブロックで retired へ）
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
    std::atomic<double> evolveReqPpq { -1.0e9 };           // ENDLESS: 次の周の頭（その拍で切り替える）
    double lastEvolveAsked = -1.0e9;
    std::atomic<int> recallReq { -1 };
    juce::SmoothedValue<float> masterSm;
    std::vector<float> bufL, bufR;
    std::atomic<float>* pVol[sq::maxLayers] {};
    std::atomic<float>* pMute[sq::maxLayers] {};
    std::atomic<float>* pLevel = nullptr;
    std::atomic<float>* pTranspose = nullptr;
    std::atomic<float>* pCount = nullptr;
    std::atomic<float>* pMode = nullptr;
    std::atomic<float>* pEvery = nullptr;
    std::atomic<float>* pEvolve = nullptr;

    JUCE_DECLARE_WEAK_REFERENCEABLE (ScrapQuiltProcessor)
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ScrapQuiltProcessor)
};
