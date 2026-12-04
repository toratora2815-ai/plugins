#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
    juce::String pct (float v, int) { return juce::String (juce::roundToInt (v)) + " %"; }
    juce::String db (float v, int)  { return v <= -29.9f ? juce::String ("-inf") : (v > 0.05f ? "+" : "") + juce::String (v, 1) + " dB"; }
    juce::String st (float v, int)  { const int i = juce::roundToInt (v); return (i > 0 ? "+" : "") + juce::String (i) + " st"; }
    const char* audioWildcard = "*.wav;*.wave;*.aif;*.aiff;*.aifc;*.flac;*.mp3;*.m4a;*.ogg;*.caf";
    float dbToGain (float d) { return d <= -29.9f ? 0.0f : std::pow (10.0f, d / 20.0f); }
}

//==============================================================================
ScrapQuiltProcessor::ScrapQuiltProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      juce::Thread ("New Phrase worker"),
      apvts (*this, nullptr, "PARAMS", createLayout())
{
    for (int i = 0; i < sq::maxLayers; ++i)
    {
        pVol[i] = apvts.getRawParameterValue ("vol" + juce::String (i + 1));
        pMute[i] = apvts.getRawParameterValue ("mute" + juce::String (i + 1));
    }
    pLevel = apvts.getRawParameterValue ("level");
    pTranspose = apvts.getRawParameterValue ("transpose");
    pCount = apvts.getRawParameterValue ("count");
    pMode = apvts.getRawParameterValue ("mode");
    pEvery = apvts.getRawParameterValue ("every");
    pEvolve = apvts.getRawParameterValue ("evolve");
    for (auto& id : structIds()) apvts.addParameterListener (id, this);
    apvts.addParameterListener ("mode", this);
    for (auto& l : layers) l.seed = (uint32_t) rng.nextInt() | 1u;
    midiSeedBase = rng.nextInt64();
    bufL.resize (1024); bufR.resize (1024);
    startThread();
}

ScrapQuiltProcessor::~ScrapQuiltProcessor()
{
    alive->store (false);
    for (auto& id : structIds()) apvts.removeParameterListener (id, this);
    apvts.removeParameterListener ("mode", this);
    signalThreadShouldExit();
    notify();
    stopThread (-1);
}

const juce::StringArray& ScrapQuiltProcessor::structIds()
{
    static const juce::StringArray ids { "count", "bars", "grid", "density", "chop", "pitch", "chaos" };
    return ids;
}

juce::AudioProcessorValueTreeState::ParameterLayout ScrapQuiltProcessor::createLayout()
{
    using F = juce::AudioParameterFloat;
    using A = juce::AudioParameterFloatAttributes;
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> v;
    auto pctParam = [&] (const char* id, const char* name, float def)
    {
        v.push_back (std::make_unique<F> (juce::ParameterID { id, 1 }, name, juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), def, A().withStringFromValueFunction (pct)));
    };
    v.push_back (std::make_unique<juce::AudioParameterInt> (juce::ParameterID { "count", 1 }, "Layers", 1, sq::maxLayers, 4));
    v.push_back (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "bars", 1 }, "Bars", juce::StringArray { "1 BAR", "2 BARS", "4 BARS", "8 BARS" }, 1));
    v.push_back (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "grid", 1 }, "Grid", juce::StringArray { "1/8", "1/16" }, 1));
    pctParam ("density", "Density", 50.0f);
    pctParam ("chop", "Chop", 40.0f);
    pctParam ("pitch", "Pitch", 20.0f);
    pctParam ("chaos", "Chaos", 25.0f);
    v.push_back (std::make_unique<F> (juce::ParameterID { "transpose", 1 }, "Transpose", juce::NormalisableRange<float> (-12.0f, 12.0f, 1.0f), 0.0f, A().withStringFromValueFunction (st)));
    v.push_back (std::make_unique<F> (juce::ParameterID { "level", 1 }, "Level", juce::NormalisableRange<float> (-30.0f, 6.0f, 0.1f), 0.0f, A().withStringFromValueFunction (db)));
    for (int i = 1; i <= sq::maxLayers; ++i)
    {
        v.push_back (std::make_unique<F> (juce::ParameterID { "vol" + juce::String (i), 1 }, "Layer " + juce::String (i) + " Volume",
                                          juce::NormalisableRange<float> (-30.0f, 6.0f, 0.1f), 0.0f, A().withStringFromValueFunction (db)));
        v.push_back (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "mute" + juce::String (i), 1 }, "Layer " + juce::String (i) + " Mute", false));
    }
    v.push_back (plink::makeGroupParameter (1));
    // 1.3.0: LOOP（同じフレーズを繰り返す）/ ENDLESS（周の頭で引き直し続ける）
    v.push_back (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "mode", 2 }, "Mode", juce::StringArray { "LOOP", "ENDLESS" }, 0));
    v.push_back (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "every", 2 }, "Endless Every", juce::StringArray { "1 LOOP", "2 LOOPS", "4 LOOPS" }, 0));
    v.push_back (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "evolve", 2 }, "Endless Change", juce::StringArray { "1 LAYER", "ALL" }, 0));
    return { v.begin(), v.end() };
}

bool ScrapQuiltProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void ScrapQuiltProcessor::prepareToPlay (double sampleRate, int)
{
    hostFs = sampleRate > 0 ? sampleRate : 48000.0;
    player.prepare (hostFs);
    masterSm.reset (hostFs, 0.03);
    const int count = juce::jlimit (1, sq::maxLayers, (int) std::lround (pCount->load()));
    masterSm.setCurrentAndTargetValue (dbToGain (pLevel->load()) / std::sqrt (juce::jmax (1.0f, count / 2.0f)));
    expectPpq = -1e9;
    wasRunning = wasAudition = false;
}

void ScrapQuiltProcessor::parameterChanged (const juce::String& id, float)
{
    if (structIds().contains (id)) dirty = true;    // 裏のスレッドで作り直す（オーディオで作らない）
    if (id == "bars" || id == "grid") clearMovesReq = true;
    if (id == "mode") clearTakeReq = true;                 // ENDLESS に入れ直したら新しいテイク   // 升の数が変わると、動かした片の元の位置が別の片を指すため
}

sq::Params ScrapQuiltProcessor::currentParams() const
{
    sq::Params p;
    p.count = juce::jlimit (1, sq::maxLayers, (int) std::lround (pCount->load()));
    const int bars = (int) std::lround (apvts.getRawParameterValue ("bars")->load());
    p.bars = 1 << juce::jlimit (0, 3, bars);   // 1 / 2 / 4 / 8
    p.stepsPerBeat = (int) std::lround (apvts.getRawParameterValue ("grid")->load()) == 0 ? 2 : 4;
    p.density = apvts.getRawParameterValue ("density")->load() * 0.01f;
    p.chop = apvts.getRawParameterValue ("chop")->load() * 0.01f;
    p.pitch = apvts.getRawParameterValue ("pitch")->load() * 0.01f;
    p.chaos = apvts.getRawParameterValue ("chaos")->load() * 0.01f;
    return p;
}

