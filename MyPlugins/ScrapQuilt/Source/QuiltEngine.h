#pragma once
// Scrap Quilt の音の中身（JUCE なし。tools/render.cpp で数値テストする）
//  - Sample  … 素材 1 つ（読み込んで、立ち上がり・音量・低音の多さを調べたもの）
//  - build   … 層ごとの「素材・種（seed）」とつまみから、フレーズ（いつ・どの素材のどこを・何拍鳴らすか）を作る
//  - Player  … フレーズを曲の位置（拍）に合わせて鳴らす。オフライン書き出しでも同じものを使う
#include <vector>
#include <map>
#include <memory>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <algorithm>
#include <string>

namespace sq
{
    constexpr int maxLayers = 32;   // 1.6.0: 8 → 32（画面に出るのは 8 段、それより下は縦スクロール）
    constexpr int ticksPerStep = 12;          // 1 升を 12 に割る（2・3・4 回の繰り返しを割り切るため）

    //==========================================================================
    struct Sample
    {
        static constexpr int numLevels = 5;  // 0 = 元の音、1〜4 = 高い所を落として 1/2 ずつに間引いた写し（高く読むときの折り返し防止）
        std::vector<float> ch[2];            // 元の音（モノなら ch[1] は空）
        std::vector<float> lv[numLevels][2]; // lv[0] は使わない（ch を読む）
        int numCh = 1;
        double fs = 48000.0;
        std::vector<long> onsets;            // 立ち上がりの位置（サンプル）
        float gain = 1.0f;                   // 音量をそろえる倍率
        float lowShare = 0.0f;               // 150 Hz より下の割合
        bool bassy = false;                  // 低音の素材（同時に鳴らすのは 1 層だけ）
        float peak = 0.0f;
        std::atomic<int> playing { 0 };      // 鳴っている声の数（0 になるまで捨てない）
        long length() const { return (long) ch[0].size(); }
        const float* data (int c, int level) const
        {
            const int cc = numCh > 1 ? c : 0;
            return level == 0 ? ch[cc].data() : lv[level][cc].data();
        }
        long levelLength (int level) const { return level == 0 ? length() : (long) lv[level][0].size(); }
        // 読む速さ（元の音のサンプル / 出口のサンプル）から、折り返さない写しを選ぶ
        static int levelFor (double absInc)
        {
            int k = 0;
            while (k + 1 < numLevels && absInc / (double) (1 << k) > 1.3) ++k;   // 1.3 倍まで: 折り返すのは 20 kHz より上だけ
            return k;
        }
    };
    using SamplePtr = std::shared_ptr<Sample>;

    // 窓付き sinc のローパス（cut = fs に対する割合）をかけて 1/2 に間引く。前後対称なので遅れなし
    inline void lowpassHalf (const std::vector<float>& in, std::vector<float>& out, double cut)
    {
        const int half = 24;
        float h[2 * half + 1];
        double sum = 0.0;
        for (int i = -half; i <= half; ++i)
        {
            const double x = 2.0 * cut * i;
            const double sinc = i == 0 ? 1.0 : std::sin (M_PI * x) / (M_PI * x);
            const double w = 0.42 + 0.5 * std::cos (M_PI * i / (half + 1)) + 0.08 * std::cos (2.0 * M_PI * i / (half + 1));
            h[i + half] = (float) (2.0 * cut * sinc * w);
            sum += h[i + half];
        }
        for (auto& v : h) v = (float) (v / sum);
        const long n = (long) in.size();
        out.assign ((size_t) ((n + 1) / 2), 0.0f);
        for (long k = 0; k < n; k += 2)
        {
            double acc = 0.0;
            const long a = std::max (0L, k - half), b = std::min (n - 1, k + half);
            for (long j = a; j <= b; ++j) acc += h[j - k + half] * in[(size_t) j];
            out[(size_t) (k / 2)] = (float) acc;
        }
    }

