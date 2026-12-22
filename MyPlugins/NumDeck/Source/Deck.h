#pragma once
#include "Actions.h"

// 割り当てと設定。テンキーが押されたら何をするかもここで決める（すべてメインスレッド）
namespace numdeck
{
    // リンクを開くときの設定（どの Chrome アカウントで、どの画面のどこに）
    struct LinkPlace
    {
        juce::String profile, profileName;  // 空 = 設定の「リンクを開く Chrome のアカウント」のまま
        juce::String screen;                // 画面の名前（例 "Built-in Retina Display"）。空 = マウスのある画面
        juce::String region;                // "" = 置き直さない（Chrome にまかせる）、"full" / "left" / "right" / "top" / "bottom"

        bool placed() const { return region.isNotEmpty(); }

        void write (juce::DynamicObject& o) const
        {
            if (profile.isNotEmpty()) { o.setProperty ("profile", profile); o.setProperty ("profileName", profileName); }
            if (region.isNotEmpty())  { o.setProperty ("region", region); o.setProperty ("screen", screen); }
        }
        void read (const juce::var& v)
        {
            profile     = v.getProperty ("profile", "").toString();
            profileName = v.getProperty ("profileName", "").toString();
            screen      = v.getProperty ("screen", "").toString();
            region      = v.getProperty ("region", "").toString();
        }

        static juce::String regionName (const juce::String& r)
        {
            if (r == "full")   return jp ("全体");
            if (r == "left")   return jp ("左半分");
            if (r == "right")  return jp ("右半分");
            if (r == "top")    return jp ("上半分");
            if (r == "bottom") return jp ("下半分");
            return jp ("Chrome にまかせる");
        }
        // 例「Built-in Retina Display の右半分」
        juce::String placeText() const
        {
            if (! placed()) return regionName ({});
            return (screen.isNotEmpty() ? screen : jp ("マウスのある画面")) + jp (" の ") + regionName (region);
        }
    };

    // マクロの 1 行
    struct Step
    {
        // "key" = 覚えさせたキー、"action" = 一覧の操作、"wait" = 待つ、"app" = アプリを開く、"url" = ページを開く
        juce::String kind;
        int keyCode = -1, mods = 0;   // key
        juce::String actionId;        // action
        int ms = 0;                   // wait
        juce::String path;            // app
        juce::String url, label;      // url（label は名前）
        LinkPlace place;              // url

        juce::var toVar() const
        {
            auto* o = new juce::DynamicObject();
            o->setProperty ("kind", kind);
            if (kind == "key")    { o->setProperty ("keyCode", keyCode); o->setProperty ("mods", mods); }
            if (kind == "action") o->setProperty ("action", actionId);
            if (kind == "wait")   o->setProperty ("ms", ms);
            if (kind == "app")    o->setProperty ("path", path);
            if (kind == "url")    { o->setProperty ("url", url); o->setProperty ("label", label); place.write (*o); }
            return juce::var (o);
        }
        static Step fromVar (const juce::var& v)
        {
            Step s;
            s.kind     = v.getProperty ("kind", "").toString();
            s.keyCode  = (int) v.getProperty ("keyCode", -1);
            s.mods     = (int) v.getProperty ("mods", 0);
            s.actionId = v.getProperty ("action", "").toString();
            s.ms       = (int) v.getProperty ("ms", 0);
            s.path     = v.getProperty ("path", "").toString();
            s.url      = v.getProperty ("url", "").toString();
            s.label    = v.getProperty ("label", "").toString();
            s.place.read (v);
            return s;
        }

        // 一覧に出す説明（例「キー ⌘C」「待つ 500 ms」）
        juce::String describe() const
        {
            if (kind == "key")    return jp ("キー  ") + shortcutText (keyCode, mods);
            if (kind == "action")
            {
                if (auto* a = findAction (actionId))
                    return jp (a->name) + (a->remote == nullptr ? "  " + shortcutText (a->keyCode, a->mods) : juce::String());
                return actionId;
            }
            if (kind == "wait")   return jp ("待つ  ") + juce::String (ms) + " ms";
            if (kind == "app")    return jp ("アプリを開く  ") + juce::String::fromUTF8 (KeyTap::appDisplayName (path.toStdString()).c_str());
            if (kind == "url")
            {
                juce::String t = jp ("ページを開く  ") + (label.isNotEmpty() ? label : juce::URL (url).getDomain());
                if (place.profileName.isNotEmpty()) t << jp ("（") << place.profileName << jp ("）");
                if (place.placed()) t << jp (" → ") << place.placeText();
                return t;
            }
            return {};
        }
    };