//==============================================================================
// 素材入れ
void ScrapQuiltProcessor::addFiles (const juce::StringArray& paths)
{
    {
        const juce::ScopedLock sl (stateLock);
        addQueue.addArray (paths);
    }
    notify();
}

// 裏のスレッドで: フォルダの中を探して素材入れに足す（Splice のフォルダ丸ごとでも画面が固まらない）
void ScrapQuiltProcessor::expandAdds()
{
    juce::StringArray paths;
    {
        const juce::ScopedLock sl (stateLock);
        paths.swapWith (addQueue);
    }
    if (paths.isEmpty()) return;
    juce::StringArray files;
    for (auto& p : paths)
    {
        juce::File f (p);
        if (f.isDirectory())
        {
            auto found = f.findChildFiles (juce::File::findFiles, true, audioWildcard);
            found.sort();
            for (auto& x : found) { files.add (x.getFullPathName()); if (files.size() > 4 * maxPool) break; }
        }
        else if (f.existsAsFile() && f.hasFileExtension ("wav;wave;aif;aiff;aifc;flac;mp3;m4a;ogg;caf"))
            files.add (f.getFullPathName());
        if (threadShouldExit()) return;
    }
    int added = 0, skipped = 0;
    {
        const juce::ScopedLock sl (stateLock);
        for (auto& f : files)
        {
            if (poolPaths.contains (f)) continue;
            if (poolPaths.size() >= maxPool) { ++skipped; continue; }
            poolPaths.add (f);
            loadQueue.add (f);
            ++added;
        }
    }
    if (files.isEmpty()) addMessage ("No audio files there (WAV / AIFF / FLAC / MP3 / M4A)");
    if (skipped > 0) addMessage ("Up to " + juce::String (maxPool) + " sounds - " + juce::String (skipped) + " left out (x on a layer takes one out)");
    if (added > 0)
    {
        ++version;
        // 素材が層の数より多くなったら、層の数を素材の数まで上げる（入れた素材が全部見えるように）
        int n = 0;
        { const juce::ScopedLock sl (stateLock); n = poolPaths.size(); }
        if (n > (int) std::lround (pCount->load()))
            juce::MessageManager::callAsync ([this, n, alive = juce::WeakReference<ScrapQuiltProcessor> (this)]
            {
                if (alive == nullptr) return;
                if (auto* prm = apvts.getParameter ("count"))
                    if ((int) std::lround (pCount->load()) < n)         // 上げるだけ（下げない）
                    {
                        prm->beginChangeGesture();
                        prm->setValueNotifyingHost (prm->convertTo0to1 ((float) juce::jmin (n, sq::maxLayers)));
                        prm->endChangeGesture();
                    }
            });
    }
}

void ScrapQuiltProcessor::addFileToLayer (int L, const juce::String& path)
{
    if (! juce::isPositiveAndBelow (L, sq::maxLayers)) return;
    juce::File f (path);
    if (! f.existsAsFile() || ! f.hasFileExtension ("wav;wave;aif;aiff;aifc;flac;mp3;m4a;ogg;caf")) { addMessage ("Drop one audio file on a layer (WAV / AIFF / FLAC / MP3 / M4A)"); return; }
    juce::String old;
    {
        const juce::ScopedLock sl (stateLock);
        if (loaded.find (path) != loaded.end())
        {
            // もう入っている素材: その層に使うだけ
            if (history.empty()) history.push_back (layers);
            layers[(size_t) L].path = path;
            layers[(size_t) L].moves.clear();
            autoMask &= ~(1 << L);                              // 自分で置いた層: 読み込みのときの「重複を直す」の対象から外す
            pushHistory();
        }
        else
        {
            // いっぱいなら、その層の今の素材と入れ替える（ほかの層も使っていればそのまま残す）
            if (! poolPaths.contains (path) && poolPaths.size() >= maxPool)
            {
                // 出すのは: この層だけが使っている素材 → 見えている層が使っていない素材 → この層の素材（同じ素材の層は別の素材に）
                const int count = juce::jlimit (1, sq::maxLayers, (int) std::lround (pCount->load()));
                auto usedByOthers = [&] (const juce::String& q, int except)
                {
                    for (int o = 0; o < count; ++o) if (o != except && layers[(size_t) o].path == q) return true;
                    return false;
                };
                const auto mine = layers[(size_t) L].path;
                if (mine.isNotEmpty() && ! usedByOthers (mine, L)) old = mine;
                for (int i = 0; i < poolPaths.size() && old.isEmpty(); ++i)
                    if (! usedByOthers (poolPaths[i], -1)) old = poolPaths[i];
                if (old.isEmpty()) old = mine.isNotEmpty() ? mine : poolPaths[0];
            }
            pendingAssign[path] = L;
        }
    }
    if (old.isNotEmpty()) removeFromPool (old);
    {
        const juce::ScopedLock sl (stateLock);
        if (pendingAssign.count (path) > 0 && ! poolPaths.contains (path) && poolPaths.size() < maxPool)
        {
            poolPaths.add (path);
            loadQueue.add (path);
        }
        else if (pendingAssign.count (path) > 0 && poolPaths.contains (path) && failed.contains (path))
        {
            failed.removeString (path);                         // 前に読めなかった素材: もう一度読んでみる（Splice でダウンロードした後など）
            loadQueue.addIfNotAlreadyThere (path);
        }
        else if (pendingAssign.count (path) > 0 && ! poolPaths.contains (path))
        {
            pendingAssign.erase (path);
            message = "Up to " + juce::String (maxPool) + " sounds - take one out with x first";
        }
    }
    dirty = true;
    ++version;
    notify();
}

void ScrapQuiltProcessor::removeLayerSample (int L)
{
    const auto p = layerPath (L);
    if (p.isNotEmpty()) removeFromPool (p);
}

void ScrapQuiltProcessor::removeFromPool (const juce::String& path)
{
    {
        const juce::ScopedLock sl (stateLock);
        poolPaths.removeString (path);
        pendingAssign.erase (path);
        loadQueue.removeString (path);
        failed.removeString (path);
        auto it = loaded.find (path);
        if (it != loaded.end()) { sampleGrave.push_back (it->second); loaded.erase (it); }
        if (previewPath == path) { previewPath = {}; sendPreview (nullptr, 2); }
        // その素材を使っていた層は、種はそのままで別の素材に
        for (int L = 0; L < sq::maxLayers; ++L)
            if (layers[(size_t) L].path == path) layers[(size_t) L].path = pickPath (L, rng);
    }
    dirty = true;
    ++version;
}