    // 読み込んだ後に 1 回（裏のスレッドで）
    inline void analyse (Sample& s)
    {
        const long n = s.length();
        for (int c = 0; c < s.numCh; ++c)
            for (auto& v : s.ch[c]) if (! std::isfinite (v)) v = 0.0f;
        s.onsets.clear();
        if (n < 16) { s.gain = 0.0f; return; }

        std::vector<float> m ((size_t) n);
        float pk = 0.0f;
        for (long i = 0; i < n; ++i)
        {
            float v = s.ch[0][(size_t) i];
            if (s.numCh > 1) v = 0.5f * (v + s.ch[1][(size_t) i]);
            m[(size_t) i] = v;
            for (int c = 0; c < s.numCh; ++c) pk = std::max (pk, std::abs (s.ch[c][(size_t) i]));
        }
        s.peak = pk;

        // 立ち上がり: 5 ms ごと、差分（高い所を強調）の 10 ms のエネルギー
        const long hop = std::max (1L, (long) (s.fs * 0.005));
        const long win = hop * 2;
        const long frames = n / hop;
        std::vector<float> e ((size_t) std::max (1L, frames));
        float eMax = -200.0f;
        for (long f = 0; f < frames; ++f)
        {
            double acc = 0.0;
            const long a = f * hop, b = std::min (n, a + win);
            for (long i = std::max (1L, a); i < b; ++i) { const double d = m[(size_t) i] - m[(size_t) i - 1]; acc += d * d; }
            e[(size_t) f] = (float) (10.0 * std::log10 (acc / (double) std::max (1L, b - a) + 1e-14));
            eMax = std::max (eMax, e[(size_t) f]);
        }
        long last = -1000;
        for (long f = 0; f < frames && s.onsets.size() < 256; ++f)
        {
            if (e[(size_t) f] < eMax - 45.0f) continue;
            float lo = 1e9f;
            for (long j = std::max (0L, f - 6); j < f; ++j) lo = std::min (lo, e[(size_t) j]);
            const bool first = s.onsets.empty();
            if ((first || e[(size_t) f] - lo > 8.0f) && f - last >= 10)
            {
                s.onsets.push_back (std::max (0L, f * hop - (long) (s.fs * 0.002)));
                last = f;
            }
        }
        if (s.onsets.empty()) s.onsets.push_back (0);

        // 音量: 100 Hz の 1 次ハイパスを通した 50 ms ごとの RMS、いちばん大きい所から 25 dB 以内の平均
        //       低音の割合: 150 Hz の 2 段ローパス
        const double aHp = std::exp (-2.0 * M_PI * 100.0 / s.fs), aLp = std::exp (-2.0 * M_PI * 150.0 / s.fs);
        double hpY = 0.0, hpX = 0.0, l1 = 0.0, l2 = 0.0;
        const long fl = std::max (1L, (long) (s.fs * 0.05));
        std::vector<double> fe, fLow, fAll;
        double accE = 0.0, accL = 0.0, accA = 0.0;
        for (long i = 0; i < n; ++i)
        {
            const double x = m[(size_t) i];
            hpY = aHp * (hpY + x - hpX); hpX = x;
            l1 = x + aLp * (l1 - x); l2 = l1 + aLp * (l2 - l1);
            accE += hpY * hpY; accL += l2 * l2; accA += x * x;
            if ((i + 1) % fl == 0 || i == n - 1)
            {
                fe.push_back (accE / fl); fLow.push_back (accL); fAll.push_back (accA);
                accE = accL = accA = 0.0;
            }
        }
        double feMax = 0.0;
        for (auto v : fe) feMax = std::max (feMax, v);
        double sum = 0.0, low = 0.0, all = 0.0; int cnt = 0;
        for (size_t i = 0; i < fe.size(); ++i)
            if (fe[i] > feMax * 0.00316 || (fAll[i] > 0.0 && fLow[i] / fAll[i] > 0.5 && fAll[i] / fl > 1e-6))
            {
                sum += fe[i]; ++cnt; low += fLow[i]; all += fAll[i];
            }
        const double rms = cnt > 0 ? std::sqrt (sum / cnt) : 0.0;
        // 低音だけの素材（808 など）はハイパスで小さく見えるので、全体の RMS とも比べる
        double rmsAll = 0.0;
        { double t = 0.0; for (size_t i = 0; i < fAll.size(); ++i) t = std::max (t, fAll[i] / fl); rmsAll = std::sqrt (t); }
        const double ref = std::max (rms, rmsAll * 0.5);
        double g = ref > 1e-6 ? 0.1 / ref : 1.0;               // −20 dBFS にそろえる
        g = std::min (g, 1.2 / std::max (1e-6, (double) pk));   // ピークは 1.2 まで（最後に軽く丸める）
        s.gain = (float) std::clamp (g, 0.063, 4.0);            // −24〜+12 dB
        s.lowShare = all > 0.0 ? (float) (low / all) : 0.0f;
        s.bassy = s.lowShare > 0.45f;

        // 高く読む用の写し: 前の段の 0.22 倍で切って 1/2 に間引く（段 k は 2^k 倍の速さまで折り返さない）
        for (int c = 0; c < s.numCh; ++c)
            for (int k = 1; k < Sample::numLevels; ++k)
                lowpassHalf (k == 1 ? s.ch[c] : s.lv[k - 1][c], s.lv[k][c], 0.22);
    }

