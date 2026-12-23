# プラグイン作りプロジェクト（Logic Pro 用）

このファイルは Claude Code が自動で読む「前提メモ」です。claude.ai のプロジェクト「プラグイン作り」の指示をここに移したものです。

## いちばん大事な決まり
- **既存のプラグインは絶対に削除しない**（2026-12-14 本人の指示）。権限があっても、整理や初期化で消さない。Codex とこのフォルダを共有するため、作業前に `git status` と `AGENTS.md` を確認し、他の作業者の変更や未追跡ファイルを保護する。
- **説明・返事・報告はすべて日本語で書く**（2026-11-06 本人の指示。すべてのチャット・セッションで守る）。
  係（サブエージェント）の結果を伝えるときも日本語。コード・コマンド・ボタン名はそのまま書いてよい

## 使う人の環境
- Mac + Logic Pro のみ。必要なのは AU（.component）だけ。VST3・Windows版は不要
- プログラミングは初心者。手順は1ステップずつ、日本語で、ボタン名やコマンドはそのまま書く
- ビルドは基本 GitHub Actions に任せる（Mac でのローカルビルドは、本人から頼まれたときだけ）
- 本人がやるのは「Artifacts（または Releases）をダウンロード → Logic に入れる」だけにしたい。それ以外は Claude が進める

## GitHub
- リポジトリ: https://github.com/toratora2815-ai/plugins （Public）
- 流れ: 編集 → commit → push → `gh run list` / `gh run watch` でビルド結果まで確認してから報告する
- コミットの作者は Claude にする（`git config user.name Claude` / `git config user.email noreply@anthropic.com`）
- 構成:
  - `.github/workflows/build.yml` … 自動ビルド
    - まず `detect` ジョブ（Linux）が、何をビルドするか決める。Mac は実際にビルドするものの分だけ借りる
    - プラグイン／アプリは `MyPlugins/` の下から自動で見つける（CMakeLists に `juce_add_plugin` ならプラグイン、`juce_add_gui_app` ならアプリ）
    - push 時は、変更があったフォルダのものだけビルドされる（build.yml や CLAUDE.md、README.md・NOTES.md など .md だけの変更では何もビルドしない）
    - 手動で動かすとき（Actions →「Run workflow」）は、`only` に名前を入れるとそれだけ、空なら全部ビルド
      - Claude から: `gh api -X POST repos/toratora2815-ai/plugins/actions/workflows/build.yml/dispatches -f ref=main -f "inputs[only]=<名前>"`
      - GitHub の Mac（arm64）が混んでビルドが始まらないときは、`-f "inputs[runner]=macos-15-intel"` を付けると別の Mac で動く
    - ビルド結果は Artifacts と、Releases の `latest` に置かれる
  - `MyPlugins/<名前>/` … 各プラグイン（CMakeLists.txt, Source/, README.md）
- 新しいプラグインを足しても build.yml を書き換える必要はない（自動で見つかる）
- `MyPlugins/Shared/` … プラグイン共通の部品（Plugin Link、PresetBar＝プリセット保存・取り消し、GainMatch＝GAIN MATCH）。CMakeLists に `../Shared` を足したものは、Shared を変えると一緒にビルドされる（Shared を変えると 20 個以上が全部ビルドになるので、まとめて変える）
- 既存プラグインを変えていないときは再ビルド不要（無駄なビルドは走らせない／走ったら止めてよい）
- Claude 側のブラウザは GitHub にログインしていない。ログインが必要な作業は、本人のいつもの Safari / Chrome で開くよう案内する

