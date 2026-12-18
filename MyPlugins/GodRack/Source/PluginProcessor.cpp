#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
    constexpr const char* selfCode = "Gdrk";
    constexpr const char* selfManu = "Mypl";
    constexpr uint32_t echoMs = 300;     // こちらが入れた値の知らせが返ってくるまでの猶予
    constexpr double hitWindowMs = 600;  // ジェスチャーのないプラグイン: この間に 3 回動いたら人が動かした
    thread_local bool applyingFromHost = false;

    juce::String macroId (int m) { return "macro" + juce::String (m + 1); }
    juce::String autoId (int k) { return "auto" + juce::String (k + 1).paddedLeft ('0', 3); }
    juce::String freeName (int k) { return juce::String::fromUTF8 ("（空き ") + juce::String (k + 1) + juce::String::fromUTF8 ("）"); }
}

GodRackProcessor::GodRackProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "GODRACK", createLayout())
{
    formats.addFormat (std::make_unique<juce::AudioUnitPluginFormat>());
    for (int m = 0; m < gr::numMacros; ++m) { macros[m] = dynamic_cast<gr::NamedParam*> (apvts.getParameter (macroId (m))); lastMacro[m] = -1.0f; }
    for (int k = 0; k < gr::numAuto; ++k) { autos[k] = dynamic_cast<gr::NamedParam*> (apvts.getParameter (autoId (k))); lastAuto[k] = -1.0f; laneHostMs[k] = 0; }
    autoOnParam = apvts.getRawParameterValue ("autoOn");
    myPresets.exclude ("autoOn");
    startTimerHz (10);
}

GodRackProcessor::~GodRackProcessor()
{
    *aliveFlag = false;
    stopTimer();
    cancelPendingUpdate();
    std::vector<std::unique_ptr<gr::Slot>> old;
    {
        const juce::ScopedLock s1 (stateLock);
        const juce::ScopedLock s2 (hostLock);
        old.swap (slots);
    }
    for (auto& s : old)
        if (s->inst != nullptr) { s->inst->removeListener (this); s->inst->releaseResources(); }
}

juce::AudioProcessorValueTreeState::ParameterLayout GodRackProcessor::createLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> ps;
    for (int m = 0; m < gr::numMacros; ++m)
        ps.push_back (std::make_unique<gr::NamedParam> (macroId (m), "M" + juce::String (m + 1), 1));
    ps.push_back (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "autoOn", 1 }, "AUTO Assign", true));
    for (int k = 0; k < gr::numAuto; ++k)
        ps.push_back (std::make_unique<gr::NamedParam> (autoId (k), freeName (k), 1));
    ps.push_back (myp::GainMatch::makeParameter());
    ps.push_back (plink::makeGroupParameter (1));
    return { ps.begin(), ps.end() };
}

bool GodRackProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in = layouts.getMainInputChannelSet(), out = layouts.getMainOutputChannelSet();
    if (in != out) return false;
    return out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
}

void GodRackProcessor::updateTrackProperties (const TrackProperties& tp)
{
    if (! tp.name.has_value()) return;
    link.setTrackName (*tp.name);
    gainMatch.setTrackName (*tp.name);
    const juce::ScopedLock sl (nameLock);
    track = *tp.name;
}

// ───────────────────────── 準備 ─────────────────────────

void GodRackProcessor::prepareInstance (juce::AudioPluginInstance& p)
{
    // メインの入出力をステレオに（できなければプラグインの最初の形のまま）、それ以外のバスは切る
    auto l = p.getBusesLayout();
    for (int i = 0; i < l.inputBuses.size(); ++i)
        l.inputBuses.getReference (i) = i == 0 ? juce::AudioChannelSet::stereo() : juce::AudioChannelSet::disabled();
    for (int i = 0; i < l.outputBuses.size(); ++i)
        l.outputBuses.getReference (i) = i == 0 ? juce::AudioChannelSet::stereo() : juce::AudioChannelSet::disabled();
    if (p.checkBusesLayoutSupported (l)) p.setBusesLayout (l);
    p.setRateAndBufferSizeDetails (rate, maxBlock);
    p.prepareToPlay (rate, maxBlock);
}

// 大きい確保（リング 1 MB など）。音のスレッドがまだこのスロットを使っていない時・止まっている時に
void GodRackProcessor::allocSlot (gr::Slot& s, juce::AudioPluginInstance* p, int maxBlock)
{
    s.ins = p != nullptr ? p->getTotalNumInputChannels() : 2;
    s.outs = p != nullptr ? p->getTotalNumOutputChannels() : 2;
    s.buf.setSize (juce::jmax (2, s.ins, s.outs), maxBlock, false, true, false);
    if (s.ring.getNumSamples() != ringSize) s.ring.setSize (2, ringSize, false, true, false);
    s.ring.clear();
    s.ringPos = 0;
    const int n = p != nullptr ? p->getParameters().size() : 0;
    if (n != s.numParams || s.lastSet == nullptr)
    {
        s.lastSet.reset (new std::atomic<float>[(size_t) juce::jmax (1, n)]);
        s.lastSetMs.reset (new std::atomic<uint32_t>[(size_t) juce::jmax (1, n)]);
        for (int i = 0; i < juce::jmax (1, n); ++i) { s.lastSet[(size_t) i] = -10.0f; s.lastSetMs[(size_t) i] = 0; }
        s.numParams = n;
    }
}

void GodRackProcessor::prepareSlotLocked (gr::Slot& s)
{
    allocSlot (s, s.inst.get(), maxBlock);
    s.fade = s.bypass.load() ? 0.0f : 1.0f;
    s.warm = 0;
    s.latency = s.inst != nullptr ? s.inst->getLatencySamples() : 0;
}

void GodRackProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    rate = sampleRate;
    maxBlock = juce::jmax (64, samplesPerBlock);
    io.setSize (2, maxBlock, false, true, false);
    dry.setSize (2, maxBlock, false, true, false);
    mainRing.setSize (2, ringSize, false, true, false);
    mainRing.clear();
    mainPos = 0;
    noMidi.ensureSize (256);
    gainMatch.prepare (sampleRate, juce::jmax (1, getTotalNumOutputChannels()), samplesPerBlock);
    {
        const juce::ScopedLock sl (hostLock);
        for (auto& s : slots)
            if (s->inst != nullptr) { prepareInstance (*s->inst); prepareSlotLocked (*s); }
    }
    for (int m = 0; m < gr::numMacros; ++m) lastMacro[m] = macros[m]->get();   // 中のつまみは保存した位置のまま（MACRO で上書きしない）
    for (int k = 0; k < gr::numAuto; ++k) lastAuto[k] = -1.0f;
    updateLatency();
}

void GodRackProcessor::releaseResources()
{
    const juce::ScopedLock sl (hostLock);
    for (auto& s : slots)
        if (s->inst != nullptr) s->inst->releaseResources();
}

// ───────────────────────── 音 ─────────────────────────

void GodRackProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    const int nIn = getTotalNumInputChannels(), nOut = getTotalNumOutputChannels();
    for (int c = nIn; c < nOut; ++c) buffer.clear (c, 0, n);
    if (! hostBypass) gainMatch.measureInput (buffer, juce::jmax (1, nIn));   // BYPASS 中は比べないので測らない
    writeMainRing (buffer);

    const juce::ScopedTryLock tl (hostLock);
    if (! tl.isLocked())   // 入れ替えの最中（一瞬だけ、申告した遅れぶん遅らせた素通り）
    {
        passDelayed (buffer);
        if (! hostBypass) gainMatch.process (buffer, juce::jmin (nOut, 2), getLatencySamples(), 0.0f);
        return;
    }

    // ラックのつまみ → 中のつまみ
    applyingFromHost = true;
    auto setInner = [this] (int uid, int idx, float v)
    {
        for (auto& s : slots)
            if (s->uid == uid)
            {
                if (s->inst == nullptr || idx < 0 || idx >= s->numParams) return false;
                if (auto* prm = s->inst->getParameters()[idx])
                {
                    prm->setValue (juce::jlimit (0.0f, 1.0f, v));
                    s->lastSet[(size_t) idx] = v;
                    s->lastSetMs[(size_t) idx] = juce::Time::getMillisecondCounter();
                }
                return true;
            }
        return false;
    };
    for (int m = 0; m < gr::numMacros; ++m)
    {
        const float v = macros[m]->get();
        if (std::abs (v - lastMacro[m].load()) < 1.0e-6f) continue;
        bool any = false, all = true;
        for (auto& t : targets[m])
            if (const int uid = t.uid.load(); uid >= 0)
            {
                any = true;
                const float lo = t.lo.load(), hi = t.hi.load();
                all = setInner (uid, t.idx.load(), lo + (hi - lo) * v) && all;
            }
        if (! any || all) lastMacro[m] = v;   // 読み込み中のプラグインがあれば、読めてから入れ直す
    }
    for (int k = 0; k < gr::numAuto; ++k)
    {
        const int uid = autoMaps[k].uid.load();
        if (uid < 0) continue;
        const float v = autos[k]->get();
        if (std::abs (v - lastAuto[k].load()) < 1.0e-6f) continue;
        if (setInner (uid, autoMaps[k].idx.load(), v)) { lastAuto[k] = v; laneHostMs[k] = juce::Time::getMillisecondCounter(); }
    }

    const float fadeStep = (float) (1.0 / (0.02 * rate));
    const int mono = nIn < 2;
    for (int start = 0; start < n; start += maxBlock)
    {
        const int k = juce::jmin (maxBlock, n - start);
        io.copyFrom (0, 0, buffer, 0, start, k);
        io.copyFrom (1, 0, buffer, mono ? 0 : 1, start, k);

        for (auto& sp : slots)
        {
            auto& s = *sp;
            if (s.inst == nullptr) continue;   // 読み込み中・見つからない → 素通り
            if (s.inst->getPlayHead() != getPlayHead()) s.inst->setPlayHead (getPlayHead());   // テンポ・曲の位置を中へ

            // 遅れ合わせの素通り（BYPASS でも全体の遅れが変わらないように）
            const int lat = juce::jlimit (0, ringSize - maxBlock - 1, s.latency.load());
            constexpr int mask = ringSize - 1;
            for (int c = 0; c < 2; ++c)
            {
                auto* r = s.ring.getWritePointer (c);
                const auto* x = io.getReadPointer (c);
                auto* d = dry.getWritePointer (c);
                for (int i = 0; i < k; ++i)
                {
                    r[(s.ringPos + i) & mask] = x[i];
                    d[i] = r[(s.ringPos + i - lat) & mask];
                }
            }
            s.ringPos = (s.ringPos + k) & mask;

            const bool warming = s.warm > 0;   // 入れた直後・戻した直後: 中を回して温めている間は素通りを出す
            const float target = (s.bypass.load() || warming) ? 0.0f : 1.0f;
            if (s.fade <= 0.0f && target <= 0.0f && ! warming)
            {
                io.copyFrom (0, 0, dry, 0, 0, k);
                io.copyFrom (1, 0, dry, 1, 0, k);
                if (s.drain > 0)
                {
                    s.buf.clear();
                    juce::AudioBuffer<float> view (s.buf.getArrayOfWritePointers(), juce::jmax (1, s.ins, s.outs), k);
                    noMidi.clear();
                    s.inst->processBlock (view, noMidi);
                    s.drain -= k;
                }
            }
            else
            {
                for (int c = 0; c < s.buf.getNumChannels(); ++c)
                {
                    if (c < 2 && c < s.ins) s.buf.copyFrom (c, 0, io, c, 0, k);
                    else s.buf.clear (c, 0, k);
                }
                if (s.ins == 1) s.buf.addFrom (0, 0, io, 1, 0, k), s.buf.applyGain (0, 0, k, 0.5f);
                juce::AudioBuffer<float> view (s.buf.getArrayOfWritePointers(), juce::jmax (1, s.ins, s.outs), k);
                noMidi.clear();
                s.inst->processBlock (view, noMidi);

                const auto* wl = s.buf.getReadPointer (0);
                const auto* wr = s.buf.getReadPointer (s.outs > 1 ? 1 : 0);
                auto* ol = io.getWritePointer (0);
                auto* orr = io.getWritePointer (1);
                const auto* dl = dry.getReadPointer (0);
                const auto* dr = dry.getReadPointer (1);
                float g = s.fade;
                for (int i = 0; i < k; ++i)
                {
                    g = target > g ? juce::jmin (target, g + fadeStep) : juce::jmax (target, g - fadeStep);
                    float l = wl[i], r = wr[i];
                    if (! std::isfinite (l) || std::abs (l) > 64.0f) l = 0.0f;   // 中のプラグインが壊れた値（+36 dBFS 超え・NaN）を出しても先へ流さない
                    if (! std::isfinite (r) || std::abs (r) > 64.0f) r = 0.0f;
                    ol[i] = dl[i] + g * (l - dl[i]);
                    orr[i] = dr[i] + g * (r - dr[i]);
                }
                if (g <= 0.0f && s.fade > 0.0f && target <= 0.0f && ! warming)
                    s.drain = (int) (rate * juce::jlimit (2.0, 10.0, s.tail.load() + 0.5));   // 絞りきった → 空にし始める
                s.fade = g;
                if (warming) s.warm -= k;
            }
            const float pk = juce::jmax (io.getMagnitude (0, 0, k), io.getMagnitude (1, 0, k));
            s.meter = juce::jmax (pk, s.meter.load() * 0.9f);
        }

        if (nOut >= 2)
        {
            buffer.copyFrom (0, start, io, 0, 0, k);
            buffer.copyFrom (1, start, io, 1, 0, k);
        }
        else if (nOut == 1)
        {
            buffer.copyFrom (0, start, io.getReadPointer (0), k, 0.5f);
            buffer.addFrom (0, start, io.getReadPointer (1), k, 0.5f);
        }
    }
    applyingFromHost = false;

    bool anyOn = false;   // 全部 BYPASS・空なら比べる元がないので GAIN MATCH は効かせない
    for (auto& sp : slots) anyOn = anyOn || (sp->inst != nullptr && ! sp->bypass.load());
    if (! hostBypass) gainMatch.process (buffer, juce::jmin (nOut, 2), getLatencySamples(), anyOn ? 1.0f : 0.0f);
}

