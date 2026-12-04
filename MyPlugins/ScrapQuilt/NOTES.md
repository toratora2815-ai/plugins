# New Phrase（旧 Scrap Quilt） — 作業メモ（Claude 用）

本人向けの説明は README.md。ここは中身の仕組み・ID・版ごとの変更の記録です。

New Phrase（旧 Scrap Quilt、フォルダ ScrapQuilt）… 素材入れに放り込んだ音をランダムに切って重ね、テンポに合ったフレーズにする AU 音源（aumu **Sqlt**）。
2026-12-03 本人「Splice で拾った音をランダムに入れて、意図しない音を作りたい」。参考は phrz（nokbeats）と Masscut（noiz audio）。
ミックスエンジニア係「形を変えれば価値あり」: phrz の全部入りにしない、ゲートは作らず My Tremolo に（RANDOM PATTERN は未着手）、fx はリバース・繰り返しだけ、キー検出は後回し、低音は同時に 1 層、層ごとに音量をそろえる。
本人の決定: 層の数は 1〜8 で選べる（1 つの素材を組み替えるのも可）、Logic のテンポで鳴る、素材はフォルダから勝手に引かずに「プラグインの中の素材入れ」へドラッグ&ドロップし、× ですぐ出せる。
名前は係の案。phrz の円形表示・style 名・new phrase / keep の言い方、Masscut の MASS / RECAST は使っていない。

## 仕組み
- Source/QuiltEngine.h（JUCE なし、tools/render.cpp で数値テスト）
  - Sample: 元の音（ステレオまで）と、高く読む用の写し 4 段（前の段を窓付き sinc 49 タップ・0.22·fs で切って 1/2 に間引く）。
    読む速さ / 2^k が 1.3 以下になる段 k を読む（折り返しは 20 kHz より上だけ。+5〜+7 半音では 14〜16 kHz から上が少し落ちる）（+24 半音・96k の素材でも折り返さない。メモリは元の約 1.9 倍）
  - analyse: 立ち上がり = 5 ms ごと・差分の 10 ms エネルギーが前 30 ms の最小より 8 dB 上（最大 −45 dB 以上、50 ms 空ける、2 ms 前へ）。
    音量 = 100 Hz の 1 次 HP の 50 ms RMS のうち最大から 25 dB 以内の平均（低音だけの素材は全体の RMS の半分と比べる）を −20 dBFS へ、ピーク 1.2 まで、−24〜+12 dB。
    low = 150 Hz の 2 段 LP のエネルギーの割合、0.45 より上で bassy
  - build: 升ごとの値は rnd(seed, 升, 種類) のハッシュ。並び方は層ごとに ばらまき / 一定の間隔 / かたまり。発音 = rnd < DENSITY × min(1, 2/√層数) × 重み（拍の頭 ×1.15）。
    長さ = (1 + (1−CHOP)^1.5 × 7) × (0.5〜1.5) 升。素材の位置は 立ち上がりから（CHAOS×0.6 の確率ででたらめな所）。音程は PITCH の確率で ±12, 7, −5, 5, … の表から（低音の素材は +7 まで）。
    逆再生 CHAOS×0.35、繰り返し CHAOS×0.45 で 2〜4 回（長さを割る。1 升 = 12 tick なので割り切れる。繰り返しの間はほかの音を置かない）。
    tick 順に並べてから、層は 1 音ずつ（次の音で切る）、bassy の層どうしは重なる音を落とす
  - Player: tick（1 升の 1/12）の境目で発音、Hermite 補間、フェード 1.5 ms / 5 ms（素材の端・長さの終わりの手前で始める）、層ごと 2 声＋試聴 1 声。
    retarget: フレーズが替わったら、素材が替わった層・層数から外れた層の声をフェード（CLEAR・× ですぐ止まる）
  - 出口 = 合計 × LEVEL / √max(1, 層数/2)、softClip（0.9 から上だけ tanh で 1.0 へ）