void ScrapQuiltProcessor::clearPool()
{
    {
        const juce::ScopedLock sl (stateLock);
        poolPaths.clear(); loadQueue.clear(); failed.clear(); pendingAssign.clear();
        for (auto& kv : loaded) sampleGrave.push_back (kv.second);
        loaded.clear();
        previewPath = {}; sendPreview (nullptr, 2);
        for (auto& l : layers) l.path = {};
    }
    dirty = true;
    ++version;
}

std::vector<ScrapQuiltProcessor::PoolItem> ScrapQuiltProcessor::poolSnapshot() const
{
    const juce::ScopedLock sl (stateLock);
    std::vector<PoolItem> out;
    const int count = juce::jlimit (1, sq::maxLayers, (int) std::lround (pCount->load()));
    for (auto& p : poolPaths)
    {
        PoolItem it;
        it.path = p;
        it.name = juce::File (p).getFileNameWithoutExtension();
        auto f = loaded.find (p);
        if (f != loaded.end())
        {
            it.state = 1;
            it.seconds = (double) f->second->length() / f->second->fs;
            it.bassy = f->second->bassy;
        }
        else if (failed.contains (p)) it.state = 2;
        for (int L = 0; L < count; ++L) if (layers[(size_t) L].path == p) it.usedBy |= 1 << L;
        out.push_back (it);
    }
    return out;
}

void ScrapQuiltProcessor::previewPool (const juce::String& path)
{
    const juce::ScopedLock sl (stateLock);
    auto it = loaded.find (path);
    if (path.isEmpty() || path == previewPath || it == loaded.end())
    {
        previewPath = {};
        sendPreview (nullptr, 2);
        return;
    }
    previewPath = path;
    sendPreview (it->second, 1);
}

void ScrapQuiltProcessor::sendPreview (sq::SamplePtr s, int cmd)
{
    sq::SamplePtr old;
    {
        const juce::SpinLock::ScopedLockType l (pubLock);
        old = std::move (previewPending);
        previewPending = std::move (s);
        previewPendingCmd = cmd;
    }
}

juce::String ScrapQuiltProcessor::pickPath (int layer, juce::Random& r) const
{
    juce::StringArray ok, fresh;
    const int count = juce::jlimit (1, sq::maxLayers, (int) std::lround (pCount->load()));
    for (auto& p : poolPaths)
    {
        if (loaded.find (p) == loaded.end()) continue;
        ok.add (p);
        bool used = false;
        for (int L = 0; L < count; ++L) used = used || (L != layer && layers[(size_t) L].path == p);
        if (! used) fresh.add (p);
    }
    const auto& from = fresh.isEmpty() ? ok : fresh;
    if (from.isEmpty()) return {};
    return from[r.nextInt (from.size())];
}

void ScrapQuiltProcessor::loadOne (const juce::String& path)
{
    auto s = std::make_shared<sq::Sample>();
    bool ok = false;
    {
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (juce::File (path)));
        if (reader != nullptr && reader->sampleRate > 1000.0 && reader->lengthInSamples > 64)
        {
            const int numCh = (int) juce::jlimit (1u, 2u, reader->numChannels);
            const int len = (int) juce::jmin ((juce::int64) (maxSeconds * reader->sampleRate), reader->lengthInSamples);
            juce::AudioBuffer<float> b (numCh, len);
            if (reader->read (&b, 0, len, 0, true, numCh > 1))
            {
                s->fs = reader->sampleRate;
                s->numCh = numCh;
                for (int c = 0; c < numCh; ++c) s->ch[c].assign (b.getReadPointer (c), b.getReadPointer (c) + len);
                sq::analyse (*s);
                ok = s->gain > 0.0f && s->peak > 1.0e-5f;
            }
        }
    }
    {
        const juce::ScopedLock sl (stateLock);
        loadQueue.removeString (path);
        if (! poolPaths.contains (path)) return;               // 読んでいる間に外された
        if (! ok)
        {
            pendingAssign.erase (path);
            failed.addIfNotAlreadyThere (path);
            message = "Could not read " + juce::File (path).getFileName() + " (silent, too short, or not downloaded)";
        }
        else
        {
            loaded[path] = s;
            // 層の行に落とした素材は、その層へ
            auto pa = pendingAssign.find (path);
            if (pa != pendingAssign.end())
            {
                const int L = pa->second;
                pendingAssign.erase (pa);
                if (history.empty()) history.push_back (layers);
                layers[(size_t) L].path = path;
                layers[(size_t) L].moves.clear();
                autoMask &= ~(1 << L);
                pushHistory();
            }
            // 空の層にはすぐ素材を入れる（まとめて入れたとき、最初の 1 つが全部の層に入らないよう、
            // 自動で入れた層がほかの層と同じ素材なら、新しく読めた素材に替える）
            bool changed = false;
            for (int L = 0; L < sq::maxLayers; ++L)
            {
                auto& lp = layers[(size_t) L].path;
                bool dup = false;
                for (int o = 0; o < L && ! dup; ++o) dup = layers[(size_t) o].path == lp;
                if (lp.isEmpty() || ((autoMask >> L) & 1 && dup && ! holds[(size_t) L]))
                {
                    const auto np = pickPath (L, rng);
                    if (np != lp) { lp = np; changed = true; }
                    autoMask |= 1 << L;
                }
            }
            if (changed && history.empty()) { history.push_back (layers); histPos = 0; }
            else if (changed && histPos < (int) history.size()) history[(size_t) histPos] = layers;
        }
    }
    dirty = true;
    ++version;
}

//==============================================================================
// 引く
void ScrapQuiltProcessor::pushHistory()
{
    if (! history.empty()) history.resize ((size_t) histPos + 1);
    history.push_back (layers);
    if (history.size() > 64) history.erase (history.begin());
    histPos = (int) history.size() - 1;
}

void ScrapQuiltProcessor::roll (juce::int64 seed)
{
    {
        const juce::ScopedLock sl (stateLock);
        if (loaded.empty()) return;
        juce::Random r (seed);
        auto& rr = seed != 0 ? r : rng;
        if (history.empty()) history.push_back (layers);
        for (int L = 0; L < sq::maxLayers; ++L)
        {
            if (holds[(size_t) L]) continue;
            layers[(size_t) L].path = {};                       // 先に外す（ほかの層と被りにくくするため順に選ぶ）
        }
        for (int L = 0; L < sq::maxLayers; ++L)
        {
            if (holds[(size_t) L]) continue;
            layers[(size_t) L].seed = (uint32_t) rr.nextInt() | 1u;
            layers[(size_t) L].path = pickPath (L, rr);
            layers[(size_t) L].moves.clear();
        }
        pushHistory();
        autoMask = 0;
    }
    dirty = true;
    ++version;
}