void GodRackProcessor::writeMainRing (const juce::AudioBuffer<float>& b)
{
    const int n = b.getNumSamples(), ch = juce::jmin (2, b.getNumChannels());
    if (mainRing.getNumSamples() != ringSize || ch == 0) return;
    constexpr int mask = ringSize - 1;
    for (int c = 0; c < 2; ++c)
    {
        const auto* x = b.getReadPointer (juce::jmin (c, ch - 1));
        auto* r = mainRing.getWritePointer (c);
        for (int i = 0; i < n; ++i) r[(mainPos + i) & mask] = x[i];
    }
    mainPos = (mainPos + n) & mask;
}

void GodRackProcessor::passDelayed (juce::AudioBuffer<float>& b)
{
    const int n = b.getNumSamples();
    if (mainRing.getNumSamples() != ringSize) return;
    constexpr int mask = ringSize - 1;
    const int lat = juce::jlimit (0, ringSize - n - 1, getLatencySamples());
    const int start = mainPos - n - lat;   // writeMainRing の後に呼ぶ
    const int outCh = b.getNumChannels();
    for (int c = 0; c < outCh && c < 2; ++c)
    {
        auto* y = b.getWritePointer (c);
        const auto* r = mainRing.getReadPointer (c);
        for (int i = 0; i < n; ++i) y[i] = outCh == 1 ? 0.5f * (r[(start + i) & mask] + mainRing.getReadPointer (1)[(start + i) & mask])
                                                      : r[(start + i) & mask];
    }
}

// Logic 側でラックごと BYPASS したとき: 遅れを合わせた素通り
void GodRackProcessor::processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    // 中を止めると、戻したときに BYPASS 前の古い音が鳴るので、中はふだんどおり回して出口だけ素通りにする
    hostBypass = true;
    processBlock (buffer, midi);
    hostBypass = false;
    passDelayed (buffer);   // processBlock が入口を mainRing に書いている
}

// ───────────────────────── 中のエフェクトの出し入れ ─────────────────────────

std::vector<gr::AuEntry> GodRackProcessor::scanEffects() const { return gr::listAuEffects (selfCode, selfManu); }

gr::Slot* GodRackProcessor::slotByUid (int uid) const
{
    for (auto& s : slots) if (s->uid == uid) return s.get();
    return nullptr;
}

gr::Slot* GodRackProcessor::slotFor (juce::AudioProcessor* p) const
{
    for (auto& s : slots) if (s->inst.get() == p) return s.get();
    return nullptr;
}

juce::String GodRackProcessor::slotName (const gr::Slot& s) const
{
    return s.desc.name.isNotEmpty() ? s.desc.name : (s.inst != nullptr ? s.inst->getName() : juce::String ("?"));
}