    struct Slot
    {
        // 空 = なし（普通の数字キーのまま）、一覧の id、"custom" = 覚えさせたキー、"app" = アプリを開く、"url" = ページを開く
        juce::String actionId;
        int keyCode = -1, mods = 0; // custom のとき
        juce::String label;         // custom / app / url のときのタイルの名前
        juce::String path;          // app のとき
        juce::String url;           // url のとき
        juce::String split;         // url のとき、2 画面で開く右側: "" = しない、"chrome" = Chrome の新しいウィンドウ、それ以外 = アプリの場所
        LinkPlace place;            // url のとき、どのアカウントで・どこに開くか（v1.16.0）
        std::vector<Step> steps;    // macro のとき（v1.16.0）

        bool isUser() const { return actionId == "custom" || actionId == "app" || actionId == "url" || actionId == "macro"; }

        juce::String toString() const
        {
            if (! isUser()) return actionId;
            auto* o = new juce::DynamicObject();
            o->setProperty ("type", actionId);
            if (actionId == "custom") { o->setProperty ("keyCode", keyCode); o->setProperty ("mods", mods); }
            if (actionId == "app")    o->setProperty ("path", path);
            if (actionId == "url")    { o->setProperty ("url", url); if (split.isNotEmpty()) o->setProperty ("split", split); place.write (*o); }
            if (actionId == "macro")
            {
                juce::Array<juce::var> arr;
                for (auto& st : steps) arr.add (st.toVar());
                o->setProperty ("steps", arr);
            }
            o->setProperty ("label", label);
            return juce::JSON::toString (juce::var (o), true);
        }

        static Slot fromString (const juce::String& s)
        {
            Slot slot;
            if (s.startsWith ("{"))
            {
                const auto v = juce::JSON::parse (s);
                slot.actionId = v.getProperty ("type", "").toString();
                slot.keyCode  = (int) v.getProperty ("keyCode", -1);
                slot.mods     = (int) v.getProperty ("mods", 0);
                slot.label    = v.getProperty ("label", "").toString();
                slot.path     = v.getProperty ("path", "").toString();
                slot.url      = v.getProperty ("url", "").toString();
                slot.split    = v.getProperty ("split", "").toString();
                slot.place.read (v);
                if (auto* arr = v.getProperty ("steps", {}).getArray())
                    for (auto& x : *arr) slot.steps.push_back (Step::fromVar (x));
                if (! slot.isUser()) slot = {};
            }
            else if (s.startsWith ("custom|")) // 1.0.0 の形式
            {
                auto parts = juce::StringArray::fromTokens (s, "|", "");
                if (parts.size() < 3) return slot;
                slot.actionId = "custom";
                slot.keyCode = parts[1].getIntValue();
                slot.mods = parts[2].getIntValue();
                parts.removeRange (0, 3);
                slot.label = parts.joinIntoString ("|");
            }
            else if (findAction (s) != nullptr)
                slot.actionId = s;
            return slot;
        }

        static Slot app (const juce::String& appPath, const juce::String& name = {})
        {
            Slot s; s.actionId = "app"; s.path = appPath; s.label = name; return s;
        }
    };

    // 画面と実行に使う、割り当ての中身
    struct Resolved
    {
        enum Kind { Key, App, Url, Remote, Macro };
        bool valid = false;
        Kind kind = Key;
        juce::String name, glyph, path, url, remote, split;
        LinkPlace place;
        std::vector<Step> steps;
        Cat cat = Cat::Custom;
        Icon icon = Icon::None;
        int keyCode = -1, mods = 0;
        bool repeat = false;
        bool toLogic = false;   // Logic Pro モードのキー: 前面のアプリに関係なく Logic に送る
    };

    class Deck
    {
    public:
        static constexpr int kPages = 4;
        static constexpr int kSlots = 11;  // キー 1〜9、キー 0（添字 9）、キー .（添字 10）
        static constexpr int kModes = 2;
        enum Mode { ModeLogic = 0, ModeWork };
        enum ToggleKey { ToggleClear = 0, ToggleEquals, ToggleNone, ToggleLearned };  // ToggleLearned = toggleKeyCode のキー