## 技術の決まり
- JUCE 8.0.15（CMake の FetchContent で自動取得）、C++17
- CMakeLists は既存プラグイン（`MyPlugins/WoolFuzz` など）と同じ形にする
  - `CMAKE_OSX_DEPLOYMENT_TARGET` 11.0、`COPY_AFTER_BUILD` オプション、`juce_generate_juce_header` を使う
  - `COMPANY_NAME "MyPlugins"`、`PLUGIN_MANUFACTURER_CODE Mypl`
  - `PLUGIN_CODE` は4文字でプラグインごとに別にする。使用済み: `Wlfz`, `Nbrv`（廃止）, `Pchd`, `Blsc`, `Rfrc`（廃止）, `Hzsp`, `Vltm`（廃止）, `Fdpl`, `Gnst`, `Hshf`, `Lmrm`, `Htsc`（廃止）, `Flps`（廃止）, `Smsc`, `Mldv`, `Mdhs`, `Frgs`, `Frgm`（廃止）, `Eldv`, `Ecdr`, `Frbx`, `Aiog`, `Vxch`, `Dcst`, `Drtr`, `Mytr`, `Myfl`, `Mycr`, `Nzot`, `Twtk`, `Rtrt`, `Hbkt`, `Aifx`（廃止）, `Sqlt`, `Gdrk`
  - ビルドは `<名前>_AU` ターゲットだけ（arm64;x86_64 ユニバーサル、`codesign --sign -` のアドホック署名）
- 歪み系は4倍オーバーサンプリング、パラメーターは APVTS ＋ SmoothedValue でスムージング
- 実在製品の名前・ロゴ・見た目は使わず、音のキャラクターを参考にしたオリジナルとして作る
- 渡す前に、コンパイルが通るかと DSP の数値テスト（発振しないか、歪み量、減衰時間など）を確認する
- 各プラグインに日本語の README（つまみの説明、おすすめ設定）を付ける
- **どのプラグインにも（今後作るものにも）必ず付ける**（2026-11-06 本人の指示）:
  - 自分のプリセットの保存・読み込みと、取り消し・やり直し … `MyPlugins/Shared/PresetBar.h`。
    プロセッサーに `myp::Presets myPresets { *this, apvts, "<名前>" };`（apvts より後）、エディターに `myp::PresetBar presetBar { processor.myPresets, 色3つ };`。
    自前のプリセット画面があるもの（Lumen Rooms）は `PresetBar (…, true)` で取り消し・やり直しだけ
  - Plugin Link … `plink::Link link { plink::kind<名前>, apvts };`、ID `linkGroup`（makeGroupParameter）、エディターに LinkBar。
    PluginLink.h に Kind を足し、相性のいい相手と「何を送って何に使うか」を決める（プラグインを 1 つにまとめるのではなく、別々のまま連携）
  - GAIN MATCH … `MyPlugins/Shared/GainMatch.h`、既定 OFF。測定器・音量を変えるのが仕事のもの・音源には付けない。付ける・直す前に `docs/claude-details.md` の「GAIN MATCH の付け方」を読む
  - 画面のいちばん下に「LINK 欄＋GAIN MATCH・プリセット・取り消し欄」（1 段 40 px か 2 段 72 px。GAIN MATCH が入ってプリセット欄が約 550 px になったので、LINK 欄に追加のつまみがあって幅 1200 未満なら 2 段）

## 専門の係（サブエージェント、`.claude/agents/`）
- 言われたとおりに作るだけにしない。おかしいと思ったら作る前に反対意見・別案を言う
- **mix-engineer**（ミックスエンジニア係）… 新しいプラグイン・アプリや大きめの機能追加は、コードを書く前に呼ぶ。
  「やめたほうがいい」「形を変えれば価値あり」と出たら、そのまま作らず本人に結果を伝えて決めてもらう
- **dsp-inspector**（DSP 検査係）… 音の処理を作った／直したら、push する前に呼ぶ。「直してから」「危ない」なら直して、もう一度呼ぶ
- **organizer**（整理係）… 新しいものを足したとき、本人が「整理したい」と言ったとき。提案だけで、消すのは本人が決めてから
- 係の結果は要点を本人に日本語で伝える（係の返事は本人には見えないため）

## インストール手順（Logic）
1. Actions の実行結果ページ下の「Artifacts」から「<名前>-macOS」をダウンロードして解凍
   （または Releases の「latest」から `<名前>.zip`）