- PluginProcessor
  - 素材入れ: poolPaths（順番）と loaded（パス → Sample）、failed、loadQueue。裏のスレッド（20 ms ごと）が 1 つずつ読む（AudioFormatManager、頭 20 秒）。
    空の層には読めたとたんに入れる。まとめて入れたとき最初の 1 つが全部の層に入らないよう、自動で入れた層（autoMask）がほかの層と同じ素材なら、次に読めた素材に替える
  - 層 = パスと種（LayerState）。ROLL は HOLD 以外を外してから順に選ぶ（ほかの層と被らない素材を優先）。履歴 64、KEEP 4（層＋構造のつまみ 7 個の正規化値）
  - フレーズの受け渡し: 裏のスレッドで build → pending。オーディオは pubLock.tryEnter で、retired が空のときだけ受け取る（古いものは retired へ、裏で捨てる）
  - 外した素材は sampleGrave に入れ、use_count == 1 かつ playing == 0 で捨てる（Sample::playing は声の開始・終わりで増減）
  - 試聴: フレーズと同じ受け渡し（previewPending → audioPreview、古いものは retiredPreview → 裏で sampleGrave へ）。試聴の声は 2 つでフェードで入れ替える
  - フォルダを落としたときに中を探すのは裏のスレッド（addQueue → expandAdds）
  - バイパス中は Player::stopNow（描かないとフェードが進まないため）
  - 停止・巻き戻し・飛び（0.02 拍＋ブロックの 0.6 倍より大きいずれ。テンポの変化では切らない）・reset で killAll（5 ms フェード）。止まっている間は PLAY WHILE STOPPED なら自分の時計（0 拍から）
  - オフライン書き出し（isNonRealtime）では読み込み・作り直しが終わるまで最大 20 秒待つ
  - DRAG WAV: 2 周鳴らして 2 周目を残す（余韻が頭に回り込んで、ループのつなぎ目が出ない）。~/Music/Scrap Quilt、24 bit ステレオ、ホストのレート
  - 状態: apvts ＋ QUILT（POOL のパス、LAYERS のパス・種・HOLD、KEEPS）。履歴は保存しない
- MIDI: C1（36）= ROLL、C#1〜E1 = KEEP 1〜4 を呼ぶ（オーディオで旗を立てるだけ、裏のスレッドが 5 ms ごとに見る。数十 ms 遅れる → README で「1/16 前に置く」）。
  C1 の種 = midiSeedBase（曲に保存）^ 位置（1/64 拍）× 定数。ROLL は HOLD 以外を先に空けてから選ぶので、同じ位置なら再生でもバウンスでも同じ。
  KEEP のつまみはメッセージのスレッドで動かす（callAsync、alive の旗、begin/endChangeGesture。paramsPending を waitForWork も待つ。作り直しはつまみがそろってから）
  - setStateInformation は同じパスの素材を読み直さない
- パラメーター ID: count（1〜32）, bars, grid, density, chop, pitch, chaos, transpose, level, vol1〜8, mute1〜8, linkGroup, mode, every, evolve, vol9〜32・mute9〜32（1.6.0、版ヒント 3。前の並びを変えないよう最後に）
- Plugin Link: LINK 欄だけ（Kind 28 は未登録）。GAIN MATCH は音源なので付けない

## テスト
- tools/render.cpp（エンジン）: NaN・ピーク・CPU（約 1,400 倍速）・同じ種なら同じ・DENSITY は足すだけ・低音は 1 層・ブロックの大きさ・切れ目のプチノイズ・声が残らない
- build/sqtest/proc/main.cpp（コミットしない。実際のプロセッサーに WAV を入れる）: 読めないファイル・まとめて入れたとき別々の素材・ROLL・戻る・HOLD・KEEP・MIDI・保存して開き直すと同じ音・
  つまみの端・DRAG WAV の長さ・停止・試聴・別スレッドで出し入れしながら鳴らす・CLEAR・位置の飛び