        bool enabled = true;
        bool logicOnly = true;     // Logic Pro モードだけに効く
        bool alwaysOnTop = false;
        bool showHud = true;  // 押した操作の名前を画面の下に一瞬出す
        juce::StringArray keepApps { "com.anthropic.claudefordesktop", "com.apple.logic" };  // 全部終了で残すアプリ（バンドル ID の前方一致）
        int mode = ModeLogic;      // 画面のクリックでだけ切り替える（テンキーでは変わらない）
        int toggleKey = ToggleClear;
        int toggleKeyCode = -1;  // ToggleLearned のときのキー（Home など）
        int modeKey = 115;  // モード（Logic Pro / 業務）を切り替えるキー。最初は Home。-1 = なし
        int lockKey = 119;  // 今の画面（モードとページ）を固定・解除するキー。最初は End。-1 = なし
        bool locked = false;  // 固定中（保存しない。起動したときはいつも解除）
        juce::String windowState;  // ウィンドウの位置と大きさ
        juce::String chromeProfile, chromeProfileName;  // リンクを開く Chrome のアカウント（空 = いつもの）

        std::function<void()> onStateChanged;     // ON/OFF やページが変わった
        std::function<void (int index)> onFired;  // 0..8 = キー 1〜9、9 = キー 0、10 = キー . のタイルが動いた
        std::function<void()> onIgnored;          // Logic が前面じゃないので送らなかった

        Deck()
        {
            juce::PropertiesFile::Options o;
            o.applicationName = "Num Deck";
            o.folderName = "Num Deck";
            o.filenameSuffix = "settings";
            o.osxLibrarySubFolder = "Application Support";
            props = std::make_unique<juce::PropertiesFile> (o);
            for (int m = 0; m < kModes; ++m)
                for (int p = 0; p < kPages; ++p)
                {
                    resetPage (m, p);
                    names[(size_t) m][(size_t) p] = defaultPageName (m, p);
                }
            load();

            // 起動したときは、いつも「業務 / リンク」から始める（前回 Logic Pro モードで終わっていても）。
            // リンクのページを隠していれば、業務の最初のページ
            constexpr int kLinkPage = 3;
            mode = ModeWork;
            pages[(size_t) ModeWork] = isVisible (ModeWork, kLinkPage) ? kLinkPage : order[(size_t) ModeWork].front();
            save();
        }

        static juce::String modeName (int m) { return m == ModeLogic ? "Logic Pro" : jp ("業務"); }

        static juce::String defaultPageName (int m, int p)
        {
            static const char* n[kModes][kPages] = { { "再生・録音", "編集", "ウィンドウ", "リファレンス" },
                                                     { "編集", "ブラウザ", "アプリ", "リンク" } };
            return jp (n[juce::jlimit (0, kModes - 1, m)][juce::jlimit (0, kPages - 1, p)]);
        }

        int page() const { return pages[(size_t) mode]; }
        void setPage (int p) { pages[(size_t) mode] = (p % kPages + kPages) % kPages; save(); }

        // 出しているページと、その並び（隠したページの割り当ては消さずに残す）
        int numVisible() const { return (int) order[(size_t) mode].size(); }
        int visiblePage (int i) const { return order[(size_t) mode][(size_t) juce::jlimit (0, numVisible() - 1, i)]; }
        bool isVisible (int m, int p) const { auto& o = order[(size_t) m]; return std::find (o.begin(), o.end(), p) != o.end(); }
        int visibleIndexOfPage() const
        {
            auto& o = order[(size_t) mode];
            auto it = std::find (o.begin(), o.end(), page());
            return it == o.end() ? 0 : (int) (it - o.begin());
        }
        // テンキーの / と * : 出しているページの中で前・次へ
        void stepPage (int dir)
        {
            const int n = numVisible();
            setPage (visiblePage (((visibleIndexOfPage() + dir) % n + n) % n));
        }
        // タブの並べ替え: from 番目のタブを to 番目へ
        void moveTab (int from, int to)
        {
            auto& o = order[(size_t) mode];
            if (from < 0 || to < 0 || from >= (int) o.size() || to >= (int) o.size() || from == to) return;
            const int p = o[(size_t) from];
            o.erase (o.begin() + from);
            o.insert (o.begin() + to, p);
            save();
        }
        void setPageVisible (int p, bool visible)
        {
            auto& o = order[(size_t) mode];
            const bool now = isVisible (mode, p);
            if (visible && ! now) o.push_back (p);
            if (! visible && now && o.size() > 1) o.erase (std::find (o.begin(), o.end(), p));
            if (! isVisible (mode, page())) { locked = false; setPage (o.front()); }
            save();
        }
        void setMode (int m) { mode = juce::jlimit (0, kModes - 1, m); save(); }

        // 画面の固定。固定中はモードもページも変わらない（タイルと ON / OFF はそのまま使える）
        void toggleLock()
        {
            locked = ! locked;
            hud ((locked ? jp ("固定：") : jp ("固定を解除：")) + pageName (page()));
            changed();
        }
        // 固定中なら、変えられないことを知らせて true
        bool refuseWhileLocked() const
        {
            if (locked)
                hud (jp ("固定中：") + pageName (page())
                     + (lockKey >= 0 ? jp ("（") + keyName (lockKey) + jp (" で解除）") : juce::String()));
            return locked;
        }