void ScrapQuiltProcessor::rollLayer (int L)
{
    if (! juce::isPositiveAndBelow (L, sq::maxLayers)) return;
    {
        const juce::ScopedLock sl (stateLock);
        if (loaded.empty()) return;
        if (history.empty()) history.push_back (layers);
        layers[(size_t) L].seed = (uint32_t) rng.nextInt() | 1u;
        layers[(size_t) L].path = pickPath (L, rng);
        layers[(size_t) L].moves.clear();
        pushHistory();
        autoMask &= ~(1 << L);
    }
    dirty = true;
    ++version;
}

void ScrapQuiltProcessor::setHold (int L, bool on)
{
    if (! juce::isPositiveAndBelow (L, sq::maxLayers)) return;
    const juce::ScopedLock sl (stateLock);
    holds[(size_t) L] = on;
    ++version;
}

void ScrapQuiltProcessor::setMove (int L, int origTick, sq::Move m)
{
    if (! juce::isPositiveAndBelow (L, sq::maxLayers)) return;
    {
        const juce::ScopedLock sl (stateLock);
        auto& mv = layers[(size_t) L].moves;
        if (m.empty()) mv.erase (origTick); else mv[origTick] = m;
        if (! holds[(size_t) L]) { holds[(size_t) L] = true; ++version; }
        if (! history.empty() && juce::isPositiveAndBelow (histPos, (int) history.size())) history[(size_t) histPos] = layers;
    }
    dirty = true;
}

sq::Move ScrapQuiltProcessor::getMove (int L, int origTick) const
{
    if (! juce::isPositiveAndBelow (L, sq::maxLayers)) return {};
    const juce::ScopedLock sl (stateLock);
    const auto& mv = layers[(size_t) L].moves;
    auto it = mv.find (origTick);
    return it != mv.end() ? it->second : sq::Move();
}

void ScrapQuiltProcessor::evolve (double at)
{
    {
        const juce::ScopedLock sl (stateLock);
        if (loaded.empty()) return;
        const auto p = currentParams();
        const int every = 1 << juce::jlimit (0, 2, (int) std::lround (pEvery->load()));
        const bool all = std::lround (pEvolve->load()) == 1;
        std::vector<int> cand;
        for (int L = 0; L < p.count; ++L) if (! holds[(size_t) L]) cand.push_back (L);
        if (cand.empty()) return;
        // 「どの層か」は周の位置で決める（1 層ずつは順番に回る）。
        // 種は周の位置＋今の層の種: 同じ状態から始めたバウンスは同じ結果、Logic のサイクルで同じ位置に戻っても毎周変わる
        const juce::int64 k = (juce::int64) std::llround (at / (p.bars * 4.0 * every));
        uint64_t mix = 0;                                       // 符号なしで計算（あふれても折り返すだけ）
        for (int L : cand) mix = mix * 1000003ull + (uint64_t) layers[(size_t) L].seed;
        juce::Random r (midiSeedBase ^ ((juce::int64) std::llround (at * 64.0) * (juce::int64) 0x9E3779B97F4A7C15ll) ^ (juce::int64) (mix * 0x5bd1e995ull) ^ 0x5EED);
        if (history.empty()) history.push_back (layers);
        if (take.empty()) if (auto cur = shownPhrase()) take.push_back ({ cur, every });   // テイクの 1 つ目 = 今鳴っていたもの
        std::vector<int> pick;
        if (all) pick = cand;
        else
        {
            // 層の選び方にも今の種を混ぜる（サイクルで同じ位置に戻っても、同じ層ばかりにならない）
            const uint64_t sz = (uint64_t) cand.size();
            pick.push_back (cand[(size_t) (((uint64_t) k + (mix >> 17)) % sz)]);
        }
        for (int L : pick) layers[(size_t) L].path = {};
        for (int L : pick)
        {
            layers[(size_t) L].seed = (uint32_t) r.nextInt() | 1u;
            layers[(size_t) L].path = pickPath (L, r);
            layers[(size_t) L].moves.clear();
        }
        pushHistory();
        autoMask = 0;
        rebuild (at);
        take.push_back ({ shownPhrase(), every });
        int bars = takeBars();
        while (take.size() > 1 && bars > maxTakeBars) { bars -= take.front().ph->bars * take.front().loops; take.erase (take.begin()); }
    }
    ++version;
}

int ScrapQuiltProcessor::takeBars() const
{
    const juce::ScopedLock sl (stateLock);
    int b = 0;
    for (auto& t : take) if (t.ph != nullptr) b += t.ph->bars * t.loops;
    return b;
}

std::vector<int> ScrapQuiltProcessor::takeLayout() const
{
    const juce::ScopedLock sl (stateLock);
    std::vector<int> v;
    for (auto& t : take) if (t.ph != nullptr) v.push_back (t.ph->bars * t.loops);
    return v;
}

void ScrapQuiltProcessor::newTake()
{
    {
        const juce::ScopedLock sl (stateLock);
        take.clear();
    }
    ++version;
}

juce::String ScrapQuiltProcessor::layerName (int L) const
{
    const juce::ScopedLock sl (stateLock);
    const auto& p = layers[(size_t) L].path;
    if (p.isEmpty()) return {};
    return juce::File (p).getFileNameWithoutExtension();
}

bool ScrapQuiltProcessor::canBack() const    { const juce::ScopedLock sl (stateLock); return histPos > 0; }
bool ScrapQuiltProcessor::canForward() const { const juce::ScopedLock sl (stateLock); return histPos + 1 < (int) history.size(); }

void ScrapQuiltProcessor::applyRoll (const Roll& r)
{
    layers = r;
    autoMask = 0;
    for (int L = 0; L < sq::maxLayers; ++L)                    // 外した素材の層は別の素材に
        if (layers[(size_t) L].path.isNotEmpty() && ! poolPaths.contains (layers[(size_t) L].path))
            layers[(size_t) L].path = pickPath (L, rng);
}

void ScrapQuiltProcessor::back()
{
    {
        const juce::ScopedLock sl (stateLock);
        if (histPos <= 0) return;
        applyRoll (history[(size_t) --histPos]);
    }
    dirty = true; ++version;
}

void ScrapQuiltProcessor::forward()
{
    {
        const juce::ScopedLock sl (stateLock);
        if (histPos + 1 >= (int) history.size()) return;
        applyRoll (history[(size_t) ++histPos]);
    }
    dirty = true; ++version;
}

bool ScrapQuiltProcessor::keepUsed (int i) const
{
    const juce::ScopedLock sl (stateLock);
    return juce::isPositiveAndBelow (i, numKeeps) && keeps[(size_t) i].used;
}