## 版
- 1.0.0（2026-12-03）最初の版（DSP 検査係の指摘 6 つ ＝ 折り返し・バイパス後のプチ・C1 の種・試聴の受け渡し・繰り返しの並べ替え・読み直しを直し、再検査「渡してよい」の残り 3 つも直した）
- 1.0.1（2026-12-03）右下の LENGTH・GRID の箱が画面の右にはみ出して LEVEL に重なっていたのを直した（箱の幅を先に取ってから、つまみを並べる）。画面の確認は build/sqsnap（コミットしない）
- 1.1.0（2026-12-03）画面を作り直した（本人「洗練されてない、参考の方が洗練されてる」）。生成りの地に墨色・細い線・色は層の布の色と朱色だけ、Avenir Next。つまみは細い線（LineSlider）、LENGTH・GRID は文字の切り替え（Segments、名前は BARS・GRID）、逆再生の片は斜線。参考の輪の表示・等幅の小文字・並びはまねしていない。音の処理は変えていない
- 1.2.0（2026-12-03）名前を New Phrase に（本人「名前をニューフレーズにして」）。PRODUCT_NAME・画面の題名・書き出し先 ~/Music/New Phrase だけ変えた。コード Sqlt、フォルダ・ターゲット・zip 名 ScrapQuilt、プリセットのフォルダ名 "ScrapQuilt"、Plugin Link Kind 28 はそのまま（曲・プリセットがそのまま開ける）
- 1.3.0（2026-12-04）本人「2 小節は短い、8 小節は欲しい・無限生成がほしい・棒をドラッグして開始を動かしたい・文字が小さい」→ ミックスエンジニア係「形を変えれば価値あり」→ 本人が選んだ形で:
  - BARS に 8（パラメーターの選択肢を足した。保存は番号なので前の曲は同じ長さで開く）。8 小節は gen を 4 小節で 2 回（種 seed と seed*2654435761+0x5bd1e995）、後半は拍ごとに前半の写し / 別の種、確率 0.15+0.35×CHAOS、最後の 1 小節はいつも別
  - MODE LOOP / ENDLESS（ID mode、every 1/2/4、evolve 1 LAYER / ALL、版のヒント 2）。周の頭の 1 拍前に evolveReqPpq → 裏の evolve(at)（種 = midiSeedBase ^ 位置、1 LAYER は周の番号で HOLD 以外を順番）→ publish(ph, at)。
    オーディオは位置のあとで受け取り、swapAt でブロックを分けて周の頭ちょうどに切り替え。外したフレーズは outgoing → 次のブロックで retired（オーディオで最後の参照を落とさない）。巻き戻し・サイクルは待たずに切り替え、lastEvolveAsked を戻す
  - ENDLESS のテイク（take、鳴った順に phrase と周の数。最大 256 小節、曲には保存しない。mode を変えたら空に、NEW TAKE で空に）。exportWav は take を順に鳴らして少しずつ書く（最後の 1 周を先に鳴らして捨てる）。ENDLESS の途中のつまみ・片の変更は take の最後に反映
  - 片の編集: LayerState.moves（元の tick → dt tick・ds 秒、Event.origTick / edited）。ドラッグ = 鳴る位置、Option = 素材の鳴らし始め、ダブルクリックで戻す、動かした層は自動で HOLD。保存は LAYERS の L の "m"。ROLL・↻ でその層の分は消え、bars・grid を変えたら全部消す
  - 低音の重なり除けは HOLD の層 → 番号の若い層の順（LayerPlan.keep。ENDLESS で HOLD の低音が消えないように）
  - 画面: 文字を全部 1.18 倍、層の表示の上に MODE / EVERY / CHANGE / VIEW（全部・前半・後半）、上の帯に NEW TAKE、DRAG WAV にテイクの小節数
  - DSP 検査係の 1 回目「直してから」で直した: swapAt は切り捨て（四捨五入だと周の頭の 1 拍目が約半分抜けた）/ evolve の種と 1 LAYER の層の選び方に候補の層の今の seed（uint64 の mix）を混ぜる（サイクルで毎周変わり、同じ層ばかりにならない）/
    周の頭を待つ pending があるうちの作り直しは pendingAt を引き継ぐ（前倒しにしない）/ 0 サンプルのブロックはすぐ return / 書き出しは 20 分を超えたら頭の周から落とす・同じ中身なら前のファイルを使い回す /
    引き直しの頼みは素材の読み込みより先、building は exchange より先。検査のテストは build/sqinspect。2 回目「渡してよい」
- 1.4.0（2026-12-04）Figma で画面の相談（ファイル「New Phrase UI」、相談点 7 つ）→ 本人: 上の 2 段・つまみ欄・色はそのまま、次の 4 つを:
  - 層の左の欄 236 → 160 px（行が 62 px 以上 = 名前 / 音量 / ボタンの 3 段、40 以上 = 名前 + 1 段、それより低い = 名前なし。名前は HOLD のツールチップに）
  - VIEW（全部・前半・後半）をやめて ZOOM − + ALL と横スクロール（QuiltView.zoom / start、ScrollBar、⌘ホイール・ピンチ、maxZoom = max(2, 小節数)、再生位置を follow、手でスクロールしたら 2.5 秒は追わない）
  - 素材入れは左下（下の帯 150 px の左 340 px、ListBox がスクロール）、つまみ欄はその右で短く、層は横いっぱい（qx = 24）。
    最初は「つまみ欄を左端から」にしたが、Figma で見た本人「つまみ欄が長すぎ。素材入れを下に落として層を横に長く」でこの形に
  - TAKE の帯（TakeStrip、processor.takeLayout() = 周ごとの小節数。ENDLESS のときだけ層の下に 22 px）