        juce::String pageName (int p) const { return names[(size_t) mode][(size_t) p]; }
        void setPageName (int p, const juce::String& n)
        {
            names[(size_t) mode][(size_t) p] = n.trim().isNotEmpty() ? n.trim() : defaultPageName (mode, p);
            save();
        }

        const Slot& slot (int p, int index) const { return slots[(size_t) mode][(size_t) p][(size_t) index]; }
        void setSlot (int p, int index, const Slot& s) { slots[(size_t) mode][(size_t) p][(size_t) index] = s; save(); }
        void swapSlots (int p, int a, int b)
        {
            auto& page = slots[(size_t) mode][(size_t) p];
            std::swap (page[(size_t) a], page[(size_t) b]);
            save();
        }

        Resolved resolve (int p, int index) const
        {
            Resolved r;
            const auto& s = slot (p, index);
            if (s.actionId == "custom" && s.keyCode >= 0)
            {
                r.valid = true;
                r.cat = Cat::Custom;
                r.keyCode = s.keyCode; r.mods = s.mods;
                r.name = s.label.isNotEmpty() ? s.label : shortcutText (s.keyCode, s.mods);
                r.glyph = shortcutText (s.keyCode, s.mods);
                r.repeat = true;
            }
            else if (s.actionId == "app" && s.path.isNotEmpty())
            {
                r.valid = true; r.kind = Resolved::App; r.cat = Cat::App; r.path = s.path;
                r.name = s.label.isNotEmpty() ? s.label
                                              : juce::String::fromUTF8 (KeyTap::appDisplayName (s.path.toStdString()).c_str());
                r.glyph = r.name.substring (0, 4).toUpperCase();
            }
            else if (s.actionId == "url" && s.url.isNotEmpty())
            {
                r.valid = true; r.kind = Resolved::Url; r.cat = Cat::Link; r.url = s.url; r.split = s.split; r.place = s.place;
                r.name = s.label.isNotEmpty() ? s.label : juce::URL (s.url).getDomain();
                r.glyph = r.name.substring (0, 4).toUpperCase();
            }
            else if (s.actionId == "macro")
            {
                r.valid = true; r.kind = Resolved::Macro; r.cat = Cat::Macro; r.steps = s.steps;
                r.name = s.label.isNotEmpty() ? s.label : jp ("マクロ");
                r.glyph = "M";
            }
            else if (auto* a = findAction (s.actionId))
            {
                r.valid = true;
                r.name = jp (a->name); r.glyph = a->glyph;
                r.cat = a->cat; r.icon = a->icon;
                r.keyCode = a->keyCode; r.mods = a->mods; r.repeat = a->repeat;
                if (a->remote != nullptr) { r.kind = Resolved::Remote; r.remote = a->remote; }   // "!" で始まるのは Num Deck 自身がやる操作
            }
            r.toLogic = mode == ModeLogic && r.kind == Resolved::Key;
            return r;
        }

        // index = どのタイルか（マクロの実行中にタイルを光らせる・もう一度押して止めるのに使う）
        void run (const Resolved& r, int index = -1)
        {
            switch (r.kind)
            {
                case Resolved::Key:
                    if (r.toLogic) KeyTap::sendKeyToLogic (r.keyCode, r.mods);
                    else           KeyTap::sendKey (r.keyCode, r.mods);
                    break;
                case Resolved::App: KeyTap::openApp (r.path.toStdString()); break;
                case Resolved::Url: openLink (r.url, r.place, r.split); break;
                case Resolved::Remote: runRemote (r.remote); break;
                case Resolved::Macro: macro.start (r.steps, mode == ModeLogic, index); break;
            }
        }

        // リンクを開く。アカウントの指定がなければ設定のアカウント。場所の指定があれば、新しいウィンドウでそこに置く
        void openLink (const juce::String& url, const LinkPlace& place, const juce::String& split = {}) const
        {
            const auto prof = (place.profile.isNotEmpty() ? place.profile : chromeProfile).toStdString();
            if (split.isNotEmpty())   KeyTap::openURLSplit (url.toStdString(), prof, split.toStdString());
            else if (place.placed())  KeyTap::openURLPlaced (url.toStdString(), prof, place.screen.toStdString(), place.region.toStdString());
            else                      KeyTap::openURL (url.toStdString(), prof);
        }