void ScrapQuiltProcessor::keepSave (int i)
{
    if (! juce::isPositiveAndBelow (i, numKeeps)) return;
    const juce::ScopedLock sl (stateLock);
    auto& k = keeps[(size_t) i];
    k.used = true;
    k.roll = layers;
    for (int j = 0; j < structIds().size(); ++j)
        if (auto* p = apvts.getParameter (structIds()[j])) k.values[(size_t) j] = p->getValue();
    ++version;
}

void ScrapQuiltProcessor::keepRecall (int i)
{
    if (! keepUsed (i)) return;
    Keep k;
    {
        const juce::ScopedLock sl (stateLock);
        k = keeps[(size_t) i];
        if (history.empty()) history.push_back (layers);
        applyRoll (k.roll);
        pushHistory();
    }
    auto setParams = [this, vals = k.values]
    {
        for (int j = 0; j < structIds().size(); ++j)
            if (auto* p = apvts.getParameter (structIds()[j]))
                if (std::abs (p->getValue() - vals[(size_t) j]) > 1.0e-6f)
                {
                    p->beginChangeGesture();
                    p->setValueNotifyingHost (vals[(size_t) j]);
                    p->endChangeGesture();
                }
        dirty = true;                                   // 素材とつまみがそろってから 1 回だけ作り直す
        paramsPending = false;
    };
    if (juce::MessageManager::getInstanceWithoutCreating() != nullptr && juce::MessageManager::getInstance()->isThisTheMessageThread())
        setParams();
    else   // MIDI から（裏のスレッド）: つまみはメッセージのスレッドで動かす（書き出しはそれも待つ）
    {
        paramsPending = true;
        juce::MessageManager::callAsync ([a = alive, setParams] { if (a->load()) setParams(); });
    }
    ++version;
}

void ScrapQuiltProcessor::keepClear (int i)
{
    if (! juce::isPositiveAndBelow (i, numKeeps)) return;
    const juce::ScopedLock sl (stateLock);
    keeps[(size_t) i] = Keep();
    ++version;
}

void ScrapQuiltProcessor::addMessage (const juce::String& m)
{
    const juce::ScopedLock sl (stateLock);
    message = m;
}

juce::String ScrapQuiltProcessor::takeMessage()
{
    const juce::ScopedLock sl (stateLock);
    auto m = message;
    message = {};
    return m;
}

//==============================================================================
// フレーズを作って渡す
void ScrapQuiltProcessor::rebuild (double at)
{
    sq::LayerPlan plan[sq::maxLayers];
    for (int L = 0; L < sq::maxLayers; ++L)
    {
        auto it = loaded.find (layers[(size_t) L].path);
        plan[L].sample = it != loaded.end() ? it->second : nullptr;
        plan[L].seed = layers[(size_t) L].seed;
        plan[L].moves = &layers[(size_t) L].moves;
        plan[L].keep = holds[(size_t) L];
    }
    publish (sq::build (plan, currentParams()), at);
}

void ScrapQuiltProcessor::publish (sq::PhrasePtr ph, double at)
{
    sq::PhrasePtr old;
    {
        const juce::SpinLock::ScopedLockType l (pubLock);
        // 周の頭を待っている引き直しがあるうちに作り直したら、その周の頭を引き継ぐ（前倒しで切り替えない。反映は最大 1 拍遅れる）
        const double swapAtPpq = (at < -1.0e8 && hasPending && pendingAt > -1.0e8) ? pendingAt : at;
        old = std::move (pending);
        pending = ph;
        hasPending = true;
        pendingAt = swapAtPpq;
    }
    // ENDLESS の途中でつまみ・片・ROLL を変えたら、テイクの最後（今鳴っている・次に鳴るもの）も今の形に
    if (at < -1.0e8 && ! take.empty() && endless()) take.back().ph = ph;
    {
        const juce::SpinLock::ScopedLockType l (shownLock);
        shown = ph;
    }
}

void ScrapQuiltProcessor::purge()
{
    sq::PhrasePtr old;
    sq::SamplePtr oldPreview;
    {
        const juce::SpinLock::ScopedLockType l (pubLock);
        old = std::move (retired);
        oldPreview = std::move (retiredPreview);
    }
    old.reset();
    const juce::ScopedLock sl (stateLock);
    // 鳴り終わるまで持つ（同じ素材を 2 回並べると参照が 1 まで下がらず、いつまでも捨てられないので 1 回だけ）
    if (oldPreview != nullptr && std::find (sampleGrave.begin(), sampleGrave.end(), oldPreview) == sampleGrave.end())
        sampleGrave.push_back (std::move (oldPreview));
    // 外すときにも並ぶので、同じ素材は 1 つにまとめてから（参照が 1 = ここだけ、になったら捨てる）
    std::sort (sampleGrave.begin(), sampleGrave.end(), [] (const sq::SamplePtr& x, const sq::SamplePtr& y) { return x.get() < y.get(); });
    sampleGrave.erase (std::unique (sampleGrave.begin(), sampleGrave.end()), sampleGrave.end());
    sampleGrave.erase (std::remove_if (sampleGrave.begin(), sampleGrave.end(),
                                       [] (const sq::SamplePtr& s) { return s.use_count() == 1 && s->playing.load() == 0; }),
                       sampleGrave.end());
}

void ScrapQuiltProcessor::run()
{
    while (! threadShouldExit())
    {
        expandAdds();
        juce::String next;
        {
            const juce::ScopedLock sl (stateLock);
            if (! loadQueue.isEmpty()) next = loadQueue[0];
        }
        // 素材の読み込みより、周の頭の引き直しを先に（間に合わないと周の途中で切り替わる）
        if (next.isNotEmpty() && evolveReqPpq.load() < -1.0e8) { loadOne (next); continue; }

        const double rp = rollReqPpq.exchange (-1.0e9);
        if (rp > -1.0e8)
        {
            // 種 = 曲の種の元 + C1 の位置（1/64 拍単位）。同じ所の C1 は、再生でもバウンスでも同じ結果
            const juce::int64 pos = (juce::int64) std::llround (rp * 64.0);
            juce::int64 seed;
            { const juce::ScopedLock sl (stateLock); seed = midiSeedBase ^ (pos * (juce::int64) 0x9E3779B97F4A7C15ll); }
            roll (seed == 0 ? 1 : seed);
        }
        const int r = recallReq.exchange (-1);
        if (r >= 0) keepRecall (r);
        if (clearTakeReq.exchange (false)) newTake();
        if (clearMovesReq.exchange (false))
        {
            const juce::ScopedLock sl (stateLock);
            for (auto& l : layers) l.moves.clear();
            for (auto& h : history) for (auto& l : h) l.moves.clear();
        }

        if (dirty.load())
        {
            building = true;
            dirty = false;
            {
                const juce::ScopedLock sl (stateLock);
                rebuild();
            }
            building = false;
        }
        if (evolveReqPpq.load() > -1.0e8)                     // 作り直しのあとで（つまみの変化を入れてから引き直す）
        {
            building = true;                                    // 先に立てる（バウンスの待ちが「暇」と見ないように）
            const double ev = evolveReqPpq.exchange (-1.0e9);
            if (ev > -1.0e8) evolve (ev);
            building = false;
        }
        purge();
        wait (5);
    }
}