    //==========================================================================
    // でたらめ（種と位置から毎回同じ値。つまみを動かしても同じ升は同じ値なので、増やすと足されるだけ）
    inline double rnd (uint32_t seed, int i, int k)
    {
        uint64_t z = (uint64_t) seed * 0x9E3779B97F4A7C15ull ^ ((uint64_t) (uint32_t) i << 20) ^ (uint64_t) (uint32_t) k * 0xBF58476D1CE4E5B9ull;
        z += 0x9E3779B97F4A7C15ull;
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
        z ^= z >> 31;
        return (double) (z >> 11) * (1.0 / 9007199254740992.0);
    }

    struct Params
    {
        int count = 4;            // 鳴らす層の数 1〜8
        int bars = 2;             // 1 / 2 / 4 / 8
        int stepsPerBeat = 4;     // 2 = 1/8、4 = 1/16
        float density = 0.5f;     // 0〜1
        float chop = 0.4f;        // 0 = 長く、1 = 短く刻む
        float pitch = 0.2f;       // 音程の動き
        float chaos = 0.25f;      // 逆再生・繰り返し・素材のでたらめな所
    };

    struct Event
    {
        int tick = 0, lenTicks = 12, layer = 0;
        int origTick = 0;         // 動かす前の位置（画面で動かした分は「層・origTick → ずれ」で覚える）
        long src = 0;             // 素材のどこから
        float semis = 0.0f;
        bool reverse = false;
        bool repeat = false;      // 繰り返しの 2 回目以降（表示用）
        bool edited = false;      // 画面で動かした片（表示用）
    };

    struct Phrase
    {
        int bars = 2, stepsPerBeat = 4, count = 0, ticks = 0;
        std::vector<Event> events;                 // tick の順
        std::vector<std::vector<int>> at;          // tick → events の番号
        SamplePtr sample[maxLayers];
        double beats() const { return bars * 4.0; }
        int steps() const { return bars * 4 * stepsPerBeat; }
    };
    using PhrasePtr = std::shared_ptr<const Phrase>;

    // 画面で動かした片: dt = 鳴る位置のずれ（tick）、ds = 素材の中の鳴らし始めのずれ（秒）
    struct Move { int dt = 0; float ds = 0.0f; bool empty() const { return dt == 0 && std::abs (ds) < 1.0e-5f; } };
    using Moves = std::map<int, Move>;   // 元の tick → ずれ
    // keep = HOLD の層。低音どうしが重なるときは、HOLD の層の音を先に残す（ほかの層を引き直しても消えない）
    struct LayerPlan { SamplePtr sample; uint32_t seed = 1; const Moves* moves = nullptr; bool keep = false; };

