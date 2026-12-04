// Scrap Quilt のエンジンの数値テスト（JUCE なし）
//   c++ -std=c++17 -O2 -I ../Source render.cpp -o render && ./render [out.raw]
// 合成した素材（キック・ハット・和音のループ・808）で、フレーズを作って鳴らし、
// NaN・ピーク・プチノイズ・つまみの単調さ・同じ種なら同じ結果・CPU を確かめる
#include "QuiltEngine.h"
#include <cstdio>
#include <chrono>
#include <random>

using namespace sq;

static SamplePtr make (const char* name, double fs, double secs, int kind)
{
    auto s = std::make_shared<Sample>();
    s->fs = fs; s->numCh = 2;
    const long n = (long) (fs * secs);
    s->ch[0].resize ((size_t) n); s->ch[1].resize ((size_t) n);
    std::mt19937 rng (kind * 77 + 1);
    std::uniform_real_distribution<float> u (-1.0f, 1.0f);
    for (long i = 0; i < n; ++i)
    {
        const double t = i / fs;
        float v = 0.0f;
        if (kind == 0) { const double tt = std::fmod (t, 0.5); v = (float) (0.9 * std::sin (2 * M_PI * (50 + 100 * std::exp (-tt * 30)) * tt) * std::exp (-tt * 8)); }
        else if (kind == 1) { const double tt = std::fmod (t, 0.125); v = u (rng) * 0.5f * (float) std::exp (-tt * 60); }
        else if (kind == 2) { v = (float) (0.2 * (std::sin (2 * M_PI * 261.6 * t) + std::sin (2 * M_PI * 329.6 * t) + std::sin (2 * M_PI * 392 * t))); v *= (float) (0.6 + 0.4 * std::sin (2 * M_PI * 2 * t)); }
        else { v = (float) (0.95 * std::sin (2 * M_PI * 45 * t) * std::exp (-t * 1.2)); }   // 808（端まで鳴っている = 端のフェードの確認）
        s->ch[0][(size_t) i] = v;
        s->ch[1][(size_t) i] = kind == 2 ? (float) (v * 0.8) : v;
    }
    analyse (*s);
    std::printf ("  %-6s fs %.0f len %.2fs onsets %3zu gain %+5.1f dB low %.2f %s\n", name, fs, secs, s->onsets.size(),
                 20 * std::log10 (s->gain), s->lowShare, s->bassy ? "BASS" : "");
    return s;
}

struct Result { double peak = 0, maxJump = 0; long nans = 0; double rms = 0; };

static Result run (const PhrasePtr& ph, double fs, double bpm, int loops, std::vector<float>* keep = nullptr, int block = 512, double startPpq = 0.0)
{
    Player pl; pl.prepare (fs);
    float gains[maxLayers]; for (auto& g : gains) g = 1.0f;
    const double pps = bpm / 60.0 / fs;
    const long total = (long) std::lround (ph->beats() * loops / pps);
    std::vector<float> L ((size_t) block), R ((size_t) block);
    Result r; double acc = 0; float prev = 0;
    double ppq = startPpq;
    const float master = 1.0f / std::sqrt (std::max (1.0f, ph->count / 2.0f));
    for (long done = 0; done < total; )
    {
        const int n = (int) std::min ((long) block, total - done);
        std::fill (L.begin(), L.end(), 0.0f); std::fill (R.begin(), R.end(), 0.0f);
        pl.process (L.data(), R.data(), n, ph.get(), true, ppq, pps, gains, 0.0f);
        for (int i = 0; i < n; ++i)
        {
            if (! std::isfinite (L[(size_t) i]) || ! std::isfinite (R[(size_t) i])) ++r.nans;
            const float y = softClip (L[(size_t) i] * master);
            r.peak = std::max (r.peak, (double) std::abs (y));
            acc += (double) y * y;
            if (keep) { keep->push_back (y); keep->push_back (softClip (R[(size_t) i] * master)); }
            prev = y;
        }
        ppq += n * pps; done += n;
    }
    (void) prev;
    r.rms = std::sqrt (acc / std::max (1L, total));
    return r;
}

