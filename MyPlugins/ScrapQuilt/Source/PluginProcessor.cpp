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
      juce::Thread ("Scrap Quilt worker"),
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
    for (auto& id : structIds()) apvts.addParameterListener (id, this);
    for (auto& l : layers) l.seed = (uint32_t) rng.nextInt() | 1u;
    midiSeedBase = rng.nextInt64();
    bufL.resize (1024); bufR.resize (1024);
    startThread();
}

ScrapQuiltProcessor::~ScrapQuiltProcessor()
{
    alive->store (false);
    for (auto& id : structIds()) apvts.removeParameterListener (id, this);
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
    v.push_back (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "bars", 1 }, "Bars", juce::StringArray { "1 BAR", "2 BARS", "4 BARS" }, 1));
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
}

sq::Params ScrapQuiltProcessor::currentParams() const
{
    sq::Params p;
    p.count = juce::jlimit (1, sq::maxLayers, (int) std::lround (pCount->load()));
    const int bars = (int) std::lround (apvts.getRawParameterValue ("bars")->load());
    p.bars = bars == 0 ? 1 : (bars == 1 ? 2 : 4);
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
    if (skipped > 0) addMessage ("The scrap bin holds " + juce::String (maxPool) + " sounds - " + juce::String (skipped) + " were left out");
    if (added > 0) ++version;
}

void ScrapQuiltProcessor::removeFromPool (const juce::String& path)
{
    {
        const juce::ScopedLock sl (stateLock);
        poolPaths.removeString (path);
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
        poolPaths.clear(); loadQueue.clear(); failed.clear();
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
            failed.addIfNotAlreadyThere (path);
            message = "Could not read " + juce::File (path).getFileName() + " (silent, too short, or not downloaded)";
        }
        else
        {
            loaded[path] = s;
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
void ScrapQuiltProcessor::rebuild()
{
    sq::LayerPlan plan[sq::maxLayers];
    for (int L = 0; L < sq::maxLayers; ++L)
    {
        auto it = loaded.find (layers[(size_t) L].path);
        plan[L].sample = it != loaded.end() ? it->second : nullptr;
        plan[L].seed = layers[(size_t) L].seed;
    }
    publish (sq::build (plan, currentParams()));
}

void ScrapQuiltProcessor::publish (sq::PhrasePtr ph)
{
    sq::PhrasePtr old;
    {
        const juce::SpinLock::ScopedLockType l (pubLock);
        old = std::move (pending);
        pending = ph;
        hasPending = true;
    }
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
    if (oldPreview != nullptr) sampleGrave.push_back (std::move (oldPreview));   // 鳴り終わるまで持つ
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
        if (next.isNotEmpty()) { loadOne (next); continue; }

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
            idle = loadQueue.isEmpty() && addQueue.isEmpty() && ! dirty.load() && ! building.load() && rollReqPpq.load() < -1.0e8 && recallReq.load() < 0 && ! paramsPending.load();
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
    if (isNonRealtime()) waitForWork();
    if (killReq.exchange (false)) player.killAll();

    // 新しいフレーズを受け取る（取れなければ前のもので鳴らす）
    if (pubLock.tryEnter())
    {
        if (hasPending && retired == nullptr)
        {
            retired = std::move (audioPhrase);
            audioPhrase = std::move (pending);
            hasPending = false;
            player.retarget (audioPhrase.get());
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
    const bool running = playing || aud;
    // 飛んだかどうか: テンポが 1 ブロックの中で変わった分（ブロックの半分くらい）までは飛びにしない
    if ((wasRunning && ! running) || (running && wasRunning && std::abs (ppq - expectPpq) > 0.02 + n * pps * 0.6))
        player.killAll();                                       // 止めた・巻き戻した・飛んだ
    wasRunning = running; wasAudition = aud;
    expectPpq = ppq + n * pps;

    float gains[sq::maxLayers];
    for (int i = 0; i < sq::maxLayers; ++i) gains[i] = pMute[i]->load() > 0.5f ? 0.0f : dbToGain (pVol[i]->load());
    const float transpose = (float) std::lround (pTranspose->load());
    const int count = juce::jlimit (1, sq::maxLayers, (int) std::lround (pCount->load()));
    masterSm.setTargetValue (dbToGain (pLevel->load()) / std::sqrt (juce::jmax (1.0f, count / 2.0f)));

    auto* outL = buffer.getWritePointer (0);
    auto* outR = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) : nullptr;
    for (int done = 0; done < n; )
    {
        const int m = juce::jmin ((int) bufL.size(), n - done);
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
    auto ph = shownPhrase();
    if (ph == nullptr || ph->events.empty()) return {};
    const double fs = hostFs, bpm = lastBpm.load();
    const double pps = bpm / 60.0 / fs;
    const long total = (long) std::lround (ph->beats() / pps);
    if (total <= 0 || total > (long) (fs * 120.0)) return {};

    float gains[sq::maxLayers];
    for (int i = 0; i < sq::maxLayers; ++i) gains[i] = pMute[i]->load() > 0.5f ? 0.0f : dbToGain (pVol[i]->load());
    const float transpose = (float) std::lround (pTranspose->load());
    const float master = dbToGain (pLevel->load()) / std::sqrt (juce::jmax (1.0f, ph->count / 2.0f));

    // 2 周鳴らして 2 周目を残す（1 周目の終わりの余韻が頭に回り込み、つなげてもつなぎ目が出ない）
    juce::AudioBuffer<float> out (2, (int) total);
    out.clear();
    sq::Player pl;
    pl.prepare (fs);
    std::vector<float> L (1024), R (1024);
    for (long done = 0; done < 2 * total; )
    {
        const int m = (int) juce::jmin (1024L, 2 * total - done);
        std::fill (L.begin(), L.end(), 0.0f); std::fill (R.begin(), R.end(), 0.0f);
        pl.process (L.data(), R.data(), m, ph.get(), true, done * pps, pps, gains, transpose);
        for (int i = 0; i < m; ++i)
        {
            const long at = done + i - total;
            if (at < 0) continue;
            out.setSample (0, (int) at, sq::softClip (L[(size_t) i] * master));
            out.setSample (1, (int) at, sq::softClip (R[(size_t) i] * master));
        }
        done += m;
    }

    auto folder = juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("Scrap Quilt");
    folder.createDirectory();
    auto f = folder.getChildFile ("Quilt " + juce::String (ph->bars) + (ph->bars == 1 ? " bar " : " bars ")
                                  + juce::String (bpm, bpm == std::floor (bpm) ? 0 : 2) + " bpm.wav").getNonexistentSibling();
    std::unique_ptr<juce::OutputStream> os (f.createOutputStream());
    if (os == nullptr) return {};
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (os.get(), fs, 2, 24, {}, 0));
    if (w == nullptr) return {};
    os.release();
    if (! w->writeFromAudioSampleBuffer (out, 0, out.getNumSamples())) return {};
    w.reset();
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
            ++L;
        }
    };
    {
        const juce::ScopedLock sl (stateLock);
        failed.clear();
        poolPaths.clear();
        const auto pool = q.getChildWithName ("POOL");
        for (int i = 0; i < pool.getNumChildren(); ++i) poolPaths.addIfNotAlreadyThere (pool.getChild (i).getProperty ("p", "").toString());
        poolPaths.removeEmptyStrings();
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