void ScrapQuiltProcessor::waitForWork()
{
    // オフラインの書き出し: 素材の読み込みとフレーズ作りが終わるまで待つ（最大 20 秒）
    for (int i = 0; i < 4000; ++i)
    {
        bool idle;
        {
            const juce::ScopedLock sl (stateLock);
            idle = loadQueue.isEmpty() && addQueue.isEmpty() && ! dirty.load() && ! building.load() && rollReqPpq.load() < -1.0e8 && recallReq.load() < 0 && ! paramsPending.load()
                   && evolveReqPpq.load() < -1.0e8;
        }
        if (idle) break;
        juce::Thread::sleep (5);
    }
}

//==============================================================================
void ScrapQuiltProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    buffer.clear();
    if (n <= 0) return;                                         // 0 サンプルのブロック: 何も受け取らない（待っているフレーズを落とさない）
    if (isNonRealtime()) waitForWork();
    if (killReq.exchange (false)) player.killAll();

    // 曲の位置
    bool playing = false;
    double ppq = 0.0, bpm = lastBpm.load();
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            playing = pos->getIsPlaying();
            if (auto b = pos->getBpm()) bpm = juce::jlimit (20.0, 400.0, *b);
            if (auto q = pos->getPpqPosition()) ppq = *q;
        }
    lastBpm = bpm;
    const double pps = bpm / 60.0 / hostFs;
    bool running = false;   // 下で決める（受け取りは位置が決まってから）

    // MIDI: C1 = ROLL（その拍の位置を種にする）、C#1〜E1 = KEEP を呼ぶ
    for (const auto m : midi)
    {
        const auto msg = m.getMessage();
        if (! msg.isNoteOn()) continue;
        const int note = msg.getNoteNumber();
        if (note == noteRoll) rollReqPpq = ppq + m.samplePosition * pps;
        else if (note > noteRoll && note <= noteRoll + numKeeps) recallReq = note - noteRoll - 1;
    }
    // 裏のスレッドは 5 ms ごとに見ている（オーディオからは起こさない。起こすとロックを取るため）
    const bool aud = audition.load() && ! playing;
    if (aud)
    {
        if (! wasAudition) auditionPpq = 0.0;
        ppq = auditionPpq;
        auditionPpq += n * pps;
    }
    running = playing || aud;

    // 新しいフレーズを受け取る（取れなければ前のもので鳴らす）。
    // ENDLESS の引き直しは周の頭ちょうどで切り替える（swapAt = ブロックの中の位置）。
    // 外したフレーズはオーディオで捨てないよう outgoing に持ち、次に retired へ渡す
    int swapAt = -1;
    sq::PhrasePtr incoming;
    if (pubLock.tryEnter())
    {
        if (outgoing != nullptr && retired == nullptr) retired = std::move (outgoing);
        if (hasPending && outgoing == nullptr)
        {
            const double endPpq = ppq + n * pps;
            if (pendingAt < -1.0e8 || ! running || audioPhrase == nullptr || pendingAt <= ppq) swapAt = 0;
            else if (pendingAt < endPpq) swapAt = juce::jlimit (0, n - 1, (int) std::floor ((pendingAt - ppq) / pps));   // 切り捨て（周の頭の tick を新しいフレーズ側に）
            // 頼むのは周の頭の 1 拍前なので、それより先にあるのは位置が戻った（巻き戻し・サイクル）とき: 待たない
            if (pendingAt > -1.0e8 && running && pendingAt > ppq + 1.5 + n * pps) swapAt = 0;
            if (swapAt >= 0) { incoming = std::move (pending); hasPending = false; pendingAt = -1.0e9; }
        }
        if (previewPendingCmd != 0 && retiredPreview == nullptr)
        {
            retiredPreview = std::move (audioPreview);          // 前の試聴の声はフェードで消える（素材は裏で鳴り終わってから捨てる）
            if (previewPendingCmd == 1) audioPreview = std::move (previewPending);
            player.preview (audioPreview.get(), audioPreview != nullptr ? audioPreview->gain : 1.0f);
            previewPendingCmd = 0;
        }
        pubLock.exit();
    }

    // ENDLESS: 次の周の頭（1・2・4 周ごと）の 1 拍前になったら、裏のスレッドに引き直しを頼む
    if (running && audioPhrase != nullptr && std::lround (pMode->load()) == 1)
    {
        const double span = audioPhrase->beats() * (double) (1 << juce::jlimit (0, 2, (int) std::lround (pEvery->load())));
        const double nextB = (std::floor (ppq / span + 1.0e-9) + 1.0) * span;
        if (nextB - ppq <= 1.0 + n * pps && std::abs (nextB - lastEvolveAsked) > 1.0e-6)
        {
            lastEvolveAsked = nextB;
            evolveReqPpq = nextB;
        }
    }
    // 飛んだかどうか: テンポが 1 ブロックの中で変わった分（ブロックの半分くらい）までは飛びにしない
    if ((wasRunning && ! running) || (running && wasRunning && std::abs (ppq - expectPpq) > 0.02 + n * pps * 0.6))
    {
        player.killAll();                                       // 止めた・巻き戻した・飛んだ
        lastEvolveAsked = -1.0e9;                               // 同じ周の頭にまた来たら、また引き直す（サイクル）
    }
    wasRunning = running; wasAudition = aud;
    expectPpq = ppq + n * pps;

    float gains[sq::maxLayers];
    // S が立っている層があれば、それ以外は鳴らさない（見えない層の S は無視: 画面を閉じたまま LAYERS が減っても無音にならない）
    const int solo = soloMask.load() & ((1 << juce::jlimit (1, sq::maxLayers, (int) std::lround (pCount->load()))) - 1);
    for (int i = 0; i < sq::maxLayers; ++i) gains[i] = (pMute[i]->load() > 0.5f || (solo != 0 && ((solo >> i) & 1) == 0)) ? 0.0f : dbToGain (pVol[i]->load());
    const float transpose = (float) std::lround (pTranspose->load());
    const int count = juce::jlimit (1, sq::maxLayers, (int) std::lround (pCount->load()));
    masterSm.setTargetValue (dbToGain (pLevel->load()) / std::sqrt (juce::jmax (1.0f, count / 2.0f)));

    auto* outL = buffer.getWritePointer (0);
    auto* outR = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) : nullptr;
    for (int done = 0; done < n; )
    {
        if (incoming != nullptr && done >= swapAt)
        {
            outgoing = std::move (audioPhrase);
            audioPhrase = std::move (incoming);
            player.retarget (audioPhrase.get());
        }
        int m = juce::jmin ((int) bufL.size(), n - done);
        if (incoming != nullptr && swapAt > done) m = juce::jmin (m, swapAt - done);
        std::fill (bufL.begin(), bufL.begin() + m, 0.0f);
        std::fill (bufR.begin(), bufR.begin() + m, 0.0f);
        player.process (bufL.data(), bufR.data(), m, audioPhrase.get(), running, ppq + done * pps, pps, gains, transpose);
        for (int i = 0; i < m; ++i)
        {
            const float g = masterSm.getNextValue();
            outL[done + i] = sq::softClip (bufL[(size_t) i] * g);
            if (outR != nullptr) outR[done + i] = sq::softClip (bufR[(size_t) i] * g);
        }
        done += m;
    }

    if (running && audioPhrase != nullptr)
    {
        const double beats = audioPhrase->beats();
        double b = std::fmod (expectPpq, beats);
        if (b < 0) b += beats;
        playBeat = b;
    }
    else playBeat = -1.0;
}

