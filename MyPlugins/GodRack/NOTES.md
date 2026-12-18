# God Rack — 作業メモ（Claude 用）

本人向けの説明は README.md。

- 2026-12-13 本人の案（Ableton のデバイス欄を Logic に）→ ミックスエンジニア係「形を変えれば価値あり」（純正は入らない、選択トラックの追従は Logic のリンク＋スロット 1 で足りる、Mod Host は広げず別に）→ 本人が Figma（ファイル「Rack（仮）UI 相談」）で決定:
  純正なしで OK / 追従は Logic のリンク / iPad はマウス / 帯は ON・名前・メーターだけ / 何個でも開いて横スクロール / 割り当ては LEARN と AUTO の両方 / 入れ替え中に一瞬ずれても OK / すぐ作る / 名前 God Rack
- 本人の一番の希望: 「つまみを使いたくない。Pro-Q の画面で描いた分がそのままオートメーションになるように」→ AUTO 1〜128

## 仕組み
- AU を読むのは Mod Host と同じ（AuList.cpp は Mod Host からコピー、namespace gr。JUCE_PLUGINHOST_AU、createPluginInstanceAsync）。Shared に移していない（Shared を変えると全部ビルドになるため）
- スロット（gr::Slot）: uid（ラック内で一意、保存。割り当ての目印）、desc、inst、savedXml（読めていない間・この Mac にない間はそのまま保存し直す）、bypass、open
- 音: スロットごとにリング 2^17 で「中の遅れぶん遅らせた素通り」を作り、BYPASS は 20 ms で素通りへクロスフェード → BYPASS でも全体の遅れは同じ。ラックの遅れ = 中の遅れの合計
  hostLock を TryLock、取れない間は素通り。中が 1e4 超え・NaN を出したら 0。モノのトラックは中を 2ch で回し、出口は平均
- パラメーター（Logic の番号の順）: macro1〜8、autoOn、auto001〜128、gainMatch、linkGroup。macro・auto は gr::NamedParam（getName を後から変える。変えたら updateHostDisplay(withParameterInfoChanged)）
  名前: MACRO =「M1 <自分で付けた名前 or 最初のつまみ名>」、AUTO =「<エフェクト名>: <つまみ名>」、空きは「（空き 23）」
- 割り当て（touched、mapLock）: 中のプラグインの AudioProcessorListener から
  - 人の操作かどうか: つかんでいる最中（ジェスチャー）か、こちらが最後に入れてから 300 ms 過ぎていて値も違う（lastSet / lastSetMs。音のスレッドで入れた値の知らせは遅れて別スレッドで返ってくるため）
  - LEARN 中ならその MACRO につなぐ（そのつかみの間は AUTO を作らない。MACRO の値をそのつまみの今の位置に合わせる）
  - AUTO ON: ジェスチャーの始まりで空き番号に割り当て、以後の値を setValueNotifyingHost（Logic の Latch / Touch でそのまま書ける）。ジェスチャーを送らないプラグインは同じつまみが 600 ms に 3 回動いたら割り当て（プリセットの読み込みで埋まらない）。MACRO がつないでいるつまみには作らない
- 再生: processBlock の頭で MACRO / AUTO の値が変わっていたら中のつまみへ setValue（読み込み中で入れられなかった分は、読めてから入れ直す）
- 保存: GODRACKSTATE ＝ apvts（＋ GainMatch）＋ RACK（SLOT: PLUGIN・PSTATE、MACRO: T uid/idx/name/lo/hi、AUTO: k uid/idx/name）。番号が変わっていたらつまみ名で探し直す（resolveTargets）
  RACK のプリセット（.godrack）は同じ RACK に MACRO / AUTO の値も入れたもの。読んだら gainMatch.requestRelearn
- 画面: RackArea が横スクロールを自前で（ScrollBar）。本物の画面（NSView）は途中で切れないので、全部見えているカードだけ出し、はみ出しているものは名前の札。高さは開いている画面のいちばん高いものに合わせて自動、幅はユーザーが変えられる（保存）
- Plugin Link: Kind 29（未登録、LINK 欄だけ）。PresetBar は取り消し専用（自前の RACK があるため）
- テスト: build/grtest/main.cpp（コミットしない）。Apple の AULowpass / AUDelay と Noise Out で、自動割り当て・エコー・LEARN・保存・BYPASS の遅れ・外したとき