// プチノイズ: 素材そのものの変化より大きい「段差」を探す。1 層・1 素材（なめらかな正弦波）で鳴らして 2 階差分を見る
static double clickTest (double fs)
{
    auto s = std::make_shared<Sample>();
    s->fs = fs; s->numCh = 1; s->ch[0].resize ((size_t) (fs * 4));
    for (size_t i = 0; i < s->ch[0].size(); ++i) s->ch[0][i] = (float) (0.5 * std::sin (2 * M_PI * 220 * i / fs));
    analyse (*s);
    s->gain = 1.0f;
    LayerPlan lay[maxLayers]; lay[0].sample = s; lay[0].seed = 1234;
    Params p; p.count = 1; p.density = 1.0f; p.chop = 1.0f; p.chaos = 1.0f; p.pitch = 1.0f;
    auto ph = build (lay, p);
    std::vector<float> out;
    Player pl; pl.prepare (fs);
    float gains[maxLayers]; for (auto& g : gains) g = 1.0f;
    const double pps = 120.0 / 60.0 / fs;
    const long total = (long) (ph->beats() * 2 / pps);
    std::vector<float> L (256), R (256);
    double ppq = 0; double worst = 0; float y1 = 0, y2 = 0;
    for (long d = 0; d < total; d += 256)
    {
        std::fill (L.begin(), L.end(), 0.0f); std::fill (R.begin(), R.end(), 0.0f);
        pl.process (L.data(), R.data(), 256, ph.get(), true, ppq, pps, gains, 0.0f);
        for (int i = 0; i < 256; ++i) { const double d2 = std::abs (L[(size_t) i] - 2 * y1 + y2); worst = std::max (worst, d2); y2 = y1; y1 = L[(size_t) i]; }
        ppq += 256 * pps;
    }
    // 正弦波 220 Hz・振幅 0.5 のふつうの 2 階差分（2 倍の高さまで）= 0.5·(2π·440/fs)²
    const double natural = 0.5 * std::pow (2 * M_PI * 440 / fs, 2) ;
    std::printf ("  click: worst 2nd diff %.5f (smooth signal up to %.5f, ratio %.1f)\n", worst, natural, worst / natural);
    return worst / natural;
}