        void runRemote (const juce::String& remote) const
        {
            if (remote == "!quitAll")
            {
                std::vector<std::string> keep;
                for (auto& k : keepApps) keep.push_back (k.toStdString());
                KeyTap::quitAllApps (keep);
            }
            else if (remote == "!fullHalf") KeyTap::toggleFullScreenOrSplit();
            else if (remote == "!sidecar")  KeyTap::toggleSidecar();
            else if (remote == "!lowLatency")
            {
                if (! KeyTap::pressLogicMenu ("録音", "Record", "低レイテンシモニタリングモード", "Low Latency Monitoring Mode"))
                    KeyTap::sendKeyToLogic (vk::L, kCmd | kOpt | kCtrl | kShift);
            }
            else if (remote.startsWith ("ic:")) KeyTap::sendRemote ("ideacatcher", remote.substring (3).toStdString());
            else if (remote.startsWith ("as:")) KeyTap::sendRemote ("aside", remote.substring (3).toStdString());
            else KeyTap::sendRemote ("referencemonitor", remote.toStdString());
        }

        //======================================================================
        // マクロを 1 行ずつ順番に実行する（メインスレッドのタイマー。画面は固まらない）
        //   ・キーとキーの間は 80 ms あける（Logic が取りこぼさないように）
        //   ・Logic Pro モードでは、最初に 1 回だけ Logic を前に出し、全部送ってから 1 回だけ元のアプリに戻す
        //   ・業務モードでは、今前にいるアプリに送る（アプリやページを開いた後は、そのアプリに届く）
        class MacroRunner : private juce::Timer
        {
        public:
            static constexpr int kGapMs = 80;

            explicit MacroRunner (Deck& d) : deck (d) {}
            ~MacroRunner() override { stopTimer(); }

            bool isRunning() const { return running; }
            int tile() const { return tileIndex; }

            void start (const std::vector<Step>& s, bool toLogic, int index)
            {
                stop();
                if (s.empty()) return;
                steps = s;
                pos = 0;
                tileIndex = index;
                running = true;
                logicMode = toLogic;
                broughtLogic = false;
                if (logicMode && needsLogic())
                {
                    broughtLogic = KeyTap::bringLogicFront();
                    waitedForLogic = 0;
                    startTimer (10);   // Logic が前に来るのを待ってから始める
                    phase = WaitLogic;
                    return;
                }
                phase = Running;
                next (0);
            }

            void stop()
            {
                if (! running) return;
                stopTimer();
                running = false;
                finish();
            }

            std::function<void()> onChanged;   // 始まった・終わった（画面を描き直す）

        private:
            enum Phase { WaitLogic, Running, Returning };

            bool needsLogic() const
            {
                for (auto& st : steps)
                {
                    if (st.kind == "key") return true;
                    if (st.kind == "action")
                        if (auto* a = findAction (st.actionId); a != nullptr && a->remote == nullptr) return true;
                }
                return false;
            }

            void next (int delayMs)
            {
                if (delayMs <= 0) { step(); return; }
                startTimer (delayMs);
            }

            void timerCallback() override
            {
                stopTimer();
                if (phase == WaitLogic)
                {
                    if (! KeyTap::isLogicFrontmost() && waitedForLogic < 40) { ++waitedForLogic; startTimer (10); return; }
                    phase = Running;
                    if (onChanged) onChanged();
                    step();
                    return;
                }
                if (phase == Returning)
                {
                    KeyTap::returnFromLogic();
                    phase = Running;
                    return;
                }
                step();
            }

            void step()
            {
                if (! running) return;
                if (pos >= (int) steps.size()) { running = false; finish(); return; }
                const auto st = steps[(size_t) pos++];
                int delay = kGapMs;

                if (st.kind == "key")       KeyTap::sendKey (st.keyCode, st.mods);
                else if (st.kind == "wait") delay = juce::jlimit (0, 60000, st.ms);
                else if (st.kind == "app")  KeyTap::openApp (st.path.toStdString());
                else if (st.kind == "url")  deck.openLink (st.url, st.place);
                else if (st.kind == "action")
                {
                    if (auto* a = findAction (st.actionId))
                    {
                        if (a->remote != nullptr) deck.runRemote (a->remote);
                        else                      KeyTap::sendKey (a->keyCode, a->mods);
                    }
                }
                next (delay);
            }

            void finish()
            {
                // Logic を前に出していたら、最後に 1 回だけ元のアプリに戻す（最後のキーが届いてから）
                if (broughtLogic)
                {
                    broughtLogic = false;
                    phase = Returning;
                    startTimer (150);
                }
                tileIndex = running ? tileIndex : -1;
                if (onChanged) onChanged();
            }