2. ターミナルで:
   ```
   cp -R ~/Downloads/*/*.component ~/Library/Audio/Plug-Ins/Components/
   xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/Components
   ```
3. Logic を起動 → Audio Units → MyPlugins
   出ないときは「Logic Pro → 設定 → プラグインマネージャ」で再スキャン
- Artifacts は90日で消える。消えたら Actions →「Build plugins」→「Run workflow」で、`only` に名前を入れてビルドし直す

## 作ったもの
ここは 1 製品 1 行。くわしい説明は `docs/claude-details.md`、細かい仕組み・ID・版ごとの変更は各フォルダの `NOTES.md`（Claude 用の作業メモ）、本人向けの説明は `README.md`。
版を上げたら NOTES.md に 1 行足し、ここは「何用か・最新版・つながる相手」が変わったときだけ直す。一覧は `MyPlugins/README.md` にも。

### 迷ったときの早見
- リバーブ: Lumen Rooms = 細かく作り込む部屋・ホール、長い響き / Elder Verb = 昔のデジタル機材の色付き / Meld Verb = ボーカルやミックスで自動で引っ込む実用リバーブ
- 聴き比べ: Reference Monitor = 他人の曲と / Mix Time Machine = 自分の前のバウンスと（マスタリング段階で使う） / Balance Scope = トラックに挿す測定器・Plugin Link の配り役
- 揺らす: トレモロ・オートパン・刻みは My Tremolo（中のプラグインのつまみを揺らすのは Mod Host）。フィルターを動かす（オートワウ・スイープ・S&H）は My Filter。
  AIO Guitar の中で歪み・AMP の前に踏むワウ = AIO の WAH（それ以外のフィルターの動きは My Filter）。AIO の AMP の前のフェイザー・ヴァイブ = AIO の WINDMILL
- 古っぽくする（Lo-Fi）: ノイズ・揺れ・歪み・ビット落とし・響き・劣化・エコーをまとめて = Retro Retro（歪みだけは Deca Satu、揺らすだけは My Tremolo）。Lo-Fi の新機能は Retro Retro に足す
- エコー: 普通のエコー（テープ・BBD など）= Echo Drift / 逆再生・音程が変わるエコー・シマー = My Crystal
- ランダムに組み立てる: いくつもの素材を切って重ねて偶然のフレーズを引く = New Phrase（AU 音源。ゲート・刻みは作らず My Tremolo、スタッター・逆再生は中の CHAOS だけ）
- 声: Vox Chop = 声を別の声に変える・声を切って鍵盤で弾く（ボーカルチョップ） / Sample Sculptor = 1 つの音を整える。声の加工の新機能は Vox Chop に足す
- ドラム: Drummer の生ドラムに 808・クラップを重ねて鳴らす = Hybrid Kit（生だけなら Logic の Drum Kit Designer のまま）/ 1 発のサンプルを作る・整える = Sample Sculptor / 手元のサンプルを口マネで探す = Sound Sketch / 太く = Fire Box、突っ込んでもアタックを残す = Drum Transient。
  Hybrid Kit に入れるのはキットの中のこと（部品の VOLUME / TUNE / LENGTH・EDM の層・マイクの混ぜ具合）まで。コンプ・歪み・リバーブは作らない。ドラム音源の新機能は Hybrid Kit に足す（別のドラム音源は作らない。2026-11-12 整理係）
- 鼻歌: Idea Catcher だけ（録ってから解析 → きれいな MIDI → Logic へドラッグ）。口ドラムは本人が「いらない」ので作らない
- 声を文字に: 言ったことを「やること」に = Aside / 会議の記録（自分と相手、議事録）= 書記（Shoki）
- リミッター: 普通のリミッター（2 ミックス・マスター）は本人の Pro-L2 / ドラムは Drum Transient / Forge Strip・Fire Box の最後のリミッターはそれぞれの中だけ
- 抑える: 雑音（サーッ・ファン）・ハム・部屋鳴り・口のピチャ音・息・吹かれを取る = Noise Out / キツい響き・サ行 = Hush Field（Noise Out に De-ess は入れない）
- ダブル・広げる: 1 本のまま広げる（モノにすると元に戻る）= Horizon Spread / 1 本録りの歌・ギターを 2 本録りに（音ごとにずれる別テイク。モノでも厚みが残る）= Twin Take /
  いつも同じずれの加工っぽい厚み = Echo Drift の Chorus Doubler・My Crystal の Detune Double。ダブルの新機能は Twin Take に足す（Horizon Spread の DOUBLE・SHIFT はこれ以上ダブル寄りにしない。歌・ギター用プリセットは本人が使っているので残す、2026-11-12）