    inline PhrasePtr build (const LayerPlan* layers, const Params& p)
    {
        auto ph = std::make_shared<Phrase>();
        ph->bars = p.bars; ph->stepsPerBeat = p.stepsPerBeat; ph->count = std::clamp (p.count, 1, maxLayers);
        const int S = ph->steps();
        ph->ticks = S * ticksPerStep;
        ph->at.assign ((size_t) ph->ticks, {});
        std::vector<char> bassBusy ((size_t) ph->ticks, 0);
        static const float table[] = { 12, -12, 7, -5, 5, -7, 3, -3, 2, -2, 10, -10 };
        const float dScale = std::min (1.0f, 2.0f / std::sqrt ((float) ph->count));
        const float d = std::clamp (p.density, 0.0f, 1.0f);
        std::vector<Event> all;
        std::vector<std::vector<Event>> perLayer ((size_t) maxLayers);

        for (int L = 0; L < ph->count; ++L)
        {
            const auto& lp = layers[L];
            ph->sample[L] = lp.sample;
            if (lp.sample == nullptr || lp.sample->length() < 32) continue;
            const Sample& s = *lp.sample;
            const uint32_t seed = lp.seed;

            // 1 層ぶんの音を S 升に並べる（8 小節は 4 小節を 2 つ作って組み合わせる）
            auto gen = [&] (const uint32_t seed, const int S) -> std::vector<Event>
            {
            // 層ごとの並び方: 0 ばらまき / 1 一定の間隔 / 2 かたまり
            const int style = (int) (rnd (seed, 0, 99) * 3.0);
            const int period = p.stepsPerBeat >= 4 ? 2 + (int) (rnd (seed, 0, 98) * 3.0) : 2;
            const double phase = rnd (seed, 0, 97), clusters = 1.0 + std::floor (rnd (seed, 0, 96) * 3.0);
            const int offset = (int) (rnd (seed, 0, 95) * period);
            std::vector<Event> ev;
            for (int i = 0; i < S; ++i)
            {
                double w = 1.0;
                if (style == 1) w = ((i + offset) % period == 0) ? 1.7 : 0.3;
                else if (style == 2) w = 0.15 + 1.55 * std::pow (0.5 + 0.5 * std::sin (2.0 * M_PI * ((double) i / S * clusters + phase)), 2.0);
                if (i % p.stepsPerBeat == 0) w *= 1.15;
                if (i == 0 && ev.empty()) w *= 1.4;
                if (rnd (seed, i, 1) >= std::min (0.97, d * dScale * w)) continue;

                Event e;
                e.layer = L;
                e.tick = i * ticksPerStep;
                const double base = 1.0 + std::pow (1.0 - p.chop, 1.5) * 7.0;
                const int len = std::max (1, (int) std::lround (base * (0.5 + rnd (seed, i, 2))));
                e.lenTicks = std::min (len, S - i) * ticksPerStep;
                if (rnd (seed, i, 3) >= p.chaos * 0.6 && ! s.onsets.empty())
                    e.src = s.onsets[(size_t) std::min ((double) s.onsets.size() - 1, std::floor (rnd (seed, i, 4) * (double) s.onsets.size()))];
                else
                    e.src = (long) (rnd (seed, i, 5) * (double) std::max (1L, s.length() - (long) (s.fs * 0.05)));
                if (rnd (seed, i, 6) < p.pitch)
                {
                    const int idx = std::min (11, (int) std::floor (rnd (seed, i, 7) * (2.0 + p.pitch * 10.0)));
                    e.semis = table[idx];
                    if (s.bassy && e.semis > 7.0f) e.semis -= 12.0f;   // 低音を上げすぎない
                }
                e.reverse = rnd (seed, i, 8) < p.chaos * 0.35;
                ev.push_back (e);
                // 繰り返し（2〜4 回、元の長さを割る）
                if (rnd (seed, i, 9) < p.chaos * 0.45)
                {
                    const int k = 2 + (int) std::floor (rnd (seed, i, 10) * 3.0);
                    const int sub = ev.back().lenTicks / k;
                    if (sub >= 3)
                    {
                        ev.back().lenTicks = sub;
                        const Event first = ev.back();          // 値で写す（push_back で配列が動くため）
                        for (int r = 1; r < k; ++r)
                        {
                            Event x = first;
                            x.tick = first.tick + r * sub;
                            x.repeat = true;
                            ev.push_back (x);
                        }
                        i += k * sub / ticksPerStep - 1;   // 繰り返しの間はほかの音を置かない
                    }
                }
            }
            return ev;
            };

            std::vector<Event> ev;
            if (p.bars >= 8)
            {
                // 8 小節: 前半 4 小節を、後半で拍ごとに少しだけ崩して繰り返す（最後の 1 小節はいつも崩す＝つなぎ）
                const int Sh = S / 2, spb = p.stepsPerBeat, beatsHalf = Sh / spb;
                const auto A = gen (seed, Sh);
                const auto B = gen (seed * 2654435761u + 0x5bd1e995u, Sh);
                const double vary = 0.15 + 0.35 * std::clamp ((double) p.chaos, 0.0, 1.0);
                std::vector<char> varied ((size_t) beatsHalf, 0);
                for (int c = 0; c < beatsHalf; ++c) varied[(size_t) c] = (c >= beatsHalf - 4 || rnd (seed, c, 21) < vary) ? 1 : 0;
                const int halfTicks = Sh * ticksPerStep;
                auto beatOf = [&] (const Event& e) { return std::clamp (e.tick / (spb * ticksPerStep), 0, beatsHalf - 1); };
                ev = A;
                for (auto e : A) if (! varied[(size_t) beatOf (e)]) { e.tick += halfTicks; ev.push_back (e); }
                for (auto e : B) if (varied[(size_t) beatOf (e)])   { e.tick += halfTicks; ev.push_back (e); }
            }
            else ev = gen (seed, S);
            for (auto& e : ev) e.origTick = e.tick;
            if (lp.moves != nullptr && ! lp.moves->empty())
                for (auto& e : ev)
                {
                    auto it = lp.moves->find (e.origTick);
                    if (it == lp.moves->end()) continue;
                    e.edited = true;
                    e.tick = std::clamp (e.tick + it->second.dt, 0, ph->ticks - 1);
                    e.lenTicks = std::min (e.lenTicks, ph->ticks - e.tick);
                    e.src = std::clamp (e.src + (long) std::lround (it->second.ds * s.fs), 0L, std::max (0L, s.length() - 32));
                }
            std::stable_sort (ev.begin(), ev.end(), [] (const Event& a, const Event& b) { return a.tick < b.tick; });
            // 1 層は 1 音ずつ（次の音で前の音を切る）
            for (size_t k = 0; k + 1 < ev.size(); ++k)
                ev[k].lenTicks = std::min (ev[k].lenTicks, ev[k + 1].tick - ev[k].tick);
            perLayer[(size_t) L] = std::move (ev);
        }
        // 低音の素材は、ほかの低音の層と重ならない音だけ（HOLD の層 → 番号の若い層の順に場所を取る）
        for (int pass = 0; pass < 2; ++pass)
            for (int L = 0; L < ph->count; ++L)
            {
                if (layers[L].keep != (pass == 0)) continue;
                const bool bassy = ph->sample[L] != nullptr && ph->sample[L]->bassy;
                for (auto& e : perLayer[(size_t) L])
                {
                    if (e.lenTicks <= 0) continue;
                    if (bassy)
                    {
                        bool clash = false;
                        for (int t = e.tick; t < e.tick + e.lenTicks && ! clash; ++t) clash = bassBusy[(size_t) t] != 0;
                        if (clash) continue;
                        for (int t = e.tick; t < e.tick + e.lenTicks; ++t) bassBusy[(size_t) t] = 1;
                    }
                    all.push_back (e);
                }
            }
        std::stable_sort (all.begin(), all.end(), [] (const Event& a, const Event& b) { return a.tick < b.tick; });
        ph->events = std::move (all);
        for (int i = 0; i < (int) ph->events.size(); ++i) ph->at[(size_t) ph->events[(size_t) i].tick].push_back (i);
        return ph;
    }