            Deck& deck;
            std::vector<Step> steps;
            int pos = 0, tileIndex = -1, waitedForLogic = 0;
            bool running = false, logicMode = false, broughtLogic = false;
            Phase phase = Running;
        };

        MacroRunner macro { *this };

        bool logicOnlyActive() const { return mode == ModeLogic && logicOnly; }

        // テンキー（修飾キーなし）が押された。true = そのキーを他のアプリに渡さない
        bool handlePadKey (int pad, bool down, bool repeat)
        {
            const bool isToggle = (toggleKey == ToggleClear && pad == PadClear)
                               || (toggleKey == ToggleEquals && pad == PadEquals);
            if (isToggle)
            {
                if (down && ! repeat) { enabled = ! enabled; hud (enabled ? "ON" : "OFF"); changed(); }
                return true;
            }
            if (! enabled) return false;

            // ページは / で前、* で次（v1.8.0 から。− と + は普通のキーのまま通す）
            const bool isPageKey = pad == PadMultiply || pad == PadDivide;
            const bool isSlot = (pad >= Pad0 && pad <= Pad9) || pad == PadDot;
            if (! isPageKey && ! isSlot) return false;

            // Reference Monitor / Idea Catcher を前に出している間も、Logic と同じに扱う
            if (logicOnlyActive() && ! KeyTap::isLogicFrontmost() && ! KeyTap::isRefMonitorFrontmost())
            {
                if (down && ! repeat && onIgnored) onIgnored();
                return false;
            }

            if (isPageKey)
            {
                if (down && ! repeat && ! refuseWhileLocked()) { stepPage (pad == PadMultiply ? 1 : -1); hud (pageName (page())); changed(); }
                return true;
            }

            const int index = pad == Pad0 ? 9 : pad == PadDot ? 10 : pad - Pad1;
            const auto r = resolve (page(), index);
            if (! r.valid) return false;  // 「なし」のキーは普通の数字キーとして通す

            // マクロの実行中に同じキーをもう一度押したら止める
            if (r.kind == Resolved::Macro && macro.isRunning() && macro.tile() == index)
            {
                if (down && ! repeat) macro.stop();
                return true;
            }
            if (down && (! repeat || r.repeat))
            {
                run (r, index);
                if (! repeat && r.remote != "!fullHalf" && r.remote != "!sidecar") hud (r.name);
                if (onFired) onFired (index);
            }
            return true;
        }

        // テンキー以外も含む全部のキー。モード切替のキーなら切り替えて true（そのキーは他のアプリに渡さない）
        bool handleAnyKey (int keyCode, bool down, bool repeat)
        {
            if (toggleKey == ToggleLearned && keyCode == toggleKeyCode)
            {
                if (down && ! repeat) { enabled = ! enabled; hud (enabled ? "ON" : "OFF"); changed(); }
                return true;
            }
            // 固定のキー。テンキーが OFF の間は普通の End として通す
            if (lockKey >= 0 && keyCode == lockKey && keyCode != modeKey)
            {
                if (! enabled) return false;
                if (down && ! repeat) toggleLock();
                return true;
            }
            if (modeKey < 0 || keyCode != modeKey) return false;
            if (down && ! repeat && ! refuseWhileLocked()) { setMode (mode == ModeLogic ? ModeWork : ModeLogic); hud (modeName (mode) + " / " + pageName (page())); changed(); }
            return true;
        }

        void resetPage (int m, int p)
        {
            auto& page = slots[(size_t) m][(size_t) p];
            for (auto& s : page) s = {};

            // キー 1〜9、キー 0、キー . の順に書く（テンキーの並びは 7 8 9 / 4 5 6 / 1 2 3 / 0 .）
            static const char* logic[kPages][kSlots] = {
                { "freeze", "record",   "rmOut",    "rewind",   "play",      "forward", "undo",   "cycle",  "metronome", "inputMon", "lowLatency" },
                { "mute",   "solo",     "automation", "join",   "split",     "zoom",    "redo",   "repeat", "delete",    "", "" },
                { "newAudio", "newInst", "bounce",  "pianoRoll", "save",     "loops",   "mixer",  "editor", "library",   "", "" },
                { "rmPlay", "rmMono",   "rmListen", "rmCue1",   "rmCue2",    "rmCue3",  "rmAB",   "rmMix",  "rmRef",     "rmWidth", "" },
            };
            static const char* work[kPages][kSlots] = {
                { "find",   "save",     "screenshot", "cut",    "copy",      "paste",   "undo",   "redo",   "selectAll", "", "" },
                { "back",   "address",  "fwd",      "prevTab",  "reload",    "nextTab", "newTab", "closeTab", "reopenTab", "", "" },
                { "", "", "", "", "", "", "", "", "", "quitAll", "fullHalf" },
                { "", "", "", "", "", "", "", "", "", "", "" },
            };
            for (int i = 0; i < kSlots; ++i)
                page[(size_t) i] = Slot::fromString (m == ModeLogic ? logic[p][i] : work[p][i]);

            if (m == ModeWork && p == 2)
            {
                // アプリのページ: 入っているアプリだけ並べる
                static const char* apps[] = { "/Applications/Slack.app", "/Applications/Google Chrome.app",
                                              "/System/Library/CoreServices/Finder.app", "/Applications/Microsoft Excel.app",
                                              "/Applications/Microsoft Word.app", "/Applications/zoom.us.app",
                                              "/System/Applications/Notes.app", "/System/Applications/Calendar.app",
                                              "/System/Applications/Mail.app" };
                static const int keys[] = { 7, 8, 9, 4, 5, 6, 1, 2, 3 };
                int k = 0;
                for (auto* a : apps)
                    if (juce::File (a).exists() && k < 9)
                        page[(size_t) keys[k++] - 1] = Slot::app (a);
            }
        }