- 1.5.0（2026-12-05）Figma で決定版 1.4.0 を見た本人「素材入れは層の左とほぼ同じ。いらない。機能は層の左に。8 個を超えることはない。S・M・×、ドラッグで外す・入れる」→
  - maxPool 48 → 8（古い曲で多いときは、層が使っている素材を先に残して 8 個に）。素材が LAYERS より多くなったら LAYERS を上げる（callAsync、上げるだけ）
  - 層の左: 名前（LayerName。クリック = 試聴、プラグインの外へドラッグして放す = 外す、右に長さ・BASS）、× = 外す、S = ソロ（soloMask、保存しない。processBlock・exportWav のゲイン）
  - 層の行にファイル 1 つを落とす = addFileToLayer（読み込み済みならその層に、未読は pendingAssign で読み終わりに。いっぱいなら この層だけの素材 → 見えていない素材 → この層の素材 を出して入れ替え）。それ以外の所に落とす = 足す
  - ScrapBin を削除。つまみは下に 1 列（全部 small）、LINK の横に SOUNDS n / 8・+ ADD・CLEAR。stripW 160 → 180（S・× の分）
  - DSP 検査係 1 回目「直してから」で直した: 読み込み済みを層に置いたら autoMask を外す / sampleGrave を重ねない（試聴→外す で解放されなかった。前からの不具合）/
    ソロは見えている層だけ（画面を閉じて LAYERS が減ると無音だった）/ 読めなかった素材を落とし直したら読み直す・setState で pendingAssign を消す / LAYERS の自動上げにジェスチャー。検査のテストは build/sqinspect/v150。2 回目「渡してよい」
- 1.6.0（2026-12-05）本人「上限 8 個を無制限に。10 は超えないと思うけど、超えたくなった時に超えれないのは不便。8 個が何もしなくても見える数で、それ以上はスクロール」→ 質問に「9 本以上も同時に鳴らす」
  - sq::maxLayers 8 → 32（声 66）。LAYERS 1〜32。マスク（soloMask・autoMask・usedBy）は 64 ビット、bit(L)
  - 素材は無制限（maxPool をなくした）。層に落とすと足してその層へ（入れ替えない）。フォルダは 1 つから頭の 64 個（maxFolderFiles）まで。setState の 8 個に絞る処理も削除
  - 古い曲: 9 本目からの層は空（種は層ごとに別）。KEEPS に fmt=2、fmt なし（1.5.0 まで）の KEEP は count の割合を 1〜8 用 → 1〜32 用に直す
  - 画面: 見えるのは 8 段（QuiltView::visMax）。それより多いと右端に縦のバー（vbar）、firstRow から 8 段だけ描く・層の左の欄も見えている段だけ置く。
    縦のホイール = 層を上下（層の左の欄の上でもエディターから渡す。音量のバーはホイールで動かさない）、横のホイール・Shift ＋ ホイール = 時間を横に。
    ファイルを持ってきて上下の端に寄せると 1 段ずつスクロール。8 本より多いときは色の印の上に層の番号。層 9〜32 の色は同じ 8 色を周ごとに暗く・明るく
  - DSP 検査係 1 回目「直してから」: mute9〜32 の版ヒントが 1 のままで AU の番号が 7 個ずれていた → 3 に。LAYERS の自動上げは 8 まで（フォルダですぐ 32 層にならない）。
    自分のプリセット（PresetBar は割合で保存）の LAYERS は 1.5.0 のものがずれる → README に書いた（保存済みのものはなかった）。メモリの上限はなし（本人の「無制限」どおり。64 個で約 0.9 GB）。
    render の 33 × 66 の回しはブロック 1 で 8 %（48k）→ 今は直さない。検査のテストは build/sqinspect/v160