    //==========================================================================
    class Player
    {
    public:
        Player() = default;
        ~Player() { for (auto& v : voices) end (v); }
        Player (const Player&) = delete;
        Player& operator= (const Player&) = delete;
        void prepare (double sampleRate)
        {
            fs = sampleRate > 0 ? sampleRate : 48000.0;
            fadeIn = std::max (1, (int) (fs * 0.0015));
            fadeOut = std::max (1, (int) (fs * 0.005));
            gSmooth = (float) (1.0 - std::exp (-1.0 / (0.02 * fs)));
            for (auto& v : voices) end (v);
            for (auto& g : layerGainNow) g = 1.0f;
        }

        // 鳴っている声を全部すばやく消す（巻き戻し・飛んだとき）
        void killAll() { for (auto& v : voices) if (v.active) startFade (v); }

        // 素材をそのまま試聴（nullptr で止める）。前の試聴はフェードで消す
        void preview (const Sample* s, float gain)
        {
            auto& a = voices[numVoices - 2];
            auto& b = voices[numVoices - 1];
            if (a.active) startFade (a);
            if (b.active) startFade (b);
            if (s == nullptr) return;
            auto& v = ! a.active ? a : (! b.active ? b : (a.fadeOutLeft < b.fadeOutLeft ? a : b));
            start (v, s, 0, s->fs / fs, (long) std::min ((double) s->length() * fs / s->fs, fs * 8.0), -1, gain);
        }