- エフェクトをまとめて並べる・iPad で触る: God Rack（中に AU を何個でも。画面で触ったつまみがそのままオートメーションに）。1 個のつまみを LFO などで揺らすのは Mod Host（God Rack に MOD は足さない）
- 参照曲まわりの新機能は Reference Monitor にだけ足す（Balance Scope の REF と二重にしない）。Mod Host は「中のプラグインのつまみを動かす」役。帯域・歪み・自動ゲインはこれ以上足さない（Forge Strip の仕事）

### 忘れると困ること
- **仕事のリンク（URL）は公開リポジトリに書かない**。Num Deck の本人の設定ファイル（~/Library/Application Support/Num Deck）にだけ入れる
- ソースを共有しているので、変えたら相手もビルドする: My Tremolo → AIO Guitar・My Filter・My Crystal・Retro Retro / Wool Fuzz・Porch Drive → AIO Guitar
- 音のファイル（Logic の録音など）・相手製品の録音データはリポジトリに入れない
- AIO Guitar に足すのは AMP の前の足元のペダルだけ（箱は 7 個で打ち止め）。ディレイ・リバーブ・DOUBLE は入れない。アンプは今の 5 種類を残して足す
- Vox Chop に空間系・歪み・ボコーダー・ケロケロは入れない。Horizon Spread の歌・ギター用プリセットは消さない
- 製品を直す・機能を足す前に、`docs/claude-details.md` のその製品の項と、フォルダの NOTES.md を読む（本人が決めた「入れないもの」が書いてある）