static juce::PluginDescription descFor (const gr::AuEntry& e)
{
    juce::PluginDescription d;
    d.name = juce::String::fromUTF8 (e.name.c_str());
    d.descriptiveName = d.name;
    d.manufacturerName = juce::String::fromUTF8 (e.manufacturer.c_str());
    d.pluginFormatName = "AudioUnit";
    d.fileOrIdentifier = juce::String::fromUTF8 (e.identifier.c_str());
    d.category = "Effect";
    d.isInstrument = false;
    return d;
}

void GodRackProcessor::addPlugin (const gr::AuEntry& e, int insertAt)
{
    jassert (juce::MessageManager::existsAndIsCurrentThread());
    if ((int) slots.size() >= gr::maxSlots) return;
    auto s = std::make_unique<gr::Slot>();
    s->uid = nextUid++;
    s->desc = descFor (e);
    s->loading = true;
    s->open = true;   // 入れたらすぐ画面を開く
    const int uid = s->uid;
    {
        const juce::ScopedLock s1 (stateLock);
        const juce::ScopedLock s2 (hostLock);
        const int at = insertAt < 0 || insertAt > (int) slots.size() ? (int) slots.size() : insertAt;
        slots.insert (slots.begin() + at, std::move (s));
    }
    notifyChanged();
    loadInto (uid, slotByUid (uid)->desc, nullptr);
}

void GodRackProcessor::loadInto (int uid, const juce::PluginDescription& d, std::unique_ptr<juce::XmlElement> pstate)
{
    std::shared_ptr<juce::XmlElement> keep (pstate.release());
    auto alive = aliveFlag;
    formats.createPluginInstanceAsync (d, rate, maxBlock,
        [this, alive, uid, keep] (std::unique_ptr<juce::AudioPluginInstance> inst, const juce::String& err)
        {
            if (! *alive) return;
            auto* s = slotByUid (uid);
            if (s == nullptr) return;   // 読み込んでいる間に外された
            s->loading = false;
            if (inst == nullptr)
            {
                s->error = err.isNotEmpty() ? err : juce::String ("could not open");
                notifyChanged();
                return;   // savedXml は残す（この Mac にないプラグインでも、保存し直して消えないように）
            }
            prepareInstance (*inst);
            allocSlot (*s, inst.get(), maxBlock);   // 音のスレッドは inst が入るまでこのスロットに触らない
            if (keep != nullptr)
            {
                juce::MemoryBlock mb;
                if (mb.fromBase64Encoding (keep->getAllSubText().trim()) && mb.getSize() > 0)
                    inst->setStateInformation (mb.getData(), (int) mb.getSize());
            }
            {
                const juce::ScopedLock s1 (stateLock);
                const juce::ScopedLock s2 (hostLock);
                s->inst = std::move (inst);
                s->error.clear();
                s->savedXml.reset();
                s->latency = s->inst->getLatencySamples();
                s->fade = 0.0f;                                        // 素通りから
                s->warm = s->bypass.load() ? 0 : s->latency.load() + 256;   // 温まってからフェードで入る
            }
            if (s->inst->getPlayHead() == nullptr) s->inst->setPlayHead (getPlayHead());
            s->inst->addListener (this);
            resolveTargets (*s);
            updateLatency();
            refreshNames();
            notifyChanged();
        });
}

void GodRackProcessor::removeSlot (int index)
{
    auto* sp = slot (index);
    if (sp == nullptr || sp->removing.load()) return;
    const int uid = sp->uid;
    if (sp->inst != nullptr && sp->fade > 0.0f)
    {
        // 20 ms で絞ってから外す（その場で外すとプチッと鳴る）
        sp->removing = true;
        sp->bypass = true;
        auto alive = aliveFlag;
        juce::Timer::callAfterDelay (60, [this, alive, uid] { if (*alive) reallyRemove (uid); });
        return;
    }
    reallyRemove (uid);
}

void GodRackProcessor::reallyRemove (int uid)
{
    int index = -1;
    for (int i = 0; i < (int) slots.size(); ++i) if (slots[(size_t) i]->uid == uid) index = i;
    if (index < 0) return;
    rackListeners.call ([uid] (Listener& l) { l.rackAboutToChange (uid); });   // 画面が中の画面を消す
    std::unique_ptr<gr::Slot> old;
    {
        const juce::ScopedLock s1 (stateLock);
        const juce::ScopedLock s2 (hostLock);
        old = std::move (slots[(size_t) index]);
        slots.erase (slots.begin() + index);
    }
    if (old->inst != nullptr) { old->inst->removeListener (this); old->inst->releaseResources(); }
    old.reset();
    forgetUid (uid);
    updateLatency();
    refreshNames();
    notifyChanged();
}

void GodRackProcessor::replacePlugin (int index, const gr::AuEntry& e)
{
    if (slot (index) == nullptr) return;
    addPlugin (e, index + 1);   // 新しいものを隣に入れてから、古いものを絞って外す
    removeSlot (index);
}

void GodRackProcessor::moveSlot (int index, int delta)
{
    const int to = index + delta;
    if (slot (index) == nullptr || slot (to) == nullptr) return;
    {
        const juce::ScopedLock s1 (stateLock);
        const juce::ScopedLock s2 (hostLock);
        std::swap (slots[(size_t) index], slots[(size_t) to]);
    }
    notifyChanged();
}

void GodRackProcessor::setBypass (int index, bool b)
{
    auto* s = slot (index);
    if (s == nullptr || s->removing.load()) return;
    if (! b && s->inst != nullptr)
    {
        const juce::ScopedLock sl (hostLock);
        if (s->fade <= 0.0f)
        {
            // BYPASS の間に中に残っていた古い音（エコーの残りなど）を消し、温めてからフェードで戻す
            s->inst->reset();
            s->drain = 0;
            s->warm = s->latency.load() + 256;
        }
        s->bypass = false;
    }
    else s->bypass = b;
    notifyChanged();
}