        // すぐに全部終わらせる（バイパス中。描かないのでフェードが進まないため）
        void stopNow() { for (auto& v : voices) end (v); }

        // out に足す。running = 曲が進んでいる。ppq = ブロックの頭の拍、pps = 1 サンプルあたりの拍
        void process (float* L, float* R, int n, const Phrase* ph, bool running, double ppq, double pps,
                      const float* layerGain, float transpose)
        {
            int pos = 0;
            if (running && ph != nullptr && ph->ticks > 0 && pps > 0.0)
            {
                const double tl = 1.0 / (ph->stepsPerBeat * (double) ticksPerStep);   // 1 tick の拍
                const double endPpq = ppq + n * pps;
                const double k0 = std::ceil (ppq / tl - 1e-7);
                for (double k = k0; k < endPpq / tl - 1e-7; k += 1.0)
                {
                    const int at = std::clamp ((int) std::floor ((k * tl - ppq) / pps + 0.5), 0, n - 1);
                    render (L, R, pos, at, layerGain);
                    pos = at;
                    long t = (long) k % ph->ticks;
                    if (t < 0) t += ph->ticks;
                    for (int idx : ph->at[(size_t) t])
                    {
                        const auto& e = ph->events[(size_t) idx];
                        const Sample* s = ph->sample[e.layer].get();
                        if (s == nullptr) continue;
                        trigger (e, s, tl / pps, transpose);
                    }
                }
            }
            render (L, R, pos, n, layerGain);
        }

        // フレーズが替わったとき: その層の素材が替わった・層が減った声はフェードで消す
        void retarget (const Phrase* ph)
        {
            for (int i = 0; i < maxLayers * 2; ++i)
            {
                auto& v = voices[i];
                if (! v.active || v.layer < 0) continue;
                const bool keep = ph != nullptr && v.layer < ph->count && ph->sample[v.layer].get() == v.s;
                if (! keep) startFade (v);
            }
        }

        int activeVoices() const { int c = 0; for (auto& v : voices) c += v.active ? 1 : 0; return c; }

    private:
        struct Voice
        {
            const Sample* s = nullptr;
            bool active = false;
            int level = 0;
            double pos = 0.0, inc = 1.0;
            long remain = 0;          // 残りの出口サンプル
            int fadeInLeft = 0, fadeOutLeft = -1;
            int layer = -1;
            float gain = 1.0f;
        };
        static constexpr int numVoices = maxLayers * 2 + 2;   // 層ごとに 2（切り替えの重なり用）＋試聴 2
        Voice voices[numVoices];
        float layerGainNow[maxLayers + 1] {};
        double fs = 48000.0;
        int fadeIn = 72, fadeOut = 240;
        float gSmooth = 0.001f;

        void end (Voice& v) { if (v.active && v.s != nullptr) const_cast<Sample*> (v.s)->playing.fetch_sub (1); v.active = false; v.s = nullptr; }
        void startFade (Voice& v) { if (v.fadeOutLeft < 0) v.fadeOutLeft = fadeOut; }

        void start (Voice& v, const Sample* s, long src, double inc, long remain, int layer, float gain)
        {
            if (v.active) end (v);
            v.s = s; v.active = true;
            const_cast<Sample*> (s)->playing.fetch_add (1);
            v.pos = (double) src; v.inc = inc; v.remain = remain; v.layer = layer; v.gain = gain;
            v.fadeInLeft = fadeIn; v.fadeOutLeft = -1;
            v.level = Sample::levelFor (std::abs (inc));
        }