void ScrapQuiltProcessor::processBlockBypassed (juce::AudioBuffer<float>& b, juce::MidiBuffer&)
{
    b.clear();
    player.stopNow();          // 描かないとフェードが進まないので、すぐ終わらせる（外したときにプチッとしない）
    wasRunning = wasAudition = false;
    playBeat = -1.0;
}

//==============================================================================
juce::File ScrapQuiltProcessor::exportWav()
{
    // 書き出す並び: LOOP = 今のフレーズ 1 周 / ENDLESS = テイク全部（鳴った順、それぞれ 1・2・4 周）
    std::vector<TakeEntry> seq;
    if (endless())
    {
        const juce::ScopedLock sl (stateLock);
        for (auto& t : take) if (t.ph != nullptr && ! t.ph->events.empty()) seq.push_back (t);
    }
    if (seq.empty())
    {
        auto ph = shownPhrase();
        if (ph == nullptr || ph->events.empty()) return {};
        seq.push_back ({ ph, 1 });
    }
    const double fs = hostFs, bpm = lastBpm.load();
    const double pps = bpm / 60.0 / fs;
    int bars = 0;
    long total = 0;
    auto lenOf = [&] (const TakeEntry& t) { return (long) std::lround (t.ph->beats() * t.loops / pps); };
    for (auto& t : seq) { bars += t.ph->bars * t.loops; total += lenOf (t); }
    // 20 分まで: 長すぎるテイク（遅いテンポ）は頭の周から落として、最後の 20 分を書く
    while (seq.size() > 1 && total > (long) (fs * 1200.0)) { bars -= seq.front().ph->bars * seq.front().loops; total -= lenOf (seq.front()); seq.erase (seq.begin()); }
    if (total <= 0 || total > (long) (fs * 1200.0)) return {};

    // 同じ中身をもう一度ドラッグしたら、前のファイルを使い回す（ドラッグのたびにファイルが増えないように）
    juce::String key;
    key << fs << "|" << bpm << "|" << pLevel->load() << "|" << pTranspose->load();
    for (int i = 0; i < sq::maxLayers; ++i) key << "|" << pMute[i]->load() << ":" << pVol[i]->load();
    bool same = key == lastExportKey && lastExportSeq.size() == seq.size() && lastExportFile.existsAsFile();
    for (size_t i = 0; same && i < seq.size(); ++i)
        same = lastExportSeq[i].first.lock() == seq[i].ph && lastExportSeq[i].second == seq[i].loops;
    if (same) return lastExportFile;

    float gains[sq::maxLayers];
    // S が立っている層があれば、それ以外は鳴らさない（見えない層の S は無視: 画面を閉じたまま LAYERS が減っても無音にならない）
    const int solo = soloMask.load() & ((1 << juce::jlimit (1, sq::maxLayers, (int) std::lround (pCount->load()))) - 1);
    for (int i = 0; i < sq::maxLayers; ++i) gains[i] = (pMute[i]->load() > 0.5f || (solo != 0 && ((solo >> i) & 1) == 0)) ? 0.0f : dbToGain (pVol[i]->load());
    const float transpose = (float) std::lround (pTranspose->load());

    auto folder = juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("New Phrase");
    folder.createDirectory();
    auto f = folder.getChildFile (juce::String (seq.size() > 1 || endless() ? "Endless " : "Phrase ") + juce::String (bars) + (bars == 1 ? " bar " : " bars ")
                                  + juce::String (bpm, bpm == std::floor (bpm) ? 0 : 2) + " bpm.wav").getNonexistentSibling();
    std::unique_ptr<juce::OutputStream> os (f.createOutputStream());
    if (os == nullptr) return {};
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (os.get(), fs, 2, 24, {}, 0));
    if (w == nullptr) return {};
    os.release();

    // 最後の 1 周を先に鳴らして捨てる（終わりの余韻が頭に回り込み、ループさせてもつなぎ目が出ない）。
    // そのあと並びを順に鳴らして、少しずつファイルへ書く（長いテイクでもメモリを使わない）
    sq::Player pl;
    pl.prepare (fs);
    std::vector<float> L (1024), R (1024);
    juce::AudioBuffer<float> chunk (2, 1024);
    auto play = [&] (const sq::Phrase* ph, long len, bool write) -> bool
    {
        pl.retarget (ph);
        for (long done = 0; done < len; )
        {
            const int m = (int) juce::jmin (1024L, len - done);
            std::fill (L.begin(), L.end(), 0.0f); std::fill (R.begin(), R.end(), 0.0f);
            pl.process (L.data(), R.data(), m, ph, true, done * pps, pps, gains, transpose);
            if (write)
            {
                const float master = dbToGain (pLevel->load()) / std::sqrt (juce::jmax (1.0f, ph->count / 2.0f));
                for (int i = 0; i < m; ++i)
                {
                    chunk.setSample (0, i, sq::softClip (L[(size_t) i] * master));
                    chunk.setSample (1, i, sq::softClip (R[(size_t) i] * master));
                }
                if (! w->writeFromAudioSampleBuffer (chunk, 0, m)) return false;
            }
            done += m;
        }
        return true;
    };
    const auto& last = seq.back();
    play (last.ph.get(), (long) std::lround (last.ph->beats() / pps), false);
    for (auto& t : seq)
        if (! play (t.ph.get(), (long) std::lround (t.ph->beats() * t.loops / pps), true)) { w.reset(); f.deleteFile(); return {}; }
    w.reset();
    lastExportKey = key;
    lastExportFile = f;
    lastExportSeq.clear();
    for (auto& t : seq) lastExportSeq.push_back ({ t.ph, t.loops });
    return f;
}