void GodRackProcessor::updateLatency()
{
    int sum = 0;
    double tail = 0.0;
    // 画面のスレッドだけがスロットの一覧を変えるので、ここではロックを取らない（音を止めない）
    for (auto& s : slots)
        if (s->inst != nullptr)
        {
            s->latency = s->inst->getLatencySamples();
            sum += juce::jlimit (0, ringSize - maxBlock - 1, s->latency.load());
            s->tail = s->inst->getTailLengthSeconds();
            tail += s->tail.load();
        }
    tailSeconds = juce::jmin (60.0, tail);
    if (sum != getLatencySamples())
    {
        setLatencySamples (sum);
        updateHostDisplay (ChangeDetails().withLatencyChanged (true));
    }
}

// ───────────────────────── 中のプラグインからの知らせ ─────────────────────────

GodRackProcessor::Touch* GodRackProcessor::touchOf (juce::AudioProcessor* p, int idx)
{
    for (auto& t : touches) if (t.p == p && t.idx == idx) return &t;
    return nullptr;
}

bool GodRackProcessor::isMacroTarget (int uid, int idx) const
{
    for (int m = 0; m < gr::numMacros; ++m)
        for (auto& t : targets[m]) if (t.uid.load() == uid && t.idx.load() == idx) return true;
    return false;
}

void GodRackProcessor::audioProcessorParameterChanged (juce::AudioProcessor* p, int index, float v)
{
    if (applyingFromHost) return;   // ラックのつまみから入れた値（同じスレッドで返ってきた）
    if (auto* s = slotFor (p)) touched (*s, index, v, 0);
}

void GodRackProcessor::audioProcessorParameterChangeGestureBegin (juce::AudioProcessor* p, int index)
{
    if (auto* s = slotFor (p)) touched (*s, index, p->getParameters()[index] != nullptr ? p->getParameters()[index]->getValue() : 0.0f, 1);
}

void GodRackProcessor::audioProcessorParameterChangeGestureEnd (juce::AudioProcessor* p, int index)
{
    if (auto* s = slotFor (p)) touched (*s, index, 0.0f, 2);
}

void GodRackProcessor::audioProcessorChanged (juce::AudioProcessor*, const ChangeDetails& d)
{
    if (d.latencyChanged) latencyDirty = true;
}

int GodRackProcessor::findAuto (int uid, int idx) const
{
    for (int k = 0; k < gr::numAuto; ++k)
        if (autoMaps[k].uid.load() == uid && autoMaps[k].idx.load() == idx) return k;
    return -1;
}

juce::String GodRackProcessor::paramNameOf (const gr::Slot& s, int idx) const
{
    if (s.inst == nullptr || idx < 0 || idx >= s.inst->getParameters().size()) return {};
    return s.inst->getParameters()[idx]->getName (64);
}

int GodRackProcessor::assignAuto (gr::Slot& s, int idx)
{
    for (int k = 0; k < gr::numAuto; ++k)
        if (autoMaps[k].uid.load() < 0)
        {
            autoMaps[k].pname = paramNameOf (s, idx);
            autoMaps[k].idx = idx;
            autoMaps[k].uid = s.uid;
            const float v = s.inst->getParameters()[idx]->getValue();
            lastAuto[k] = v;
            autos[k]->setValueNotifyingHost (v);
            namesDirty = true;
            return k;
        }
    return -1;   // 128 個ぜんぶ使っている
}

void GodRackProcessor::touched (gr::Slot& s, int idx, float v, int kind)
{
    if (s.inst == nullptr || idx < 0 || idx >= s.numParams) return;
    const juce::ScopedLock sl (mapLock);
    auto* p = s.inst.get();

    if (kind == 2)
    {
        for (auto& t : touches) if (t.p == p && t.idx == idx) t = {};
        if (const int k = findAuto (s.uid, idx); k >= 0) autos[k]->endChangeGesture();
        return;
    }

    auto* touch = touchOf (p, idx);
    const bool grabbed = kind == 1 || touch != nullptr;
    if (kind == 0 && touch != nullptr && touch->noAuto) return;   // LEARN でつないだ時のつかみ
    if (kind == 0 && ! grabbed)
    {
        // こちらが入れた値の知らせ（遅れて別のスレッドで返ってくる）は人の操作ではない
        const uint32_t since = juce::Time::getMillisecondCounter() - s.lastSetMs[(size_t) idx].load();
        if (since < echoMs || std::abs (v - s.lastSet[(size_t) idx].load()) < 1.0e-5f) return;
    }
    if (kind == 1 && touch == nullptr)
        for (auto& t : touches) if (t.p == nullptr) { t = { p, idx, false }; touch = &t; break; }

    // LEARN 中なら、そのつまみを MACRO につなぐ
    if (const int m = learnMacro.load(); m >= 0)
    {
        bool dup = false;
        for (auto& t : targets[m]) dup = dup || (t.uid.load() == s.uid && t.idx.load() == idx);
        if (! dup)
            for (auto& t : targets[m])
                if (t.uid.load() < 0)
                {
                    t.pname = paramNameOf (s, idx);
                    t.lo = 0.0f; t.hi = 1.0f;
                    t.idx = idx; t.uid = s.uid;
                    break;
                }
        learnMacro = -1;
        if (touch != nullptr) touch->noAuto = true;
        lastMacro[m] = -1.0f;
        // MACRO を今のつまみの位置に合わせる（つないだとたんに音が飛ばないように）
        macros[m]->setValueNotifyingHost (s.inst->getParameters()[idx]->getValue());
        lastMacro[m] = macros[m]->get();
        namesDirty = true;
        return;
    }

    int k = findAuto (s.uid, idx);
    if (k < 0)
    {
        if (! autoAssignOn() || isMacroTarget (s.uid, idx)) return;   // MACRO が動かしているつまみには別の欄を作らない
        if (kind == 0 && ! grabbed)
        {
            // ジェスチャーを送らないプラグイン: 同じつまみが短い間に 3 回動いたら割り当てる
            const double now = juce::Time::getMillisecondCounterHiRes();
            Hit* h = nullptr;
            for (auto& x : hits) if (x.p == p && x.idx == idx) h = &x;
            if (h == nullptr) { Hit* oldest = &hits[0]; for (auto& x : hits) if (x.t < oldest->t) oldest = &x; h = oldest; *h = { p, idx, 0, now }; }
            if (now - h->t > hitWindowMs) { h->count = 0; h->t = now; }
            if (++h->count < 3) return;
            *h = {};
        }
        k = assignAuto (s, idx);
        if (k < 0) return;
        if (kind == 1) autos[k]->beginChangeGesture();
        return;
    }

    if (kind == 1) { autos[k]->beginChangeGesture(); return; }
    // つかんでいないのに来た値で、Logic のオートメーションがこの欄を 1.5 秒以内に動かしている → こちらが入れた値の知らせ
    if (! grabbed && juce::Time::getMillisecondCounter() - laneHostMs[k].load() < 1500) return;
    lastAuto[k] = v;
    autos[k]->setValueNotifyingHost (v);   // Logic が Latch / Touch なら、これがそのままオートメーションになる
}