        void trigger (const Event& e, const Sample* s, double samplesPerTick, float transpose)
        {
            // 同じ層の前の音はフェードで消す
            Voice* freeV = nullptr;
            for (int i = 0; i < 2; ++i)
            {
                auto& v = voices[e.layer * 2 + i];
                if (v.active) startFade (v);
            }
            for (int i = 0; i < 2 && freeV == nullptr; ++i) if (! voices[e.layer * 2 + i].active) freeV = &voices[e.layer * 2 + i];
            if (freeV == nullptr)   // 2 つとも鳴っている → 残りの少ない方を使う
            {
                auto& a = voices[e.layer * 2]; auto& b = voices[e.layer * 2 + 1];
                freeV = (a.fadeOutLeft >= 0 && (b.fadeOutLeft < 0 || a.fadeOutLeft < b.fadeOutLeft)) ? &a : &b;
            }
            const double ratio = std::pow (2.0, (e.semis + transpose) / 12.0) * s->fs / fs;
            const long remain = std::max (1L, (long) std::lround (e.lenTicks * samplesPerTick));
            long src = e.src;
            if (e.reverse)
                src = (long) std::min ((double) s->length() - 3.0, (double) e.src + remain * ratio);
            start (*freeV, s, std::clamp (src, 0L, std::max (0L, s->length() - 3)), e.reverse ? -ratio : ratio, remain, e.layer, s->gain);
        }

        static inline float hermite (const float* d, long n, double pos)
        {
            const long i = (long) pos;
            const float f = (float) (pos - (double) i);
            const float xm = d[std::max (0L, i - 1)], x0 = d[i], x1 = d[std::min (n - 1, i + 1)], x2 = d[std::min (n - 1, i + 2)];
            const float c1 = 0.5f * (x1 - xm), c2 = xm - 2.5f * x0 + 2.0f * x1 - 0.5f * x2, c3 = 0.5f * (x2 - xm) + 1.5f * (x0 - x1);
            return ((c3 * f + c2) * f + c1) * f + x0;
        }

        void render (float* L, float* R, int from, int to, const float* layerGain)
        {
            if (to <= from) return;
            for (int li = 0; li <= maxLayers; ++li)
            {
                // 層の音量はなめらかに（試聴は 1）
                const float target = li < maxLayers ? layerGain[li] : 1.0f;
                float& g = layerGainNow[li];
                const float g0 = g;
                g += (target - g) * std::min (1.0f, gSmooth * (float) (to - from));
                if (std::abs (g - target) < 1e-5f) g = target;
                for (int vi = 0; vi < numVoices; ++vi)
                {
                    auto& v = voices[vi];
                    if (! v.active) continue;
                    const int lay = v.layer < 0 ? maxLayers : v.layer;
                    if (lay != li) continue;
                    const long n = v.s->length();
                    const long ln = v.s->levelLength (v.level);
                    const double scale = 1.0 / (double) (1 << v.level);
                    const float* dl = v.s->data (0, v.level);
                    const float* dr = v.s->data (1, v.level);
                    for (int i = from; i < to; ++i)
                    {
                        // 素材の端や長さの終わりに近づいたら、先にフェードを始める
                        if (v.fadeOutLeft < 0)
                        {
                            const double room = v.inc > 0 ? ((double) n - 3.0 - v.pos) / v.inc : (v.pos - 1.0) / -v.inc;
                            if (v.remain <= fadeOut || room <= fadeOut) v.fadeOutLeft = std::max (1, (int) std::min ((double) fadeOut, std::max (1.0, std::min ((double) v.remain, room))));
                        }
                        if (v.pos < 0.0 || v.pos > (double) n - 3.0 || v.fadeOutLeft == 0) { end (v); break; }
                        float env = 1.0f;
                        if (v.fadeInLeft > 0) { env = 1.0f - (float) v.fadeInLeft / (float) fadeIn; --v.fadeInLeft; }
                        if (v.fadeOutLeft > 0) { env *= (float) v.fadeOutLeft / (float) fadeOut; --v.fadeOutLeft; }
                        const float gi = g0 + (g - g0) * (float) (i - from + 1) / (float) (to - from);
                        const float a = env * v.gain * gi;
                        const double lp = std::min ((double) ln - 1.0, v.pos * scale);
                        L[i] += hermite (dl, ln, lp) * a;
                        R[i] += hermite (dr, ln, lp) * a;
                        v.pos += v.inc;
                        --v.remain;
                    }
                }
            }
        }
    };

    // 最後の丸め（0.9 を超えた所だけなめらかに 1.0 へ寄せる）
    inline float softClip (float x)
    {
        if (! std::isfinite (x)) return 0.0f;
        const float a = std::abs (x);
        if (a <= 0.9f) return x;
        const float y = 0.9f + 0.1f * std::tanh ((a - 0.9f) / 0.1f);
        return x < 0 ? -y : y;
    }
}