### プラグイン（AU）
- Wool Fuzz（WoolFuzz）1.1.0 … ビッグマフ系ファズ
- Porch Drive（PorchDrive）1.1.0 … BD-2系ブルースドライブ
- Lumen Rooms（LumenRooms）1.5.1 … 映画・ポップス向けの広くなめらかな部屋のリバーブ（初期反射＋リバーブ、ECHO、EQ、テンポ同期、FREEZE、自前のプリセット画面）
- Elder Verb（ElderVerb）1.1.1 … 70〜80 年代のデジタルリバーブ機材ふう
- Meld Verb（MeldVerb）1.2.1 … EARLY / PLATE / HALL を三角形の BLEND パッドで混ぜる
- Balance Scope（BalanceScope）1.3.1 … 帯域バランス解析
- Horizon Spread（HorizonSpread）1.4.2 … ステレオ感の全部入り（Side だけ加工）
- Hush Field（HushField）1.2.3 … 動的レゾナンス抑制
- Fader Pilot（FaderPilot）1.2.0 … ボーカルのフェーダーを自動で上げ下げ（遅延ゼロ）
- Gain Stage（GainStage）1.1.0 … トラックの入口の音量をワンクリックでそろえる（遅延ゼロ）
- Sample Sculptor（SampleSculptor）1.2.0 … サンプル編集（AU 音源 aumu Smsc）
- Echo Drift（EchoDrift）1.3.3 … テープ・BBD・ラジオ・コーラス系 31 スタイルのディレイ
- Fire Box（FireBox）1.2.2 … 太く・大きくする全部入り
- Mod Host（ModHost）1.2.0 … 好きな AU を中に読み込み、MOD 1〜4（LFO / ENV / SIDECHAIN / RANDOM / STEPS / LINK）でつまみを動かす
- AIO Guitar（AIOGuitar）0.9.0 … 本人のエレキをライン録りした音で鳴らす全部入りギター音源（AU 音源 aumu Aiog ＋単体アプリ、CMakeLists の ALSO_APP で AIOGuitar-App.zip も）
- Forge Strip（ForgeStrip）1.3.2 … 11 モジュールのチャンネルストリップ（並び替え可、最後にリミッター）
- Vox Chop（VoxChop）1.0.0 … 自分の声を別の声に変えて、切って鍵盤で弾く AU 音源（aumu Vxch）
- Drum Transient（DrumTransient）1.1.0 … ドラム専用のトランジェント・リミッター
- Deca Satu（DecaSatu）1.1.0 … トラック用サチュレーター
- My Tremolo（MyTremolo）1.1.1 … トレモロの全部入り
- My Filter（MyFilter）1.1.0 … 音に合わせて動くフィルターの全部入り
- My Crystal（MyCrystal）1.0.0 … 音を短く切って音程を変え・逆再生しながら重ねるエコー
- Noise Out（NoiseOut）1.1.0 … 録った音の雑音・ハム・部屋鳴り・口のピチャ音・息・吹かれを取る
- Twin Take（TwinTake）1.2.0 … 1 本録りの歌・ギターを「2 回録って重ねた」ように聞かせるダブラー（2026-11-11。提案の Double Take は実在製品名なので改名）
- Retro Retro（RetroRetro）1.0.0 … 音を古っぽくする全部入り
- Hybrid Kit（HybridKit）0.2.0 … 生ドラム＋EDM のドラム音源（AU 音源 aumu Hbkt）
- New Phrase（フォルダは ScrapQuilt のまま）1.6.0 … 素材の音を ROLL でランダムに 1〜32 層へ割り当て、テンポに合わせて切って並べる AU 音源（aumu Sqlt）
- God Rack（GodRack）0.1.1 … Ableton のデバイス欄のように、トラックに 1 つ挿して中に市販・自作の AU を 16 個まで並べる入れ物（2026-12-13 本人。Figma「Rack（仮）UI 相談」で決定）

### 単体 Mac アプリ（.app）
- Reference Monitor（ReferenceMonitor）1.6.0 … 他人の曲との聴き比べ（macOS 14.2〜、プロセスタップで Logic とミュージックの音を受ける）
- Mix Time Machine（MixTimeMachine）1.0.0 … バウンス履歴と聴き比べ
- Num Deck（NumDeck）1.28.0 … テンキーに Logic などの操作を割り当てる（3×3 タイル画面、Logic Pro / 業務モード、マクロ、2 画面）
- Idea Catcher（IdeaCatcher）1.5.0 … 思いつきの鼻歌を録って、キー・テンポ入りの MIDI にするメニューバー常駐アプリ
- Sound Sketch（SoundSketch）1.0.0 … 口マネで手元のサンプルを探す
- Aside（Aside）1.1.0 … ひとりごと秘書
- 書記（Shoki）1.0.0 … オンライン会議の書記（2026-11-18）

### Plugin Link（MyPlugins/Shared/PluginLink.h・PluginLinkJuce.h）
自作プラグイン同士の連携（共有メモリの掲示板、LINK 1〜4、FROM で相手選び）。詳しい並び・今つながっているもの・空き番号は `MyPlugins/Shared/NOTES.md`。
新しくつなぐときは Kind と送る数値の番号を PluginLink.h に足す。Kind 6・7（削除した Reference・Nebula）は空き番号のまま使い回さない。Forge は独自の 200 / 201（Forge Mixer は削除）