void GodRackProcessor::forgetUid (int uid)
{
    const juce::ScopedLock sl (mapLock);
    for (int m = 0; m < gr::numMacros; ++m)
        for (auto& t : targets[m])
            if (t.uid.load() == uid) { t.uid = -1; t.idx = -1; t.pname.clear(); }
    for (int k = 0; k < gr::numAuto; ++k)
        if (autoMaps[k].uid.load() == uid) { autoMaps[k].uid = -1; autoMaps[k].idx = -1; autoMaps[k].pname.clear(); }
    namesDirty = true;
}

// 保存してあった番号が、読み込んだプラグインの今の番号と合っているか（名前で確かめ、違えば名前で探す）
void GodRackProcessor::resolveTargets (gr::Slot& s)
{
    const juce::ScopedLock sl (mapLock);
    auto fix = [&] (std::atomic<int>& idx, const juce::String& name)
    {
        if (name.isEmpty()) return;
        const auto& params = s.inst->getParameters();
        const int i = idx.load();
        if (i >= 0 && i < params.size() && params[i]->getName (64) == name) return;
        for (int j = 0; j < params.size(); ++j)
            if (params[j]->getName (64) == name) { idx = j; return; }
    };
    for (int m = 0; m < gr::numMacros; ++m)
        for (auto& t : targets[m])
            if (t.uid.load() == s.uid) { fix (t.idx, t.pname); lastMacro[m] = macros[m]->get(); }   // 保存した中の位置のまま
    for (int k = 0; k < gr::numAuto; ++k)
        if (autoMaps[k].uid.load() == s.uid) { fix (autoMaps[k].idx, autoMaps[k].pname); lastAuto[k] = -1.0f; laneHostMs[k] = 0; }
}

// ───────────────────────── 名前（Logic のオートメーション欄） ─────────────────────────

void GodRackProcessor::refreshNames()
{
    bool changed = false;
    {
        const juce::ScopedLock sl (mapLock);
        for (int m = 0; m < gr::numMacros; ++m)
        {
            juce::String n = "M" + juce::String (m + 1);
            if (macroNames[m].isNotEmpty()) n << " " << macroNames[m];
            else
                for (auto& t : targets[m])
                    if (t.uid.load() >= 0) { n << " " << t.pname; break; }
            changed = macros[m]->setShownName (n) || changed;
        }
        for (int k = 0; k < gr::numAuto; ++k)
        {
            juce::String n = freeName (k);
            if (autoMaps[k].uid.load() >= 0)
                if (auto* s = slotByUid (autoMaps[k].uid.load())) n = slotName (*s) + ": " + autoMaps[k].pname;
            changed = autos[k]->setShownName (n) || changed;
        }
    }
    namesDirty = false;
    if (changed) updateHostDisplay (ChangeDetails().withParameterInfoChanged (true));
}

void GodRackProcessor::timerCallback()
{
    if (namesDirty.load()) refreshNames();
    if (latencyDirty.exchange (false)) updateLatency();
}

int GodRackProcessor::numMacroTargets (int m) const
{
    int n = 0;
    for (auto& t : targets[m]) n += t.uid.load() >= 0 ? 1 : 0;
    return n;
}

juce::String GodRackProcessor::macroTargetText (int m, int t) const
{
    const auto& x = targets[m][t];
    if (x.uid.load() < 0) return {};
    auto* s = slotByUid (x.uid.load());
    return (s != nullptr ? slotName (*s) : juce::String ("?")) + ": " + x.pname
         + "  (" + juce::String (juce::roundToInt (x.lo.load() * 100)) + "% -> " + juce::String (juce::roundToInt (x.hi.load() * 100)) + "%)";
}

void GodRackProcessor::macroTargetRangeFromCurrent (int m, int t, bool setHigh)
{
    auto& x = targets[m][t];
    auto* s = slotByUid (x.uid.load());
    if (s == nullptr || s->inst == nullptr || x.idx.load() < 0 || x.idx.load() >= s->numParams) return;
    const float v = s->inst->getParameters()[x.idx.load()]->getValue();
    (setHigh ? x.hi : x.lo) = v;
    lastMacro[m] = -1.0f;
}