## 版
- 0.1.0（2026-12-13）: 最初の版
- 0.1.1（2026-12-15）: + ADD のメニューの上に Logic の「プラグインお気に入り」（プラグインマネージャのカテゴリで名前にお気に入り / Favorite があるもの）をそのまま並べ、ほかのカテゴリは Logic categories に。~/Music/Audio Music Apps/Databases/Tags/<種類>-<コード>-<メーカー>.tagset（plist、tags の値が "user" のもの）と MusicApps.properties の sorting を読む。メニューを開くたびに読み直す。Logic のトラックのスロットに挿したプラグインはラックから見えない（AU からは同じトラックの他のスロットが見えない）
- 0.1.5（2026-12-18）: 0.1.2〜0.1.4（Codex）の外側の Viewport（縦スクロール）をやめ、MACRO（macroH 168→96、つまみを左・名前と LEARN を右）と下の欄を下に固定。エディターの高さは画面に入る高さまで（HostWindow.mm: NSWindow の frame − エディターの大きさ = Logic の枠、visibleFrame から引く。0.5 秒ごとに測り直すので別の画面へ動かしても追う）。MAXIMIZE は推測の数字（−24 / −164）をやめ、この計算でぴったり＋窓を画面の左上へ動かす、RESTORE で元の大きさと場所。高すぎる中の画面は縦横比を保って setSize で縮めてみる（SlotCard::fitHeight、縮められなければ「高すぎる」の札）。Logic の窓の本物の緑ボタンは付けない（Logic の窓は Logic のもの。リンクで中身が入れ替わる窓に手を入れると落ちる危険）
- 0.1.6（2026-12-18）: 本人「MAXIMIZE いらん。MacBook と Sidecar の iPad の 2 つの画面に合わせて」→ MAXIMIZE をやめて FIT ▾（proc.fitScreen、既定 ON、状態に保存）。広さは推測せず、実際に画面に出ている位置から測る（measureRoom: getScreenBounds と Displays の userBounds の差、0.5 秒ごと）。Show on = NSScreen の localizedName、窓をその画面の visibleFrame の左上へ。0.1.5 の NSWindow の枠からの計算（hostFit）は外した（Logic でずれてマクロが画面の外に出た）。開いた画面は縦横比を保って場所いっぱいに広げる（SlotCard::fitTo、同じ広さで 2 回は頼まない）。中の画面の大きさが変わった知らせから updateSize を直接呼ぶと入れ子で止まらなくなったので、AsyncUpdater で後から（build/grtest で画面に出す試験で見つけた）
- 0.1.7（2026-12-18）: Hush Field が右で切れていた。JUCE で作った AU（自作のほぼ全部）は、ホストが AU の NSView の枠を変えても中の JUCE の画面は元の大きさのまま（build/grtest/hush.mm で確認: 枠 1144x770 / 中身 1040x700）→ 枠だけ縮むと切れる。fitTo で大きさを頼んだ 0.4 秒後に、AU の NSView の中身が 1 枚でその大きさが枠と違えば（gr::pluginViewFollows）中身の大きさに戻して fixedSize（もう変えない）。FabFilter は中身ごと変わるので今までどおり広がる
- 0.1.8（2026-12-18）: 中の Mac の部品（AU の NSView）を切り抜けるようにした。カードごとに GodRackClipView_1（HostWindow.mm、flipped、clipsToBounds、何もない所の hitTest は nil）を God Rack の NSView に足し、bounds の原点を frame と同じにして（中の座標 = 画面全体の座標のまま、JUCE の NSViewAttachment が置く位置をそのまま使える）AU の NSView をその中へ移す。見せる四角 = カードの本体 ∩ ラックの見えている所。これで横スクロールの途中のカードも本物の画面が見え（「scroll to see」の札は廃止）、大きさを変えられない高すぎる画面（JUCE の AU = 自作）は右の縦バーで送れる（「taller than the space」の札も廃止）。build/grtest/clip.mm で確認: Hush Field 1040x700 を 393 の高さに切り抜き