        void hud (const juce::String& text) const { if (showHud) KeyTap::showHUD (text.toStdString()); }

        // 設定ファイルの書き出し・読み込み（バックアップ）
        juce::File settingsFile() const { return props->getFile(); }
        bool exportSettings (const juce::File& to) { save(); return settingsFile().copyFileTo (to); }
        bool importSettings (const juce::File& from)
        {
            if (! from.existsAsFile() || ! from.loadFileAsString().contains ("<PROPERTIES")) return false;
            if (! from.copyFileTo (settingsFile())) return false;
            props->reload();
            locked = false;
            load();
            return true;
        }

        void resetCurrentPage() { resetPage (mode, page()); save(); }
        void resetCurrentMode() { for (int p = 0; p < kPages; ++p) resetPage (mode, p); save(); }

        void save()
        {
            props->setValue ("enabled", enabled);
            props->setValue ("logicOnly", logicOnly);
            props->setValue ("alwaysOnTop", alwaysOnTop);
            props->setValue ("showHud", showHud);
            props->setValue ("keepApps", keepApps.joinIntoString (","));
            props->setValue ("mode", mode);
            props->setValue ("toggleKey", toggleKey);
            props->setValue ("toggleKeyCode", toggleKeyCode);
            props->setValue ("modeKey", modeKey);
            props->setValue ("lockKey", lockKey);
            props->setValue ("window", windowState);
            props->setValue ("chromeProfile", chromeProfile);
            props->setValue ("chromeProfileName", chromeProfileName);
            for (int m = 0; m < kModes; ++m)
            {
                props->setValue (prefix (m) + "page", pages[(size_t) m]);
                juce::StringArray ord;
                for (int p : order[(size_t) m]) ord.add (juce::String (p));
                props->setValue (prefix (m) + "pageOrder", ord.joinIntoString (","));
                for (int p = 0; p < kPages; ++p)
                {
                    props->setValue (prefix (m) + "pageName" + juce::String (p), names[(size_t) m][(size_t) p]);
                    for (int i = 0; i < kSlots; ++i)
                        props->setValue (slotKey (m, p, i), slots[(size_t) m][(size_t) p][(size_t) i].toString());
                }
            }
            props->saveIfNeeded();
        }

    private:
        std::unique_ptr<juce::PropertiesFile> props;
        std::array<std::array<std::array<Slot, kSlots>, kPages>, kModes> slots;
        std::array<std::array<juce::String, kPages>, kModes> names;
        std::array<std::vector<int>, kModes> order;
        std::array<int, kModes> pages {};

        // Logic Pro モードは 1.0.0 と同じ名前で保存する
        static juce::String prefix (int m) { return m == ModeLogic ? "" : "work_"; }
        static juce::String slotKey (int m, int p, int i) { return prefix (m) + "slot" + juce::String (p) + "_" + (i == 10 ? juce::String ("dot") : juce::String ((i + 1) % 10)); }

        void changed() { save(); if (onStateChanged) onStateChanged(); }