void GodRackProcessor::invertMacroTarget (int m, int t)
{
    auto& x = targets[m][t];
    const float lo = x.lo.load();
    x.lo = x.hi.load(); x.hi = lo;
    lastMacro[m] = -1.0f;
}

void GodRackProcessor::removeMacroTarget (int m, int t)
{
    const juce::ScopedLock sl (mapLock);
    targets[m][t].uid = -1; targets[m][t].idx = -1; targets[m][t].pname.clear();
    namesDirty = true;
}

void GodRackProcessor::clearMacro (int m)
{
    for (int t = 0; t < gr::macroTargets; ++t) removeMacroTarget (m, t);
    macroNames[m].clear();
    refreshNames();
}

int GodRackProcessor::numAutoUsed() const
{
    int n = 0;
    for (auto& a : autoMaps) n += a.uid.load() >= 0 ? 1 : 0;
    return n;
}

juce::String GodRackProcessor::autoText (int k) const
{
    return autoMaps[k].uid.load() >= 0 ? autos[k]->getName (128) : juce::String();
}

void GodRackProcessor::clearAuto (int k)
{
    {
        const juce::ScopedLock sl (mapLock);
        autoMaps[k].uid = -1; autoMaps[k].idx = -1; autoMaps[k].pname.clear();
    }
    refreshNames();
}

void GodRackProcessor::clearAllAuto()
{
    {
        const juce::ScopedLock sl (mapLock);
        for (auto& a : autoMaps) { a.uid = -1; a.idx = -1; a.pname.clear(); }
    }
    refreshNames();
}

// ───────────────────────── 保存 ─────────────────────────

std::unique_ptr<juce::XmlElement> GodRackProcessor::rackToXml (bool forPreset) const
{
    auto x = std::make_unique<juce::XmlElement> ("RACK");
    x->setAttribute ("nextUid", nextUid);
    x->setAttribute ("width", editorWidth);
    x->setAttribute ("fitScreen", fitScreen);
    {
        const juce::ScopedLock sl (stateLock);
        for (auto& s : slots)
        {
            auto* e = x->createNewChildElement ("SLOT");
            e->setAttribute ("uid", s->uid);
            e->setAttribute ("open", s->open);
            e->setAttribute ("bypass", s->bypass.load());
            if (s->inst != nullptr)
            {
                e->createNewChildElement ("PLUGIN")->addChildElement (s->desc.createXml().release());
                juce::MemoryBlock mb;
                s->inst->getStateInformation (mb);
                e->createNewChildElement ("PSTATE")->addTextElement (mb.toBase64Encoding());
            }
            else if (s->savedXml != nullptr)
            {
                for (auto* c : s->savedXml->getChildIterator()) e->addChildElement (new juce::XmlElement (*c));
            }
            else e->createNewChildElement ("PLUGIN")->addChildElement (s->desc.createXml().release());
        }
    }
    const juce::ScopedLock ml (mapLock);
    for (int m = 0; m < gr::numMacros; ++m)
    {
        auto* e = x->createNewChildElement ("MACRO");
        e->setAttribute ("i", m);
        e->setAttribute ("name", macroNames[m]);
        if (forPreset) e->setAttribute ("value", (double) macros[m]->get());
        for (auto& t : targets[m])
            if (t.uid.load() >= 0)
            {
                auto* te = e->createNewChildElement ("T");
                te->setAttribute ("uid", t.uid.load()); te->setAttribute ("idx", t.idx.load());
                te->setAttribute ("name", t.pname);
                te->setAttribute ("lo", (double) t.lo.load()); te->setAttribute ("hi", (double) t.hi.load());
            }
    }
    for (int k = 0; k < gr::numAuto; ++k)
        if (autoMaps[k].uid.load() >= 0)
        {
            auto* e = x->createNewChildElement ("AUTO");
            e->setAttribute ("k", k);
            e->setAttribute ("uid", autoMaps[k].uid.load()); e->setAttribute ("idx", autoMaps[k].idx.load());
            e->setAttribute ("name", autoMaps[k].pname);
            if (forPreset) e->setAttribute ("value", (double) autos[k]->get());
        }
    return x;
}