//==============================================================================
void ScrapQuiltProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.removeChild (state.getChildWithName ("QUILT"), nullptr);
    juce::ValueTree q ("QUILT");
    auto writeRoll = [] (juce::ValueTree& parent, const Roll& r, const std::array<bool, sq::maxLayers>* h)
    {
        for (int L = 0; L < sq::maxLayers; ++L)
        {
            juce::ValueTree t ("L");
            t.setProperty ("p", r[(size_t) L].path, nullptr);
            t.setProperty ("s", (juce::int64) r[(size_t) L].seed, nullptr);
            if (h != nullptr) t.setProperty ("h", (*h)[(size_t) L], nullptr);
            juce::String m;                                     // 動かした片: 元の tick:ずれ tick:ずれ 秒;...
            for (auto& [k, v] : r[(size_t) L].moves) m << k << ":" << v.dt << ":" << juce::String (v.ds, 5) << ";";
            if (m.isNotEmpty()) t.setProperty ("m", m, nullptr);
            parent.appendChild (t, nullptr);
        }
    };
    {
        const juce::ScopedLock sl (stateLock);
        q.setProperty ("midiSeed", midiSeedBase, nullptr);
        juce::ValueTree pool ("POOL");
        for (auto& p : poolPaths) { juce::ValueTree t ("F"); t.setProperty ("p", p, nullptr); pool.appendChild (t, nullptr); }
        q.appendChild (pool, nullptr);
        juce::ValueTree lay ("LAYERS");
        writeRoll (lay, layers, &holds);
        q.appendChild (lay, nullptr);
        juce::ValueTree ks ("KEEPS");
        for (int i = 0; i < numKeeps; ++i)
        {
            const auto& k = keeps[(size_t) i];
            if (! k.used) continue;
            juce::ValueTree t ("K");
            t.setProperty ("i", i, nullptr);
            juce::String vals;
            for (auto v : k.values) vals << juce::String (v, 6) << " ";
            t.setProperty ("v", vals.trim(), nullptr);
            writeRoll (t, k.roll, nullptr);
            ks.appendChild (t, nullptr);
        }
        q.appendChild (ks, nullptr);
    }
    state.appendChild (q, nullptr);
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, destData);
}

void ScrapQuiltProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType())) return;
    auto tree = juce::ValueTree::fromXml (*xml);
    const auto q = tree.getChildWithName ("QUILT");
    tree.removeChild (q, nullptr);
    apvts.replaceState (tree);
    if (! q.isValid()) { dirty = true; return; }

    auto readRoll = [] (const juce::ValueTree& parent, Roll& r, std::array<bool, sq::maxLayers>* h)
    {
        int L = 0;
        for (int i = 0; i < parent.getNumChildren() && L < sq::maxLayers; ++i)
        {
            const auto t = parent.getChild (i);
            if (! t.hasType ("L")) continue;
            r[(size_t) L].path = t.getProperty ("p", "").toString();
            r[(size_t) L].seed = (uint32_t) (juce::int64) t.getProperty ("s", 1);
            if (h != nullptr) (*h)[(size_t) L] = (bool) t.getProperty ("h", false);
            r[(size_t) L].moves.clear();
            for (auto& item : juce::StringArray::fromTokens (t.getProperty ("m", "").toString(), ";", ""))
            {
                auto f = juce::StringArray::fromTokens (item, ":", "");
                if (f.size() < 3) continue;
                sq::Move mv { f[1].getIntValue(), f[2].getFloatValue() };
                if (! mv.empty()) r[(size_t) L].moves[f[0].getIntValue()] = mv;
            }
            ++L;
        }
    };
    {
        const juce::ScopedLock sl (stateLock);
        failed.clear();
        pendingAssign.clear();
        poolPaths.clear();
        const auto pool = q.getChildWithName ("POOL");
        for (int i = 0; i < pool.getNumChildren(); ++i) poolPaths.addIfNotAlreadyThere (pool.getChild (i).getProperty ("p", "").toString());
        poolPaths.removeEmptyStrings();
        // 1.5.0 で素材は 8 個まで: 前の版の曲で多いときは、層が使っている素材を先に残す
        if (poolPaths.size() > maxPool)
        {
            juce::StringArray keep;
            const auto lays = q.getChildWithName ("LAYERS");
            for (int i = 0; i < lays.getNumChildren() && keep.size() < maxPool; ++i)
            {
                const auto lp = lays.getChild (i).getProperty ("p", "").toString();
                if (lp.isNotEmpty() && poolPaths.contains (lp)) keep.addIfNotAlreadyThere (lp);
            }
            for (auto& p : poolPaths) if (keep.size() < maxPool) keep.addIfNotAlreadyThere (p);
            poolPaths = keep;
        }
        // 同じパスの素材は読み直さずに使う（Logic が状態を入れ直すたびに全部読み直さない）
        for (auto it = loaded.begin(); it != loaded.end(); )
        {
            if (poolPaths.contains (it->first)) ++it;
            else { sampleGrave.push_back (it->second); it = loaded.erase (it); }
        }
        loadQueue.clear();
        for (auto& p : poolPaths) if (loaded.find (p) == loaded.end()) loadQueue.add (p);
        addQueue.clear();
        if (q.hasProperty ("midiSeed")) midiSeedBase = (juce::int64) q.getProperty ("midiSeed");
        readRoll (q.getChildWithName ("LAYERS"), layers, &holds);
        keeps = {};
        const auto ks = q.getChildWithName ("KEEPS");
        for (int i = 0; i < ks.getNumChildren(); ++i)
        {
            const auto t = ks.getChild (i);
            const int idx = (int) t.getProperty ("i", -1);
            if (! juce::isPositiveAndBelow (idx, numKeeps)) continue;
            auto& k = keeps[(size_t) idx];
            k.used = true;
            auto toks = juce::StringArray::fromTokens (t.getProperty ("v", "").toString(), " ", "");
            for (int j = 0; j < (int) k.values.size() && j < toks.size(); ++j) k.values[(size_t) j] = toks[j].getFloatValue();
            readRoll (t, k.roll, nullptr);
        }
        autoMask = 0;
        history.clear();
        history.push_back (layers);
        histPos = 0;
        previewPath = {};
        sendPreview (nullptr, 2);
    }
    dirty = true;
    ++version;
    notify();
}

juce::AudioProcessorEditor* ScrapQuiltProcessor::createEditor() { return new ScrapQuiltEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new ScrapQuiltProcessor(); }