        void load()
        {
            enabled     = props->getBoolValue ("enabled", true);
            logicOnly   = props->getBoolValue ("logicOnly", true);
            alwaysOnTop = props->getBoolValue ("alwaysOnTop", false);
            showHud     = props->getBoolValue ("showHud", true);
            if (props->containsKey ("keepApps"))
                keepApps = juce::StringArray::fromTokens (props->getValue ("keepApps"), ",", "");
            keepApps.removeEmptyStrings();
            mode        = juce::jlimit (0, kModes - 1, props->getIntValue ("mode", ModeLogic));
            toggleKey   = juce::jlimit (0, (int) ToggleLearned, props->getIntValue ("toggleKey", ToggleClear));
            toggleKeyCode = props->getIntValue ("toggleKeyCode", -1);
            if (toggleKey == ToggleLearned && toggleKeyCode < 0) toggleKey = ToggleClear;
            windowState = props->getValue ("window");
            modeKey     = props->getIntValue ("modeKey", 115);
            lockKey     = props->getIntValue ("lockKey", 119);
            chromeProfile     = props->getValue ("chromeProfile");
            chromeProfileName = props->getValue ("chromeProfileName");
            for (int m = 0; m < kModes; ++m)
            {
                pages[(size_t) m] = juce::jlimit (0, kPages - 1, props->getIntValue (prefix (m) + "page", 0));
                auto& o = order[(size_t) m];
                o.clear();
                for (auto& t : juce::StringArray::fromTokens (props->getValue (prefix (m) + "pageOrder", "0,1,2,3"), ",", ""))
                {
                    const int p = t.getIntValue();
                    if (t.trim().isNotEmpty() && p >= 0 && p < kPages && std::find (o.begin(), o.end(), p) == o.end()) o.push_back (p);
                }
                if (o.empty()) for (int p = 0; p < kPages; ++p) o.push_back (p);
                if (std::find (o.begin(), o.end(), pages[(size_t) m]) == o.end()) pages[(size_t) m] = o.front();
                for (int p = 0; p < kPages; ++p)
                {
                    const auto nk = prefix (m) + "pageName" + juce::String (p);
                    if (props->containsKey (nk)) names[(size_t) m][(size_t) p] = props->getValue (nk);
                    for (int i = 0; i < kSlots; ++i)
                        if (props->containsKey (slotKey (m, p, i)))
                            slots[(size_t) m][(size_t) p][(size_t) i] = Slot::fromString (props->getValue (slotKey (m, p, i)));
                }
            }

            // 1.3.0: Logic Pro モードの 4 ページ目（空いていた「自由」）に Reference Monitor の操作を入れる
            if (! props->getBoolValue ("refMonPage", false))
            {
                auto& p4 = slots[(size_t) ModeLogic][3];
                if (std::all_of (p4.begin(), p4.end(), [] (const Slot& s) { return s.actionId.isEmpty(); }))
                    resetPage (ModeLogic, 3);
                if (names[(size_t) ModeLogic][3] == jp ("自由"))
                    names[(size_t) ModeLogic][3] = defaultPageName (ModeLogic, 3);
                props->setValue ("refMonPage", true);
                save();
            }
            // 1.3.1: 1 ページ目の「キャプチャ録音」を Reference Monitor の出力 A/B 切替に
            if (! props->getBoolValue ("outSwitch", false))
            {
                auto& s3 = slots[(size_t) ModeLogic][0][2];
                if (s3.actionId == "capture") { s3 = Slot(); s3.actionId = "rmOut"; }
                props->setValue ("outSwitch", true);
                save();
            }
            // 1.12.0: Logic Pro モードの「リファレンス」ページの 0（空いていたら）を TONE / WIDTH 切替に
            if (! props->getBoolValue ("refWidthKey", false))
            {
                auto& s0 = slots[(size_t) ModeLogic][3][9];
                if (s0.actionId.isEmpty()) s0.actionId = "rmWidth";
                props->setValue ("refWidthKey", true);
                save();
            }
            // 1.15.0: 業務モードの「アプリ」ページの .（空いていたら）を全画面 ⇔ 半画面に
            if (! props->getBoolValue ("fullHalfKey", false))
            {
                auto& sd = slots[(size_t) ModeWork][2][10];
                if (sd.actionId.isEmpty()) sd.actionId = "fullHalf";
                props->setValue ("fullHalfKey", true);
                save();
            }
            // 1.10.1: 業務モードの「アプリ」ページの 0（空いていたら）をアプリを全部終了に
            if (! props->getBoolValue ("quitAllKey", false))
            {
                auto& s0 = slots[(size_t) ModeWork][2][9];
                if (s0.actionId.isEmpty()) s0.actionId = "quitAll";
                props->setValue ("quitAllKey", true);
                save();
            }
            // 1.3.2: 1 ページ目の「先頭へ」（Return で足りる）をトラックのフリーズに
            if (! props->getBoolValue ("freezeKey", false))
            {
                auto& s1 = slots[(size_t) ModeLogic][0][0];
                if (s1.actionId == "start") { s1 = Slot(); s1.actionId = "freeze"; }
                props->setValue ("freezeKey", true);
                save();
            }
        }
    };
}