void GodRackProcessor::rackFromXml (const juce::XmlElement& x)
{
    jassert (juce::MessageManager::existsAndIsCurrentThread());
    rackListeners.call ([] (Listener& l) { l.rackAboutToChange (-1); });
    std::vector<std::unique_ptr<gr::Slot>> old;
    {
        const juce::ScopedLock s1 (stateLock);
        const juce::ScopedLock s2 (hostLock);
        old.swap (slots);
    }
    for (auto& s : old)
        if (s->inst != nullptr) { s->inst->removeListener (this); s->inst->releaseResources(); }
    old.clear();

    {
        const juce::ScopedLock sl (mapLock);
        for (int m = 0; m < gr::numMacros; ++m)
        {
            macroNames[m].clear();
            for (auto& t : targets[m]) { t.uid = -1; t.idx = -1; t.pname.clear(); }
            lastMacro[m] = -1.0f;
        }
        for (int k = 0; k < gr::numAuto; ++k) { autoMaps[k].uid = -1; autoMaps[k].idx = -1; autoMaps[k].pname.clear(); lastAuto[k] = -1.0f; laneHostMs[k] = 0; }

        for (auto* e : x.getChildWithTagNameIterator ("MACRO"))
        {
            const int m = e->getIntAttribute ("i", -1);
            if (m < 0 || m >= gr::numMacros) continue;
            macroNames[m] = e->getStringAttribute ("name");
            if (e->hasAttribute ("value")) macros[m]->setValueNotifyingHost ((float) e->getDoubleAttribute ("value"));
            lastMacro[m] = macros[m]->get();
            int t = 0;
            for (auto* te : e->getChildWithTagNameIterator ("T"))
            {
                if (t >= gr::macroTargets) break;
                auto& tg = targets[m][t++];
                tg.pname = te->getStringAttribute ("name");
                tg.lo = (float) te->getDoubleAttribute ("lo", 0.0); tg.hi = (float) te->getDoubleAttribute ("hi", 1.0);
                tg.idx = te->getIntAttribute ("idx", -1);
                tg.uid = te->getIntAttribute ("uid", -1);
            }
        }
        for (auto* e : x.getChildWithTagNameIterator ("AUTO"))
        {
            const int k = e->getIntAttribute ("k", -1);
            if (k < 0 || k >= gr::numAuto) continue;
            autoMaps[k].pname = e->getStringAttribute ("name");
            autoMaps[k].idx = e->getIntAttribute ("idx", -1);
            autoMaps[k].uid = e->getIntAttribute ("uid", -1);
            if (e->hasAttribute ("value")) autos[k]->setValueNotifyingHost ((float) e->getDoubleAttribute ("value"));
        }
    }

    nextUid = juce::jmax (1, x.getIntAttribute ("nextUid", 1));
    editorWidth = juce::jlimit (700, 4000, x.getIntAttribute ("width", editorWidth));
    fitScreen = x.getBoolAttribute ("fitScreen", fitScreen);
    std::vector<std::pair<int, std::unique_ptr<juce::XmlElement>>> toLoad;
    for (auto* e : x.getChildWithTagNameIterator ("SLOT"))
    {
        if ((int) slots.size() >= gr::maxSlots) break;
        auto s = std::make_unique<gr::Slot>();
        s->uid = e->getIntAttribute ("uid", nextUid);
        nextUid = juce::jmax (nextUid, s->uid + 1);
        s->open = e->getBoolAttribute ("open", false);
        s->bypass = e->getBoolAttribute ("bypass", false);
        s->savedXml = std::make_unique<juce::XmlElement> (*e);
        if (auto* pd = e->getChildByName ("PLUGIN"))
            if (auto* d = pd->getFirstChildElement()) s->desc.loadFromXml (*d);
        s->loading = s->desc.fileOrIdentifier.isNotEmpty();
        if (! s->loading) s->error = "no plugin";
        std::unique_ptr<juce::XmlElement> ps;
        if (auto* p = e->getChildByName ("PSTATE")) ps = std::make_unique<juce::XmlElement> (*p);
        if (s->loading) toLoad.emplace_back (s->uid, std::move (ps));
        const juce::ScopedLock s1 (stateLock);
        const juce::ScopedLock s2 (hostLock);
        slots.push_back (std::move (s));
    }
    updateLatency();
    refreshNames();
    notifyChanged();
    for (auto& [uid, ps] : toLoad)
        if (auto* s = slotByUid (uid)) loadInto (uid, s->desc, std::move (ps));
}

void GodRackProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    juce::XmlElement root ("GODRACKSTATE");
    root.setAttribute ("version", JucePlugin_VersionString);
    auto st = apvts.copyState();
    gainMatch.saveTo (st);
    if (auto x = st.createXml()) root.addChildElement (x.release());
    {
        const juce::ScopedLock sl (pendingLock);
        if (pendingState != nullptr) root.addChildElement (new juce::XmlElement (*pendingState));   // まだ組み立て前
        else if (inFlight != nullptr) root.addChildElement (new juce::XmlElement (*inFlight));   // 組み立ての最中
        else root.addChildElement (rackToXml (false).release());
    }
    copyXmlToBinary (root, destData);
}

void GodRackProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName ("GODRACKSTATE")) return;
    if (auto* p = xml->getChildByName (apvts.state.getType()))
    {
        apvts.replaceState (juce::ValueTree::fromXml (*p));
        gainMatch.loadFrom (apvts.state);
    }
    if (auto* r = xml->getChildByName ("RACK"))
    {
        const juce::ScopedLock sl (pendingLock);
        pendingState = std::make_unique<juce::XmlElement> (*r);
    }
    triggerAsyncUpdate();   // 中のプラグインを開くのは画面のスレッドで
}

void GodRackProcessor::handleAsyncUpdate()
{
    std::unique_ptr<juce::XmlElement> x;
    {
        const juce::ScopedLock sl (pendingLock);
        if (pendingState == nullptr) return;
        x = std::move (pendingState);   // 途中で次の状態が来ても消さない
        inFlight = std::make_unique<juce::XmlElement> (*x);
    }
    rackFromXml (*x);
    {
        const juce::ScopedLock sl (pendingLock);
        inFlight.reset();
    }
}

// ───────────────────────── RACK のプリセット ─────────────────────────

juce::File GodRackProcessor::rackFolder() const
{
    return juce::File::getSpecialLocation (juce::File::userHomeDirectory)
               .getChildFile ("Library/Audio/Presets/MyPlugins/God Rack/Racks");
}

bool GodRackProcessor::saveRack (const juce::String& rawName)
{
    const auto name = juce::File::createLegalFileName (rawName.trim());
    if (name.isEmpty()) return false;
    rackFolder().createDirectory();
    auto x = rackToXml (true);
    x->setAttribute ("name", name);
    const bool ok = x->writeTo (rackFolder().getChildFile (name + ".godrack"));
    if (ok) rackName = name;
    return ok;
}

bool GodRackProcessor::loadRack (const juce::File& f)
{
    auto x = juce::parseXML (f);
    if (x == nullptr || ! x->hasTagName ("RACK")) return false;
    rackFromXml (*x);
    rackName = f.getFileNameWithoutExtension();
    gainMatch.requestRelearn();
    return true;
}

juce::AudioProcessorEditor* GodRackProcessor::createEditor() { return new GodRackEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new GodRackProcessor(); }