### やめたもの（作り直さない。ソースは git の履歴にだけ残る）
- Velvet Tamer（Vltm）… 2026-11-06。ややこしいので Hush Field に一本化
- Hum Keys … 2026-11-06。その場で MIDI にする遅れ（低い声で 30〜90 ms）が仕組み上縮められず「疲れる」。クオンタイズ・手直しは Idea Catcher に移した
- Hit Sculptor（Htsc）・Flipside（Flps）… 2026-11-06。本人の意図は「サンプル編集」だったので Sample Sculptor にまとめた
- AIO Effecter（Aifx）… 2026-12-02。Guitar Rig 7 Pro の部品を測って真似たラック型（0.15.0 まで）。本人が Guitar Rig 7 Pro を買ったので「真似て作ったものは全部消して」。測定の記録 build/aiofx（53 GB）もゴミ箱へ。AIO Guitar のペダル（回路から作った自作）は残す
- Third Time … 2026-11-06。「うっとうしい」
- Forge Mixer（Frgm）… 2026-11-06。本人「消そっか」
- Nebula Reverb（Nbrv）… 2026-11-06。Lumen Rooms と被るので
- Reference（プラグイン、Rfrc）… 2026-11-06。Reference Monitor（アプリ）で足りる
- Resume Card … 2026-11-06。「うっとうしい」
- 消したものの zip は、build.yml が Releases の latest から自動で消す（MyPlugins/ にフォルダがないもの）

## Claude からの提案（余った利用枠の活用）
- Claude が自分で「次に作るもの・直すもの」を3つ提案し、本人が「GO」を出したら作る仕組み。指示書は `ideas/PROPOSAL_PROMPT.md`
- 2つの入口:
  - クラウドの定期実行（スケジュールタスク「プラグイン提案」。2026-11-09 から停止中）… 提案を `ideas/proposals/` に保存して push、スマホに通知
  - Mac の残量チェック（`tools/usage-watch/`）… 使用率 50% 以下でリセットまで1時間以内なら、提案を `~/Documents/Claudeの提案/` に保存して Mac に通知
- 「GO 2」「GO 1 3」と言われたら: その会話の提案（なければ `ideas/proposals/` か `~/Documents/Claudeの提案/` の一番新しいもの）の
  その番号を、このファイルの決まりどおりに作ってビルドまで確認する。終わったら提案ファイルのその項目に「→ GO 済み（日付）」と書き足す
- 提案の段階ではコードを変えない

## 夜の健康診断
- Mac が毎晩 3 時に測り（launchd）、毎朝 7:30 の定期実行が `build/health/reports/` に報告する。報告の段階ではコードを直さない
- 「健康診断の 1 を直して」と言われたら、いちばん新しい報告のその番号を、いつもの決まり（DSP 検査係 → push → ビルド → インストール）で直す
- 仕様と決めたものは KNOWN.md へ（本人が決める）。仕組みと手での動かし方は `docs/claude-details.md` の「夜の健康診断」と `tools/health-check/README.md`

## 単体アプリ（.app）を Mac に入れるとき
- `tools/install-app.sh <名前>`（例: `tools/install-app.sh NumDeck`）で、Releases の latest から ~/Applications に入れる
- この Mac には専用の署名「MyPlugins Local Signing」がある（キーチェーン ~/Library/Keychains/myplugins-signing.keychain-db、
  パスワードは ~/.config/myplugins/signing-keychain-pass）。スクリプトがこれで署名し直すので、
  アクセシビリティなどの許可が更新のたびに外れない（アドホック署名のままだと毎回外れる）
- キーチェーン操作はサンドボックスの外で実行する必要がある

## Mac の Claude Code で作業するとき
- このフォルダで作業していれば、ここで直接ビルドもできる（本人が頼んだときだけ）:
  ```
  cmake -S MyPlugins/<名前> -B build/<名前> -G Xcode -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"
  cmake --build build/<名前> --config Release --target <名前>_AU
  ```
  （Xcode と CMake が必要。`COPY_AFTER_BUILD` で ~/Library/Audio/Plug-Ins/Components に自動で入る）
- 入ったプラグインは `auval -a` で一覧、`auval -v aufx <PLUGIN_CODE> Mypl` で検査できる
- GitHub の Mac が借りられないときは、build/tools/venv の cmake + Ninja + build/_juce でこの Mac でビルドできる（本人が頼んだとき）
- `build/` はコミットしない