int main (int argc, char** argv)
{
    const double fs = 48000;
    std::printf ("samples:\n");
    std::vector<SamplePtr> pool {
        make ("kick", 44100, 2.0, 0), make ("hat", 48000, 1.0, 1), make ("chord", 44100, 8.0, 2), make ("808", 48000, 3.0, 3) };
    LayerPlan lay[maxLayers];
    for (int i = 0; i < maxLayers; ++i) { lay[i].sample = pool[(size_t) i % pool.size()]; lay[i].seed = 1000u + (uint32_t) i * 7919u; }

    int fails = 0;
    auto check = [&] (bool ok, const char* what) { std::printf ("  [%s] %s\n", ok ? "ok" : "NG", what); if (! ok) ++fails; };

    Params p;
    auto ph = build (lay, p);
    std::printf ("phrase: %zu events, %d ticks\n", ph->events.size(), ph->ticks);
    std::vector<float> keep;
    auto t0 = std::chrono::steady_clock::now();
    auto r = run (ph, fs, 120, 8, argc > 1 ? &keep : nullptr);
    const double secs = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
    const double audio = ph->beats() * 8 / 2.0;
    std::printf ("render: peak %.3f rms %.3f (%.1f dBFS) nans %ld, %.1f s audio in %.3f s (%.0fx realtime)\n",
                 r.peak, r.rms, 20 * std::log10 (r.rms + 1e-9), r.nans, audio, secs, audio / secs);
    check (r.nans == 0, "no NaN");
    check (r.peak <= 1.0, "peak <= 1.0");
    check (r.rms > 0.02, "not silent");
    check (audio / secs > 50, "CPU: > 50x realtime");

    // 8 層・全部最大
    Params big; big.count = 8; big.density = 1; big.chop = 1; big.pitch = 1; big.chaos = 1;
    auto r8 = run (build (lay, big), fs, 174, 4);
    std::printf ("8 layers max: peak %.3f rms %.3f nans %ld\n", r8.peak, r8.rms, r8.nans);
    check (r8.nans == 0 && r8.peak <= 1.0, "8 layers max: safe");

    // 同じ種・同じつまみなら同じフレーズ
    auto a = build (lay, p), b = build (lay, p);
    bool same = a->events.size() == b->events.size();
    for (size_t i = 0; same && i < a->events.size(); ++i) same = a->events[i].tick == b->events[i].tick && a->events[i].src == b->events[i].src;
    check (same, "same seed -> same phrase");

    // DENSITY を上げると音は増えるだけ（消えない）。1 層・低音なしで確かめる
    {
        LayerPlan one[maxLayers]; one[0] = lay[1];
        Params q; q.count = 1; q.chaos = 0; int prevCount = -1; bool mono = true;
        std::vector<int> prevTicks;
        for (float dd = 0.1f; dd <= 1.0f; dd += 0.1f)
        {
            q.density = dd;
            auto x = build (one, q);
            std::vector<int> ticks; for (auto& e : x->events) ticks.push_back (e.tick);
            for (int t : prevTicks) if (std::find (ticks.begin(), ticks.end(), t) == ticks.end()) mono = false;
            std::printf ("  density %.1f -> %zu events\n", dd, ticks.size());
            if ((int) ticks.size() < prevCount) mono = false;
            prevCount = (int) ticks.size(); prevTicks = ticks;
        }
        check (mono, "density only adds hits");
    }

    // 低音の層は同時に 1 つだけ
    {
        LayerPlan bb[maxLayers]; for (int i = 0; i < 4; ++i) { bb[i].sample = pool[3]; bb[i].seed = 50u + (uint32_t) i; }
        Params q; q.count = 4; q.density = 1; q.chop = 0;
        auto x = build (bb, q);
        std::vector<int> busy ((size_t) x->ticks, 0); bool ok = true;
        for (auto& e : x->events) for (int t = e.tick; t < e.tick + e.lenTicks; ++t) if (busy[(size_t) t]++ > 0) ok = false;
        std::printf ("  808 x4 layers: %zu events\n", x->events.size());
        check (ok && ! x->events.empty(), "only one bass layer at a time");
    }

    // ブロックの大きさ・途中から再生しても壊れない
    for (int blk : { 1, 17, 64, 4096 })
    {
        auto rr = run (ph, 44100, 97, 2, nullptr, blk, 3.37);
        std::printf ("  block %4d: peak %.3f rms %.3f\n", blk, rr.peak, rr.rms);
        if (rr.nans || rr.peak > 1.0 || rr.rms < 0.01) { check (false, "block size"); }
    }

    check (clickTest (fs) < 30.0, "no clicks at cuts (a hard cut would be > 150)");

    // 空のフレーズ・素材なし
    {
        LayerPlan none[maxLayers];
        auto x = build (none, p);
        auto rr = run (x, fs, 120, 1);
        check (x->events.empty() && rr.peak == 0.0, "no samples -> silence");
    }

    // 鳴り終わったら声が残らない（素材の playing が 0 に戻る）
    {
        Player pl; pl.prepare (fs);
        float gains[maxLayers]; for (auto& g : gains) g = 1.0f;
        std::vector<float> L (512), R (512);
        double ppq = 0, pps = 120.0 / 60 / fs;
        for (int i = 0; i < 400; ++i) { pl.process (L.data(), R.data(), 512, ph.get(), true, ppq, pps, gains, 0); ppq += 512 * pps; }
        pl.killAll();
        for (int i = 0; i < 4; ++i) pl.process (L.data(), R.data(), 512, ph.get(), false, ppq, pps, gains, 0);
        int playing = 0; for (auto& s : pool) playing += s->playing.load();
        std::printf ("  active %d playing %d\n", pl.activeVoices(), playing);
        check (pl.activeVoices() == 0 && playing == 0, "voices end after stop");
    }

    // 1.3.0: 8 小節 = 前半 4 小節を後半で少し崩して繰り返す。後半の頭 3 小節は前半と多く同じ、最後の 1 小節はいつも崩す
    {
        Params p8 = p; p8.bars = 8; p8.count = 1; p8.density = 0.6f;
        LayerPlan one[maxLayers]; one[0] = lay[1];
        auto x = build (one, p8);
        const int half = x->ticks / 2, bar = x->ticks / 8;
        int firstHalf = 0, copied = 0;
        for (auto& e : x->events) if (e.tick < 3 * bar) ++firstHalf;
        for (auto& e : x->events)
            if (e.tick < 3 * bar)
                for (auto& f : x->events) if (f.tick == e.tick + half && f.src == e.src && f.semis == e.semis) { ++copied; break; }
        std::printf ("8 bars: %zu events, %d in bars 1-3, %d of them repeat in bars 5-7\n", x->events.size(), firstHalf, copied);
        check (x->ticks == 8 * 16 * ticksPerStep, "8 bars: length");
        check (firstHalf > 0 && copied * 10 >= firstHalf * 4 && copied < firstHalf, "8 bars: second half repeats the first half, with changes");
        auto rr = run (x, fs, 120, 2);
        check (rr.nans == 0 && rr.peak <= 1.0 && rr.rms > 0.01, "8 bars: plays safely");
    }

    // 片の編集: 鳴る位置（tick）と素材の鳴らし始め（秒）。ほかの片は変わらない・端で止まる
    {
        LayerPlan one[maxLayers]; one[0] = lay[2];
        Params p1 = p; p1.count = 1; p1.chaos = 0;
        auto base = build (one, p1);
        Moves mv;
        const auto& e0 = base->events[0];
        const auto& e1 = base->events[base->events.size() > 1 ? 1 : 0];
        mv[e0.origTick] = { 5, 0.0f };
        mv[e1.origTick] = { 0, 0.010f };
        mv[999999] = { 3, 0.0f };                       // 無い片 → 何もしない
        one[0].moves = &mv;
        auto x = build (one, p1);
        bool okT = false, okS = false, othersSame = true;
        for (auto& e : x->events)
        {
            if (e.origTick == e0.origTick) okT = e.tick == std::min (e0.origTick + 5, x->ticks - 1) && e.edited;
            if (e.origTick == e1.origTick && &e1 != &e0) okS = e.src == e1.src + (long) std::lround (0.010 * one[0].sample->fs) && e.tick == e1.tick;
            if (e.origTick != e0.origTick && e.origTick != e1.origTick)
            {
                bool found = false;
                for (auto& b : base->events) if (b.origTick == e.origTick) found = b.tick == e.tick && b.src == e.src;
                othersSame = othersSame && found;
            }
        }
        check (okT, "move: timing shift");
        check (okS || base->events.size() < 2, "move: start-in-sample shift");
        check (othersSame, "move: other pieces unchanged");
        Moves far; far[e0.origTick] = { -100000, -100.0f }; one[0].moves = &far;
        auto y = build (one, p1);
        bool inRange = true;
        for (auto& e : y->events) inRange = inRange && e.tick >= 0 && e.tick < y->ticks && e.src >= 0 && e.src < one[0].sample->length();
        check (inRange, "move: clamped to the phrase and the sample");
        auto rr = run (y, fs, 120, 2);
        check (rr.nans == 0 && rr.peak <= 1.0, "move: plays safely");
    }

    if (argc > 1)
    {
        FILE* f = std::fopen (argv[1], "wb");
        std::fwrite (keep.data(), sizeof (float), keep.size(), f);
        std::fclose (f);
        std::printf ("wrote %s (float32 stereo 48k)\n", argv[1]);
    }
    std::printf (fails == 0 ? "ALL OK\n" : "%d FAILED\n", fails);
    return fails == 0 ? 0 : 1;
}
