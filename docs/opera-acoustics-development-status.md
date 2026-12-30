# 開発状況 (フェーズ0–5)

記録日: 2026-07-16。対象 branch: `claude/opera-acoustics`
(フェーズ0/1 はコミット 093bcc4 済み、フェーズ2 は作業ツリー上で実装中、
フェーズ3/4/5 は作業ツリー上で実装済み)。

## 1. フェーズ進捗表

| フェーズ | 内容 | 状態 | 根拠 (実在する成果物) |
|---|---|---|---|
| 0 | 事前調査・基準記録・ライセンス調査 | **完了** | `docs/opera-acoustics-existing-analysis.md` / `opera-acoustics-baseline.md` (selftest 1560 checks 実測) / `licensing-review.md` |
| 1 | C++14 音響分析コア (RIR パイプライン + WAV I/O + テスト) | **完了** | `src/acoustics/core/` (RirAnalyzer ほか 9 モジュール)、`src/acoustics/io/` (WavReader/Writer)、`tests/acoustics/` 6 テスト + 生成器。検証 392 checks / 0 failures (`docs/opera-acoustics-validation.md`) |
| 2 | GUI 統合 (C API / Qt アダプター / RirAnalysisTab / .ofdx / CI) | **完了 (2026-08-23)** | CMake ターゲット分離 (`ofdx_acoustic_core` C++14 固定 / `ofdx_acoustic_c_api`)、C API 実装 + 純 C テスト (`test_c_api.c`)、`QtAcousticAdapter`、`OperaAcousticSettings`、`.ofdx opera_analysis` save/load、CI への ctest 追加、`RirAnalysisTab` と MainWindow 統合、schemaVersion "1.1" 書き出し (§2 の 1〜6 をすべて消化) |
| 3 | 歌声信号分析 (VocalAnalyzer: YIN F0 / ピッチ安定性 / ビブラート / LTAS / 重心 / HNR / H1–H8 / 帯域エネルギー / 歌手フォルマント比 / フォルマント F1–F3 (LPC — 負債 #14)) | **実装済み** | `src/acoustics/core/` VocalAnalyzer + FormantEstimator (C++14)、`VocalAnalysisTab`。定義: `docs/opera-acoustic-metrics.md` §10、ADR-0006 |
| 4 | 可聴化 (ConvolutionEngine: 自前 radix-2 FFT + Overlap-Add、A/B = ドライ/ウェット WAV 書き出し) | **実装済み** | `src/acoustics/core/` Fft / ConvolutionEngine、`AuralizationTab`、`.ofdx` `opera_analysis.auralization`。ADR-0005。旧フェーズ4 計画分 (ST 系 / G 絶対値 / 校正ワークフロー / レポート出力) は残課題へ移動 (§3 負債 #10) |
| 5 | 外部音響ソルバー連携 (AcousticRunner QProcess 疎結合・AcousticBackend 5 値・出力契約・モックソルバー CI・AcousticFdtdEstimator) | **実装済み** | `src/acoustics/qt/AcousticRunner`、`AcousticSolverTab`、`.ofdx` `opera_analysis.solver`、CI モックソルバー統合テスト。ADR-0004 / ADR-0007 |

## 2. フェーズ2 の残作業 (実装中 → 完了の条件)

1. **RirAnalysisTab の実装**: `src/tabs/` に新規タブ (WAV 選択、設定
   編集、分析実行、指標テーブル (品質 3 値表示)、波形 / Schroeder
   減衰カーブの MiniPlot 表示、反射時間区分の表示)。
2. **MainWindow 統合**: 音響ドメインの `onDomainChanged()` 分岐に
   タブ追加 (既存 2 タブの並び・文言は不変 — baseline 運用ルール)。
3. **I18n キー追加**: 新 UI 文言の日英対訳。
4. **selftest 拡張**: `opera_analysis` の .ofdx ラウンドトリップ
   チェック追加 (チェック総数が 1560 から増えるため baseline 文書の
   数値更新もセット)。
5. ~~**schemaVersion "1.1" 書き出し**~~ → **完了** (2026-08-23)。
   `OfdxIO::serialize` が**実際に書いた中身**から版を決める
   (`acoustic.opera_analysis` があれば "1.1"、無ければ "1.0")。固定値に
   しないのは、この関数が opera_analysis を出さない構成になったときに
   版だけ残って嘘にならないようにするため。未知キーの書き戻し
   (`ofdxMergeExtra`) の後に決めるので他ツールが足した分も反映される。
   読み手は従来どおり版で分岐せずキーの有無で判定する
   (`docs/opera-acoustics-file-format.md` §1)。selftest `ofdx-schema`
   +13 checks (旧 1.0 ファイルを読んで書き戻すと 1.1 へ上がること、
   同じ中身なら版が違っても読み取り結果が同一であること、版の更新で
   他ツールの未知キーを失わないこと、未知の将来版 "9.9" でも読み込みが
   成功してキーの中身が読めること)。
6. ~~**calibration_offset_db の追加** (負債 #1)~~ → **完了**
   (`OperaAcousticSettings::calibrationOffsetDb` / `.ofdx`
   `calibration_offset_db` / `RirAnalysisTab` の入力欄 /
   `QtAcousticAdapter` の Absolute 限定ゲート)。

## 3. 既知の技術的負債

| # | 内容 | 影響 | 対応方針 |
|---|---|---|---|
| 1 | ~~`calibrationOffsetDb` が `OperaAcousticSettings` / `.ofdx` / `QtAcousticAdapter::toAnalyzerConfig` に無い~~ **解消済み** | (解消前: GUI 経由で Absolute を選んでもオフセット 0 dB で絶対 SPL が dBFS のままだった) | **完了**: `OperaAcousticSettings::calibrationOffsetDb` (既定 0.0) + `.ofdx` `calibration_offset_db` (欠落時 0.0) + `RirAnalysisTab` の入力欄 (Absolute 時のみ有効) + `QtAcousticAdapter::toAnalyzerConfig` / `toVocalConfig` で **Absolute 以外は 0 を渡す**ゲート。selftest に往復 / 旧ファイル既定 / ゲート規則のチェックを追加 |
| 2 | ~~save が `schemaVersion: "1.0"` を書く~~ **解消済み (2026-08-23)** | (解消前: 1.1 ファイルの識別ができない。実害は小で、読み込みは元よりキー有無判定) | **完了**: `OfdxIO::serialize` が出力の中身から版を決める (`acoustic.opera_analysis` があれば "1.1")。固定値にせず実際に書いた内容から決めるので、将来 opera_analysis を出さない構成になっても版が嘘にならない。読み手は従来どおり版で分岐しない。selftest `ofdx-schema` +13 checks (版の更新で未知キーを失わないこと、未知の将来版 "9.9" でも読めることを追加) |
| 3 | ~~selftest に `opera_analysis` ラウンドトリップ未追加~~ **解消済み (2026-08-15)** | (解消前: 永続化の回帰をテストが検出しない) | **完了**: 実際には往復テスト (`testOperaAcousticSettings` §2) は既に存在しており、この記述は古かった。ただし**全 25 フィールド中 20 しか設定しておらず**、後から追加された ESS 掃引逆畳み込みの 5 フィールド (`sweepDeconvolve`/`sweepStartHz`/`sweepEndHz`/`sweepSec`/`sweepHarmonics`) が往復・旧ファイル既定値の両方から漏れていた (シリアライズ実装自体は正しかったことを確認)。構造体と代入群の突き合わせで検出し、往復 (+3 checks) と旧ファイル既定値 (+1 check) を追加して全 25 フィールドを網羅した |
| 4 | ~~`.ofdx` の未知キーが保存時に消える (既知フィールド再構成方式)~~ **解消済み (2026-08-15)** | (解消前: 他ツールとの .ofdx 共有で相手のキーを失った) | **完了**: ADR-0003 案B を実装。ロード時に「ファイル − 再シリアライズ結果」の差分を `Project::ofdxExtra()` に保持し、save がマージして書き戻す。既知キーは常に新しい値が勝つ (差分方式なので stale 復活なし)。未知キーの無いファイルでは出力バイト不変。selftest 13 checks (往復逐語保全 / fresh 優先 / バイト不変 / 繰り返し安定)。詳細は ADR-0003 の Update 節 |
| 5 | ~~C API が広帯域 7 指標のみ (帯域別結果・反射リスト・warning 文字列・Early/Late は未公開)~~ **解消済み (2026-08-16)** | (解消前: 外部カーネルからの利用範囲が限定的だった) | **完了**: `api_version` を 2 に上げた。(a) `ofdx_ac_metrics` へ early_late_50/80・st_early/st_late を**末尾追加** — バージョン 1 呼び出し側 (api_version=1 + 旧 struct_size = `offsetof(ofdx_ac_metrics, early_late_50)`) は引き続き受理し、旧レイアウト分のみ書く。(b) 可変長データ (帯域別指標・反射リスト・warning 文字列) は不透明ハンドル `ofdx_ac_result` + アクセサ関数で公開 — `ofdx_ac_analyze_rir_full` (config NULL = Compat6、band_set 5 種) / `band_count`・`band_info` (中心周波数・エッジ・filter_ok・INR)・`band_label`・`band_metrics` / `reflection_count`・`reflection` / `warning_count`・`warning` / `overall_quality` / `result_destroy`。out 構造体はすべて struct_size 検査つき (今後も末尾追加のみ)。ST は測定条件をデータから検証できないため生値+品質を返し (JSON と同じ方針)、3 値表示規則の適用は呼び出し側の責任とヘッダに明記。`test_c_api` 39 → 281 checks (v1 互換の番兵不変 / el50=D50/(1−D50) 恒等式 / FULL_ONLY と広帯域 API の同値 / 帯域別 T30 ±0.15 / エコー検出 / エラー系) — 純 C99 コンパイルのまま |
| 6 | ~~`QtAcousticAdapter::readWav` がファイル全体を QByteArray に読む~~ **解消済み (2026-08-16)** | (解消前: 巨大 WAV (長時間・高 fs) でファイル全体の複製分メモリピークが増えた) | **完了**: `WavReader` に逐次読みの供給源抽象 `WavByteSource` (read/seek/size, C++14・Qt 非依存) を導入し、パーサを 2 パス (チャンクヘッダ走査 → data チャンクへ戻って 64 KiB ブロック単位デコード) の `readWavFromSource()` に一本化。`readWavFromMemory` / `readWavFile` / `QtAcousticAdapter::readWav` (QFile 供給源 — 非 ASCII パス対応は従来どおり) の 3 経路すべてが同じパーサを通るので挙動差は構造的に生じない。メモリピークはデコード結果 (double 配列) + 64 KiB。デコード式は不変で、`test_wav` +14 checks (ファイル/メモリ経路のビット一致 / data チャンクが fmt より前でも読める / 切り詰めファイルの FileReadError) |
| 7 | ~~帯域フィルタの数値精度検証が fs=48 kHz のみ (低い fc/fs 比 — 例 63 Hz @ 96 kHz — の IIR 係数精度が未検証)~~ **解消済み** | (解消前: 高 fs 入力の低帯域で精度低下の可能性が未評価だった) | **完了**: `tests/acoustics/test_bandfilter.cpp` (563 checks) を追加。48/96 kHz の 63・125・250 Hz オクターブ帯と 100 Hz 1/3 オクターブ帯について、設計された離散フィルタの**厳密な期待振幅特性** (プリワープ後のバターワース解析解) と正弦波応答を直接比較。**精度低下は無かった** — 解析解との相対誤差は最悪 3.7e-6 (63 Hz @ 96 kHz, fc/fs = 6.6e-4)、48 kHz でも 96 kHz でも通過帯域利得 1.000000±4e-6 / エッジ −3.0103 dB / ±1 oct −13.274 dB / ±2 oct −28.99 dB。インパルス応答の末尾減衰 (≤1e-21·peak) と DC 漏れ (≤1e-13) で係数の悪条件も否定 |
| 8 | ~~クリッピング検出の陽性系ユニットテストが無い (統合テストの陰性確認のみ)~~ **解消済み** | (解消前: 検出ロジック回帰の検出漏れ) | **完了**: `tests/acoustics/test_clipping.cpp` (60 checks) を追加。`RirAnalyzer` (連続区間検出) と `ConvolutionEngine` (サンプル数カウント) の**両方**について陽性系を検証。境界値は実装仕様に合わせる — 判定は**厳密な `>`** なので閾値ちょうど (0.999) は非検出、1 ulp 上と 1.0 は検出。連続数が `clipRunLength` (既定 3) 未満は非検出、`clippedRunCount` は区間数 (サンプル数ではない)、判定は DC 除去の**前**に生サンプルで行う |
| 9 | ~~MiniPlot に対話機能 (ズーム/カーソル) が無い (フェーズ0 調査 §2.3)~~ **解消済み (2026-08-15)** | (解消前: 減衰カーブの詳細確認がしづらい) | **完了**: ホバーで最寄り点へスナップして値を読み出し (24px 以内。遠いときはカーソル座標)、ラバーバンドドラッグで x/y 拡大、ダブルクリックで全体表示。拡大中は "zoom" 表示 + 系列をプロット枠でクリップ。`setSeries` で拡大は解除 (データが変わったのに古い視野を残すと空の図を黙って見せるため)。写像は `computeView()` に集約し描画とマウス処理で共有 (2 か所で別々に計算するとずれる)。外部ライブラリなし (QPainter のみ)、全 MiniPlot 利用タブ (減衰カーブ / RT60 / NC / エコーグラム / 分散曲線 …) に自動で効く |
| 10 | ~~ST 系~~ / G / ~~実測 STI~~ / 校正ワークフロー拡充が未実装 (旧フェーズ4 計画分)。~~レポート出力~~ と **ST_early / ST_late は解消済み** (2026-08-15: `AcousticMetrics` に ISO 3382-1 Annex C の舞台支援を追加。矩形 RIR で厳密一致・指数減衰 RIR で閉形式 ±0.01 dB・窓欠け/無基準の invalid を `test_clarity` で検証。1 m 舞台測定が前提である旨をタブに注記。**実測 STI も解消済み** (2026-08-15: `SpeechTransmissionIndex` に IEC 60268-16 間接法を実装。7 オクターブ帯域 × 14 変調周波数の MTF → TI → MTI → STI、男声重み。既存の 4 次バターワース帯域フィルタ基盤に載せた。検証は指数減衰 RIR の MTF 閉形式と最悪 0.0007 で一致、無響 STI = 1.0、残響長で単調減少、前提未達 (fs<16k / RIR<1.6s / 位置不正) は invalid。`test_sti` 23 checks。背景雑音は考慮しない旨をタブが注記。**校正・測定条件ワークフロー (要求 §3.2 の ST 3 値表示規則) も解消済み**
(2026-08-16: ST_early / ST_late の測定条件 (舞台上・音源から 1 m・空席) は
データから検証できないため、`OperaAcousticSettings::stConditionDeclared`
(.ofdx `opera_analysis.st_condition_declared`、false なら書かない) の
自己申告で表示を切り替える。規則は `AcousticResultModel::MetricDisplayOptions`
に集約し、タブの表・CSV・一括レポートの 3 経路が同じ規則に従う:
申告なし (既定) = 値を出さず「測定条件不適合」/ 申告あり = 値 + Warning
「参考値 (測定条件は自己申告)」(Valid にはしない) / コアの invalid はそのまま。
JSON は機械可読の一次データとして生値を保ち `st_condition_declared` を併記。
レポートの「対象」表に申告状態の行を出す。selftest +28 checks (表示 3 態 /
CSV 行形 / JSON フラグ / レポート表示・非表示 / .ofdx 往復・既定バイト不変)。
**G も解消済み** (2026-08-16: `SoundStrength` に ISO 3382-1 A.2.6 の
G = 10log10(∫p²dt/∫p₁₀²dt) を実装。分母は「同じ音源を自由音場で測った基準
インパルス応答」で、`.ofdx` `opera_analysis.strength` に基準録音 (WAV) /
基準レベル [dB] / 基準距離 [m] を持つ。**G に絶対 SPL 校正は不要**で、
前提は「基準録音と実測 RIR が同じ利得系で録られていること」の 1 点
(データからは確認できないためタブが注記)。基準が 10 m でない場合は
自由音場の逆二乗則 −20log10(r/10) で補正する。エネルギーは Σx²/fs で
積分するので実測と基準の fs が違っても比が正しい。早期 (〜80 ms) /
後期 (80 ms〜) も同じ分母で出す。検証は代数の厳密アンカー
(恒等 0 dB / 相似 20log10(k) / 距離補正 / fs 非依存 / 早期+後期の
エネルギー加算恒等式 / 等比級数の閉形式) で `test_strength` 89 checks。
**基準未設定のときは値を出さない** (0 dB を出すと「基準と同じ強さ」に
見えるため)。**この作業中に、前日実装した実測 STI の表示がタブに
配線されていなかったこと (`m_stiLabel` と `rir_sti_*` の I18n キーは
存在するのにラベルを生成・更新するコードが無く、値は JSON にしか
出ていなかった) を発見して併せて修正した**) | 舞台支援・声の届きの定量値が不足 — **解消済み** (2026-08-16: 校正・測定条件ワークフロー = 要求 §3.2 の ST 3 値表示規則を実装し、負債 #10 の項目はすべて完了) | **レポート出力は完了** (2026-08-16 追補: STI / G / G_early / G_late を
`AcousticResultModel::metricRows` の末尾に広帯域行として足したので、
タブの指標表・CSV・一括レポートの 3 経路へ同時に載るようになった。
レポートの「対象」表には G の分母 (基準録音 / 基準レベル / 距離、未設定なら
その旨) を出し、指標表の直下に ST・STI・G の測定前提の注記を添える):
`src/acoustics/qt/AcousticReportBuilder` (Widget 非依存) が実行済みの RIR 分析 + 歌声分析を一括 HTML (自己完結・外部参照なし) / CSV (`source` 列で系統を区別) にまとめる。入口はファイルメニュー「音響レポート出力…」(`MainWindow::exportAcousticReport`)。分析は再実行せず、未実行の系統は**「未実行」と明示** (絶対規則 5)。出力は現在時刻を含まず決定的 (同一入力 → 同一バイト列) で、selftest 19 checks (未実行明示 / 決定性 / HTML エスケープ / 校正オフセットの Absolute 限定) で検証。残り (ST 系 / G / 実測 STI / 校正ワークフロー) は別課題として継続 (要求 §3.2 / §4.3、仮定 §1/§2) |
| 11 | ~~可聴化のリアルタイム再生が無い (A/B はドライ/ウェット WAV 書き出しのみ)~~ **方針決定により終結 (2026-11-02)** | 切替比較は外部プレイヤーで行う (アプリ内の即時切替は無い) | **リアルタイム再生は実装しない** (ADR-0005 Update 2026-11-02): 音声出力には依存の追加 (Qt Multimedia か OS 固有の音声 API) が要り、CLAUDE.md の「依存を増やさない」に見合わないため、外部プレイヤーでの比較を恒久の方針とした。依存の追加が別の理由で認められた場合のみ再検討する。依存を増やさずにできる部分は 2026-10-19 に対応: 単発実行の A/B 欄に 「▶ ドライ / ▶ ウェットを試聴」(外部プレイヤーで開く。一括表の ▶ 試聴と同じ方式) を追加し、音源の前処理 (トリム / HPF / ゲイン) を掛けた実行では**実際に畳み込んだドライ**を `<ウェット名>_dry.wav` に書き出してそれを開くようにした。従来の案内どおり元ファイルと比べると、部屋の響きの差に前処理の差まで混ざって聞こえていた (ADR-0005 決定 5「ドライ / ウェット WAV を書き出して比較」の徹底)。利用者の音源・結果と同じパスには書かない。selftest `ab-dry` +18 checks |
| 12 | ~~リサンプリング未実装 (ドライと RIR の fs 不一致は明示エラー)~~ **解消済み** | (解消前: fs の異なる素材は外部ツールで変換が必要だった) | **完了**: `src/acoustics/core/Resampler` (C++14, Qt 非依存) — 有理比 L/M のポリフェーズ Kaiser 窓 sinc (阻止域 ~90 dB 設計、群遅延補正で時間原点を保持、決定的)。`QtAcousticAdapter::convolveFiles` が fs 不一致時に **RIR をドライ側 fs へ**変換して続行し、変換の事実を UI (可聴化タブ / 音響タブ) に必ず明示する (黙って変換しない。ドライ音源は変換しない)。selftest 47 checks (恒等ビット一致 / 44.1k↔48k 正弦波の振幅 <0.1 dB と位相 / 折り返し抑圧 ≤−85 dB / 出力長 round(N·L/M)±1 / インパルスのピーク位置 / 決定性 / convolveFiles 配線)。仮定 §21 参照。**2026-08-06 追補**: 1 段の上限 (L, M ≤ 4096) を超える比 (FDTD の格子刻み由来の端数 fs — 例 1201 Hz → 48000 Hz = 48000/1201) を多段カスケードで実現し、分割できない比 (fs が大きな素数) は 1 段で押し切る (max(L,M) ≤ 65536)。それも超える比だけをエラーにし、メッセージに実際の fs を入れる。**2026-10-18 追補**: 他の fs 不一致箇所への展開も確認した — 音響編集の連結 (`AudioEditEngine::crossfadeConcat`) とハイブリッド RIR (`HybridRir`) は既に同じ Resampler で変換していた。ただし連結は**変換できない比 (例: 96001 Hz → 48000 Hz、65537 Hz → 48000 Hz — 整数 fs の実 WAV でも起こる) で b を a の fs のまま黙って並べていた** (音程・速度がずれた波形を成功として返す)。失敗時は結合せず a を変更せずに返し、理由を error で返すよう修正し、編集タブの「連結」はバッファを差し替えずに理由をステータスへ出す (「SRC 変換」ボタンと同じ扱い)。selftest +6 checks (変換可能な比で error が空・前回理由を持ち越さない / 変換不能な比で error が fs を名指しし a をビット不変で返す / error を受け取らない呼び出しでも結合しない) |
| 13 | ~~実音響ソルバーが存在しない (CI はモックのみ)~~ **ExternalFDTD / ExternalGeometric とも解消済み** (FDTD 2026-08-05 / 幾何音響 2026-08-06) | — | **ExternalFDTD の実ソルバーを [Sirokujira/OpenAcoustics](https://github.com/Sirokujira/OpenAcoustics) (`ofdx_acoustic_fdtd`) として実装** (ADR-0007 契約準拠、C11、3D スタガード格子線形音響 FDTD、吸音率→インピーダンス境界、受音点ごとの `rir.wav`/`rir_<名前>.wav` 出力 = 一括可聴化の自動割当と噛み合う)。検証は解析解 (閉箱軸モード ±3%・管端反射 R=√(1−α) ±3%・直接音到達・剛壁エネルギー保存・Sabine 式) + 決定性 + 契約。同リポジトリ CI (3 OS + sanitize) green。GUI からはカーネルパス設定か `$OFDX_ACOUSTIC_SOLVER` でバイナリを指定する。本リポジトリの CI モック統合テストは契約の番人としてそのまま維持 (ADR-0007 §5)。GUI 入口は従来どおり `AcousticSolverTab` + `AcousticRunner` **2026-10-18 追補**: 角度依存吸音 (ADR-0011) — AcousticSolverTab のトグルで `.ofdx` `acoustic.angle_dependent_absorption` を書くと、両ソルバーが吸音表の α をランダム入射として読み、Paris の式の逆解 ζ の局所反応境界に切り替わる (既定オフ = 従来どおり垂直入射 R = √(1−α)、キーも書かない)。ソルバー側の番人は OpenAcoustics の (i) / (I)、GUI 側は selftest `angdep-ofdx:`。 **2026-10-19 追補**: 障害物の材質 (ADR-0012) — AcousticSolverTab の「障害物の材質」表 (行 = geometry、材質あり + α 6 バンド) で `.ofdx` `acoustic.obstacles` を書くと、FDTD は障害物と空気の界面を外壁と同じインピーダンス境界に、幾何音響は障害物の面の反射に同じ材質を使う (行が無い障害物は剛体、キーも書かない)。geometry の挿入・削除で番号が追随し、各行の他のキー (幾何音響の scattering 等) は往復で保持する。GUI 側の番人は selftest `obs-ofdx:`。 **2026-10-19 追補 2**: 幾何音響ソルバーの設定 (ADR-0013) — AcousticSolverTab の「幾何音響ソルバーの設定」で `.ofdx` `acoustic.ga` の 9 項目 (鏡像法次数・レイ本数・散乱係数・空気吸収と温湿度/気圧・受音球半径・計算時間) を設定できる。明示した項目だけを書き (既定のままならキーも書かない)、GUI が扱わない手書きの子キー (ga.obstacles、バンド別 scattering 配列) は保持し、既定に戻した項目は復活しない。GUI 側の番人は selftest `ga-ofdx:` **2026-10-31 追補**: 音源の指向性 (ADR-0014) — AcousticSolverTab の feed 表の「指向性」(無指向〜カーディオイド〜8 の字の 6 種) と「向き」(x, y, z) で `.ofdx` `acoustic.feeds[].directivity` / `aim` を書くと、両ソルバーが D(θ) = a + (1−a) cosθ の音源にする (FDTD は単極 + 力の双極子、幾何音響はバンド別に直接音・鏡像・レイへ)。無指向のままならキーを書かない。手書きのバンド別配列・行の未知キーは往復で保持する (以前は GUI でゲインを変えると手書きの指向性が消えていた)。向きの無い指向性・未知の名前は起動前点検で止める。GUI 側の番人は selftest `dir-ofdx:` / `preflight:`。音源リストの「⚡ ソルバ波源へ反映」も種類 (カーディオイド) と向き (`parseAim`) を feed の指向性として渡す (バイポーラ・指向性は 1 次で表せないので無指向 + 件数の通知。番人は `src->feed dir:`) **2026-11-08 追補**: 帯域内の周波数依存インピーダンス (ADR-0015) — AcousticSolverTab のトグルで `.ofdx` `acoustic.frequency_dependent_impedance` を書くと、FDTD が境界を抵抗 + 質量 / 剛性の受動 1 次素子にし、有効帯域内の最低・最高バンドで \|R\| = √(1−α) に合わせる (既定オフ = 帯域内平均の 1 値、キーも書かない。幾何音響は影響なし)。ソルバー側の番人は OpenAcoustics の (p)、GUI 側は selftest `fdimp-ofdx:` **2026-11-23 追補**: 幾何音響の 1 次エッジ回折 (ADR-0013 追記) — 「幾何音響ソルバーの設定」のチェックボックスで `.ofdx` `acoustic.ga.diffraction` を書くと、幾何音響ソルバーが障害物の稜線 (直方体・三角柱・角錐台) からの 1 次回折を Biot–Tolstoy–Medwin の厳密解で足す (影の側に回り込む音が出る。既定オフ = 回折なし、キーも書かない)。ソルバー側の番人は OpenAcoustics の (O)、GUI 側は selftest `ga-ofdx:` **2026-12-22 追補**: 2 次回折 (ADR-0013 追記) — 「2 次回折も計算する」で `acoustic.ga.diffraction_order` = 2 を書くと、衝立・箱の真裏に届く稜線 2 本の経路も足す (既定オフ = 1 次まで、キーも書かない。計算時間は大きく増える) **2026-12-27 追補**: 直方体でない室 (ADR-0017) — ジオメトリタブの「室の形」で扇形・切妻・片流れ・隅切りを作ると、メッシュ範囲の余りを三角柱で埋め、`.ofdx` `acoustic.room.fill` に「室の一部」として書く。AcousticSolverTab の「障害物の材質」表の「室の一部」列で行ごとにも指定できる。両ソルバーは選んだ面の吸音率を使い、容積・表面積・残響時間の推定・有効帯域を埋めた後の室で計算する (既定 = 直方体、キーも書かない)。統計推定 (RoomAcousticsTab) の容積・表面積は自動では追随しない (「計算モデルから取り込む」で、室の一部を除いた寸法・容積・表面積を入れる。番人は selftest `room measure`)。ソルバー側の番人は OpenAcoustics の (Q)、GUI 側は selftest `room fill` **2026-12-28 追補**: 3 次・4 次の回折 (ADR-0018) — 「2 次回折も計算する」を「回折の次数」(1〜4) に替え、`acoustic.ga.diffraction_order` = 3 / 4 で平行な稜線を続けて回る経路 (衝立が 2 枚続く裏) も足す。1 本の経路の反射の上限 `acoustic.ga.diffraction_reflections` (既定 2) も設定できる (どちらも既定ならキーを書かない)。GUI 側の番人は selftest `ga-ofdx:` **2026-12-28 追補 2**: 三角形メッシュの室 (ADR-0019) — 形状タブの「室をモデルから作る」で、取り込んだ 3D モデル (閉じた形) をそのまま室にする。曲がった壁・ドーム・2 方向に傾いた面が使える。モデルが無くても、ひな形 (円弧の後壁・かまぼこ天井・ドーム・2 方向に傾いた天井) から作れる。`.ofdx` `acoustic.room.mesh` に書き、メッシュ範囲は室を囲む箱になる (既定 = 直方体、キーも書かない)。部位ごとに役割・曲面の印・吸音率を決める。このキーを知らない古いソルバーは囲む箱を黙って計算するので、metadata.json に `room_mesh` が無い結果は採用しない (ADR-0007 追記)。残る制限: 曲面からの反射は波形が雑音状、室の稜線では回折しない、FDTD の階段の影響、閉じていない形は使えない。ソルバー側の番人は OpenAcoustics の (R)、GUI 側は selftest `room mesh` / `room template`、ctest `geometry.room_mesh` / `acoustics.runner` |
| 14 | ~~フォルマント周波数推定 (F1/F2) が無い~~ **フォルマント推定は解消済み** (声区 (レジスター) 分析は将来課題) | (解消前: 歌手フォルマントは帯域エネルギー比のみで声楽的フィードバックの分解能が限定的だった) | **完了 (フォルマント)**: `src/acoustics/core/FormantEstimator` (LPC — 反エイリアス FIR + 1/5 間引きで内部 fs 9.6 kHz、p = 2 + round(fs/1000) = 12、プリエンファシス 0.97 + ハミング窓、Levinson-Durbin、Durand-Kerner 根 (決定的初期値・乱数不使用))。YIN の有声判定フレームのみ推定し、F ≥ 90 Hz・帯域幅 ≤ 400 Hz の極を昇順に F1/F2/F3、代表値は有効フレームの時間中央値 (MetricValue)。`VocalAnalysisTab` に F1/F2/F3 中央値 + 軌跡 MiniPlot、CSV/JSON 出力に追加。検証は `tests/acoustics/test_formant.cpp` (合成母音 ±10% — `docs/opera-acoustics-validation.md` §12)。診断的結論の禁止 (ADR-0006) は維持 — 共鳴周波数という物理量のみを報告する。**声区分析は引き続き将来課題** |
| 15 | ~~歌声分析が GUI スレッドで同期実行される (`.claude/rules/gui.md` の既知負債 — 本表には未記載だった)~~ **解消済み (2026-10-19)** | (解消前: 分析中は画面全体が固まった。Release ビルドの実測で ~33 ms / 音声 1 秒 = 60 秒の歌唱で約 2 秒、3 分のアリアで約 6 秒。gui.md の「~2 秒 / 10 秒」は古い値だった) | **完了**: `VocalAnalysisTab::runAnalysis` を `QThread` で非同期化。入力 (`OperaAcousticSettings`) は値で捕捉してワーカーへ渡し、実行中はボタン無効化 + 「分析中… (ファイル名)」を表示、再入は無視、ワーカー内の例外は受けて内部エラーとして表示する。完了時は **分析が読む設定だけ** (voicePath / channelMode / voiceType / F0 範囲 / 校正状態 / 実際に適用される校正オフセット) を `QtAcousticAdapter::vocalInputsEqual` で比べ、実行中に変わっていたら結果を表示せず破棄して理由を出す — `Project::changed` は他タブの編集でも飛ぶので「何か変わったら破棄」にはしていない。selftest `vocal-async` +16 checks (分析が読む 7 設定の変化を必ず検出 / 読まない設定と非 Absolute 時の未使用オフセットは無視 / 「同じ」と判定した 2 設定で実 WAV の分析結果がビット一致)。実タブを offscreen で駆動する使い捨てハーネスでも確認: 60 秒の WAV で click が 0 ms で戻り (変更前は 2,082 ms 戻らなかった)、実行中に声種を変えると破棄・RIR パスを変えても結果は残る。実測 RIR 分析 (`RirAnalysisTab`) は 2.5 秒 RIR の 1/3 oct で 0.37 s と短いので同期のまま |

## 4. 品質基準の現在値

- 既存 baseline: `ofdx_selftest` = 24 files loaded, **6994 checks,
  0 failures** (2026-08-05 更新: リサンプラ (負債 #12) +47 checks で
  6859 → 6906、受音点ごとの RIR (`receivers[].rir_file` — 一括可聴化)
  +12 checks で 6906 → 6918、音声加工処理の拡充 (RBJ biquad 補完 /
  resampleTo / 範囲編集) +35 checks で 6918 → 6953、RIR 自動割当
  (`core/RirAutoAssign` の対応規則) +29 checks で 6953 → 6982、
  音源リスト → ソルバ波源 (feed) の反映 +12 checks で 6982 → 6994、
  ナビの音響/水中向けラベル (④ 波源 → ④ 音源) +3 checks で
  6994 → 6997、音源の信号 (WAV) → 可聴化のドライ音源 +13 checks で
  7164 → 7177、音響解析の進め方パネルの状態判定 +21 checks で
  7177 → 7198、ナビのカテゴリ再編 (応用の新設) +72 checks で
  7198 → 7270、④ 音源 (励振) → 音源リストへの導線 +6 checks で
  7270 → 7276、端数 fs の多段リサンプリング + RIR 帯域の注記
  +30 checks で 7276 → 7306、ハイブリッド RIR 合成 (低域 FDTD + 高域
  幾何音響) と metadata.json 読み取り +47 checks で
  7306 → 7353、ハイブリッド実行 (2 ソルバー連続起動) と両ソルバーの申告
  帯域からのクロスオーバー決定 +13 checks で 7353 → **7366 (現在値)**。
  ソルバー起動前の入力点検 +13 checks で 7366 → **7379 (現在値)**。
  減らないこと。`OFDX_BELLHOP_BIN` 設定時は bellhop 統合
  +5 checks、`OFDX_OFD_BIN` 設定時は ofd 統合 +5 checks。実行種別ゲート /
  TPA 入力検証 / 解析解の検証 / 校正オフセットの往復・ゲート検証 /
  一括レポート (負債 #10) / 音響編集エンジン (`src/audio/AudioEditEngine` —
  生成の決定性・K 特性ラウドネス・Schroeder RT・ノイズ除去) /
  音響ソルバー連携設定の往復 (`opera_analysis.solver`) を追加済み)。
- **2026-08-16 実測値**: `ofdx_selftest` = 24 files loaded,
  **11264 checks, 0 failures** (HDF5=ON) / **11160 checks, 0 failures**
  (`USE_HDF5=OFF`)。G の基準 (負債 #10) の
  .ofdx 往復・旧ファイル既定・既定バイト不変・アダプタ配線で +22、
  一括レポートへの STI / G 取り込みで +10 (**11274 / 11170**)、
  main マージ後 11283、ST 3 値表示規則 (要求 §3.2) で +28 (**11311**)。
  その後 Windows での CUDA+MPI 対応 (Runner の起動規約・エンジン可用性判定)
  で +27 (**11338**)、GUI の Runner を MPI で実際に走らせる統合テスト
  (ctest `kernel.runner_mpi`、22 checks) を追加、schemaVersion "1.1" の
  書き出し (負債 #2) で +8。
  **2026-08-23 の値: `ofdx_selftest` = 24 files loaded, 11,455 checks,
  0 failures / `ctest` = 23 テスト, 0 failures** (`USE_HDF5=ON` +
  実カーネル接続 `OFDX_OFD_BIN` / `OFDX_BELLHOP_BIN` で測定。カーネル無し・
  `USE_HDF5=OFF` の既定ビルドでは 11,258)。
  **現在値 (2026-12-27 実測、`USE_HDF5=ON` / カーネル無し):
  `ofdx_selftest` = 24 files loaded, 13,021 checks, 0 failures
  (`USE_HDF5=OFF` では下記の部品分け +3 と部品の色 +1 の前で、main の #130〜#133 も入る前で 12,151。2026-12-14〜12-22 にここへ書いた 11,794 / 12,146 は
  OFF の値を ON と誤記したもの) /
  `ctest` = 32 テスト 0 failures (checks 合計 2,719)**。
  内訳の変化は負債 #5 (C API api_version 2) の `test_c_api` +242 (281 checks)、
  負債 #6 (WAV ストリーミング読み) の `test_wav` +14 (66 checks)、
  `ofdx-schema` への追加 +5 (13 checks — 版の更新で未知キーを失わないこと /
  未知の将来版も読めること)、音響編集の連結が変換できない fs 比で黙って
  誤速度に結合しないこと (負債 #12 の取りこぼし) +6、歌声分析の非同期化
  (負債 #15) の `vocal-async` +16、可変音響の一括解析 (`var-acoustics`、
  Sabine の閉形式と面積不足・S 超過の判定) +18、main の光 RCWA 拡張 (#125) +286、
  薄膜の層内電界分布 (`thinfilm-field`、定在波の閉形式・界面の連続・
  分布の体積積分による吸収 = 1 − R − T) +31、レンズの波面収差マップ
  (`lens-wavefront`、デカルトの楕円面で無収差・Welford の 3 次展開と Seidel 和の
  一致・Zernike の厳密復元) +22、main の光 RCWA 入射角 (#127) +48、
  円・楕円の層 (#128 / #129) +337、薄膜のニードル法 (`thinfilm-needle`) +15、
  CAD 取込の引数・報告・探索 (`cad-converter`) +5。`-DBUILD_STEP2MESH=ON` では
  ctest に変換の通し検証 `cad.step2mesh` と、色のある STEP をタブへ取り込む
  `geometry.part_colors` が加わって 31 テストになる。
  部品の大きさと修復後の部品分け (`mesh-import`) +3、形状タブの部品ごとの
  材料割当・小部品の除外 `geometry.part_assignment` +18 (ctest)、
  EMC・屋外騒音・遮音設計の計算書 `report.tab_report` +22 (ctest)、
  回路・光回路ファイルの取込 `import.circuit_files` +144 (ctest)、
  基板から PEEC の直接抽出 `import.pcb_peec` +153 (ctest。`OFDX_PEEC_BIN` / `OFDX_OFD_BIN` で実カーネルも使うと 180)、
  main の光 RCWA 拡張 (#130〜#133) +137、SPICE の実行 `circuit.spice_deck` +61 (ctest。PATH に ngspice が
  あると 77、`OFDX_PEEC_BIN` も指定すると 88)、プロジェクトを開いたときの配色の当て直しの回数
  `gui.project_open` +47 (ctest。上の 32 テストには入れていない)。
  ctest は RirAnalyzer の無音の ITDG の修正 (`test_reverberation` +84、
  `test_inr` +1 — validation §2) で 2,040 → 2,125。
- 音響コア: `ctest` の `acoustics.*` **22 テスト / 合計 2,114 checks,
  0 failures** (2026-12-14 実測。統計モデルの受聴位置 RIR `test_statrir` 129
  checks を追加。残り 2 本は `roomac.fitzroy` 11 checks と
  `kernel.runner_mpi`。従来の「15 テスト / 1292」はテスト追加を反映して
  いない古い集計だった) (`docs/opera-acoustics-validation.md` §9。負債 #7 / #8 の
  `test_bandfilter` 563 checks・`test_clipping` 60 checks、負債 #14 の
  `test_formant` 72 checks を含む)。
- CI: Linux job に `ctest --test-dir build --output-on-failure`、
  Windows job に `-C Release` + `TMPDIR` 設定を追加済み (作業ツリー)。

### 計算ボタンと ADR-0004 の整合 (2026-08-05)

音響ドメインの 計算 ボタンは ofd (電磁 FDTD) を波動アナロジーとして起動する
だけで音響指標の定量値は得られない (ADR-0004 — 音響 FDTD は外部専用ソルバー)。
定量計算と誤解させないため (絶対規則 5)、以下を追加:

- 計算実行前の確認ダイアログ (`MainWindow::runSimulation`、音響ドメインのみ。
  定量的な代替 3 経路 — 統計推定 / 実測 RIR 分析 / 外部音響ソルバー — へ誘導。
  「今後表示しない」は QSettings `run/acousticAnalogyWarned` に永続化)。
- 結果プロットの収束モード (⟨p⟩/⟨v⟩ 表示) に「波動アナロジー — 定量的な
  音響量ではありません」の注記 (`ppb_conv_ac_note`)、④音源の波形セクションに
  「励振は解析用波形で、音源リストの WAV は可聴化タブで RIR と畳み込む」の
  注記 (`sox_ac_wave_note`)、音響ソルバ連携タブに「ExternalFDTD ≠ OpenFDTD
  (ofd)」の明記とソルバー未検出時の具体的な導入案内。
- ofd の HDF5 `/metadata/VPoint` 波形からの RIR 抽出は**実装しない**:
  Maxwell の解 (ベクトル場・電磁境界/材料モデル) であり音響 RIR として
  書き出すと数値の捏造になるため (ADR-0004 の採択理由そのまま)。
- selftest +6 checks (確認ダイアログの I18n キーと文言の要点) で
  7158 → 7164。

### 音源の信号 (WAV) 設定と可聴化への受け渡し (2026-08-05)

「スピーカーから流れる音が設定できない」への対応。音源リストの「信号」列は
`.ofdx` `acoustic.sources[].signal` に保存されていたが、素の編集セルのみで
ファイル選択の導線が無かった。

- `AcousticSourceTab` に「🎵 信号 (WAV) を選択…」「信号を解除」ボタンを追加
  (選択行に対して動作。行未選択のときは無効化ではなく理由をダイアログで
  提示する)。信号列は従来どおり直接編集も可能 (自由記述の "chirp 3-5kHz"
  などを壊さない)。
- 表示は列幅の都合でファイル名のみ + ツールチップにフルパス。**実在しない
  パスはグレー表示 + 「ファイルが見つかりません」**をツールチップに出す
  (設定済みのように見せない — 絶対規則 5)。パス区切りか音声拡張子を持つ
  文字列だけをファイルとみなし、自由記述はそのまま表示する。
- `AuralizationTab` の①入力に「🎵 音源リストから」を追加。信号が設定された
  **有効な**音源から 1 つ選んで `auralizationDryFile` に入れる。候補が無い
  ときはボタンを無効化し、理由 (音源/WAV/指向性タブで信号を設定する) を
  ツールチップに出す。**複数音源の同時再生 (ミックス) は未実装**であることを
  UI に明記し、合成が要る場合は音響編集・解析タブで作った WAV を選ぶよう案内。
- 反映ロジックは `AuralizationTab::drySourceCandidates` /
  `setDryFromSource` (ヘッダ内 inline static) に切り出し、selftest +13 checks
  (候補の選別・取り込み・範囲外/無効行/信号なしの拒否とモデル不変・
  フルパスの `.ofdx` ラウンドトリップ) で検証。7164 → 7177。

### 音響ソルバ実行結果の RIR を実測RIR分析タブへ反映 (2026-08-05)

`AcousticSolverTab` は `rirReady` で `operaAcoustic().rirPath` を書いて
`touch()` していたが、`RirAnalysisTab` は `Project::loaded` にしか
`refresh` を繋いでいないため、実行後にタブを開いても WAV 欄が空のままだった
(バグ)。`AcousticSolverTab::rirAssigned(QString)` を追加し、`MainWindow` が
`RirAnalysisTab::applySolverRir` へ中継する (タブ同士の直接依存を作らない)。
`Project::changed` への無差別接続は編集中の入力欄を他タブの `touch()` で
上書きし得るため採らず、「実行完了」という単発イベントだけを橋渡しする。
反映されたことが分かるよう、WAV 欄の直下に「音響ソルバ連携の実行結果 (%1) を
実測RIRに設定しました — 下の『▶ RIR を分析』で分析できます」のヒントを出す
(利用者が別ファイルを選び直したら消える)。

### 音響解析の進め方パネル / 未実装表示の明確化 (2026-08-05)

「音響解析の対応が全体的に操作しにくい (どのタブを何の順に触るのか
分からない)」への対応。

- **音響解析タブ (`AcousticTab`) の先頭に手順パネル**を追加。7 ステップを
  「番号 / やること / 対応タブ (左ナビ表記そのまま) / 現在の状態」の 4 列で
  並べる。行をクリックすると `navigateRequested(navKey)` を発行し、
  `MainWindow` が `TabNavigator::selectKey` で該当タブへ切り替える
  (タブ同士の直接依存を作らない)。
  ステップと対応タブ: ①部屋の形状とメッシュ→①形状/メッシュ詳細、
  ②音源の位置→④音源、③受音点の位置→④音源の観測点/⑤モニター、
  ④壁の吸音率→🏛 ホール解析、⑤計算の実行→🔌 音響ソルバ連携、
  ⑥指標の分析→🎤 実測RIR分析、⑦聞こえ方の生成→🔊 可聴化。
- 「現在の状態」は**プロジェクトの実データからのみ**判定する
  (メッシュ有効性と総セル数 / 形状数 / feed 数 / point 数 / 吸音表の
  有効行数 / 外部ソルバーの解決可否と RIR の有無 / ドライ音源の有無)。
  未設定を設定済みと書かない (絶対規則 5)。`Project::changed` で追随する。
- 判定は `AcousticTab::workflowStatus()` (ヘッダ内 inline static、純関数) に
  切り出し、ナビキーは `workflowNavKey()`。selftest +21 checks
  (空プロジェクト / メッシュのみ / 形状・feed・point あり / 吸音表の
  全無効・空 / ソルバー解決可否 × RIR の有無 / 空白のみパス /
  範囲外ステップ・範囲外 readiness / ナビキーの一致) で 7177 → 7198。
- **未実装表示の明確化**: `AcousticSourceTab` の CLF/GLL ライブラリボタンは
  文言を「CLF/GLL (未実装)」に変え、ツールチップと直下の注記で
  「パーサ未実装 — 指向性は解析モデル (無指向/カーディオイド/指向性) を
  使う」ことを明示 (無効化だけでは理由が分からなかった)。左ペイン幅で
  文言が切れないようボタン行を 2 行に分けた。
- `RoomAcousticsTab` の先頭にタブの役割を追記: 吸音バジェット (α と面積) が
  残響時間と「音響解析」タブの材質設定に直結すること、`.ofdx` に保存されて
  「🔌 音響ソルバ連携」の実行時に入力としてソルバーへ渡されること
  (実際に使うかは外部ソルバー側の実装次第、と留保も明記)。

### 左ナビの「応用」カテゴリ新設 / ホール解析の実行ボタン配線 (2026-08-05)

「音源/WAV/指向性〜超音波 までがライブラリの箇所にあるのがしっくりこない」
への対応。ライブラリ (そこから選んで使う部品・素材のカタログ) と、ドメイン
固有の応用解析が同じカテゴリに同居していた。

- **カテゴリ「応用 / APPLICATIONS」(`cat_apps`) を新設**し、ライブラリの直後に
  置いた。ライブラリに残すのは コンポーネント / 材料Explorer / ガラスカタログ /
  Lens / GDS / Schematic。応用へ移したのは 光 (FDTD/RCWA/BPM/FMM ·
  モードソルバ FDE · 多層膜コート · 照明/測色 · ディスプレイAR/VR) /
  音響 (音源WAV指向性 · 音響編集・解析 · ホール解析 · 音響ソルバ連携 ·
  防音設計 · 屋外騒音 · 車内NVH · 超音波) / 水中 (海洋環境)。
  **ドメイン別の表示可否 (`domains`) と エキスパート表示の `core` フラグは
  不変** — 表示件数は変わらない (EM は応用が 0 件になるため、`TabNavigator`
  の既存仕様どおり見出しごと出ない)。
- カテゴリ対応表は `src/core/NavCatalog.h` (ヘッダのみ・Qt 非依存) へ切り出し、
  `MainWindow::buildLeftNav` はキーからカテゴリを引く。selftest が同じ表を
  読めるようになり、二重管理も消える (`core/ComponentCatalog.h` と同じ流儀)。
- **ホール解析の実行ボタンを配線**。「▶ このホールでFDTD/Ray解析を実行」は
  `markNotImplemented` のままだったが、実音響ソルバー (負債 #13) が存在する
  ようになったので、`RoomAcousticsTab::runSolverRequested()` を発行し
  `MainWindow` が 🔌 音響ソルバ連携タブへ切り替える (`AcousticTab` の
  進め方パネルと同じ中継。タブ同士の直接依存を作らない)。**実行までは自動化
  しない** — 外部ソルバーのバイナリ解決を確認してから ▶ 実行 を押す設計の
  ため、切替後にステータスバーでその旨を案内する。文言は実装済みの経路だけを
  名乗るよう「▶ 音響ソルバ連携で計算する」に変更した (幾何音響 (Ray) の内製
  経路は無い — 絶対規則 5)。
- selftest +72 checks (カテゴリ対応表 31 件の期待値 / キー重複なし / カテゴリの
  連続性 (見出しが 2 回出ないこと) / 見出しと案内文言の I18n) で 7198 → 7270。

### ソルバー起動前の入力点検 (室外の音源で落ちるのを事前に止める) (2026-08-06)

実測の不具合報告への対応。コンサートホール テンプレート (30×20×12 m) に
🎤 音源/WAV/指向性 タブの「⚡ 有効な音源をソルバ波源へ反映」を使うと、
**音源リストの既定 3 音源 (L_main = (-3, 4.5, 5) ほか) がそのまま feed に
なり、L_main は室外 (x < 0)**。この状態で ▶▶ ハイブリッド実行すると

- **① 低域 (FDTD) は成功する** — `ofdx_acoustic_fdtd` の `snap_cell()` が
  室外座標を最寄りセルへ**クランプ**するため (音源が黙って ~3 m 移動する)
- **② 高域 (幾何音響) だけ失敗する** — `ofdx_acoustic_ga` は
  `feed position (-3, 4.5, 5) is outside the room` で非零終了する

という「片方だけ落ちる」挙動になり、理由はソルバーログにしか出なかった。

- `core/AcousticPreflight` を新設 (Qt Core のみ、Project を読む純関数)。
  ソルバーが非零終了する条件を**起動前に**同じ基準で見る: メッシュ不正 /
  音源・受音点が無い / 音源・受音点が室外 (座標と室の範囲を併記) /
  セル総数 > 3,000 万。**どのタブで直すかを文中に書く**。
- `AcousticSolverTab` の全実行経路 (▶ 実行 / ▶▶ ハイブリッド / ① ② の
  片側実行) が起動前に点検し、問題があれば**入力を書き出す前に**止めて
  パネルとログに理由を出す。**タブは自動で切り替えない** — 切り替えると
  理由のメッセージ自体が見えなくなるため (実装中に実測して気付いた)。
- 「⚡ ソルバ波源へ反映」の確認ダイアログにも、室外になる音源の**件数と
  室の範囲**を出す (壊れた状態を作る前に気付けるように)。
- 検証: selftest +13 checks (正常構成 / 既定音源 3 個が 5×4×3 m 室で全部
  室外 / 音源・受音点の欠落 / 受音点の室外 / 境界ちょうどは許容 /
  セル上限 / メッシュ不正で短絡)。ヘッドレス実操作 8 checks (ホール
  テンプレート + ⚡ 反映の状態で ▶▶ が起動しないこと・理由が残ること・
  タブが動かないこと・位置を直すと起動すること)。7366 → 7379。

### 高域 RIR を GUI だけで用意できるようにした (2026-08-06)

「高域 RIR はどう設定するのか」への対応。従来は ▶▶ ハイブリッド実行で
まとめて作るか、CLI で `ofdx_acoustic_ga` を手動実行して 📁 参照… で
選ぶしかなかった。合成パネルに **「① 低域だけ実行 (FDTD)」「② 高域だけ実行
(幾何音響)」** を追加し、片側だけ計算してその欄を埋められるようにした
(合成はしない — ユーザーが「▶ 合成する」を押す)。

- 段の管理は既存の `m_hybridPhase` を拡張 (3 = 低域のみ / 4 = 高域のみ)。
  一括実行と同じく作業ディレクトリは `hybrid_fdtd/` `hybrid_ga/` に分け、
  **単発の結果は可聴化の RIR へ流さない** (欄に入れるだけ)。
- 片側実行のボタンは**そのソルバーだけ解決できれば有効**にする
  (一括実行は両方必要)。無効時の理由はツールチップに出す。
- 検証: 実バイナリでのヘッドレス実操作 +4 checks (② を押すと高域欄が
  hybrid_ga/rir.wav で埋まる / 可聴化の RIR は変わらない / ボタンの活性条件)。
  0.4 秒で完了。selftest 7366 / ctest 16/16 は維持。

### ハイブリッド実行 (FDTD → 幾何音響 → 合成) の一括化 (2026-08-06)

幾何音響ソルバー `ofdx_acoustic_ga` が
[OpenAcoustics](https://github.com/Sirokujira/OpenAcoustics) に実装されたので、
GUI 側を「2 本のソルバーを順に起動して合成まで通す」ところまで進めた。

- **バイナリ名の修正**: 幾何音響の探索名が `ofdx_acoustic_geom` のままで、
  実装名 `ofdx_acoustic_ga` を見つけられなかった。候補リスト化して
  `ofdx_acoustic_ga` → `ofdx_acoustic_geom` (旧称) の順に探す。
- **`AcousticRunner::resolveSolverForHybrid`**: バックエンドを区別しない
  上書き (`$OFDX_ACOUSTIC_SOLVER` / カーネルパス設定 / solver.executable) を
  そのまま使うと **2 本とも同じバイナリ**を起動してしまうため、ファイル名が
  そのバックエンドの候補と一致するときだけ採用する。単発実行の従来経路は
  無条件採用のまま (挙動を変えない)。
- **「▶▶ ハイブリッド実行」**: FDTD → 幾何音響 → 合成 → 可聴化の RIR へ設定、
  までを 1 ボタンで行う。段ごとに作業ディレクトリを分け
  (`hybrid_fdtd/` / `hybrid_ga/`)、契約ファイル (rir.wav / metadata.json) の
  衝突を避ける。**中間 RIR は可聴化へ流さない** (最終的に設定するのは
  合成結果だけ)。片方のバイナリが見つからないときは走り出さずボタンを
  無効化し、理由をツールチップに出す。
- **クロスオーバーの自動決定を両ソルバーの申告帯域から**行うようにした。
  FDTD の `source.fmax_hz` (上限) と幾何音響の `valid_band_hz[0]`
  (= Schroeder 周波数、下限) の**重なりの幾何平均** — 対数周波数で両方の
  限界から最も遠い点。重なりが無い場合も合成はするが、
  「どちらの手法も担保しない帯域がある」ことを warning に出す。
- 検証: selftest +13 checks (幾何平均の決定 / 帯域ギャップの警告 /
  幾何音響 metadata の `valid_band_hz`・`method` の読み取り)、
  ctest の runner テスト +8 checks (名前候補の解決 / 上書きの名前一致判定 /
  単発実行の従来挙動)。**実バイナリでの e2e**: 8×6×4 m・dx = 0.25 m の室で
  FDTD (fs 2401 Hz, fmax 137 Hz) → 幾何音響 (fs 48 kHz, 有効帯域下限
  124 Hz) → 合成 (クロスオーバー 130.4 Hz) が 1.3 秒で通り、合成 RIR の
  直接音が r/c = 11.66 ms に立つことを確認 (製品と同じ `DirectSoundDetector`
  で測定)。7353 → 7366。

### ハイブリッド RIR 合成 (低域 FDTD + 高域 幾何音響) — 合成側 (2026-08-06)

FDTD の有効帯域は格子分解能で決まる (`fmax = c/(10·dx)`。dx = 0.5 m の
実例で **68.6 Hz** — RIR の fs 1201 Hz のナイキスト 601 Hz ではない)。
歌声の可聴化に要る 4 kHz は FDTD 単独では 114 億セルとなり原理的に
不可能なので、低域を FDTD・高域を幾何音響が担う合成を実装した。
設計判断は **ADR-0008**。**幾何音響ソルバー自体は未実装** (OpenAcoustics 側の
別課題) で、ここは「足す」側だけ。

- `src/acoustics/core/HybridRir` (C++14, Qt 非依存):
  - **音源パルスの逆フィルタ** — FDTD の出力は Green 関数ではなく
    「ガウシアン微分パルス s の時間微分 s' との畳み込み」。metadata の
    σ / t0 から s' を再構成し正則化逆フィルタ (ε 既定 1e-6 = 増幅上限
    54 dB) を掛ける (**2026-12-26 訂正**: 当初は s で割っていて低域が
    6 dB/oct 下がり位相が 90 度ずれていた。レベル整合も RIR の長さの違いで
    3 dB 単位でずれていた。詳細と再計算の要否は ADR-0008 の追記)。
    s' が t0 を含むので**遅延の除去も同時に済む** (直接音が r/c に来る)。
  - **相補な線形位相クロスオーバー** — `h_hp = δ[center] − h_lp`。厳密に
    相補なので合成でエネルギーの山谷ができず、共通遅延を落とせば
    時間原点 (直接音・ITDG) が保たれる。
  - **レベル整合** — クロスオーバー帯のバンドエネルギーで FDTD 側を
    幾何音響側 (自由音場 1/(4πr) 規約) に合わせ、掛けた量を UI に出す。
- `QtAcousticAdapter::readSolverMetadata` / `metadataForRir` を新設し、
  ADR-0007 の `metadata.json` から `source.fmax_hz` / `sigma_s` / `t0_s` /
  `grid.dx_m` を読む。可聴化の**帯域警告もこの申告値を使う**ように変更
  (従来は fs/2 = ナイキストで、FDTD の帯域を桁で過大表示していた)。
- AcousticSolverTab に合成パネルを追加 (低域/高域/出力 RIR、クロスオーバー
  = 空欄で自動、▶ 合成する、合成結果を可聴化の RIR に設定)。幾何音響 RIR が
  未指定なら**ボタンを無効化して理由をツールチップに**出す (絶対規則 5)。
  入力パスは**セッション限り** — `.ofdx` は 1 バイトも変えない (絶対規則 2)。
- 検証: selftest +47 checks (相補性の再構成誤差 2e-16 / 時間原点 / 帯域の
  出所と入れ替え時の 80 dB 以上の阻止 / 逆フィルタによる t0 除去と反射比の
  復元 / レベル整合 +6.02 dB / 自動クロスオーバー / 異常系 / metadata の
  往復と契約外 JSON の拒否)、ヘッドレス実操作 21 checks
  (ボタンの活性条件・既定パス・合成 → WAV → 可聴化への設定)。7306 → 7353。

### 端数 fs の RIR を可聴化できるようにした (2026-08-06)

実測の不具合報告への対応。ホール解析の RIR (FDTD ソルバー出力、
格子刻みから決まる **fs = 1201 Hz**) と 48 kHz のドライ歌唱を可聴化すると
`UnsupportedSampleRate — rir resample: conversion ratio 48000/1201 exceeds
the supported factor limit (4096)` で失敗していた。

- **原因**: リサンプラは約分後の L/M をそのまま 1 段のポリフェーズで
  実装しており、L が 1 段の上限 (4096) を超える比を扱えなかった。
  標準 fs 同士 (最大 640 = 11025↔48000) しか想定していなかったが、
  FDTD の RIR は fs が格子刻みで決まるため端数 (素数を含む) になる。
- **対応 (`src/acoustics/core/Resampler.cpp`)**: L と M を上限以下の因子へ
  分けた**多段カスケード**を実装。中間レートが
  min(fs_in, fs_out) 〜 max(fs_in, fs_out) に収まる分割だけを採用するので
  (`ratesStayInRange`)、通過帯域端 (0.90 × min ナイキスト) と阻止域
  (~90 dB/段) は 1 段の場合と同じ。1201→48000 は 2 段 (3000/1201 → 16/1)
  で、タップ数は 1 段換算 549 万 → **34.5 万**に収まる。
  分割できない比 (fs が大きな素数) は max(L,M) ≤ 65536 なら 1 段で押し切り、
  それも超える比だけをエラーにする (黙って劣化させない)。
  **1 段で足りる比の経路・出力は従来と完全に同一** (標準 fs は無変更)。
- **帯域の明示**: fs を上げても RIR の帯域は広がらない (1201 Hz の RIR は
  601 Hz まで)。48 kHz の出力を「高域まである音」と誤解させないよう、
  RIR のナイキストが 16 kHz 未満なら警告を出す。文言は 3 タブ
  (可聴化 単発/一括・音響解析) で共有するため
  `tabhelp::rirSampleRateNotes` に集約した。変換不能時のメッセージにも
  実際の fs (変換元→変換先) が入るようにした。
- 検証: selftest +30 checks (多段の振幅 ±0.1 dB / イメージ ≤ −85 dB /
  群遅延 / 決定性 / 出力長 / 素数 fs のフォールバック / 上限超えの拒否と
  メッセージ / 標準 fs が 1 段のままであること / 注記の生成規則)。
  実データ相当のヘッドレス e2e 13 checks (48 kHz ドライ × 1201 Hz RIR →
  48 kHz ウェット WAV、注記 2 行)。7276 → 7306。

### ④ 音源 (励振) → 音源リストへの導線 (2026-08-05)

「音源の信号 (WAV) 設定はセットアップ ④ の音源で行うべきでは」という指摘への
対応。**WAV を ④ に持ち込むことはしない** — ④ は `.ofd` の feed (ソルバ励振)
で、WAV はソルバへ渡す量ではない (RIR ではなく「その音が鳴った結果」になって
しまう) ため。代わりに探しにくさの側を直した:

- ④ の音響向け注記 (`sox_ac_wave_note`) の下に「🎤 音源/WAV/指向性 タブへ」
  ボタンを追加。`SourceTab::navigateRequested()` を `MainWindow` が中継して
  ナビを切り替える (タブ同士の直接依存を作らない — 進め方パネルと同じ流儀)。
  表示は音源リストタブがある音響/水中のみ (注記自体は室内音響のみのまま)。
  逆向き (音源リスト → feed 反映) は既存の「⚡ 有効な音源をソルバ波源へ反映」。
- 飛び先キーは `SourceTab::acSourceNavKey()` (ヘッダ内 inline static) に出し、
  `NavCatalog` に存在することを selftest が検証する (キーの打ち間違いで
  ボタンが黙って効かなくなる事故の番人)。
- ナビ表記を音響/水中で「④ 音源」→「**④ 音源 (励振)**」に変更
  (英語は "④ Sources (excitation)")。🎤 音源/WAV/指向性 と同名だと
  どちらを開けばよいか一覧から判断できないため。`.ofd` / `.ofdx` は無変更。
- selftest +6 checks (④ ラベルが「励振」を名乗り 🎤 と別表記であること (日英) /
  飛び先キーがカタログに登録済み) で 7270 → 7276。ヘッドレス実操作 10 checks
  (EM・光で非表示 / 音響・水中で表示 / クリックでナビが 🎤 へ移動) も実施。

### 音源リスト → ソルバ波源 (feed) の反映 (2026-08-05)

音源リスト (AcousticSourceTab、`.ofdx` `acoustic.sources`) に「⚡ 有効な
音源をソルバ波源へ反映」ボタンを追加 (室内音響のみ — 水中は BELLHOP が
feed を使わないため非表示)。有効行の**位置のみ**を Z 向き・既定振幅/位相/
内部抵抗の feed として書き込み、既存 feed を置き換える (確認ダイアログ付き。
レベル [dB] は校正が無いため振幅へ換算しない — 絶対規則 6)。表に「ソルバ」
列を追加し、位置一致 (許容 1e-9 m) する feed を「ソルバ波源 #n」と表示。
反映本体は `AcousticSourceTab::syncFeedsFromSources` (ヘッダ内 inline static)
で、selftest +12 checks (有効/無効行の選別・置換・feed 既定値・.ofd の
本家 feed 行書式とラウンドトリップ・有効 0 行は無変更) を追加。指向性・
WAV・レベルのソルバ入力化 (校正込み) は引き続き将来課題。

### 音源設定 2 系統の UI 明確化 (2026-08-05)

音源リスト (ライブラリ) とソルバ波源 (④) の取り違え対策として、上記の
反映ボタンに加えて以下を実装:

- ナビのタブ名を音響/水中ドメインでは「④ 音源」と表示
  (`TabNavigator::Entry::acLabelKey` — 電磁/光は従来どおり「④ 波源」。
  SourceTab 内の文言切替と表記を揃えた)。
- コンポーネントタブに配置対応のヒント 1 行を追加
  (スピーカー = 点音源 feed / マイクロホン = 観測点 /
  パネル・形状 = 物体として .ofd に追加される旨)。
- 音響ドメインで吸音系コンポーネント (Absorber panel / Diffuser (QRD) /
  Audience block) をビューポートへドロップしたとき、通知に「形状は剛体と
  して配置 — 吸音率は室内音響タブの面別吸音率で設定」の注記を追加
  (吸音率が設定されたと誤解させない — 絶対規則 5)。

### コンポーネントのドメイン対応見直し (2026-08-05)

部品単位のドメイン許可表を `core/ComponentCatalog.h` に新設し、表示
(ComponentsTab のグリッド/お気に入り/最近使用) とドロップ判定
(`ComponentDrop::canPlace` のドメイン付き版) の両方で適用。EM から
プラズモニクス (metal) と光専用波源/モニターを、室内音響から EM/光専用の
source カテゴリと Mode expansion / Flux を除外。水中音響は BELLHOP が
配置部品を使わないため全部品を非表示・ドロップ拒否とし、理由の説明を
グリッド位置に表示。selftest +149 checks (監査表の代表ケース + 水中全滅)。

### 音声加工処理の拡充 (2026-08-05)

音響編集エンジン (`src/audio/AudioEditEngine`) に RBJ Cookbook biquad の補完
(LowShelf / HighShelf / Notch / BandPass)、高品質サンプルレート変換
`resampleTo` (音響コア `acoustics::resampleBuffer` への委譲 — 再実装なし、
失敗時は入力不変 + 理由返却)、範囲編集の補完 (`insertSilence` /
`repeatRange` / 等パワー sin/cos の `crossfadeConcat`、fs 不一致は自動変換)
を追加し、AudioEditorTab へ配線 (SRC は非同期実行、既存 applyRate =
速度変更とは別導線)。selftest +35 checks (シェルフの DC/Nyquist 恒等式・
Notch 零点・BandPass 0 dB を正弦波の定常振幅比で検証、恒等変換のビット一致、
無音部の厳密 0、コピーのビット一致、sin²+cos²=1)。

### 複数受音点の一括可聴化 (2026-08-05)

可聴化タブに「複数受音点の一括可聴化」を追加。受音点リスト
(`AcousticOpts::receivers` — 音響タブと共有) の各行に受音点ごとの RIR WAV
(`ReceiverRow::rirFile`、`.ofdx` `acoustic.receivers[].rir_file` 追加キー) を
割り当て、有効かつ RIR 指定済みの行を QThread で順に畳み込んで
`<ドライ名>_<受音点名>.wav` (空名・重複・使用不可文字はサニタイズ) を
出力先フォルダ (既定 = プロジェクトのフォルダ) へ書き出す。行間で中断可能。
fs 不一致の RIR は負債 #12 のリサンプラで自動変換し行の結果に明示、
RIR 未指定の行はスキップ理由を表示する (受聴位置が違えば RIR は異なるため、
単一 RIR を全受音点へ使い回す導線は置かない)。完了行には外部プレイヤーでの
試聴ボタンを付ける。selftest +12 checks (ラウンドトリップ / 旧ファイル既定値)。
「📂 フォルダから自動割当」も追加: フォルダ直下の *.wav を対応規則
(`core/RirAutoAssign` — (1) 完全一致 <名前>.wav / (2) rir_<名前>.wav・
<名前>_rir.wav / (3) 唯一の rir.wav → 唯一の対象行。拡張子・大小・記号無視) で
各行へ一括割当する。既定「未設定の行のみ」で既存設定を守り、候補が複数の行は
割り当てず理由を状態欄に表示する (selftest +29 checks のテーブル駆動検証)。

### 未実装マーカー棚卸し (2026-08-04)

GUI 全体の `markNotImplemented` / `sampleNote` / `unwiredNote` 全 304 箇所を
棚卸しした結果: **実態と乖離した表示 (stale) は 0 件** (マーカーは全て正確)、
実装可能 128 件、外部依存・カーネル契約未定義等で未実装表示のままが妥当
196 件。実装可能のうち既存インフラの再利用で完結する小規模項目
(防音 Sabine RT60 実計算 / 音源ポーラ図の指向性実計算 / WAV 実読込
プレビュー・外部プレイヤー試聴 / ソルバ領域のモック固定値→実計算置換 /
検証タブの PML 対策ボタン / H5 ループ切替・h5py/Jupyter 生成 / スクリプト
読込・保存 / 散乱の平面波配線 / ツール連携の手動パス / 形状の配置変換・計測 /
光・音響・水中設定の `.ofdx` 永続化) は実装済み。残り (中・大規模 —
音源リストのモデル化、RoomAcoustics の IR 実解析配線) は棚卸し結果を
優先度整理のうえ別課題として継続する (ThinFilm のスタック計算は
2026-08-07 に解消)。

### 光導波路モードソルバ FDE (2026-08-04)

`src/optics/FdeModeSolver` (Qt 非依存 C++17) を新設し、モードソルバ FDE タブの
表示を簡易近似式から実計算へ置き換えた。手法は断面 2D の 5 点差分 + 虚軸伝搬
(シフト逆べき乗) + ADI/Thomas 三重対角解 + Gram-Schmidt デフレーション、
スカラー / 半ベクトル TE・TM 対応。出力は neff / |E|² 分布 / 閉込め係数 Γ /
実効断面積で、ng・群速度分散 D・複屈折 Δn・dneff/dT・dneff/dw・プロセスコーナーは
λ・寸法・温度を変えた複数ソルブの差分から実算出する。材料は
`src/optics/MaterialDispersion` (公刊 Sellmeier + 熱光学係数 dn/dT、出典明記) を
材料Explorer と共用する。

検証は対称 3 層スラブの厳密解 (超越方程式を selftest 側で二分法により独立に解く)
との比較で、dy = 10/5/2.5 nm の誤差比が 3 点とも 0.250 = **2 次収束**を確認
(離散化誤差でありスキームのバグでないことの証明)。実効屈折率法との交差検証、
モード直交性、決定性、Γ の範囲も検査 (計 76 checks)。
**2026-12-26 訂正**: リブ導波路で、横のスラブへ漏れる状態 (neff がスラブモードを
下回り、Dirichlet 窓の壁だけで止まっている) も導波モードに数えていた。導波の下限を
`cutoffIndex` (クラッド屈折率と、窓の端の層構造の最大 neff の大きい方) に改めた。
曲げの放射カウスティックも、リブではスラブの実効屈折率を基準にする。
同じ偏波のスラブモードだけを見るので、TM リブモードが TE スラブモードへ変換して
漏れる現象は扱えない。
既定条件 (Si 450×220 nm / SiO₂ / 1550 nm / TE) で **0.6 秒**、実 GUI での
実測は計算 1.2 秒・掃引 4.3 秒・コーナー 3.6 秒。

**曲げ損失は対象外** (曲がり導波路の漏れモード = 複素 neff 解析が必要) で
固定サンプル + `sampleNote` を維持。伝搬損失 [dB/cm] も実屈折率のみの FDE では
求まらないため「—」表示。モード波源・モード展開モニター・Schematic への
受け渡しは受け側モデルが未実装のため `markNotImplemented` を維持。

### 計算結果の 3D 表示 (2026-08-04)

3D シーン (`Viewport3D`) はプリプロセス表示専用で、結果は 2D 断面でしか
見られなかった。さらに ビュースタイル「+ Field」はモック由来の合成式
(v = sin(8r−0.08t)·exp(−0.6r)) を実結果のように描いており、ダミーである旨の
表示が無かった (絶対規則 5 違反)。以下で解消:

- `Viewport3D::setResultSlice()` を追加し、ソルバ出力の断面を 3D 空間の
  正しい位置・寸法の平面へ描く (jet 着色の画像を 1 回アフィン変換で貼る。
  正射影なので断面の像は厳密にアフィン)。合成式 `drawFieldOverlay()` は削除し、
  結果が無いときは「結果未読込 — 偽の界分布は表示しません」と明示する。
  「+ Rays」も合成レイなので「サンプル表示 — ソルバ結果ではありません」を常時表示
- `H5Reader::ofdGridCoords()` を追加 (新 `/geometry` / 旧 `/metadata` の
  節点座標 [m] を軸ごとにフォールバックして読む)。断面の物理位置はこれで決め、
  座標が取れない経路 (obpm の `/field/Ixz` 等) では 3D へ置かない
- ビューポートに「結果断面を重ねる」トグル。スタイルコンボと二重管理しない
- `H5ViewerTab` の「複数断面同時表示 (3 面ビュー)」を実装
  (XY/XZ/YZ 同時・カラースケール共通・3 面同時にアニメ再生)
- 旧レイアウト (`/data%06d`) を開いたとき、時系列の `E` ではなく同じグループの
  `P` (3D) が自動選択されて再生も 3 面ビューも無効のままになる不具合を修正

未対応: 等値面・ボリュームレンダリング、ev2/ev3 のネイティブ描画、
ParaView/VTK 出力 (いずれも既存のマーカーを維持)。

### 3D 表示: 起動直後から Solid で塗る (2026-12-28)

起動直後は表示形式の欄に「Solid」と出ているのに、物体形状が塗られず線だけだった。
別の形式を選んでから Solid に戻すと塗られたが、次に起動するとまた線だけに戻った。
`--view-style solid` を付けても塗られなかった。

- 原因: 塗るかどうかを、表示形式 `m_viewStyle` (初期値 Solid) とは別の `m_solid`
  (初期値 false) に持っていた。`setViewStyle` は同じ形式なら何もせずに戻るので、
  起動時に Solid を渡しても `m_solid` が変わらなかった。
- 直した: `m_solid` をなくし、塗るかどうかは `m_viewStyle` だけで決める。
- 起動直後の見た目が変わる (形状の上面が塗られ、線は薄くなる)。描き方そのものは
  変えていない。線だけの表示は「Wire」で選べる。

検証 (ctest `gui.viewport_style`、12 checks): 起動直後の画像が、別の形式を経由して
選び直した後の画像と画素単位で一致すること。3D 表示だけの場合 (OpenUWA) と、
中央ペインの初めての起動・前回の形式 4 通りが残っている起動で見る。

### 3D 表示: 三角柱・錐台を計算と同じ位置に描く (2026-12-28)

三角柱 (31〜33)・角錐台 (41〜43)・円錐台 (51〜53) が、計算に使われる形とは位置も
大きさも違う箱で描かれていた。`pyramid.ofd` の角錐台は 1 枚の板に見え、「室の形」で
作った扇形の室の埋め草は室の外へはみ出した。計算と保存には影響していない。

- 原因: 8 個のパラメータを、種類と軸に関係なく「g[0..1] = x、g[2..3] = y、
  g[4..7] = z」とみなしていた。
- 直した: `Geometry::coordIndices` と同じ並びで軸の両端の断面 (三角形・矩形・楕円) を
  求め、つないだ形を描く (`Viewport3D::drawLoft`)。線は両端の輪郭と稜線 (円錐台は
  母線 4 本)、名前は形の頂点に置く。
- Wire 以外の塗りは、直方体で上面だけを塗るのにならい、上を向く面だけを塗る。縦の面は
  法線の z 成分が 0 だが、積和演算 (FMA) を使うビルド (CI の Ubuntu 26.04 など) では
  丸めの分だけずれるので、対角線の長さの積の 1e-9 倍までは 0 とみなす。
- 6 個のパラメータの形状 (直方体・楕円体・円柱) の描き方は変えていない。

検証 (ctest `gui.viewport_shapes`、135 checks): 別の種類の形状で表した同じ立体と
絵を比べる。両端の幅が同じ角錐台 = 直方体、片方の幅だけ 0 まで細る角錐台 = 別の軸の
三角柱、両端が同じ円錐台 = 軸の向きから見て直方体の π/4 の面積。どの形状も、描かれた
範囲が外接する直方体と同じこと。塗りは、真上から見て輪郭の中が埋まること、縦の面を
塗らないこと、頂点の回る向き・軸の範囲の向きに依らないことを見る。

### 車内音響・屋外騒音の `sampleNote` 解消 (2026-08-04)

固定サンプル値だった 5 箇所を実計算・実データ・「未計算」の明示へ置き換え、
`tabhelp::sampleNote` を両タブから除去した。計算は Qt 非依存コアへ切り出し、
selftest から解析解・規格値と突き合わせている。

- 新規 `src/acoustics/core/RoomModes` (C++14, Qt 非依存) — 剛壁直方体室の
  固有周波数 f = (c/2)·√((nx/L)²+(ny/W)²+(nz/H)²) (Rayleigh 1896 /
  Morse & Ingard 1968)、軸・接線・斜めの分類、ISO 9613-1 の音速。
  `CabinAcousticsTab` の「1次 42Hz / 2次 68Hz / 3次 87Hz」固定表示を、
  入力寸法・室温・上限周波数からの実計算表へ置換
- 新規 `src/acoustics/core/EnvironmentalNoise` (C++14, Qt 非依存) —
  幾何拡散 A_div (ISO 9613-2 §7.1、点音源 20lg d + 11 / 線音源 10lg d + 8)、
  前川チャートの回折減衰 ΔL = 10lg(3+20N) (Maekawa 1968、上限 24 dB)、
  騒音に係る環境基準の基準値 (平成10年環境庁告示第64号)、断面予測と
  等レベル距離の逆算。`OutdoorNoiseTab` の「ΔL = 12.4 dB @ 500Hz」
  「予測 52 dB(A)」「環境基準クリア」の固定表示を、幾何からの実計算と
  告示の基準値との比較判定へ置換 (等高線 SVG も計算結果から描く断面図に)
- 「未計算」に倒した箇所: 車内の耳位置 SPL / AI / Loudness / Sharpness は
  連成解析が未実装で算出根拠が無いため値を「—」とし、何があれば埋まるかを
  表に併記 (校正なし絶対 SPL を出さない — 絶対規則 6)。対策検討の
  効果・重量・コストは空欄の入力セルとし、加算が成り立つ重量のみ合計する
- 未実装のまま残したもの (画面に明示): (A_atm / A_gr / A_misc / C_met は 2026-12-28 に実装 — 下の節)、
  防音壁の頂部形状 (Y型・枝付き・吸音型) の付加効果、交通量・車速から
  音響パワーを求める発生源モデル (ASJ RTN-Model / CNOSSOS-EU)、
  車室の構造振動+音響連成解析

### 三角柱・錐台の外接範囲を 4 か所で読み違えていたのを直す (2026-12-29)

8 個のパラメータの形状 (31〜33・41〜43・51〜53) でも `g[0..5]` を
X1 X2 Y1 Y2 Z1 Z2 とみなしていた。`Geometry::bounds` (軸ごとの外接範囲) を作り、
次の 4 か所で使う。6 個のパラメータの形状の範囲は変わらない。

- 最適化の「密度場を形状へ変換」: 設計領域の外にある三角柱が消えることがあった。
  領域の中の三角柱・錐台は密度場に入らない (内外判定を持たない) ので、置き換えずに
  残し、残した数を表示する。置き換えるユニットより後にあったものは、直方体に
  埋もれないようその後ろへ置く。
- メッシュのプレビュー: 点線の矩形の位置と大きさ。見出しの分割数とセル数が 1 つずつ
  ずれて出ていた (10 × 20 で「X Y × 10 = 20 cells」) のも直した。
- 散乱: 電気サイズ ka に使う半径。
- 静電界の電極一覧: 寸法の表示 (範囲が逆順の直方体でも負の長さを出さない)。

検証 (ctest `gui.shape_bounds`、122 checks): 手で求めた範囲との一致と、その範囲の
直方体を渡したときと同じ表示になること、変換の後に残る形状とその順番。

### 超音波・連成解析・SAR の `sampleNote` 解消 (2026-08-04)

固定サンプル値だった 4 箇所 (`UltrasoundTab` ×2 / `MultiphysicsTab` /
`SarTab`) を実計算・実データ・「未計算」の明示へ置き換え、3 タブから
`tabhelp::sampleNote` を除去した。計算はいずれも Qt 非依存コアへ切り出し、
selftest から解析解・規格値・手計算値と突き合わせている。

- 新規 `src/acoustics/core/FocusedField` (C++14, Qt 非依存) —
  球面集束開口の軸上音圧の厳密閉形式 (O'Neil, JASA 21, 516 (1949))、
  焦点音圧 p = ρc·u0·k·h、強度 I = p²/(2ρc)、べき乗則吸収 α₀f^y、
  −6 dB 幅 1.408λF# (2026-12-25 訂正: それまでの 1.028λF# は −3 dB 幅)、機械指標 MI (IEC 62359)、非線形係数 β = 1+B/2A・
  衝撃形成距離 x_sh = 1/(βεk)・Gol'dberg 数 Γ = 1/(αx_sh)
  (Hamilton & Blackstock 1998)、および媒質の文献値データベース
  (Duck 1990 / IT'IS V4.1 / Krautkrämer 1990)。
  `UltrasoundTab` の「~8 MPa + 非線形域バッジ」固定表示を、開口径・曲率半径・
  周波数・音響出力・選択媒質からの実計算セクションへ置換。媒質表は出典付き
  データベースとして位置づけ直し (y と Z = ρc の列を追加)、選択行を
  `Project::materials()` の ρ・c へ反映するボタンを追加した
- 新規 `src/optics/PlasmaDispersion` (Qt 非依存) — Drude の
  Δn = −ω_p²/(2nω²)・Δα と、Soref & Bennett (IEEE JQE-23, 123 (1987)) の
  c-Si 実測フィット (1.31 / 1.55 μm)。`MultiphysicsTab` の
  「Δn ~ -8.8e-22 × ΔN」固定表示を、ΔN・ΔP・λ・n を入力とする実計算へ置換
  (λ の既定はプロジェクトの光波長帯の中心)。Drude の Δα が直流移動度では
  過小評価になることも画面に明示
- 新規 `src/em/SarMetrics` (Qt 非依存) — SAR = σ|E|²/(2ρ) (IEEE C95.1-2019 /
  IEC 62704-1)、平面波 S = E_rms²/Z0、断熱温度上昇 ΔT = SAR·t/c_p、
  および ICNIRP 2020 / IEEE C95.1-2019 / FCC 47 CFR の基本制限テーブル
  (周波数範囲・平均化質量/時間・出典条項つき)
- 「未計算」に倒した箇所: `SarTab` の評価指標表。ICNIRP/FCC の「適合」を
  無条件表示していたものを、算出値「—」・判定「未評価」とし、指針値の欄だけを
  周波数と曝露区分から規格値で埋める。何を実行すれば埋まるか (ofd の SAR 分布
  + IEC 62704-1 の空間平均) を表の下に明記した。あわせて定義式で計算できる
  「点 SAR 換算」を追加し、点 SAR が 1 g/10 g 空間平均とは別量で適合判定には
  使えないことを画面に明示 (絶対規則 5・6)
- 未実装のまま残したもの (画面に明示): 時間領域の非線形伝搬 (Westervelt /
  KZK)、ビームフォーミング・出力チェックのカーネル反映、FDTD ↔ CHARGE /
  HEAT の連成計算、SAR 分布計算と適合宣言レポート

### 精度検証・ばらつき解析の `sampleNote` 解消 (2026-08-04)

固定サンプル値・乱数合成だった 5 箇所 (`VerificationTab` ×4 /
`ToleranceTab` ×1) を実計算・実データ・「未計算」の明示へ置き換え、両タブから
`tabhelp::sampleNote` を除去した。計算は Qt 非依存コアへ切り出し、
`ofdx_selftest` から解析解・公表式・極限値と直接突き合わせている
(チェック総数 6289 → 6404、+115)。

- 新規 `src/core/FdtdVerification` (Qt 非依存) — メッシュ解像度の計画値
  (セル数 / λ/Δx / 推定メモリ)、吸収境界の設計反射率
  (PML: R(θ)=R₀^cosθ — Berenger, J. Comput. Phys. 114, 185 (1994) 式(26) /
  Taflove & Hagness 3rd ed. §7.7、1 次 Mur: R(θ)=(1−cosθ)/(1+cosθ) —
  Mur, IEEE Trans. EMC-23, 377 (1981) / Engquist & Majda, Math. Comp. 31,
  629 (1977))、Courant 数 S = c·Δt·√(Σ1/Δa²)、および分解能・安定条件・
  境界余裕・波源–観測点距離の判定 (閾値の根拠は Taflove §4.5/§4.7、
  Balanis 4th ed. §2.2.4)。実行ログ (`ofd.log` / `orcwa.log` / `obpm.log`) の
  収束履歴パーサも同居する
- 新規 `src/core/ToleranceStats` (Qt 非依存) — 正規 / 一様 / レイリー分布の
  密度・モーメント・被覆区間 (NIST/SEMATECH e-Handbook §1.3.6.6、
  JCGM 100:2008 (GUM) §4.3.7 の a/√3 と k=1,2,3 の被覆確率)
- 実データにした箇所: `VerificationTab` ③ のエネルギー減衰曲線。**固定シード
  の乱数で合成していた偽の減衰曲線を廃止**し、作業ディレクトリのソルバー
  実行ログから収束履歴 (平均|E| / 平均|H|) を読んで描画、`solver` キーの
  収束判定値を破線で重ねる。未実行時はグラフごと隠して「未実行」と表示する
  (タブ表示時と「⟳ 実行ログを再読込」で読み直す)
- 実判定にした箇所: 自動診断 7 行。λ/Δx・CFL 安定条件・吸収境界の設定・
  観測点が領域内か・波源と観測点の距離・形状と境界の余裕をプロジェクト設定
  から計算する。Δt = 0 (カーネルの自動決定) は「自動」、実行ログが要る
  「収束到達」行は未実行時「未判定」と表示する
- 「未計算」に倒した箇所: ① メッシュ収束表の「結果」「誤差」列 (各解像度での
  ソルバー実行が必要 — 自動収束テストは未実装)、② 反射率の「実測」列
  (設計値と実測値を別列にして混同を避けた)、`ToleranceTab` の歩留まり
  (モンテカルロ未実装)。いずれも何をすれば埋まるかを表の下に明記した
- `ToleranceTab` のばらつき要因表は中心・σ/半幅を編集可能にし、選択した
  入力変数の確率密度と 3σ 相当の被覆区間を実計算で表示する
  (性能 FoM の分布ではないことを画面に明示)。表の保存 (.ofdx) と
  ソルバー連携は未実装のまま注記
- 未実装のまま残したもの (画面に明示): 自動収束テスト、境界反射の実測、
  クロスバリデーション実行、モンテカルロ (歩留まり・感度・ロバスト最適化)

### 物体形状 (CAD パイプライン) の `sampleNote` 解消 (2026-08-04)

`GeometryTab` の固定サンプル 5 箇所 (アセンブリツリー / ジオメトリ修復 /
取込プレビュー / 取込済みモデル / 細分化領域) を実測値・実計算・編集可能な
実データ・「未取込」の明示へ置き換え、同タブから `tabhelp::sampleNote` を
除去した。

- 新規 `src/io/MeshDiagnostics` (Qt Widgets 非依存) — 取込メッシュを頂点溶接
  (許容差 = bbox 対角 × 1e-6、近傍 27 セル探索) してから半辺位相を数え、
  重複頂点 / 縮退三角形 (面積 0) / 境界エッジ (穴) / 非多様体エッジ (3 枚
  以上の共有) / 法線の向きの不一致 を検出する。水密判定は「境界エッジ 0
  かつ非多様体エッジ 0」。三角形数が上限 (20 万) を超えるときは検査せず
  `skippedTooLarge` を返す (GUI スレッドを塞がない / 偽の OK を出さない)。
  selftest から立方体の位相 (頂点 8・辺 18・12 三角形) で導ける厳密な
  期待値 — 穴あき → 境界エッジ 3、面の複製 → 非多様体エッジ 3、面の裏返し
  → 向き不一致 3 — と突き合わせている
- 実測値にした箇所: 「ジオメトリ修復」を **「ジオメトリ検査」** に位置づけ
  直し、検出列を上記の実計算値に置換 (自動修復は未実装なので検出のみと明記)。
  アセンブリツリーは STEP の部品階層ではなく取込 STL の実測値 (三角形数 /
  溶接後頂点数 / bbox / 表面積 / 体積) を単一部品として表示する
- 「未取込」に倒した箇所: 取込プレビューのバッジは取込前は「—」、取込済み
  モデル表はモック由来の「(例)」4 行を廃止して空表示にし、どちらも
  「📥 取込実行」への導線を出す (実取込後に実測値で埋まる既存配線はそのまま)
- 実データにした箇所: 細分化領域を `Project::refineRegions()` (.ofdx の
  追加キー `geometry.refine_regions`) に結び付け、追加・削除・範囲 [mm]・
  分割比 r を編集して永続化できるようにした。既定は空リストで、領域が 1 つも
  無ければ `geometry` キー自体を書かないので旧 .ofdx とバイト一致。
  「セル増」は現在の xmesh/ymesh/zmesh から数えた領域内セル数 × (r³−1) の
  実計算 (「メッシュ細分化」節のバッジも同じ計算に置換し、モック由来の
  「全セルの 12%」係数を廃止)
- 未実装のまま残したもの (画面に明示): STEP/IGES など B-rep CAD の取込と
  テセレーション・部品階層 (外部 CAD カーネルが必要 — 依存は増やさない)、
  自動修復 (縫合・法線統一・デシメーション)、細分化エンジン
  (サブグリッド / AMR) の実行、物性値割当、3D ピッキング

### ディスプレイ AR/VR・照明測色・レンズの `sampleNote` 解消 (2026-08-04)

`DisplayOpticsTab` (4 箇所) / `IlluminationTab` (1 箇所) / `LensEditorTab`
(1 箇所) の固定サンプルを解析式による実計算・編集可能な実データ・「未計算」の
明示へ置き換え、3 タブから `tabhelp::sampleNote` を除去した。計算はいずれも
Qt 非依存コアへ切り出し、selftest から公表基準値・恒等式と突き合わせている。

- 新規 `src/optics/Colorimetry` — CIE 1931 2° 等色関数を Wyman, Sloan,
  Shirley (JCGT 2(2), 2013) の多ローブ区分ガウシアン近似で持ち (数表を
  持ち込まない)、分光分布 → 三刺激値 → 色度 (x,y)/(u',v')・相関色温度
  (CIE 1960 UCS 上で黒体軌跡までの距離を最小化する Judd の定義)・Duv・
  放射発光効率 K [lm/W] を計算する。selftest は ȳ(555)≈1、等エネルギー白
  (1/3,1/3)、黒体 2856 K = イルミナント A (x=0.4476,y=0.4074)、黒体の CCT
  復元と Duv≈0、単色 555 nm の K≈683 lm/W で検証
- 新規 `src/optics/SourceSpectrum` — `IlluminationOpts` のスペクトルモデル
  (青LED+蛍光体 / RGB 3チップ / 黒体 / 単色) を分光分布へ展開する
- 新規 `src/optics/DisplayMetrics` — 導波路コンバイナの FOV 帯域
  (格子式 + TIR 条件, Levola 2006)、アイボックス幅 W=L−2·ER·tan(FOV/2)
  (Kress 2021)、無コート平板の透過率 (1−R)/(1+R)、射出円錐 (1−cosθc)/2 と
  OLED の 1/(2n²) (Greenham 1994) / LED の 3/(2n²) (Schubert 9章)、
  側壁再結合 η=η0/(1+4Sτ/L) (Olivier 2017)、環境光コントラスト
  CR=(Lw+R·E/π)/(Lb+R·E/π) (IEC 62341-6-1)
- 新規 `src/optics/ParaxialTrace` — 順次系の y-nu 近軸追跡。焦点距離・
  前後主点・バックフォーカス・F 値・近軸像高・像面デフォーカスを計算する。
  selftest は薄肉両凸のレンズメーカー式 (f=50)、単一屈折面 n'R/(n'−n)、
  2 枚薄肉レンズの合成式、平行平板がアフォーカルであることで検証
- 実データにした箇所: 3 タブのフォームを `Project::displayOptics()` /
  `Project::illumination()` (.ofdx の追加キー `display_optics` /
  `illumination`) に結び付け、基板屈折率・設計波長・瞳拡大の幾何・
  スペクトルのローブ・設計目標 (FOV/アイボックス/シースルー/CCT/Duv) を
  編集して永続化できるようにした。既定値のままなら**キー自体を書かない**
  ので旧 .ofdx とバイト一致。Merit Function の目標・重みも編集可能にした
- 「未計算」に倒した箇所 (画面に必要な計算を明示): 光効率 [nit/lm]・輝度
  均一性・色均一性・迷光 (RCWA + レイトレース)、OLED の取り出し構造の向上分
  と SPP/導波モードの内訳 (双極子 FDTD)、microLED の側壁 DBR・指向性化
  (チップ形状のレイトレース)、LCD の視野角特性 (Berreman 4×4)、全光束・
  光学効率・ビーム角・均斉度・色ムラ (レイトレース)、Ra・TM-30
  (CIE 13.3 / IES TM-30 の試験色分光反射率データ)、UGR (CIE 117)、
  収差オペランド SPHA/COMA/ASTI/DIST (実光線追跡)
- 近軸諸元は「カタログにないガラスは n=1.6 と仮定」した銘柄名を表に出し、
  計算値の出所を隠さない

### EMC/EMI・回路系ソルバ・フォトニック回路の `sampleNote` 解消 (2026-08-04)

`EmcTab` (3 箇所) / `CircuitSolversTab` (2 箇所) / `SchematicTab` (1 箇所) の
固定サンプルを、規格の公表値・解析式による実計算・編集可能な実データ・
「未計算」の明示へ置き換え、3 タブから `tabhelp::sampleNote` を除去した。

- 新規 `src/em/EmcStandards` (Qt 非依存) — 放射妨害波限度値の**公表値**
  (CISPR 32:2015 Table A.3/A.4 = 10 m 準尖頭値、FCC 47 CFR §15.109 の
  μV/m 規定) と逆距離則による測定距離換算 (CISPR 16-2-3 / ANSI C63.4)、
  平面波に対する金属シールドの SE = A + R + B (Schelkunoff 1943 /
  Ott, EMC Engineering 2009 §6.4 式 6-9,6-11,6-12)、開口の
  SE = 20log10(λ/2L) − 10log10(n) (同 §6.7 式 6-33)、直列素子の挿入損失
  IL = 20log10(1+Z/Zc) (CISPR 17 の定義)、IEC 61000-4-2 Table 2 の
  接触放電電流 (3.75/2/1 A per kV)。selftest は規格の表の値・手計算と照合
- 新規 `src/em/LumpedRlc` (Qt 非依存) — 直列/並列 RLC の |Z(f)| と共振
  周波数の解析式。selftest は共振で |Z| が R に一致すること等で検証
- 実データにした箇所: `CircuitSolversTab` のポート定義表を
  `Project::circuitPorts()` (.ofdx 追加キー `circuit.ports`)、
  `SchematicTab` のネットリストを `Project::photonicNetlist()`
  (.ofdx 追加キー `schematic.netlist`) に結び付け、行の追加・削除・編集を
  永続化できるようにした。既定行のままなら**キー自体を書かない**ので
  旧 .ofdx とバイト一致 (selftest でラウンドトリップと既定値を検証)
- 実計算にした箇所: 判定結果の限度値カーブ (規格の公表値を測定距離へ換算)、
  対策検討の改善量 (フェライトコア/コモンモードチョークの挿入損失・
  スリット短縮の開口 SE) と筐体シールドの SE、イミュニティの電力密度
  S = E²/Z0・80% AM 尖頭包絡線 1.8E・ESD 接触放電電流、結果ページの
  |Z(f)| (集中定数モデル。`.ofd` の `load` 行があればその値で初期化)
- 「未計算」に倒した箇所 (画面に必要な計算を明示): 放射エミッションの
  被測定値・マージン・判定 (解析/実測レベルの取り込みが未実装のため「—」。
  限度値だけが実データであることを注記で明示)、CISPR 25 / DO-160 /
  MIL-STD-461 の限度値表 (未収載。推定値は出さない)、GND ビア追加の
  改善量 (定量モデル無し)、イミュニティのクリティカル判定
  (筐体内部電界・基板誘導電圧には FDTD 実行結果と結合モデルが必要)、
  PEEC/FEM の寄生抽出そのもの (抽出実行・書出ボタンは未配線のまま)

### ScriptsTab のスクリプト実行 (2026-08-07)

スクリプトタブの「▶ 実行 / ⏸ 中断」を配線した。**Python のみ**、外部の
`python3` (無ければ `python`) を `QProcess` で起動する方式。組込
インタプリタは持たない — Qt6 Widgets のみという制約で `QJSEngine`
(Qt Qml 依存) が使えず、独自言語を作っても numpy / h5py が無いと結果の
後処理には足りないため。パラメータ掃引は `kernel/SweepRunner` が担うので、
このタブの役目は **カーネル出力の自由な後処理**に絞る。

- 実行時の文脈は環境変数で渡す: `OFDX_PROJECT` (開いている .ofd のパス。
  未保存なら空) / `OFDX_WORKDIR` (作業ディレクトリ = cwd)。cwd を出力の
  置き場にするので、スクリプトは相対パスで `ofd.log` 等を開ける
- `MergedChannels` + `python3 -u` で標準出力/標準エラーを逐次コンソールへ。
  終了コード・異常終了・中断・起動失敗をそれぞれ明示する
  (`FailedToStart` は `finished` が来ないので `errorOccurred` 側で後始末)
- LSF は Lumerical 専用言語でインタプリタが存在しないため実行不可。
  ボタンを無効化し、**理由をツールチップに出す** (絶対規則 5)。
  python3 が PATH に無い環境も同様に理由を出す
- Python サンプル 4 本 (電磁 / 光 / 室内音響 / 水中音響) を、存在しない
  埋め込み API (`import openfdtd_x`) を使ったモック転記から、**標準
  ライブラリだけでそのまま動く後処理スクリプト**へ差し替えた。電磁は
  `ofd.log` の給電点表 (`feed #N` ブロック) から反射最小点と −10 dB 帯域を
  出す。実際の dipole 実行結果に対して f = 2.45 GHz / Ref = −15.88 dB /
  VSWR = 1.383 / 帯域 2.35〜2.60 GHz を得ることを確認済み。
  光は `rcwa_efficiency.csv` / `activation_curve.csv`、室内音響は
  `metrics.json` + `rir.wav`、水中は BELLHOP の `.env` / `.prt` 等を読む
- 早見表も、存在しない API の一覧から**実際に触れるもの** (環境変数と
  カーネル出力のファイル名) の一覧へ差し替えた

### 薄膜多層膜タブの未配線解消 — 周期記法・膜厚最適化・レシピ・感度 (2026-08-07)

`ThinFilmTab` に残っていた 10 個の未実装マーカーのうち 6 個を実装で解消した
(残る 4 個 — needle / tunneling / GA、層数・材料の探索、成膜法・モニタリング
方式の誤差モデル、層間の誤差相関 — は別の設計判断が要るため未実装のまま。
その後 GA・層間の誤差相関・ニードル法と層数を実装し、2026-12-26 にモニタリング
方式も実装した。今の残りは `docs/unwired-inventory.md` を参照)。

- 新規 `src/optics/FilmNotation` (Qt 非依存) — 多層膜の周期記法
  (Macleod 記法) のパーサ。`Air | (H L)^12 H | Sub  H=Si3N4 L=SiO2 @ 1550nm`
  を層列へ展開する。係数 (`0.5H` = 1/8 波長、`2L` = 半波長)、入れ子の
  `( )^N` / `[ ]^N`、記号への材料割当、設計波長 (nm/µm/m) に対応。
  **解釈できない入力は必ず false** を返し部分解釈を残さない。`(H L)^100000`
  のような爆発は層数上限で弾く (GUI が固まらないようにするため)。
  selftest は表駆動で 18 種の不正入力を含めて検証
- `optics::optimizeThickness()` — メリット関数を最小化する膜厚最適化
  (Nelder–Mead シンプレックス法, Computer Journal 7, 308 (1965))。層数・材料は
  固定で**物理膜厚だけ**を動かす。乱数を使わないので同じ入力からは常に同じ
  結果になる。膜厚の上下限を守る
- タブ側の配線: 「展開」(周期記法 → 層構成)、「最適化実行」(改善したときだけ
  層構成へ書き戻す)、「成膜レシピ書出」(層順・材料・n(λ₀)・物理膜厚・光学
  膜厚 + 前提条件を CSV へ)、「感度解析」(層ごとの %/nm を一覧するダイアログ)。
  最適化の手法選択は実装のある simplex のみ選べるようにし、他は無効化した

検証 (いずれも解析解・閉形式との比較):

- 周期記法 → 物理膜厚 → 特性行列法の経路を、四分の一波長積層の閉形式
  Y = (nH/nL)^{2N}·nH²/ns と照合。`(H L)^12 H` (Si3N4/SiO2 @1550nm) で
  R = 0.999389720804 が両者で一致 (差 2.2e-16)、R+T = 1
- 膜厚最適化は単層無反射膜の厳密解 d = λ/(4√(n0·ns)) へ収束することを
  両側の初期値から確認 (誤差 < 0.05 nm)。上下限の遵守・決定性も検証
- 実設計として 2 層 V コート (MgF2/ZrO2 on BK7) を 500–600 nm で最適化し、
  平均反射率 3.73 % → 0.268 % (35 反復で収束)。selftest に regression 化

`ofdx_selftest` 7880 → 7941 checks / 0 failures。

### 室内音響タブ: 帯域内 INR の検査 (ISO 3382-2) (2026-08-07)

「INR (Impulse-to-Noise Ratio) 検査」チェックボックスが未実装のまま置かれて
いたのを実装した。減衰時間が評価できるかは信号対雑音比で決まるので、
**帯域ごとの** INR を出せないと「なぜこの帯域の T30 が『—』なのか」が
分からない (絶対規則 6 の裏返し — 無効にするだけでなく理由を示す)。

- `AcousticMetrics.h` に `requiredInrDb()` / `inrSufficient()` を追加。
  ISO 3382-2:2008 §5.3 / Table 1 の要求 (評価区間の深さ + 10 dB マージン) を
  そのまま表にしたもの: EDT 20 dB / T20 35 dB / T30 45 dB
- `RirAnalyzer` が帯域信号のピークと末尾ノイズフロアの差を
  `BandMetricsResult::{noiseOk, peakDb, noiseFloorDb, inrDb}` へ入れる
  (ISO 18233:2006 §3.6 の INR)。**広帯域の `preprocess.dynamicRangeDb` とは
  別物**で、低域ほど厳しくなるため帯域ごとに見る必要がある
- タブ側はチェックで表に INR 行を足し、ISO の要求に照らして色分け
  (T30 可 / T20 まで / 不足) + 何 dB 足りないかをツールチップに出す。
  まとめ行に「T30 の 45 dB に足りない帯域」「T20 の 35 dB に足りない帯域」と
  最小 INR を出し、S/N を上げる手段 (音源出力・平均回数) を添える。
  統計推定にはノイズフロアが無いので、実測 IR を解析したときだけ出す

検証は新規 ctest `acoustics.inr` (65 checks)。芯は **INR の判定と指標の
`valid` が食い違わないこと** — INR が要求を下回る帯域で T30 が valid に
なったら画面の説明が嘘になる。ノイズフロア −70/−45/−28 dBFS × 6 帯域で確認。
数値は `docs/opera-acoustics-validation.md` §13 に記載。

### 入力信号 (WAV) の前処理を可聴化まで配線 (2026-08-07)

音源モデリングタブ「入力信号」ページのトリム / ゲイン / ハイパスが
`unwiredNote` (どこにも読まれない) のままだったのを、モデルへ載せて
プレビューと可聴化の両方に効かせた。

- `audio/AudioEditEngine::prepareSource()` (Qt 非依存) — 適用順を
  **トリム → HPF → ゲイン** に固定する。順序で結果が変わるため
  (HPF をゲインの後に掛けるとクリップ済みの信号を濾すことになり、
  トリムを最後にすると HPF の過渡応答が切り口に残る)。HPF は 2 次
  バタワース (RBJ biquad, Q=1/√2)。**既定 (何もしない) 設定では入力を
  そのまま返す** (ビット一致)
- `.ofdx` `acoustic.source_wav` (追加キー)。既定のままならキー自体を
  書かないので旧ファイルとバイト一致 (絶対規則 2)
- `QtAcousticAdapter::convolveBuffers()` を新設 (`convolveFiles` から
  WAV 読み込みだけを切り出した純粋な抽出) し、`tabhelp::convolveWithPrep()`
  が「読む → 前処理 → 畳み込む」を 1 箇所に集約。可聴化の **3 経路**
  (可聴化タブの単発 / 一括、音響タブの畳み込み) が同じ変換を通る
  — 一括だけ違う音になる、という食い違いを構造的に防ぐ
- 前処理を適用したときは結果画面に必ずその事実を出す (黙って音源を
  加工しない)。プレビューも前処理後の波形と RMS/Peak/Crest を出す

検証 (selftest +36 checks):

- `prepareSource` — トリムの残サンプル数と開始位置、±6.02 dB がちょうど
  2 倍 / 半分、HPF が DC を除去し通過域 (遮断の 10 倍) を素通しすること、
  適用順 (トリム後にゲインが乗る)、範囲外のトリムで空バッファを作らないこと
- `.ofdx` — 往復、既定でキーを書かないこと、**既定へ戻すと出力がバイト
  一致に戻ること**、旧ファイルが既定値になること
- `convolveWithPrep` — 既定設定で従来の `convolveFiles` と**出力 WAV が
  バイト一致**すること (リファクタの回帰ガード)、ゲイン +6.02 dB が出力
  ピークを同量押し上げること、トリムが出力長を縮めること

### 室内音響タブ: ESS 逆畳み込みと高調波分離 (2026-08-08)

「ESS 逆畳み込み」「高調波分離」のチェックボックスが未実装のまま置かれて
いたのを実装した。実測の現場にあるのはインパルス応答ではなく **掃引を
再生した録音** なので、ここが無いと実測 IR を取り込む入口が塞がっている。

- 新規 `src/acoustics/core/SweepDeconvolution` (C++14, Qt 非依存) —
  ESS の生成 / 逆フィルタ / 逆畳み込み / 高調波分離 (Farina 2000)。
  逆フィルタは時間反転 + 6 dB/oct 補正で、**掃引そのものを逆畳み込みすると
  振幅 1 の単一インパルスになる**ようスカラー正規化してある
- `.ofdx` `opera_analysis.sweep` (追加キー、既定ならキー自体を書かない)
- `QtAcousticAdapter::analyzeFile` が `sweepDeconvolve` 有効時に録音を
  逆畳み込みしてから分析する。**逆畳み込みに失敗したら IR として解析し
  直したりしない** (掃引のつもりの録音を IR として解析すると意味のない
  指標が出るため、エラーにする)
- 画面には逆畳み込みした事実と **帯域制限** (掃引の範囲外は復元できない)、
  高調波分離時は THD と次数別レベルを必ず出す

検証は新規 ctest `acoustics.sweep` (47 checks)。芯は
**復元結果 == h ⊛ 帯域制限核** という線形時不変性で、実測の最大差は
**3.33e-16** (機械精度)。帯域制限でデルタが復元できないこと自体も
リンギング量として検証に固定した。数値は
`docs/opera-acoustics-validation.md` §14 に記載。

### H5 ビューア: 時間範囲の再生反映と動画設定の ffmpeg 配線 (2026-08-08)

H5 ビューアで「時間範囲の入力が再生に反映されない」「動画設定 (FPS/解像度/
コーデック) が ffmpeg 呼び出しに反映されない」という 2 つの `unwiredNote` を
解消した。どちらも「入力欄はあるが効かない」状態だった。

- 新規 `src/io/MovieExport` (純関数のみ) — `frameRangeForTimes()` と
  `buildFfmpegArgs()`。ffmpeg を起動せずに selftest から検証できるよう、
  GUI から切り離してある
- `H5Reader::readOfdSeriesTimes()` — `/timeseries/time` (H は `time_H`) から
  各フレームの時刻 [s] を読む。旧 `/data%06d` 形式には時刻が無いので
  **絞り込み自体を無効化して理由を出す** (フレーム番号を時刻とみなすような
  推測はしない)
- 時間範囲は再生と**書き出しの両方**に効く (画面で見ている範囲と書き出しが
  ずれない)。動画化するときだけ PNG を 0 始まりの連番に振り直す
  (ffmpeg の `%05d` が 0 始まりのため)。PNG 連番として出すときは元のフレーム
  番号を残す
- 動画設定は ffmpeg へ渡る。解像度「元のまま」を既定にして拡大でぼかさない。
  片側だけ指定したときは `-2` でアスペクト比を保つ。**scale は crop より前**
  (順序が逆だと yuv420p 用の偶数化が壊れる)
- 凡例・形状の焼き込みはレンダリング側の話で ffmpeg ではどうにもならないため、
  未実装として明示・無効化した

検証 (selftest +27 checks)。実装中に**境界の浮動小数点問題**を見つけて直した:
時刻列が `t[i] = i·Δt` と積まれていると `9·1e-9 > 9e-9` になり、利用者が
「フレームの時刻ちょうど」を境界に入れたときにそのフレームが外れる。
相対イプシロン 1e-9 (フレーム間隔よりはるかに小さく、丸め誤差よりはるかに
大きい) で比較するようにした。

### 形状タブ: メッシュの自動修復 (2026-08-08)

`GeometryTab`「ジオメトリ修復」の「▶ 自動修復実行」が未実装 (検出のみ) の
まま置かれていたのを実装した。検出側 (`io/MeshDiagnostics`) は既に実計算
だったので、対になる修復側を足した形。

- 新規 `src/io/MeshRepair` (Qt Widgets 非依存、決定的) — 3 つの修復:
  ① 頂点溶接 (位相を作る前提工程。常に行う)、② 縮退三角形の除去、
  ③ 法線の統一 (面の隣接グラフを幅優先で辿り、辺を共有する 2 枚が逆向きに
  辿るよう裏返す)。連結成分が**閉じている**場合は符号付き体積で外向きへ
  揃える (開いた成分は基準が無いので触らない)
- **穴埋めは実装していない**。塞ぎ方が一意でなく形状を変えるので、黙って
  埋めずに「境界エッジが N 本残っている」と報告して元の CAD での修正を促す
- タブは修復後に配置・変換をかけ直して検査をやり直し、何をどれだけ直したか
  (溶接・除去・反転の数、外向き化した成分数、残った穴) を必ず出す

検証は selftest +41 checks。既存の `orientedCube` 群を再利用して、構成した
欠陥から期待値が決まる形にした:

- 健全な立方体 → 溶接 28 頂点のみ、表面積 6a² と bbox が不変
- 1 枚裏返した立方体 → 不一致辺 3 本が **0** になり水密のまま、三角形は減らない
- 全面内向きの立方体 → 検出には引っかからない (向きは「一致」している) が、
  符号付き体積で外向きへ反転される。反転が符号を**厳密に**変えること
  (`vol6(fixed) == -vol6(inward)`) と、大きさが 6a³ = 4.8e-5 に一致することを確認
- 縮退三角形 → 除去され、`dropDegenerate = false` では残る
- 穴あき → 塞がず境界エッジ 3 本を報告、三角形は増えない
- 決定性と冪等性 (直したものを直しても幾何が変わらない)

浮動小数点まわりで 2 点、**テスト側の期待値が誤っていた**ので直した:
頂点が float なので 6V の比較は相対 1e-6 が要る (絶対 1e-12 では実測差
3.2e-12 で落ちる)。また `ImportedMesh` は常に三角形スープ (頂点を共有しない
形式) なので、修復後に再度溶接しても「消えた頂点 28」は変わらない — これは
正常なので、冪等性は幾何の一致で判定するようにした。

### 形状タブ: 主軸の自動検出 (2026-08-08)

「配置・変換」の「主軸を自動検出」チェックが未実装のまま置かれていたのを
実装した。傾いた STL を取り込んだときに、手で回転角を探さずに軸へ揃えられる。

- 新規 `src/io/MeshAxes` (Qt Widgets 非依存、決定的) — **面積重み付き**の
  慣性主軸。頂点をそのまま使う PCA は頂点密度に引きずられる (細かく切った
  面が重く効く) ので採らず、三角形ごとの閉形式 2 次モーメント
  `∫_T (p−g)(p−g)ᵀ dA = (A/12) Σ (p_i − g)(p_i − g)ᵀ` を平行軸の定理で
  積む。固有値分解は対称 3×3 の Jacobi 法 (乱数・時刻を使わない)
- 軸は固有値の降順、符号は「絶対値最大の成分を正」で一意化し右手系へ。
  配置・変換が X→Y→Z の順に回すので、その形から Euler 角を抽出する
- **主軸が縮退している形 (立方体・球のように回しても同じ) では回転を入れず
  理由を出す**。一意に決まらないのに角度を入れると「検出できた」と誤解させる

検証は selftest +27 checks。角度そのものではなく **戻した結果の形** で判定
する (主軸には符号・入れ替えの自由度があり、利用者にとっての正しさは
「軸に整列するか」なので):

- 軸に沿った直方体 → 第 1 主軸が最長辺の X、角度は 0、モーメントは狭義単調減少
- 既知の角度 (単軸 3 種 + 3 軸複合) で傾けた 2a×a×a/2 の直方体 → 検出した
  角度で戻すと bbox の辺長が元の (a/2, a, 2a) に一致する (相対 1e-5)
- 立方体は縮退として報告される
- 面積 0 に近い微小三角形を 200 個足しても第 1 主軸が変わらない
  (面積重み付けが効いていること — 頂点 PCA なら寄ってしまう)
- 決定性と不正入力

### 形状タブ: ボクセル化の内外判定 (一般化巻き数) と区間まとめの配線 (2026-08-08)

ボクセル化のオプション群が「入力欄はあるが Voxelizer が読まない」状態
だったのを、実装できるものだけ実際に効かせた。

- `Voxelizer::windingNumber()` — 一般化巻き数 (Jacobson et al., ACM TOG
  32(4), 2013)。各三角形が張る符号付き立体角の和 / 4π で、閉じた面の内側で
  1、外側で 0。立体角は Van Oosterom & Strackee (1983) の閉形式
  `tan(Ω/2) = a·(b×c) / (|a||b||c| + (a·b)|c| + (a·c)|b| + (b·c)|a|)` を
  `atan2` で評価する
- `VoxelOptions{ inside, mergeRuns }` を追加。内外判定 (レイの偶奇 / 巻き数)
  と「連続セルをまとめる」が実際に効く。**既定はレイの偶奇** — UI は
  巻き数が既定になっていて実装 (レイ) と食い違っていたので実装側へ揃えた
- **巻き数は法線の向きが揃っていることが前提**。揃っていないと + と − が
  打ち消し合い、内側でも w ≈ 0 になって全セルが「外」になる。GUI は
  `MeshDiagnostics::inconsistentEdges > 0` なら実行せず、PR #66 で入れた
  「ジオメトリ修復」(法線統一) へ誘導する
- 表面処理の共形・サブセル、PVF、八分木、GPU はエンジン未実装なので
  個別に markNotImplemented を付けて、何が効いて何が効かないかを明示した

検証は selftest +45 checks。**穴の開いたメッシュでの差が採用理由そのもの**:

| 手法 | 占有セル (真値 216) | 誤差 |
|---|---|---|
| レイの偶奇 | 126 | 90 |
| 一般化巻き数 | **216** | **0** |

閉じたメッシュでは両者一致 (216 セル / 36 直方体)。巻き数は内側で |w| = 1、
外側で 0 が 1e-9 で成り立つこと、箱の大きさに依らないことも確認した。
「まとめない」設定は占有セル数を変えずに 1 セル 1 直方体 (216 個、各 1 セル幅)
になることを検証している。

実装中に、テスト用の `boxMesh` が **向きの揃っていない三角形スープ** だった
ことが分かった (レイの偶奇は向きに依らないので今まで露見しなかった)。
外向きで首尾一貫するよう直した — 巻き数の検証にはこれが必須。

### 形状タブ: ボクセル化の部分体積率 (PVF) を配線 (2026-08-08)

前項で「エンジン未実装」として残していた PVF を実装した。**セルを部分的に
埋める表現ではない** — `.ofd` の geometry は直方体単位なので、そもそも
半端に埋まったセルは書けない。PVF が置き換えるのは **占有判定** の方で、
セル中心 1 点の可否判定を N³ 点の体積率 f に置き換え、`f >= 0.5` を占有とする
(材質の内挿 = 共形/サブセル FDTD はカーネル側の機能なので引き続き未実装)。

- 面が横切るセル (境界セル) だけを再標本化する。三角形の AABB が重なる
  セルを立てるので **必ず超集合** になり、立たなかったセルには面が通らない
  = 中心 1 点で厳密に決まる。無駄な再標本化は境界の一層ぶんに限られる
- `VoxelOptions{ pvf, pvfSamples, pvfThreshold, pvfWorkCap }` を追加。
  **`pvfSamples = 1` は中心 1 点そのものなので従来と完全に一致する**
  (従来判定は N = 1 の特別な場合)。GUI は N = 4 (64 点) で呼ぶ
- `VoxelResult` に `stairVolume` (占有セルの総体積) / `pvfVolume` (Σf·セル体積)
  / `boundaryCells` を追加。ボクセル統計の「境界セル数」「形状誤差」が
  実測値になった (PVF 無効時は「— (PVF 無効)」のまま)
- 再標本化の作業量 (境界セル × 標本数 × 三角形数) が上限を超えたら
  **黙って粗くせずエラーにする**。何を計算したか分からない結果を出さない

検証は selftest +18 checks。立方体は閉形式と厳密に一致する:

格子 0.2 m、立方体 [−0.55, 0.55]³ (厳密体積 1.331 m³)、N = 8 の標本間隔
0.025 m → 軸方向の標本 44 点 = 長さ 1.100 ちょうど。よって

| 量 | 値 | メッシュ体積との差 |
|---|---|---|
| セル中心 1 点判定 | 216 セル = 1.728 m³ | **+29.8%** |
| PVF の体積推定 | 1.331 m³ | **±0 (厳密)** |
| PVF 閾値 0.5 の占有 | 208 セル = 1.664 m³ | +25.0% |

208 セルも閉形式で決まる: 軸ごとの占有率が [0,0,.75,1,1,1,1,.75,0,0] なので
1·1·1 → 4³ = 64、1·1·.75 → 3·32 = 96、1·.75·.75 → 3·16 = 48 の計 208
(.75³ = 0.422 の角 8 セルだけが閾値未満)。

曲面 (直径 5 セルしかない粗い格子の球) では、多面体の厳密体積に対して
階段近似が 13.1% ずれるのに対し PVF の体積推定は N = 2/4/8 で
0.92% / 0.24% / 0.05%。**対象は球ではなく多面体なので誤差は単調には
減らない** (面の位置と標本格子の噛み合わせで上下する) ため、判定は
単調性ではなく「N ≥ 4 で 1% 未満」にしてある。

### Windows での CUDA+MPI 対応と Runner の実行規約 (2026-08-21)

管理者権限の無い Windows PC (RTX 3060, MSVC 14.36) で CUDA 13.1 (NVIDIA redist
zip を展開) と MS-MPI 10.1 (conda-forge パッケージを展開) をユーザー空間に
用意し、OpenFDTD / OpenRCWA / OpenBPM の **4 構成 × 3 リポジトリ = 12 本**の
カーネルをすべてビルドして実機で動かした。手順と結果は
`docs/windows-cuda-mpi-build.md`。GUI 側の変更:

- **`Runner::findMpiLauncher(cfg)`** — PATH だけでなく GUI 設定
  (`mpiLauncherSetting`、カーネルパス設定ダイアログの「並列実行 (MPI)」行) →
  `$MSMPI_BIN` → `C:\Program Files\Microsoft MPI\Bin` → 各カーネルディレクトリ
  (直下と `bin/`) を探索し、見つけた mpiexec のフォルダを子プロセスの PATH に
  足す (システムに `msmpi.dll` が無くても `<kernel>_mpi.exe` が起動する)。
- **`Runner::solverArguments` / `postArguments`** — CUDA 版 (`ofd_cuda` 等) は
  `-n <thread>` を受け付けない (未知の引数として入力名に取り違える) ので
  GPU 系エンジンには渡さない。純関数にして selftest で検証 (+13 checks)。
- **`Runner::engineUnsupportedReason`** — 実機で判明した「仕様上できない」
  組合せ: orcwa の MPI / CUDA 版は FDTD 専用で RCWA / FMM (`rcwalayer`) を
  計算できない (メッシュ 0 のまま走って落ちる)、obpm の MPI 版は FDTD 専用で
  BPM を計算しない (`obpm_cuda` は BPM 対応)。`updateEngineItems` が選択肢を
  理由つきで無効化し、`runSimulation` 直前にも再確認、`onProjectChanged` は
  「ドメイン:光ソルバー:層スタック有効」の署名が変わったときだけ再評価する
  (+9 checks)。
- **`openfdtd_x --check-kernels`** — 各カーネル × エンジンの解決パス・mpiexec
  の所在・使えない理由を画面なしで表示する診断 CLI。
- CMake: MSVC の `/utf-8` を全ターゲットへ (テスト生成ツールに無く、日本語
  ロケール (CP932) の PC で C2001 になっていた — 英語ロケールの CI では警告止まり)。

カーネル側 (各リポジトリのローカルブランチ、未 push):

- 3 リポジトリ共通: `CMAKE_CUDA_ARCHITECTURES` の 60 固定を「利用者指定を
  尊重、未指定なら nvcc<13 → 60 / nvcc≥13 → 75」へ (CUDA 13 は sm_60/70 を
  打ち切った)。MSVC に無い `pthread` / `m` の直リンク除去、`/utf-8` を
  CUDA には `-Xcompiler` で中継、MPI / CUDA 実行ファイルにも `/STACK:16MB`。
- OpenFDTD: **HDM (既定) で `ofd_cuda` / `ofd_cuda_mpi` が HDF5 スナップショット
  の device メモリを host から読んで 0xC0000005 で落ちる**バグを修正
  (`snapshot_host_fields`)。`-cpu` / UM では出ないので GPU の無い CI は検出
  できなかった。修正後、`ofd_mpi` (2 ランク) は CPU とビット一致、CUDA 系は
  float の総和順序で収束履歴 6 桁目のみ差、インピーダンス表は一致。
- OpenRCWA: MPI / CUDA 版の main が RCWA 入力を受けたら理由を出して終了。
  GPU 版 RCWA テスト (gdstk + cuSOLVER + MAGMA) を `WITH_RCWA_LEGACY_TESTS`
  で切り離し。`hdf5::hdf5` → `HDF5::HDF5`。
- OpenRCWA `orcwa_cuda_mpi` / OpenBPM `obpm_mpi` / `obpm_cuda_mpi`: 並列 HDF5 の
  集団操作を rank 0 だけが呼ぶ構造で **2 ランク以上でデッドロック**していた
  (寸法も rank 0 のローカル NN で多ランクでは中身が正しくない)。**集団書き込みへの
  作り替えで解決済み** (OpenRCWA PR #17 / OpenBPM PR #23)。手本は
  `OpenRCWA/mpi/solve.c` — 全体配列の添字 (`g_Ni` / `w_i0` 群) で担当範囲を分けて
  `H5FD_MPIO_COLLECTIVE` で書き、metadata 節は全 rank で作成して書き込みだけ
  rank 0 に限定する。CUDA 版ではさらに `memcopy3_gpu()` を `if (io)` の外へ出す
  必要がある (rank 0 だけコピーすると非 rank 0 が未初期化の host 配列を書く)。
  検証は 1/2/3/4 ランクでの HDF5 全データセット突き合わせ (`obpm_mpi` は
  1.9e-15、CUDA 系は 3.2e-07 = 単精度の差、インピーダンス表は完全一致)。

検証: `ofdx_selftest` 24 files, **11,250 checks, 0 failures** (+27 — 引数規約 12、
MPI ランチャ探索 6、仕様判定 9)、ctest 22/22。
Windows (Qt 6.8.3 msvc2022_64, Ninja) でのビルド・テストが初めて通った。

**追補 (同日): 水中音響の GPU 版と、HDF5 の中身の突き合わせ。**

- **bellhopcuda (水中音響) の GPU 版をビルドして検証**。CUDA の対象
  アーキテクチャは同リポジトリが `native` (実機自動判定) なので追加設定は
  不要だった (glm サブモジュールの取得は必須)。`bellhopcxx` (CPU) と
  `bellhopcuda` (GPU) で `MunkB_Coh` を走らせ、`.shd` (4 MB) を同リポジトリ
  同梱の `compare_shdfil.py` (ULP 単位) で突き合わせて**差分なし**。
  `--check-kernels` で GUI からも GPU エンジンが「usable」になった。
  MPI 版は存在しないので、その旨は従来どおり `checkAvailability` が出す。
- **`time_series_data.h5` の全データセットを構成間で比較** (h5py、dipole、
  CPU 基準、複合型は成分ごとに数値比較)。MPI (n=2 / n=4) は 1e-15 以下で
  実質ビット一致、CUDA 3 構成 (HDM / UM / CUDA+MPI) は最大 1.1e-6
  (`freqdomain/H`、単精度 DFT の差)。データセットの構成も `loss/P_loss`
  (熱解析 = CPU 版のみ、README のとおり) を除いて一致。
- この比較で **CUDA 単体版が収束履歴の最後の 1 点を落とす**バグを検出し、
  3 リポジトリとも修正した (`cuda/solve.cu` の `Niter` 加算が収束判定の
  `break` より後にあった。CPU / MPI / CUDA+MPI は格納直後に加算しており、
  この実装だけがずれていた)。実測で `convergence/iter` が CPU の 0..550
  (12 点) に対し CUDA は 0..500 (11 点)、`metadata/Niter` も 12 対 11。
  修正後は 5 構成すべて一致。**ログの回帰基準値にも解析解の比較にも現れず、
  HDF5 の中身を構成間で突き合わせて初めて分かる種類の不具合**だった。
- 外部音響ソルバー [OpenAcoustics](https://github.com/Sirokujira/OpenAcoustics)
  も確認したが、こちらは OpenMP のみで CUDA / MPI 変種を持たない
  (`AcousticRunner` の契約どおり単一実行ファイル)。
- **環境変数ゲートの統合テストをこの PC で初めて全部走らせた**。
  `USE_HDF5=ON` でビルドし `OFDX_OFD_BIN` / `OFDX_BELLHOP_BIN` を実カーネルに
  向けると **11,250 → 11,447 checks (0 failures)**。増えた 197 checks は
  H5 リーダ (`io/H5Reader` — カーネルの `time_series_data.h5` を読む経路)、
  `ofd` 統合 (実行 → `ofd.log` の給電点表を GUI のパーサで読む → GUI の
  Courant 推定がカーネルの `Dt` と一致)、bellhop 統合 (`BellhopIO` が書いた
  `.env` を実カーネルで走らせ `.shd` 生成まで) の分。`OFDX_PEEC_BIN` /
  `OFDX_OFE_BIN` は対応リポジトリ未ビルドのため skip のまま。
  手順は `docs/windows-cuda-mpi-build.md` §4 に記載。
- **ビルドした実行ファイルが単体で起動できない件も解消**。ビルドに使った
  シェル (Qt を PATH に持つ) からしか起動できず、Explorer からのダブル
  クリックでは `0xC0000135` (DLL not found) で無言のまま落ちていた。
  `windeployqt` で Qt の DLL とプラグインを実行ファイルの隣へ配置し、
  ヘッドレス用に `qoffscreen.dll` / `qminimal.dll` も手でコピーする
  (windeployqt は `qwindows.dll` しか置かず、無いと offscreen 起動時に
  モーダルダイアログが出たまま止まる)。MPI 版カーネルは `msmpi.dll` を隣へ。
  `ofd_cuda` / `bellhopcuda` は CUDA ランタイムまで静的なので措置不要。
  手順と対応表は `docs/windows-cuda-mpi-build.md` §2.5。

## 5. 次の作業 (優先順)

1. ~~フェーズ2 残作業 §2 の 5 (schemaVersion "1.1" の書き出し — 負債 #2)~~
   → **完了 (2026-08-23)**。§2 の 1〜6 がすべて完了したので**フェーズ2 は
   完了**。`auralization` / `solver` ネストのラウンドトリップは負債 #3 の
   対応時に全 25 フィールドを網羅済み。
2. ~~負債 #7 / #8 の追加テスト (96 kHz 帯域フィルタ、クリッピング陽性)~~
   → **完了** (`tests/acoustics/test_bandfilter.cpp` /
   `tests/acoustics/test_clipping.cpp`)。
3. ~~フェーズ2 完了時に baseline 文書のチェック総数を更新し、
   本書のフェーズ表を更新~~ → **完了 (2026-08-23)**。
   `docs/opera-acoustics-baseline.md` の実測出力と運用ルール 2 を
   現在値 (11,455 checks) に更新し、本書のフェーズ表の #2 を完了にした。
4. 残課題の優先度整理: リアルタイム再生 (負債 #11)、実音響ソルバー
   (負債 #13)、声区分析 (負債 #14 の残り — フォルマント推定は解消済み)、
   旧フェーズ4 計画分 (負債 #10 の残り — レポート出力は解消済み、
   ST 系 / G / 実測 STI / 校正ワークフローが継続)。リサンプリング
   (負債 #12) は解消済み (可聴化に加え、音響編集の連結・ハイブリッド RIR も
   同じ Resampler で変換済み。2026-10-18 に連結の「変換できない比で黙って
   誤速度に結合する」取りこぼしを修正)。

### 光タブ: S パラメータの Touchstone / CSV 出力を配線 (2026-08-09)

光タブ「S パラメータ抽出」の出力ボタンが未配線だったのを解消した。同時に
`io/Touchstone` を**読み側込み**に拡張し、これまで書き出し 2 関数だけで
どこからも呼ばれていなかったモジュールに実利用者を与えた。

**判明した事実 — カーネルの `test.snp` は Touchstone 準拠ではない。**
`ofd` / `orcwa` の `sol/outputSpara.c` はポート 1 だけを励振して
S_n1 (行列の **第 1 列**) を計算するので、1 行あたりの数値は `1 + 2·N` 個
(準拠なら `1 + 2·N²`)。2 ポートなら 5 個で、Touchstone が要求する
S11 S21 S12 S22 のうち後半 2 つが存在しない。

そのため出力は次の 2 本立てにした (**欠けた要素を仮定で埋めない** —
相反性を仮定して S12 = S21 と置いても S22 は依然不明で、埋めた瞬間に
「計算していない値」を出力することになる。絶対規則 5):

- **CSV** — 選択した S11 / S21 について `|S|[dB]`、位相 [deg] (「位相情報を
  含む」時)、群遅延 [ps] (「群遅延」時)。カーネル出力でも第 1 列は実測値
  なので、入力ポート 1 なら S11・S_n1 とも完全に出せる
- **Touchstone** — 選んだポート対の**全要素が計算済みのときだけ** `.s1p` /
  `.s2p` を書く。書けない場合は理由 (S12/S22 が無い) を明示して CSV のみ
  出力する。入力ポートに 1 以外を指定した場合は「その励振は計算されて
  いない」と言って中断する

`Touchstone::read()` は Touchstone 1.x の周波数単位 (HZ/KHZ/MHZ/GHZ)・
数値形式 (MA/DB/RI)・基準抵抗 `R` を解釈し、**2 ポートだけ列順が
S11 S21 S12 S22 と転置になる仕様**を読み書きの両方で吸収する
(`TouchstoneData::s` は常に行優先)。第 1 列だけのファイルは
`column1Only` を立て、`isKnown()` / `series()` / `subset()` が
**未知要素を配らない**。1 行の数値が「N ポート全行列」とも
「M ポート第 1 列」とも読める場合 (9 個 = 2 ポート全行列 / 4 ポート第 1 列)
は 拡張子 `.sNp` → 呼び出し側のポート数 → 準拠解釈 の順で解く。
雑音パラメータブロック (周波数が戻る) は S データの終わりとして切る。
Touchstone 2.0 の `[Version]` 記法は誤読せずエラーにする。

検証は selftest +62 checks (8116 → 8178):

- 2 ポート全行列の往復と、書いたテキストの**列順が S11 S21 S12 S22**
  であることの直接確認
- カーネル形式 (`# Hz S MA R 50` + 第 1 列) の読み分け、
  `isKnown` / `series` / `subset` が未知要素を配らないこと
- DB/GHZ/R 75 の解釈 (−20 dB → |S| = 0.1、−40 dB∠−90° → −0.01j)
- N = 3 (複数行 1 レコード) の往復、`portsHint` による曖昧さの解消、
  雑音ブロックの切り落とし、Touchstone 2.0 の拒否
- 群遅延: 純遅延線 S21 = exp(−i·2πfτ) (τ = 5 ps) に対し位相の連続化が
  単調で 1 ステップが −2π·df·τ、群遅延が **τ に対して誤差 < 1e-15 s**
  (位相が線形なので中心差分は厳密)

### 電磁ポスト: スミスチャート / S11 表示と回路系タブの表記修正 (2026-08-09)

計算結果を確認する画面 (中央ペインの「プロット」) に **スミスチャート**
モードを追加した。素データは既存の周波数特性と同じ `<kernel>.log` の
給電点表なので、**カーネル側の変更も新しい実行も要らない** — 実行済みの
結果がそのまま反射平面で見られる。

新規 `src/em/Reflection` (Qt 非依存) が計算実体:

- `Γ = (Z − Z0)/(Z + Z0)`、`|S11|[dB] = 20 log10|Γ|`、
  `VSWR = (1+|Γ|)/(1−|Γ|)`、逆変換 `z = (1+Γ)/(1−Γ)`
- スミスチャートの目盛は円になる — 等抵抗円は中心 `(r/(1+r), 0)`・
  半径 `1/(1+r)`、等リアクタンス円は中心 `(1, 1/x)`・半径 `|1/x|`
  (Pozar, *Microwave Engineering* 4th ed. §2.3/§2.4)

**∞ を丸めない。** 完全整合の `S11[dB]` は −∞、全反射の VSWR は +∞ を
`std::numeric_limits<double>::infinity()` のまま返す。有限値へ丸めると
「整合していないのに整合して見える」ため (絶対規則 5)。表示側は
`std::isfinite()` で分岐して「−∞ (完全整合)」「∞ (全反射)」と出し、
CSV では該当列を**空欄**にする。

表示の内容:

- 単位円 (|Γ| = 1) と等抵抗円 r ∈ {0.2, 0.5, 1, 2, 5} / 等リアクタンス円
  x = ±{0.2, 0.5, 1, 2, 5} (単位円でクリップ)、実軸、中心の整合点
- Γ の周波数軌跡 (○ = f 最小、● = f 最大 で掃引の向きが分かる)
- 読み取り値: feed 番号・Z0・周波数範囲・**|Γ| が最小になる周波数**での
  Z / |Γ|∠θ / S11[dB] / VSWR
- CSV 出力は `feed, frequency_Hz, Rin, Xin, Z0, Γre, Γim, |Γ|, ∠Γ, S11_dB, VSWR`

**S21 は出さない。** `ofd` の給電点表は給電点ごとの Zin しか持たないので
1 給電点 = 1 ポート、つまり S11 = Γ しか定義できない。伝達項が無いことを
画面の注記で明示する (光ドメインの S パラメータ抽出とは別系統)。

**回路系電磁解析タブの表記修正 (実装済みの機能を未実装と書いていた)。**
`CircuitSolversTab` の「抽出実行」は OpenPEEC (`peec`) / OpenFEM (`ofe`) を
`QProcess` で起動して `zin.csv` / `ofe.log` を読み込む実装が既に入っている
のに、ポート表と結果ページの注記が「抽出エンジンの起動は未実装」「ポート
定義は計算に渡されません」と書いたままだった。実際の動作 (有効なポート行が
`.peec` の `port` / `.ofe` の端子として書き出される、結果は上の表に出る) に
合わせて書き換えた。絶対規則 5 は「未完成を動作済みと見せない」ことだが、
逆向きの誤記も利用者を機能から遠ざけるので同じく直す。

検証は selftest +63 checks (8178 → 8241):

- 整合 (Γ=0, VSWR=1, S11=−∞)・短絡 (Γ=−1, ∠180°, VSWR=∞)・開放 (Γ=+1)
- `Z = 2Z0` → Γ = 1/3・VSWR = 2・S11 = −9.542 dB (手計算)
- 複素負荷 `Z = 25 + j50` → Γ = 1/13 + j8/13、|Γ| = √(5/13)、逆変換で復元
- 受動負荷 (R ≥ 0) は必ず単位円の内側に入ること (20 通り)
- 目盛円: r=0 が単位円、r=1 が中心を通る、x=±1 が実軸対称、x=0 は円でない
- **目盛円上の点を逆変換すると本当に等 r / 等 x になること** (円の式の検算)

目視確認は直列 RLC 共振 (R=30 Ω, L=5 nH, f0=2.4 GHz) を給電点表に見立てて
描画し、共振点で Γ = −0.25・VSWR = 1.667・S11 = −12.04 dB という手計算と
一致すること、軌跡が共振より下で容量性 (下半面)・上で誘導性 (上半面) に
なることを確認した。

### EMC/EMI: FDTD 遠方界からの放射エミッション予測を配線 (2026-08-09)

`EmcTab` の放射エミッションは「限度値だけが実データで、被測定値・マージン・
判定は常に『—』」という状態だった。FDTD の遠方界 (far1d.log) を規格と同じ
土俵 (測定距離での電界強度 [dBμV/m]) に載せて、判定まで出せるようにした。

**鍵は far1d.log の値が何かを確定させたこと。** OpenFDTD の
`post/outputFar1d.c` が書く `E-abs[dB]` は `sol/farfield.c` の
`farfactor()` を掛けた場の 20log10 で、給電のある問題では

    ffctr = k / √(8π·η0·P_in),  P_in = Σ_feed 0.5·Re(V·I*)

である。利得の定義 `G = 4πr²|E|²/(2η0 P_in)` を書き下すと `G = ffctr²·|I|²`
となり、**出力値の 2 乗がそのまま利得**になる。つまり

    far1d.log の E-abs[dB] = 利得 [dBi]

**平面波入射 (`planewave`) では成り立たない** (farfactor が `k/(E_inc√4π)` に
なり RCS 系の量になる)。給電のある問題専用であることを画面に明示している。

新規 `src/em/RadiatedEmission` (Qt 非依存) が換算の実体:

    E[dBμV/m] = 134.771 + 10log10(P_t[W]) + G[dBi] − 20log10(d[m])
    134.771 = 20·log10(√30 × 10⁶)

**P_t は利用者が入れる。** `.ofd` の給電振幅は規格化された任意値なので、
実機の放射電力は GUI からは知り得ない。P_t が無い間は換算せず、その理由を
出す (絶対規則 5 — 校正なしの絶対値を出さない)。

画面 (放射エミッションの「FDTD 結果からの予測」節):

- far1d.log のパス (プロジェクトの隣を自動探索、参照ボタンあり)
- 放射電力 P_t [W]、放射体の最大寸法 D [m]、グランド反射 +6 dB の加算
- 周波数ごとに **切断面全体の最大利得** → 予測電界 → 規格限度 → マージン →
  予測判定。限度値表の範囲外の周波数は「範囲外」と言い、判定を出さない
- 予測値は下の判定結果の表 (区間内の最悪値) と限度値曲線にも重なる
- 遠方界条件 2D²/λ を測定距離が下回る周波数があれば警告を出す

適用限界も画面に列挙した: 給電のある問題専用 / far1d の切断面内の最大で
あって全球最大とは限らない / 自由空間の式 (実サイトは +6 dB) / 予測であって
実測ではない。

検証は selftest +51 checks (8241 → 8292、実カーネルあり):

- 定数項が 20log10(√30×10⁶)、1 W・0 dBi・1 m で 134.771 dBμV/m・30 dBm EIRP
- dB 経路と V/m 経路 (`√(30GP)/d`) が独立計算で一致すること
- 距離 3 倍で −9.542 dB、電力 4 倍で +6.02 dB、利得 +10 dBi で +10 dB
- グランド反射上限 = 20log10(2)、遠方界距離 = 2D²/λ、マージンの符号
- **CISPR 32 Class B の限度値を EIRP に逆算すると 1 μW 未満**であること、
  その EIRP を戻すと限度値に厳密に一致すること
- **実カーネル統合 (`OFDX_OFD_BIN`)**: `ofd` → `ofd_post` を回して far1d.log を
  作り、`dipole.ofd` (全長 50 mm = λ/2 @3 GHz) の最大利得が **2.15 dBi**
  (半波長ダイポールの教科書値) と ±0.3 dB で一致し、最大放射が素子に直交する
  θ=90° に出ることを確認する。**「E-abs[dB] は利得である」という前提そのものを
  教科書値で押さえる回帰**で、ここが崩れたら換算式ごと間違っている

### 「計算へ反映されません」注記に主語を入れ、全 82 箇所を棚卸し (2026-08-09)

**利用者から「ソルバ設定が全部死んでいるように見える」と報告があった。**
原因は機能の不足ではなく**注記の書き方**だった。`tabhelp::unwiredNote()` は

    ▸ この設定は現在計算へ反映されません (未実装)

という**主語のない一文**を出す。節の中に反映される入力と反映されない入力が
混在していると、これは「節ごと死んでいる」としか読めない。実際、光ソルバの
RCWA ページは 13 個の入力のうち 9 個 (周期・次数・層分割・波長範囲) が
`.ofdx` へ反映されているのに、残り 4 個 (Truncation 法・入射角・偏波・出力
チェック) のせいで節全体にこの一文が出ていた。

**情報はソースには既にあった。** 各呼び出しの直前に
「Truncation 法・入射角 (θ, φ, ψ)・TE/TM/出力チェックは apply() が読まない
(周期/次数/層分割/波長範囲のみ .ofdx へ反映)」のような正確なコメントが
書かれていた。**それが画面に出ていなかっただけ**である。

対応:

- `unwiredNote(parent, what[, wired])` を追加し、**全 82 箇所に主語を入れた**。
  混在する節では「反映されるもの」も併記する (14 箇所)
- 助詞を避けてダッシュで受ける (`▸ %1 — 現在計算へ反映されません (未実装)`)。
  主語は名詞句なので「…チェック群 は」のような不自然な連結を作らない
- 引数なしの版は既存互換で残すが、**selftest が呼び出し 0 件を強制する**
  (`testUnwiredNotesHaveSubject`)。新規に主語なしの注記を足せない

`docs/unwired-inventory.md` に全 82 件の表を作り、A/B/C で区分した:

| 区分 | 意味 | 件数 |
|---|---|---|
| A | 表示が古いだけで実際は配線済み (= 誤記) | 0 (解消済み) |
| B | `.ofd` にキーが無い / ソルバー本体が無い → カーネル側 | 33 |
| C | GUI 層だけで実装できる | 49 |

**A が実在した。** 棚卸しで見つかった 2 件はいずれも `CircuitSolversTab` で、
`runExtraction()` が `peec` / `ofe` を実際に起動しているのに「抽出エンジンの
起動は未実装」と書いてあった (同日の別変更で修正)。絶対規則 5 は「未完成を
動作済みと見せない」ことだが、**逆向きの誤記も利用者を機能から遠ざける**ので
同じ害がある。棚卸しは両方向で行うこと。

検証は selftest +3 checks (8264 → 8267)。`.ofd` / `.ofdx` の出力は 1 バイトも
変わらない (UI 文字列のみの変更)。

### 形状取込: OBJ / PLY に対応 (StlImporter → MeshImporter) (2026-08-10)

形状タブの「3Dモデル取込」は **STL しか読めなかった**。ファイルダイアログの
フィルタには STEP/IGES/OBJ/PLY/3MF が並ぶのに実体は STL だけで、他を選ぶと
取込に失敗する (バッジの色分けで「未対応」は示していたが、選べてしまう)。

`io/StlImporter` を `io/MeshImporter` へ改名し、**OBJ と PLY のパーサを
自前で追加**した (外部ライブラリ無し — 絶対規則 4/5)。

| 形式 | 対応 |
|---|---|
| STL | バイナリ / ASCII (従来どおり) |
| OBJ | `v` / `f` のみ解釈。多角形は扇状に三角形化。`f a/b/c` `f a//c` の添字形式と**負添字** (末尾からの相対) に対応。mtl・法線・UV は読み飛ばす |
| PLY | ascii / binary_little_endian / binary_big_endian。頂点は x,y,z を**名前で**拾い、他プロパティは型のサイズぶん読み飛ばす。面はリストプロパティを扇状に三角形化 |
| 3MF | **未対応** — ZIP (deflate) の展開が要る |
| STEP / IGES / BREP | 2026-12-22 に対応 — 外部ツール `ofdx_step2mesh` (OpenCASCADE) で変換してから読む (ADR-0016) |
| Parasolid / SAT | **未対応** |

ファイルダイアログのフィルタは `MeshImporter::fileDialogFilter()` が
対応形式から組み立てる (**選べるのに読めない状態を作らない**)。バッジは
STL / OBJ / PLY がアクセント色、3MF 以降は muted のまま。文言も
「STL のみ取込可」「STL を取り込む」から実態に合わせて直し、取込済みモデル
表の形式列も STL 決め打ちをやめて拡張子から出すようにした。

出力はどの形式でも同じ `ImportedMesh` なので、下流 (Voxelizer /
MeshDiagnostics / MeshRepair / MeshAxes) は形式を意識しない。

検証は selftest +76 checks (8267 → 8343):

- 同じ形状 (z=0 の 1×1 正方形) を STL / OBJ / PLY で書き、**三角形数・面積・
  bbox が 3 形式で一致**すること (形式差が下流へ漏れないことの保証)
- OBJ の添字 3 形式 (`1 2 3` / `1/1/1` / `1//1`) と**負添字**が同じ結果を出すこと
- PLY のバイナリ両エンディアン、x/y/z 以外のプロパティ (nx, red, ny) が
  混ざった順序でも**名前で正しく拾える**こと
- **閉じた立方体 (辺 2) の符号付き体積が +8**、表面積が 24 になること —
  多角形を扇状に割るときに**周回方向が保たれている**ことの検査。
  向きが壊れると符号が反転するので、ここが唯一の見張りになる
- 範囲外の頂点添字・空ファイル・`end_header` の無い PLY・存在しないファイルが
  **理由付きで失敗**すること (空メッシュを黙って返さない)

### 回路系: SPICE ネットリストの取込 → .ofd の load 行 (2026-08-10)

「コンポーネントの取込みモデルでの回路設計図のファイルもここに追加？」への
対応。回路系電磁解析タブの「SPICE 連成」は**ファイル選択欄にパスを入れる
だけ**で、取込処理そのものが無かった。

新規 `io/SpiceNetlist` が SPICE ネットリスト (.cir / .sp / .net) を読み、
R / L / C を取り出す。取り出した素子は **`.ofd` の `load` 行**
(`load = <dir> <x> <y> <z> <R|L|C> <value>`) としてプロジェクトへ入る。
`load` は本家 OpenFDTD の入力キーそのものなので、**取り込んだ素子は
カーネルまで届く** (GUI 内で完結しない)。

対応範囲と、あえて対応しないもの:

| 項目 | 扱い |
|---|---|
| 2 端子 R / L / C 行 | 取り込む |
| 先頭行 | タイトル (回路行として解釈しない) |
| コメント `*` / 行中 `;` | 除去 |
| 継続行 `+` | 直前の行へ連結 |
| `.subckt` … `.ends` | **展開せず読み飛ばす** (件数を警告に出す) |
| その他 `.` ディレクティブ | 読み飛ばす |
| V / I / D / Q / M / X … | 読み飛ばす (種類ごとに集計して警告に出す) |

**読み飛ばしたものは必ず警告に残す。** 黙って落とすと「取り込んだつもりの
素子が計算に入っていない」という一番たちの悪い状態になる (絶対規則 5)。

**配置は利用者が与える。** ネットリストは位置を持たないので、素子をどの
セル辺に置くか (方向 X/Y/Z と座標 x,y,z) は表で入力させる。GUI が座標を
推測して埋めることはしない。方向・座標が揃っていない行は追加せず、
その件数を出す。

数値は SPICE の接尾辞を解釈する (T/G/MEG/K/M/MIL/U/N/P/F)。
**`M` はミリで `MEG` がメガ**という SPICE 固有の規則があり、取り違えると
3 桁ずれるので selftest で名指しで固定した。接尾辞の後ろの文字は単位表記と
みなして読み捨てる (`4.7kOhm` = 4700)。

検証は selftest +62 checks (8343 → 8405):

- 接尾辞の全種類。**`1m` = 1e-3 と `1meg` = 1e6 を別々に**確認
- `.subckt` の中の素子が**取り込まれないこと**、読み飛ばした `.subckt` と
  V/D/X が警告に出ること
- 継続行・行中コメント・タイトル行の扱い、壊れた行が理由付きで落ちること
- **SpiceElement → Load → .ofd テキスト → 読み直し** の一周で
  50 Ω / 2.5 nH / 0.5 pF と指定した軸が保たれること
  (「カーネルまで届く」という主張の実体)
- 何も取り込まなければ `.ofd` に `load` 行が 1 行も出ないこと (既存出力不変)

あわせて、**QLabel は markdown を描画しない**ことに気付いたので、本セッションで
自分が入れた `**強調**` を UI 文字列から外した (画面にアスタリスクがそのまま
出ていた)。同じ書き方が他のタブにも残っている (10 ファイル程度) — 別途整理する。

### UI 文字列から markdown を除去し、混入を selftest で止める (2026-08-10)

画面に `**強調**` のアスタリスクがそのまま出ていた。`QLabel` の既定
(`Qt::AutoText`) は `Qt::mightBeRichText()` で **HTML を検出**するが、
markdown は解釈しないため。SPICE 取込の画面を目視確認していて気付いた。

対象は 9 ファイル 18 箇所 (`AcousticSolverTab` / `AcousticSourceTab` /
`AudioEditorTab` / `LayoutGDSTab` / `MultiphysicsTab` /
`OceanEnvironmentTab` / `RoomAcousticsTab` / `ScatteringTab` /
`UnderwaterTab`)。日本語は `「」` に、英語はマーカーを落として文の
組み立てで表すよう直した。

**RichText へ倒す案は採らなかった。** UI 文字列には `<kernel>.log` のように
山括弧を含むものがあり、`Qt::RichText` にするとタグとして食われて消える。
`Qt::MarkdownText` も `*.stl` や `_` を含む文字列を壊す。素の文字列で書くのが
一番安全なので、そちらへ寄せた。

`H5ViewerTab` だけは対象外にしている — あそこの `**` は
**生成する Python コード** (`frame ** 2` = べき乗) で、画面に出る文言ではない。

再発防止に selftest `ui-markdown` を追加した。src/ の .cpp を走査し、
**文字列リテラルの中の** `**` を検出して file:line で報告する
(C++ コメントや `T **p` の宣言は除外する)。ガードが実際に落ちることを、
1 箇所へわざと `**` を戻して確認した (`ScatteringTab.cpp:63` を名指しで検出)。
規則は `.claude/rules/gui.md` に追記。

検証は selftest +2 checks (8405 → 8407)。表示文言のみの変更で、
`.ofd` / `.ofdx` の出力は変わらない。

### ポスト処理: チェックしても図が出ない項目を名指しする (2026-08-10)

**「チェックつけた項目で対処できていない部分がある」という報告の調査結果。**
配線の欠落ではなく、**カーネル側の前提条件**だった。

`ofd_post` は `.ofd` のチェックを見るが、それとは別に前提がある。満たさなければ
チェックが入っていても図は 1 枚も出ない。出典は本家 `post/` のコード:

| 項目 | 前提 | 出典 |
|---|---|---|
| 収束状況 | 無条件 | post/post.c:21 |
| 給電点波形 | NFeed > 0 | post/plot2dFeed.c:14 |
| 観測点波形 | NPoint > 0 | post/plot2dPoint.c:14 |
| スミスチャート / Zin / Yin / 反射係数 | **NFeed > 0** | post/plot2dFreq.c:29/36/43/50 |
| S パラメータ | **NPoint > 0** (給電点ではない) | post/plot2dFreq.c:57 |
| 結合係数 | NFeed > 0 かつ NPoint > 0 | post/plot2dFreq.c:64 |
| 周波数特性すべて | NFreq1 > 0 | post/post.c:33 |
| 遠方界・近傍界すべて | NFreq2 > 0 | post/post.c:37 |

**報告された画面は RCS (平面波入射) のプロジェクトだった。** 給電点も観測点も
無いので、9 個チェックしても出るのは収束状況だけ。GUI はチェックを受け付けて
黙っていたので「反映されない」ように見えていた。

新規 `core/PostPrereq` (Qt Core のみ) にこの前提を写し、ポスト(1) / ポスト(2)
の先頭に **出ない項目とその理由**を出すようにした:

```
⚠ チェックが入っていても、このプロジェクトでは出力されない項目が 8 件あります:
  給電点波形・スペクトル (給電点が無い)、… S パラメータ (観測点が無い)、
  結合係数 (給電点も観測点も無い)。
  給電点は「④ 波源」タブ、観測点は「⑤ モニター」タブ、
  frequency1 / frequency2 は「全般」タブで設定します。
```

**S パラメータだけ観測点で、結合係数は両方**という非対称性は取り違えやすい
(給電点だと思い込みやすい) ので、selftest で名指しで固定した。

検証は selftest +97 checks (8407 → 8504、実カーネルあり):

- 前提の表を全項目・全欠落パターンで検査。特に spara が観測点、coupling が
  両方であること、frequency1 は周波数特性だけ・frequency2 は遠方界近傍界だけを
  塞ぐこと
- `postInputsOf()` が frequency の点数を **div + 1** で数えること
  (OpenFDTD sol/input_data.c:420)、キーが無ければ 0 点
- **実カーネル統合**: `em_rcs` テンプレート (給電点・観測点なし) に 9 項目を
  チェックして `ofd` → `ofd_post` を回し、**ev.ev2 のページが実際に 1 枚だけ**
  であることを確認する。GUI の予告 (8 件が出ない) がカーネルの実挙動と
  一致することの検証で、ここがずれたら予告が嘘になる

なお調査の途中で `.ofd` の `end` 行より後ろに書いたキーは読まれないことを
実測で確認した (最初の実験はそれで空振りした)。

### 散乱/RCS: カーネルが出した散乱断面積を表示する (2026-08-10)

ポスト処理の見直しの続き。散乱/RCS タブは設定だけで**実行結果を何も出して
いなかった**が、カーネルは平面波入射の問題について `<kernel>.log` へ
散乱断面積を書いている:

```
=== cross section ===
  frequency[Hz] backward[m*m]  forward[m*m]
    3.00000e+09    1.2594e-02    1.9587e-01
```

`sol/outputChars.c:37` — `IPlanewave && NFreq2` のときだけ書かれる。
**単位は m² の実値**で、給電電力ではなく入射平面波で正規化されている
(`sol/farfield.c` の farfactor が平面波分岐を持つ) ので、そのまま dBsm へ
換算できる。

- `io/KernelResultReader` に `readCrossSection()` を追加 (見出しの次の節まで、
  数値行だけを読む)
- 新規 `em/RadarCrossSection` (Qt 非依存) — m² / dBsm / σ/λ² / σ/(πa²) と
  電気サイズ ka。**σ は電力次元なので dBsm は 10log10** (20log10 ではない)
- 散乱/RCS タブに結果表 (周波数 / 後方散乱 / 前方散乱 / ka)。既存の「単位」
  コンボがここに効くようになったので、未反映注記に「反映されるもの」を併記した

**ka の基準半径は最大半寸法**にした。外接球半径 (半対角) を使うと球でも
√3 倍に膨らんで ka がずれる (実際に一度そうなって 5.445 と出た。正しくは
3.144)。球ならこれが半径そのもので、球以外では代表寸法の目安である旨を
画面に書いてある。

検証は selftest +50 checks (8482)、実カーネルありで 8532:

- dBsm の往復と、**2 倍が +3.01 dB になること** (+6.02 なら 20log10 の誤り)
- σ/λ²・σ/(πa²)・ka の定義式、0 や負の入力で無限大を丸めないこと
- カーネルの出力書式そのままのテキストを読み、見出し行を飛ばして次の
  `===` で止まること。cross section の無いログでは空を返すこと
- **実カーネル統合**: 本家の検証サンプル `sphere_rcs.ofd` (ka = 3.0, a = 0.05 m)
  を走らせ、GUI のパーサが読んだ値を**完全導体球の Mie 厳密解**
  (後方 4.0901e-03 m² / 前方 8.4797e-02 m²) と比べる。許容は本家の
  `sphere_rcs_check.sh` と同じ 0.625〜1.6 倍。期待値の出所がコードから独立
  している点が重要で、単位や桁を取り違えていればこの窓を外れる

### 最適化タブ: 「掃引」手法を実際に実行できるようにした (2026-08-10)

最適化タブは 3 つの実行ボタンが全部無効で、最適化ループが 1 つも動かなかった。
**「掃引」だけは既存の `kernel/SweepRunner` で実行できる**ので (散乱・検証・
ばらつきの 3 タブが既に使っている実績のある機構)、そこを配線した。

足りなかったのは「どの点が良いか」を決める部分だけだったので、新規
`kernel/OptimizeFom` に切り出した:

| FoM | 向き | 出所 |
|---|---|---|
| 反射 Ref [dB] | 最小化 | 給電点表 |
| VSWR | 最小化 | 給電点表 |
| 遠方界の最大 E-abs [dB] | 最大化 | far1d.log |
| 前後比 F/B [dB] | 最大化 | far1d.log の 0° と 180° の差 |

**最大化 / 最小化の向きは `fomMaximizes()` に集約**し、最良点の選択は
`bestPointIndex()` だけが行う。向きを呼び出し側に書くと必ずどこかで逆になり、
**最悪の点を最良と呼ぶ**ので、そこは 1 箇所に閉じ込めた。

値が取れない点 (カーネルが失敗した / その量を出していない / VSWR < 1 の
壊れた行) は `valid = false` にして候補から外す。0 や NaN を混ぜない。

画面は「振る量」「評価量 (FoM)」「評価周波数」を選んで実行するだけ。範囲は
既存の変数表の最小 / 最大 / 分割をそのまま使う。実行中はボタンが「中止」に
変わり、進捗バーと結果表 (振った値 / 評価量 / 状態) が伸び、終了時に最良点を
出して該当行を選択する。

**振れる量は掃引エンジンが対応しているものに限る** (平面波の入射角 θ / φ、
メッシュ分割の倍率)。形状寸法を振るには `SweepRunner` 側の対応が要るので
選択肢に出していない。変数表の「変数名」列は実在の量に結び付いていないため、
未反映注記に残したまま「最小 / 最大 / 分割の列は使われる」と併記した。

検証は selftest +18 checks (8482 → 8500) と、実カーネルでの通し確認:

- FoM の向き (反射・VSWR は最小化 / 利得・前後比は最大化) を名指しで固定
- 周波数指定ありは最近傍点、指定なしは各点の最良値を採ること
- 失敗した点・データの無い点・VSWR < 1 の行が候補から外れること
- 最良点の選択が向きに従うこと、無効な点が「良い数字」でも勝たないこと、
  同値なら先に出た点を採る (順序で決まるので再現する) こと
- **通し確認**: dipole をメッシュ倍率 ×1.0 → ×1.4 の 2 点で掃引し、カーネルが
  2 回走って結果表が埋まり、最良点が **−14.483 dB (×1.0)** — 2 点のうち小さい
  方 — として選ばれることを確認した

### ソルバ領域タブ: Δt (CFL 係数) と自動シャットオフを .ofd へ配線 (2026-08-10)

ソルバ領域タブの「シミュレーション時間」節は、Δt もステップ数も**表示だけ**
していた。CFL 係数を 0.5 にしても計算は何も変わらない — 画面が推定値を出す
だけの節だった。

`.ofd` には対応するキーが最初からある:

| 画面 | .ofd キー | カーネル |
|---|---|---|
| Δt = CFL 係数 × Courant 限界 | `timestep = <秒>` | `sol/input_data.c:473` → `Dt` |
| シミュレーション時間 ÷ Δt | `solver` の第 1 引数 (反復回数) | `Solver.maxiter` |
| 自動シャットオフのレベル | `solver` の第 3 引数 (収束条件) | `Solver.converg` |

`Project::courantDt()` はカーネルの `sol/setup.c:setup_timestep()` と同式
(`1/√(Σ 1/d²)/c`) なので、CFL 係数 = 1 がちょうど安定限界になる。

**既定は「反映しない」** — 節に「この節の値を計算へ反映する」チェックを足し、
OFF のあいだは `GeneralOpts` に一切書かない。したがって既存プロジェクトの
出力バイト列は変わらない (絶対規則 2)。`timestep` が既に書かれている
ファイルを開いたときだけ ON 表示にし、CFL 係数を `dt / courantDt()` として
逆算して見せる (書いてあるのに OFF と見せると画面と `.ofd` が食い違う)。

CFL 欄は逆算した丸め文字列が入るので、**利用者が実際にその欄を編集したとき
だけ** Δt を作り直す。そうしないと他の欄をいじっただけで、読み込んだ
`timestep` が丸め値に化ける。

自動シャットオフ OFF は `converg = 0`。カーネルの判定は
`fsum < fmax * converg` (`sol/solve.c:471`) なので 0 は決して成立せず、
「打ち切らない」に正確に対応する。

検証は selftest +14 checks (8500 → 8514) と実カーネルでの通し確認:

- `courantDt()` が等方メッシュで `d/(c₀√3)`、非等方で `1/(c₀√(Σ1/d²))` に
  一致すること。細かいセルを入れると Δt が必ず短くなること (安定条件の向き)
- `dt = 0` (既定) では `timestep` 行が出ないこと = 出力バイト列不変
- `dt > 0` の往復と、`dt / courantDt()` で CFL 係数が戻ること
- `converg = 0` が往復すること
- **実カーネル統合**: dipole.ofd を実行し、カーネルが自分でログに書いた
  `Dt[sec]` と GUI の `courantDt()` が一致することを確認する。期待値の出所が
  GUI のコードから独立しているので、式を取り違えればここで落ちる
- **手動での通し確認**: dipole.ofd に `timestep = 4.6545e-12` (CFL 0.5) を
  挿入して実行すると、ログの `Dt[sec]` が自動値 9.3089e-12 からちょうど
  半分の 4.6545e-12 に変わった (`Tw/Dt` も 54.572 → 109.142 と倍)

#### 副次的に直した二重書き込みの穴

`GeneralOpts` を書くタブが 2 つになったので、**片方の変更をもう片方が
取り込んでいない**問題が表面化した (ソルバ領域タブの PML 層数で以前から
あった)。取り込まないと、古い値を握ったままの「全般」タブで 1 項目でも
いじった瞬間に `apply()` が全項目を古い値で上書きする。

両タブとも `Project::changed` で `refresh()` するようにし、
**自タブの入力欄にフォーカスがあるあいだは上書きしない**ガードを入れた
(CFL 欄は 1 打鍵ごとに書き込むので、書式化されると入力そのものができない)。

### 結果プロット「ポスト表」— ev2d / ev3d を使わないポスト表示 (2026-08-10)

要望「ev2d/ev3D を使用しないポスト表示の画面対応を追加」への対応。

既に far2d.log / near2d.log の 2 次元マップと far1d.log の放射パターンは
ev を介さず描いていたが、**ポスト(1) の主役である給電点・観測点の波形と
スペクトルは ev.ev2 の中にしか無かった**。つまりチェックを入れても、
ev2d ビューワか HTML を開かないと中身が見られなかった。

`ofd_post` は作図と**同じ内容をテキスト表にも書いている**:

| ファイル | 内容 | 出典 |
|---|---|---|
| `feed.log` | 給電点の時間波形 (V, I) とスペクトル | `post/plot2dFeed.c` |
| `point.log` | 観測点の時間波形 (E) とスペクトル | `post/plot2dPoint.c` |
| `far0d.log` | 指定方向の遠方界の周波数特性 | `post/outputFar0d.c` |
| `near1d.log` | 線上の近傍界分布 | `post/outputNear1d.c` |

4 つとも「見出し行 → 列見出し行 → 先頭が通し番号の数値行」という**同じ形**を
しているので、`KernelResultReader::readPostTables()` 1 本で全部読める。列の
意味はカーネルが決めたものなので、GUI は**列名をそのまま持ち回り、解釈を
足さない**。

結果プロットに「ポスト表」モードを足し、表の選択コンボ・対数 Y 軸・CSV 保存を
付けた。

#### 横軸の選び方 (先頭列固定では線上分布にならない)

`near1d.log` は X / Y / Z の 3 列を持ち、線に沿って動くのはそのうち 1 つ
だけである。先頭の数値列を横軸にすると X の一点に潰れて線分布にならないので、
**表の中で値が変化する最初の列**を横軸に採る。値が変わらなかった列は捨てずに
注記へ回す (断面位置の情報そのものなので)。

ただし**行が 1 本しかない表では退避しない** — 周波数 1 点の `far0d.log` は
全列が「一定」に見えるので、退避すると系列が 1 本も残らず表ごと消える。

#### 縦軸は列ごとに正規化する

同じ表に単位の違う列が並ぶ (V[V] と I[A]、E-abs[dB] と degree)。共通の縦軸に
押し込むと桁の小さい列が潰れて「出ていない」ように見えるので、**列ごとに
自分の最小最大へ正規化**して重ね、各列のレンジを凡例に数値で書く。

#### 表示の訂正

ポスト(1) の冒頭注記は「この設定では結果プロットは変わりません」と書いて
いたが、ポスト表モードができたので**もう正しくない**。注記とログ文言
(`log_noplotdata`) を実態に合わせて直した。動くものを「反映されない」と
書くのは、未完成を動作済みと見せるのと同じだけ害がある。

検証は selftest +21 checks と、実カーネルでの通し確認:

- `feed.log` の波形 / スペクトル 2 ブロックが分離でき、V と I が入れ替わらない
- `near1d.log` の横軸が Z になり、固定座標 X / Y が注記へ回ること
- 1 行だけの `far0d.log` が消えないこと
- 列名がデータ列より少ないとき生成名で埋めること
- 表の無いテキスト・空テキスト・1 列だけの表からは何も作らないこと
- **実カーネル統合**: dipole.ofd に `plotfeed` / `plotfar0d` / `plotnear1d` を
  足して `ofd` → `ofd_post` を走らせ、**実際に書かれた 3 ファイル**を
  パーサに通す。時刻が 0 から単調増加すること、スペクトルが frequency1
  (2〜3 GHz) に収まること、near1d の Z がメッシュ全長 (±0.075 m) にわたること

### ポスト表の大規模データ対応 (2026-08-10)

前節の「ポスト表」は **ファイル全体を `QString` に載せ、全行を折れ線で描いて
いた**。dipole (30×30×31 セル) でも `near2d.log` が 117 KB あるので、規模を
上げれば素直に破綻する。要望「大規模データの場合の対応」の第一歩として、
自分で作った経路を先に直した。

#### 読み込み: 1 行ずつ + 行数の上限

パーサを行単位の状態機械 (`PostTableParser`) に分け、`readPostTables()` は
`QTextStream` で 1 行ずつ食わせる。全体を文字列に載せない。

行数が `kMaxTableRows` (20 万) を超えたら「**半分に間引いてストライドを倍**」を
繰り返す。残る行は必ず 0, s, 2s, … の等間隔になるので、横軸の目盛が歪まない
(先頭だけ密になる、といったことが起きない)。元の行数は `PostTable::totalRows`
に残し、画面に「N 行を M 点へ間引いた」と出す — **黙って切り捨てない**。

実際の反復回数はこの上限より桁で小さいので通常は効かない。安全網である。

#### 描画: 間引きではなく最小/最大の包絡線

点数が横方向の画素数を超えたら、**1 画素ごとの最小と最大を縦線で描く**。
単純に間引くと振動波形の山谷が消えて「振幅が小さくなった」ように見える —
波形の見た目が嘘になる。包絡線なら山谷が正しく残り、描画量も画素数で頭打ちに
なる。

検証は selftest +14 checks (8535 → 8549):

- 上限超えの表で元の行数が残り、残った行が**等間隔**であること
- 間引いても x と y が同じ行のまま対応していること (v = 2t を確認)
- 上限以下の表が「間引いた」と誤検知されないこと
- **ファイル経路とテキスト経路が同じ結果になること** (実装が 2 本あるので、
  片方だけ直したときにここが落ちる)
- 存在しないファイルからは何も作らないこと

#### 2 次元マップ (far2d.log / near2d.log) も 1 行ずつ読む

同じ問題がポスト表示の本体側にもあった。`readFar2d()` / `readNear2d()` は
ファイル全体を `QString` に載せていた。**`QString` は UTF-16 なのでファイルの
約 2 倍**を追加で使う (`QByteArray` と合わせて実質 3 倍)。これらのログは
セル数 (または角度分解能) と周波数点数の積で増えるので、規模を上げれば効く。

パーサを `Far2dCollector` / `Near2dCollector` (行を 1 本ずつ食わせる) に分け、
テキストからでもファイルからでも同じ処理を通すようにした。常時メモリに載るの
は **1 周波数ぶんの格子だけ**になる。

selftest はファイル経路とテキスト経路が同じ `FieldMap` (行数・列数・値・軸名・
周波数) を返すことを比較する。実装が 2 本あるので、片方だけ直したときに落ちる。

#### 残りのカーネル出力リーダも 1 行ずつ読む (`readAll` を消した)

給電点表 (`<kernel>.log`)・遠方界パターン (`far1d.log`)・散乱断面積・熱解析の
診断行も、まだファイル全体を `QString` に載せていた。同じ形に揃えて、
**`io/KernelResultReader` から `readAll()` を消した** — これでこのリーダに
「ファイルを丸ごと載せる経路」は 1 本も残っていない。

| 読み取り | 常時メモリに載るもの |
|---|---|
| `readFeedSweeps` | 給電点 1 個ぶんの周波数表 |
| `readFar1d` | 1 面 × 1 周波数のパターン |
| `readFar2d` / `readNear2d` | 1 周波数ぶんの格子 |
| `readPostTables` | 1 ブロック (上限 20 万行、超過分は等間隔で間引き) |
| `readCrossSection` / `readThermal` | 数点の診断値 |

`parse*(QString)` は文字列を受ける API として残してある (テストと、既にテキスト
を持っている呼び出し側のため)。両者が同じ状態機械を通るので、意味は一致する。

selftest はテキスト経路とファイル経路が同じ結果を返すことを 6 種類すべてで
比較する。読み取りの実装が 2 本ある以上、片方だけ直したときに落ちる必要がある。

### チャネル解析: MIMO とビームフォーミングを実計算へ (2026-08-10)

電波伝搬・チャネル解析タブの「送受信」節は、AP 台数・MIMO 4×4・ビーム
フォーミング・受信点の種別がどれも表示だけだった。このうち **MIMO と
ビームフォーミングは GUI 層だけで確定した値が出せる**ので配線した。

`em/RadioPropagation` に 2 本追加 (どちらも公刊の式):

| 追加 | 式 | 出典 |
|---|---|---|
| `arrayGainDb(N)` | 10·log10(N) | Balanis, *Antenna Theory* 4th ed. §6.3 |
| `mimoCapacity(B, SNR, Nt, Nr)` | min(Nt,Nr)·B·log2(1+SNR/Nt) | Telatar (1999) / Foschini–Gans (1998) |

チャネル特性表に「アレイ利得 (ビームフォーミング)」「空間多重の容量上限
(MIMO)」の 2 行を足し、チェックの状態で 4×4 / 1×1 を切り替える。

**アレイ利得は受信電力に足していない。** EIRP は定義上すでに送信アンテナ
利得を含むので、利用者が入れた EIRP がアレイ込みなら二重計上になる。
「単一素子に対する増分であり、上の受信電力には加えていない」と注記に明記し、
値は別行として出すだけにした。

検証は selftest +10 checks:

- 素子数 2 倍が **+3.01 dB** (+6.02 なら 20log10 の誤り)
- 1×1 の MIMO 容量が Shannon 容量と厳密一致すること
- ストリーム数が min(Nt,Nr) で決まること (4×2 は 2 本)
- **高 SNR では 4×4 が SISO の 3 倍超**、逆に**低 SNR では 2 倍に届かない**
  (電力を Nt 本へ等分する損が多重利得を上回る)。向きを両側から固定する
- 帯域 0・アンテナ 0 で 0 を返すこと (計算しない)

#### カバレッジ図 (受信点 = 格子)

「受信点」のセグメント選択も表示だけだったので、「格子」を選んだときに
**カバレッジ図**を描くようにした。`em/RadioPropagation::coverageMap()` が
送信点を中心に置いた水平面へ受信点を並べ、2 波モデルで受信電力 [dBm] を
求める。描画は既存の `widgets/FieldHeatmap` を再利用 (新しい部品を作らない)。

図はアンテナ指向性も遮蔽物も含まないので**円対称**になる。見通し内の距離
依存を見るための図である旨を注記に明記した。経路・個別点は配置の入力が要る
ので未実装のままで、選ぶと理由を出す。

##### 「ピークは送信点にある」は間違いだった

最初のテストは「最大は中心」と書いて**落ちた**。ブレークポイント距離
d_bp = 4·ht·hr/λ ≈ 700 m に対して図の半幅は 200 m なので、格子はまるごと
2 波の干渉領域に入る。最大は干渉が強め合うリング上に来るのが正しい
(画面にも同心円の縞が出る)。図の見た目についての思い込みであって、
モデルの主張ではなかった。

テストは言える不変条件に置き換えた: 格子が干渉領域に入っていること、
中心が遠方の隅より強いこと、包絡線 (内側 1/4 の最大 > 外側 1/4 の最大) が
距離とともに落ちること。加えて**格子の各点が 2 波モデルの直接評価と一致する
こと**を全点で比較する — 図が別の式で描かれていれば落ちる。

### 散乱/RCS: 完全導体球の Mie 厳密解を並べて表示 (2026-08-10)

「その他散乱量」の Mie チェックは表示だけだった。**理論値はカーネルが要らない**
(閉じた級数で書ける) ので、GUI 層だけで計算して結果表に並べられる。

新規 `em/MieSphere` (Qt 非依存)。完全導体球の Mie 級数:

```
x = ka = 2πa/λ
a_n = j_n(x) / h_n(x)
b_n = (x·j_{n-1}(x) − n·j_n(x)) / (x·h_{n-1}(x) − n·h_n(x))
σ_b = (πa²/x²)·|Σ (−1)ⁿ (2n+1)(a_n − b_n)|²
σ_f = (πa²/x²)·|Σ     (2n+1)(a_n + b_n)|²
```

球ベッセル `j_n` は**下向き漸化 (Miller)**、`y_n` は上向き漸化。`j_n` を上向きで
作ると n > x の領域で丸め誤差に埋もれる。打ち切りは Wiscombe の
N = x + 4·x^(1/3) + 2 に余裕を足したもの。

散乱/RCS タブの結果表に「後方 (Mie 厳密解)」「前方 (Mie 厳密解)」の 2 列を足し、
**形状が球 (shape 2) のときだけ**計算する。球でない形へ球の厳密解を並べると
比較になっていない値を出すことになるので、そのときは列を隠して理由を出す。

#### 検証の出所は 2 つともコードの外

| 検証 | 出所 |
|---|---|
| Rayleigh 極限 σ_b/(πa²) → 9·x⁴ | 古典的な解析的漸近形 |
| ka = 3.0 / a = 0.05 m で後方 4.0901e-03 m² / 前方 8.4797e-02 m² | 本家 `data/sample/sphere_rcs_check.sh` |

**片方だけでは足りない**: Rayleigh 極限は n = 1 項でほぼ決まるので、高次項が
壊れていても通ってしまう。ka = 3 は 9 項ほど効くので級数全体を見る。実装は
両方に 1e-4 (相対) 以内で当たった。

実カーネル統合では、`sphere_rcs.ofd` の実行結果 (階段近似) と、GUI が画面に
並べる Mie 値が**同じ許容窓 (0.625〜1.6 倍)** に収まることまで確認する。

### EMC: グランド反射を試験配置から計算する (2026-08-10)

放射エミッション予測のグランド反射は **配置に依らない一律 +6.02 dB** だった。
これは「直接波と反射波が同相で合成されるときの上限」であって、実際の増分では
ない。距離・アンテナ高・周波数で決まり、**打ち消し側に振れることもある**。

`em/RadiatedEmission` に `groundEnhancement()` を追加し、試験配置の
サイト種別・測定距離・アンテナ高から 2 波の増分を求めるようにした
(`em/RadioPropagation` の自由空間損と 2 波損の差)。

| サイト | 扱い |
|---|---|
| OATS / 半電波暗室 | 2 波 (グランドプレーンあり) |
| 全電波暗室 | 反射なし — 増分 0 (`applies = false`) |
| 反射室 | 距離基準の換算に載らないので反射分を加えない |

前提は CISPR 16-1-4 / ANSI C63.4 に合わせた: EUT は卓上配置で高さ 0.8 m、
受信アンテナは 1〜4 m を走査して**最大値**を測定値とする。画面には
「指定アンテナ高での値」と「1〜4 m 走査の最大」を両方出す (規格の最大を
使いたければアンテナ高をその値に合わせてもらう)。反射係数は Γ = −1
(水平偏波の grazing 入射) を仮定する。

**以前は全電波暗室でもチェックすれば +6 dB が乗っていた** — 物理的に無い
反射を足していたので、これは誤りの修正でもある。

検証は selftest +7 checks:

- 反射の無いサイト (全電波暗室 / 反射室) で `applies = false`・増分 0
- 1〜4 m を 0.05 m 刻みで走査して、**どの高さでも 6.02 dB を超えないこと**
  (超えたら 2 波の合成が壊れている)
- 走査の最大が、その走査に含まれるどの点の値より小さくないこと
- **強め合う高さと打ち消す高さが両方あること** — 一律 +6 dB ならここで落ちる
- OATS と半電波暗室が同じ 2 波幾何になること
- 走査の最大が上限に肉薄すること (規格が最大を拾う前提と整合する)
- 距離・高さ・周波数が非正なら計算しないこと

### SAR: 送信電力から遠方界の入射量を出す (2026-08-10)

SAR タブの「曝露源」節は、機器の選択も送信電力もどこにも読まれていなかった。

棚卸しの見立ては「送信電力は SAR 正規化の係数にできる」だったが、**これは
できない** — カーネルは SAR 分布を出さないので、正規化する対象が無い。
代わりに**遠方界の入射量**なら送信電力から確定した値が出せる:

```
S = P_t·G / (4πd²)   [W/m²]      E_rms = √(S·Z0)
```

ICNIRP 2020 / IEEE C95.1-2019 / FCC の**参考レベルは S と E で与えられる**ので、
この値はそのまま `Metric::IncidentPowerDensity` と比べられる。アンテナ利得と
評価距離の入力欄を足し、算出値と各規格の参考レベルとの比を出す。

#### 規格ごとに適用周波数が違う

最初は ICNIRP だけを引いていたが、1950 MHz では**「参考レベルがありません」と
出た**。ICNIRP 2020 の入射電力密度は 2 GHz 以上、FCC の MPE は 1.5 GHz 以上で、
この周波数は FCC にだけ該当する。1 つだけ引いて「無い」と出すと、他の規格には
有ることを隠すことになる。収録した 3 規格すべてを引いて、該当したものを
出典つきで並べるようにした。

#### 近傍界では出さない

反応性近傍界の境界 λ/(2π) より内側では遠方界の式が成り立たない。1950 MHz なら
24.5 mm で、**携帯電話やウェアラブルの密着配置 (5 mm) はこの内側**に入る。
その場合は値を出さずに、SAR を場の分布から直接求める必要がある旨を表示する。

検証は selftest +11 checks:

- 30 dBm = 1 W / 0 dBm = 1 mW
- 1 W 等方 1 m で S = 1/(4π)、**利得 +3.01 dB で 2 倍・距離 2 倍で 1/4**
- 画面が出す S と E_rms が同じ平面波の関係で結ばれていること
- 24 dBm 等方 1 m ≈ 0.02 W/m² / 2.74 V/m (画面表示の裏取り)
- 境界が λ/(2π) であること、1950 MHz で約 24.5 mm、**5 mm 配置がその内側**
- 電力 0・距離 0・周波数 0 では計算しないこと

### 回路抽出 (PEEC): 抽出ページの設定を実際に .peec へ渡す (2026-08-11)

回路系電磁解析タブの「抽出設定」は、PEEC ページの入力欄がどれも**匿名ウィジェット
のまま捨てられていた**。一方 `Project::circuit()` (`CircuitOpts`) には対応する
フィールドが最初からあり、`io/CircuitIO` はそれを読んで `.peec` を書いていた。
つまり**受け皿は揃っていて、画面から書き込む線だけが無かった**。

| 画面 (PEEC ページ) | `CircuitOpts` | `.peec` |
|---|---|---|
| メッシュ分割 [mm] | `peecMesh_mm` | `bar` 行の分割数 |
| 部分容量 Cp | `peecCapacitance` | `capacitance = 1` |
| 抵抗 (表皮効果) | `peecSkinEffect` | `skineffect = 1` |
| 遅延 PEEC / 準静的 PEEC | `peecRetardation` | `retardation = 1` |
| 周波数範囲 [MHz] と分割数 | `fmin_Hz` / `fmax_Hz` / `fdiv` | `frequency = f0 f1 ndiv` |

**部分インダクタンス Lp のチェックだけは無効化した。** Lp は PEEC の手法その
ものなので常に計算され、切れる設定ではない。押せるが効かないチェックを残す方が
悪い (絶対規則 5)。遅延 PEEC と準静的 PEEC は同じ 1 個の設定の裏表なので排他に
した。分割数の欄はモックには無いが、「周波数分割」を配線するには欄が要る。

#### 実カーネルで通した

selftest に `OFDX_PEEC_BIN` ゲートの統合検証を足した。GUI が作った `.peec` を
**本物の `peec` に食わせて解く**。「文字列に正しい行が入っている」だけでは、
ソルバが受け付けるかは分からない。

期待値は 2 つともコードの外にある:

- 直流抵抗の閉形式 R = 1/(σ·w·t) = 1/(5.8e7 × 1e-5) = **1.724138e-3 Ω**
- インダクタンスは OpenPEEC の検証サンプル `data/sample/bar_single.peec` の
  記載値 **L = 1.141093e-6 H**

実測は R が閉形式と 0.1% 以内、L が記載値と 1% 以内で一致した。

### 回路抽出 (FEM): 渦電流解析が 1 度も走っていなかった (2026-08-11)

PEEC ページに続いて FEM ページを配線したところ、**ソルバ選択そのものが
`.ofe` に届いていない**ことが分かった。「渦電流 FEM」を選んでも
`CircuitOpts::femAnalysis` は初期値の `"C L"` のままで、生成される `.ofe` は
準静的解析の入力だった。

さらに `analysis = F` が要求する 3 つのキーを `io/CircuitIO::femText` が
**どれも書いていなかった**。実カーネルで順に確かめると:

```
*** analysis F requires the tline key (2D eddy current)
*** analysis F requires the frequency key
*** analysis F requires conductorsigma for conductor 0
```

つまり仮に解析種別が届いていても、その `.ofe` は**解けない**。

| 追加したキー | 条件 | 理由 |
|---|---|---|
| `tline = <軸>` | C / L に加え **F でも** | 2 次元渦電流は線路軸を要求する |
| `frequency = <Hz>` | **F / A のとき** | `Freq > 0` が必須。C/L だけの解析では書かない (tanδ 項が入って結果が変わる) |
| `conductorsigma = <id> <σ>` | σ を読む解析 (R / F / A / E) | 導体の DC 直列抵抗に要る |

PEC には有限の σ が無いので、`conductorsigma` には銅 (5.8e7 S/m) を入れる
(σ = 0 はカーネルが弾く)。

画面側は、ソルバ選択 → `femAnalysis` (準静的 = `C L`、RLGC チェックで `C L R`、
渦電流 = `F`)、femw の周波数範囲 [GHz] → `fmin_Hz` を配線した。
**`.ofe` は掃引を持たない**ので、範囲の下端を単一の動作周波数として使う旨を
画面に明記している。

#### 実カーネルで通した

`OFDX_OFE_BIN` ゲートの統合検証を足した。断面 2 次元の 2 導体を作って渦電流を
解かせ、

- `requires the …` の欠落キーエラーが**出ないこと** (以前はここで止まった)
- ログに `Analysis = F` と `Frequency = 1.000000e+08` が出ること
- 報告される表皮深さが **δ = √(2/(ωμσ))** と 2% 以内で一致すること

を確認する。表皮深さの期待値はテスト側で独立に計算しており、カーネルの出力とは
別の出所になっている。

### 光ソルバのクロスバリデーション: 一括実行を動かす (2026-08-11)

光学ソルバ選択タブの「クロスバリデーション」節は、再実行チェック 4 つが
どこにも読まれず、「全ソルバ実行」ボタンは `markNotImplemented()` で無効だった。

チェックしたソルバを**上から順に 1 本ずつ**起動するようにした。ソルバごとに
`optical().solver` を差し替えた `.ofd` を専用ディレクトリ (`cross_run/fdtd`
など) へ書き、`Runner` が解決したバイナリを `QProcess` で起動する。直列に
回すのは、同じ作業ディレクトリの出力を取り合わせないため。

`Project` は `QObject` でコピーできないので、書き出しのあいだだけ solver を
差し替えて**必ず元に戻す**。`touch()` を呼ばないので他のビューは動かない。

結果表には ソルバ / 状態 / 生成ファイル / 作業先 を出す。カーネルが見つからない
ソルバは「起動できず」と理由を出して次へ進む (途中で止めない)。

#### 数値の突き合わせはしていない

各ソルバの出力量が違う (RCWA は回折効率、BPM は伝搬電力、FDTD は近傍界/遠方界)
ので、共通の観測量へ落とす作業が別に要る。**「実行した」と「一致を確かめた」を
混同させない**よう、注記に明記した。

#### 「選択がカーネル入力に届いているか」を固定した

回路タブの渦電流で「ソルバを選んでも入力が変わらない」不具合を踏んだばかり
なので、光の 4 ソルバについて同じ不変条件を selftest に足した:

- 4 つの選択がそれぞれ正しいカーネルに解決すること
  (FDTD / BPM は自分のカーネル、RCWA と FMM は orcwa)
- 4 つの選択がそれぞれのカーネルが読めるヘッダを書くこと
  (`OpenFDTD 4 2` / `OpenRCWA 4 2`)

クロスバリデーションはこの対応が正しいことに全面的に依存する — ここが崩れると
「別のソルバを走らせたつもりで同じものを走らせる」ことになる。

### アンテナ特性: 切断面から出せる指標を実計算する (2026-08-11)

アンテナ特性タブの「放射 / 偏波 / アレイ」チェックはどれも読まれていなかった。
このうち **far1d.log の 1 切断面だけで確定するもの**は GUI 層で計算できる。

新規 `em/PatternMetrics` (Qt 非依存):

| 指標 | 定義 |
|---|---|
| ピークとその方向 | 最大値と角度 |
| 3 dB 幅 (HPBW) | ピークから両側 −3 dB へ落ちる点の間隔 (線形内挿) |
| SLL | 主ビームの外で最も高いローブの、ピークからの差 |
| F/B | ピーク方向とその 180° 逆方向の差 |

タブに「パターン指標」表を足し、CSV レポートにも同じ値を書くようにした。

#### 出せないものは理由を出す

指向性・放射効率・アンテナ効率は**全球積分が要る** (far1d は切断面しか持たない
— far2d の出力が必要)。偏波成分・軸比・XPD は **far1d.log が E-abs しか
持たない**ため出せない。未反映注記にこの理由を併記した。

#### 主ビームの境界で 2 回間違えた

1. **テストパターンの取り違え**: 一様開口の sinc を θ の全周で作ると
   u = πL·sinθ が sinθ の関数なので **180° にも同じ主ビームが立つ**。
   「サイドローブ」を探すと 0 dB が返り、教科書値 −13.26 dB と合わなかった。
   後ろ半分を −60 dB の床にして 1 本の主ビームにした。
2. **実装のバグ**: 2 つのヌルがパターン全体を囲っている (ローブが 1 つしか
   ない) とき、「ヌルの外側」を歩くとピークへ戻ってしまい、サイドローブ =
   0 dB という嘘を出していた。**歩行中にピークへ戻ったらサイドローブ無し**と
   する判定を入れた。カージオイドのテストがこれを踏んで落ちた。

#### 検証の出所は教科書値

| 検証 | 出所 |
|---|---|
| 一様開口の第一サイドローブ = −13.26 dB | 開口分布が一様なときの古典的な値 |
| 一様開口の 3 dB 幅 = 0.886·λ/L | 同上 |
| 半波長ダイポールの HPBW = 78° | E 面 cos(π/2·cosθ)/sinθ の −3 dB 全幅 |

さらに**実カーネル出力**にも当てる: dipole.ofd の far1d.log (5° 刻み) から
HPBW を測る。

#### 実カーネルの 3 dB 幅は 78° ではなかった (CI で発覚)

最初に書いた「実測 HPBW が教科書の 78° と ±4° で一致する」判定は誤りで、
CI の linux ジョブが落ちた (実測は 71.79°)。原因は期待値の方にあった:

- dipole.ofd の線導体は幾何長 50 mm = 0.5004λ だが、**放射パターンは
  L ≈ 0.6λ の有限長ダイポール**のもの (ボクセル化された PEC 線と給電
  ギャップのぶん電気長が伸びている)。
- 有限長ダイポールの解析式 F(θ) = [cos(kL/2·cosθ) − cos(kL/2)]/sinθ に
  L = 0.6λ を入れると、切断面全体が **−20 dB より上で 0.076 dB** の差で
  一致する。3 dB 幅も 72.8° で実測 71.79° に近い。

そこで判定を「教科書値の丸写し」から「**解析式のどの長さに一致するか**」へ
変えた (同じ角度列で解析パターンを作り、同じ patternMetrics へ通して
3 dB 幅が 1.5° 以内・形が 0.3 dB 以内)。合成パターン側にも
L = 0.5λ → 78° / L = 0.6λ → 72.8° と、5° 刻みでも幅が 0.5° 以内で出ることを
足した。

### レンズ設計: 3 次収差 (ザイデル和) を実計算する (2026-08-11)

レンズエディタタブの Merit 表は収差オペランド (SPHA/COMA/ASTI/DIST) を
「実光線追跡が必要 — 未実装」として「—」にしていた。これは**間違った
あきらめ方**で、3 次収差は近軸の縁光線と主光線の 2 本だけで閉形式に決まる
(W. T. Welford, Aberrations of Optical Systems §8 / R. Kingslake, Lens
Design Fundamentals §10)。

新規 `optics/SeidelAberration` (Qt 非依存):

| 量 | 式 |
|---|---|
| S_I 球面収差 | −A²·y·Δ(u/n) |
| S_II コマ | −A·Ā·y·Δ(u/n) |
| S_III 非点 | −Ā²·y·Δ(u/n) |
| S_IV 像面湾曲 | −H²·c·Δ(1/n) |
| S_V 歪曲 | 下記 (教科書形は A が分母に来る) |

A = n(y·c+u) は縁光線の屈折不変量、Ā は主光線の同じ量、H はラグランジュ
不変量。主光線は「視野角で入る適当な 1 本 + 縁光線の定数倍」で絞り中心を
通るように作る (近軸追跡は線形なので厳密)。

レンズエディタタブに「3 次収差 (ザイデル)」表 (面ごとの寄与 + 総和 +
ペッツバール半径 + ラグランジュ不変量) を足し、Merit の 4 オペランドを
d 線の波長単位で埋めた。光学タブ側の面データは固定の設計例のままなので、
そちらには「実計算はレンズエディタタブにある」と誘導だけを置いた。

#### 教科書形の S_V は 0/0 になる — 分母を約分した

S_V = −(Ā/A)(S_III + S_IV) は **平行光が当たる平面**で A = 0、かつ
S_III = S_IV = 0 になり 0/0 になる。実際、平凸レンズを平面側から使うと
歪曲が 0.0037 (本来 0) と出ていた。屈折不変量の恒等式

    Δ(u/n) = A(1/n'² − 1/n²) − y·c·Δ(1/n),   H = Ā·y − A·ȳ

を代入すると A が約分でき、分母の無い等価形

    S_V = Ā[ Ā²·y·(1/n'² − 1/n²) + c·Δ(1/n)·(A·ȳ² − 2·Ā·y·ȳ) ]

になる。A ≠ 0 の面で両形が 8 桁一致することを確かめたうえで、こちらを採用した。

#### 判定はすべて解析的な恒等式

| 検証 | 出所 |
|---|---|
| ペッツバール半径 = −n·f | 単レンズの古典的な結果 |
| 絞り密着の薄レンズで S_III = H²·φ | 曲げ (bending) に依らない |
| 同 S_IV = H²·φ/n、S_V = 0 | 同上 |
| 曲げても S_III/S_IV は動かず S_I だけ動き、最小は内側 | 単レンズの best form |
| 平凸は凸面を平行光側へ向けた方が S_I が小さい | 教科書 (実測で約 4 分の 1) |
| 同心面 (絞りが曲率中心) で S_II = S_III = S_V = 0 | Ā = 0 になるため |
| 絞りを動かしても S_I と S_IV は不変 | ザイデルの絞り移動式 |
| S_III* = S_III + 2E·S_II + E²·S_I | 同上 (E は S_II の変化から逆算) |
| 屈折率が変わらないダミー平面は 1 ビットも変えない | Δ(u/n) = Δ(1/n) = 0 |

薄レンズの恒等式は厚み 0 が数値上作れないので 1e-6 mm で近似しており、
相対 1e-6 で判定する (厚みを 10 分の 1 にすると差も 10 分の 1 になることを
実測して 1 次であることを確認済み)。

### 音源: ラインアレイの指向性を実際に合成する (2026-08-11)

音源タブ「アレイ・ライン音源」ページは素子数・素子間隔・splay・ステアリング・
サブの配置と遅延を並べていたが、どれも読まれていなかった。**これらは外部
ソルバーを使わずに合成できる** — 素子位置と遅延が決まれば遠方界は和で書ける。

新規 `acoustics/core/ArrayDirectivity` (Qt 非依存 / C++14):

    p(θ) = Σ_k g_k · D(θ − φ_k) · exp(i·k₀·û(θ)·p_k) · exp(−i·ω·τ_k)

箱は 1 つ上の箱の面に沿って下へ積み、splay は相対角で累積する (EASE /
ArrayCalc と同じ流儀)。素子単体は箱の高さぶんの連続線音源 sinc(π·h·sinψ/λ)。

画面には評価周波数を選ぶ欄とビームパターン図、指標表 (最大方向 / 主ローブの
3 dB 幅 / −6 dB カバー範囲 / 主ローブ外の最大 / アレイ長 / グレーティング
ローブ出現周波数) を出し、評価周波数が出現周波数を超えていて「蜂巣構造防止」
に印が付いているときは警告を出す。サブアレイ側は遅延に見合う間隔 (= c·τ) で
前後比・前方最大周波数を出す。

#### 3 dB 幅を「カバー範囲」と呼んではいけない

J カーブ (splay 0…14°) を付けても **主ローブ自体は細いまま**で、1 kHz で
5.4° しかない。客席をカバーしているのは複数ローブの包絡なので、
−6 dB が及ぶ角度範囲 (同条件で −3.6°〜+64.0°) を併記した。片方だけ出すと
「J カーブにしたのにビームが広がらない」という誤読を生む。

#### 検証 (`ctest` の acoustics.array — 59 checks)

一様直線アレイの 3 dB 幅 0.886·λ/(N·d) (N=32 で 0.1 % 一致)、第一サイド
ローブ −13.26 dB、ステアリング角の再現 (±0.1°)、グレーティングローブ出現
周波数 c/(d(1+|sinθs|)) ちょうどで ±90° が 0 dB になること、カージオイドサブ
(逆相 + τ = d/c) の後方が全周波数で −100 dB 以下・前方が +6.02 dB になること。
詳細は `docs/opera-acoustics-validation.md` §15。

#### 渡らないものは渡らないと書く

このページの設定は .ofd / .ofdx に対応キーが無いのでソルバーへは渡らない。
未反映注記を「画面の合成はこの設定から GUI が実計算したもの。ソルバ入力への
対応キーは無い」と書き分けた。「Air absorption 補償」は距離に依存する量で
遠方界の相対パターンには効かないため、無効化して明示する。

### ポスト表: 時間波形を窓関数つきスペクトルで見る (2026-08-11)

ev2d / ev3d を使わないポスト表示 (feed.log / point.log / far0d.log /
near1d.log の直接描画) に、**時間波形を周波数領域で見る経路**を足した。
モニタータブの apodization (「開始時 / 終了時 / 両端」) はこれまでどこにも
読まれていなかったが、意味するところはまさに「記録の端の過渡を落としてから
DFT する」なので、ここで実際に効くようにした。

新規 `core/WaveformSpectrum` (Qt 非依存):

- 解析窓は `audio/AudioEditEngine` の窓関数ライブラリ (15 種)、FFT は音響コアの
  自前 radix-2 を使う — **どちらも既にあるので再実装しない**。
- apodization は Tukey (raised-cosine) テーパを指定した側にだけ掛ける。
  解析窓 (全長に掛かる) とは別物なので 2 段構えにしてある。
- 出力は片側スペクトルを最大 0 dB で正規化したもの。窓とゼロ詰めで振幅の
  意味が変わるので絶対値は出さない。
- コヒーレント利得 Σw/N と等価雑音帯域幅 N·Σw²/(Σw)² を返し、画面に出す。

結果プロットの「ポスト表」モードで x 列が時間の表を選ぶと「スペクトル」
チェックが出る。窓と apodization を選べ、apodization の選択は QSettings
`post/apodization` でモニタータブと共有する (.ofd に対応キーが無いので
プロジェクトには保存しない — セッション設定)。

#### 等間隔判定を 1e-6 にしていて実データが全て弾かれた

「時間列が等間隔でなければスペクトルを作らない」判定の許容幅を、最初は
相対 1e-6 にしていた。実際の feed.log を通すと **1 本も通らなかった**。
原因は ofd_post の time 列が 6 桁の指数表記であること — dt = 9.309e-12 s に
対して桁落ちが 1e-14 s あり、隣り合う差が **0.1 % (実測 9.5e-4)** 揺れる。

許容幅を 2 % に広げ、dt も端から端までの平均で取るようにした (先頭の 1 差分は
丸めの外れ値になりうる)。30 % ずれるような本当の非等間隔はこの幅でも落ちる。
selftest の実カーネル経路に「実測のばらつきは 1e-6 より大きく 2 % より小さい」
という判定を置いて、閾値を戻せないようにした。

#### 検証

合成信号 (fs = 1 MHz, 1024 点) で:

| 判定 | 出所 |
|---|---|
| ビン中心の正弦波は隣のビンへ漏れない (< −100 dB) | 矩形窓の DFT の性質 |
| コヒーレント利得 Rect 1.0 / Hann 0.5 / Hamming 0.54 / Blackman 0.42 | Harris 1978 表 1 |
| 等価雑音帯域幅 1.0 / 1.5 / 1.36 / 1.73 bin | 同上 |
| ビン間中央の正弦波で Hann は矩形より 20 dB 以上漏れが小さい | 窓の効能 |
| 端のテーパは掛けた側だけを 0 にし、中央と反対端は 1 のまま | Tukey の定義 |
| テーパ率 0 は無効化と厳密に一致 | 後方互換 |
| ゼロ詰めは df を 1/4 にするがピーク位置を動かさない | DFT の性質 |

実カーネル出力 (dipole.ofd の feed.log) でも、Hann の ENBW 1.5 / 利得 0.5 が
そのまま出ること、励振が 3 GHz を覆い 18 GHz では 15 dB 以上落ちていることを
確認する。

### レイアウト: GDS の多角形を FDTD の形状へ変換する (2026-08-11)

レイアウトタブの GDS 取込は、これまで**内容を要約するだけ**だった。
`Project` の形状モデルは本家 .ofd の形状コード (直方体・楕円体・円柱 …) で、
任意多角形を受ける型が無いためである。多角形を**軸平行な矩形の集合へ分解**
すれば直方体で表せるので、そこを実装した。

新規 `io/GdsGeometry`:

- 分解は水平スラブ法。頂点の y で区間に切り、各区間の中央 y で辺との交点を
  求め、偶奇規則で内部区間にする。上下で x 区間が一致するスラブは 1 つの
  矩形へ結合する (結合しないと縦に細切れの直方体が大量に出る)。
- レイヤーごとの z 範囲で押し出して `Geometry` (shape = 1) にする。

#### 面積は厳密に保存される (斜辺があっても)

頂点 y の間では多角形の幅が y の 1 次式なので、中点で測った幅の積分は厳密
になる (中点則は 1 次式に対して厳密)。したがって**三角形や台形でも面積は
一致する**。一致しないのは形だけで、斜辺は階段近似になる。そこは
`manhattan` フラグで呼び出し側へ渡し、画面に「%1 個の多角形に斜辺が
ありました — 形は階段近似です (面積は保存されます)」と出す。
シリコンフォトニクスのレイアウトは通常 Manhattan なので実用上は厳密。

#### 画面

レイヤー表に「z 下端 [µm]」「厚さ [µm]」「材料#」の 3 列を足し (編集可)、
「選択レイヤを形状へ変換」ボタンで押し出す。既存の形状には**追加**する
(置き換えない)。変換後は多角形数・直方体数・底面積を出し、外接範囲が
チップサイズを超えていれば警告する。

**既定の z 値は「一般的な SOI 光導波路の目安」であって特定 PDK の値ではない**
ことを画面に明記した。PDK 別の断面は公開値を持っていないので、勝手に
それらしい数字を入れて権威があるように見せない (絶対規則 5 の趣旨)。

#### 検証 (selftest — 42 checks)

| 判定 | 出所 |
|---|---|
| 長方形は 1 個のまま / L 字は 2 個 / U 字は 3 個 | 直交多角形の最小分割 |
| 生成した矩形は互いに重ならない | 重なると材料が二重に置かれる |
| 面積が厳密に保存される (L 字 3.0 / U 字 5.0) | 靴紐公式と一致 |
| 三角形 0.5・台形 6.0 も厳密 | 中点則が 1 次式に厳密なため |
| 斜辺があれば manhattan = false | 階段近似であることの明示 |
| 押し出し後の XY は多角形から、Z はレイヤーから | 変換の定義 |
| 厚さ 0 のレイヤーは何も作らない | 「変換しない」の意味 |
| GdsIO で書いて読み直しても矩形数・面積が変わらない | ファイル経路込みの往復 |

### 車内音響: 騒音源の寄与を合成する (2026-08-11)

車内音響タブの騒音源チェック (エンジン透過音・ロードノイズ・風切り音 …) は
どこにも読まれていなかった。**源ごとのレベルが分かれば合計と寄与は閉形式で
出る**ので、そこを実装した。

新規 `core/LevelSum` (Qt 非依存):

    合計     L  = 10·log10( Σ 10^(Lᵢ/10) )
    寄与率   pᵢ = 10^(Lᵢ/10) / Σ 10^(Lⱼ/10)
    除去効果 ΔLᵢ = −10·log10(1 − pᵢ)

タブには「騒音源の寄与 (エネルギー加算)」表 (源 / レベル [dB(A)] / 寄与率 /
消したときの低減) と要約行を足した。レベル列は編集でき、対象 (乗用車 / EV /
鉄道 / 航空機) を切り替えると源の並びが入れ替わる。チェックを外した源は
合成に入らない。

#### 「1 つ潰しても効かない」ことを言う

上位 2 つの差が 3 dB 未満のときは「差が小さいので 1 つだけ対策しても効果は
限定的です (最大でも N dB)」と付ける。寄与分析で一番よくある誤解が
「一番うるさい源を消せば静かになる」なので、数字が出た時点でそこを言う。

#### 前提と限界を書く

- レベルは**入力値**で、既定値は代表的な走行条件の目安にすぎない
  (実測値や部品メーカーの値に置き換えてもらう)。校正された測定値ではない。
- 源同士は**無相関**とみなしている。相関があると干渉で ±6 dB ずれる。
- 伝達経路 (車室への入り方) は扱わない — 構造音響連成が要るので未反映の
  ままとし、注記を「チェックの、伝達経路の扱い」に書き分けた。

#### 検証 (selftest — 36 checks)

| 判定 | 出所 |
|---|---|
| 等レベル n 個で +10·log10(n) (n = 1,2,4,10,100) | エネルギー加算の定義 |
| 10 dB 下の源は +0.414 dB しか上げず、消しても同じだけ | 10·log10(1.1) |
| 寄与率の総和が 1 | 定義 |
| 除去効果が −10·log10(1−p) と厳密一致 | 閉形式 |
| 合計は最大の源と「全部同レベル」の上限の間 | 挟み撃ち |
| 源が 1 つなら合計は自分自身で、消せば全部消える | 端の場合 |
| 負のレベルでも同じ / 空や非有限は valid = false | 壊れた入力 |

### ジオメトリ: 取込メッシュを部品ごとに別材料へ割り当てる (2026-08-11)

ジオメトリタブの「物性値割当」節 (方式 + 既定材料) はどこにも読まれておらず、
取込メッシュは常にボクセル化行の材質番号 1 つで塗られていた。**多材料の
モデルを 1 材料に潰していた**ことになる。

原因は取込側にあった。`MeshImporter` は OBJ の `g` / `o` / `usemtl` を
読み飛ばしていて、部品の情報がそもそも残っていなかった。

- `ImportedMesh` に `groupNames` / `triGroup` を追加し、OBJ の
  `g` / `o` / `usemtl` で部品を分けるようにした。同じ名前が離れて何度も
  出てくる OBJ (材質ごとに面をまとめない書き出し) は 1 部品にまとめる。
- **部品が 1 つ以下なら両方を空にする**。STL / PLY と単一部品の OBJ を
  今までどおり扱うため (`hasGroups()` が false のまま = 既存経路は不変)。
- `subMeshOfGroup()` で 1 部品だけを取り出せるようにした (bbox・面積は再計算)。
- ジオメトリタブに「部品 → 材料番号」の割当表を足し、方式が「名前で」の
  ときは **部品ごとにボクセル化**して別材料のユニットを作る。

#### 選べない方式は理由を出して無効化する

「色で」は取込側が面の色を保持していないため選べない (STL/OBJ/PLY のいずれも
色を読み飛ばしている)。「手動」は上の部品表がそれ自体なので、同じことをする
選択肢を 2 つ置かない — どちらもツールチップに理由を書いて無効化した。

#### 検証 (selftest — 58 checks)

| 判定 | 出所 |
|---|---|
| `g` 2 つの OBJ で部品名・三角形ごとの所属が正しい | OBJ の仕様 |
| `usemtl` でも分かれ、同じ名前は 1 部品にまとまる | 同上 |
| 部品を取り出すと三角形数・bbox・面積が正しく、和が全体と一致 | 分割の不変条件 |
| 部品が 1 つの OBJ / STL / PLY は「部品分けなし」に戻る | 後方互換 |
| 名前が付く前の面は「(default)」部品になる | 端の場合 |
| **部品ごとにボクセル化した占有セル数の和 = 全体を 1 材料でボクセル化した数** | 部品が重ならないので和集合は同じ |
| 部品ごとのユニットがそれぞれの材料番号を持つ | 割当の目的そのもの |

### 音源: 同時駆動の見積り (距離・遅延・クリップ余裕) (2026-08-11)

音源タブ共通設定の 3 つのチェック (正規化「同時駆動でクリップ防止」/ 遅延
「距離自動補正」/ 位相「音源間相互コヒーレンス」) はどこにも読まれていなかった。
**音源リストにも受音点リストにも位置がある**ので、直接音の距離・到達時刻・
受音レベルは計算できる。

`core/LevelSum` に 2 つ足した:

- `coherentSum()` — 同相で重なったときの上限 L = 20·log10(Σ10^(Lᵢ/20))。
  等レベル 2 源で +6.02 dB (無相関なら +3.01 dB)。
- `spreadingLoss_db()` — 自由音場の逆二乗則 −20·log10(d)。

タブに「同時駆動の見積り」表 (音源 / 距離 / 到達 / 補正遅延 / 受音レベル) と
要約行を足した。3 つのチェックはここに効く:

| チェック | 効き方 |
|---|---|
| 距離自動補正 | 一番遠い音源に合わせた補正遅延を出す (負の遅延は作れないので遅らせる側で揃える) |
| クリップ防止 | 同相で重なる最悪ケースを見て、必要なトリム量 [dB] を出す |
| 相互コヒーレンス | 合計を無相関と同相の両方で併記する |

#### クリップ余裕は「同相の最悪ケース」で取る

無相関の合計だけを見ていると、たまたま位相が揃ったときに割れる。既定の
3 音源では無相関 82.5 dB に対し同相 87.3 dB で、必要なトリムは 9.1 dB になる。
両方を出すのは、この差そのものが設計判断だから。

#### 直接音だけであることを明示する

レベルは各音源の「基準SPL @1m」から逆二乗則を引いた値で、室の反射を含まない。
画面にそう書いてある (残響のあるホールでは実際の受音レベルはこれより高い)。

#### 検証 (selftest — 14 checks)

同相合計が +20·log10(n) (n = 1,3,10)、等レベル 2 源で同相が無相関より厳密に
3.01 dB 高いこと、逆二乗則が 1 m で 0 dB・10 m で −20 dB・倍距離ごとに
−6.02 dB、距離 0 以下では減衰させないこと、空や非有限は valid = false。
画面の既定値 (音源 3 本・受音点 (0, 1.2, 0)) は独立計算と一致する:
距離 6.70 / 6.70 / 6.17 m、到達 19.53 / 19.53 / 17.99 ms、受音 77.5 / 77.5 /
78.2 dB、無相関 82.5 dB / 同相 87.3 dB / トリム 9.1 dB。

### ジオメトリ: 細分化領域を実際の格子へ適用する (2026-08-11)

「メッシュ細分化」節と「細分化領域」表は、領域の定義こそ .ofdx に保存されて
いたものの、**格子も .ofd の出力も一切変わらなかった** (「細分化エンジン未実装」)。

しかし本家の `xmesh = x0 d1 x1 d2 x2 …` は**元から非均一を表せる**。区間を割って
分割数を増やすだけで細分化になり、新しいキーは 1 つも要らない。

新規 `core/MeshRefine`:

1. 既存の節点に領域の下限・上限を節点として挿入する
2. 各区間は元のセル幅を保ったまま分割数を決め直す
3. 領域の内側にある区間は分割数を比率倍する (重なりは細かい方が勝つ)

「自動細分化」ボタンで 3 軸へ適用する。**押す前に確認ダイアログでセル数の
変化を実数で見せる** — 3 軸すべてに比率 3 が掛かるとセル数は 27 倍になるので、
気付かずに実行させない。隣接セル比 (最大) も出し、2 を超えるときは
「境目で数値反射が無視できなくなる」と警告する。

#### 掛けていないときは 1 バイトも変えない

比率 1 の領域・範囲外の領域・領域が空のときは、入力の `MeshAxis` を
**ビット等価で**返す。絶対規則 2 (有効にしていない機能は出力を変えない) を
関数の側で保証しておく。

#### 選べない手法は理由を出して無効化

サブグリッド法は .ofd の格子が 1 段の非均一メッシュしか表せないため、
AMR は解の途中で格子を変えるためカーネル側の対応が要る — どちらも
ツールチップに理由を書いて無効化した。

#### 検証 (selftest — 40 checks)

| 判定 | 出所 |
|---|---|
| 領域無し / 比率 1 / 範囲外 / 幅 0 は入力とビット等価 | 後方互換 |
| 0…1 を 10 分割 + 領域 [0.4,0.6] 比率 3 → 節点 4 個・分割 {4,6,4}・14 セル | 定義そのもの |
| 領域の外側のセル幅は変わらない / 最小セルは基本の 1/3 | 同上 |
| 全体を覆う領域は全セルを比率倍し、格子は一様のまま | 端の場合 |
| 元が非均一でも区間ごとのセル幅を保つ | 非均一格子での正しさ |
| 重なった領域は細かい方が勝つ | 設計判断の固定 |
| **細分化した格子が .ofd を往復して同じに戻る** | これが通らないとカーネルへ届かない |

### 解析グループ: 割り当てたスクリプトを実際に実行する (2026-08-11)

解析グループタブは「モニター + スクリプトをまとめた再利用可能なポスト処理
単位」だが、**スクリプトを実行する手段が無かった**ため、言語の選択も含めて
定義を記録するだけだった。

- `AnalysisGroupRow` に `script` (パス) を追加。**空のときは .ofdx に書かない**
  ので、使わない限り出力は従来とバイト一致のまま (絶対規則 2 / io-compat)。
- 一覧に「スクリプト」列を足し、「スクリプトを選択…」で行に割り当てる。
- 「実行」で QProcess から Python を起動する。作業ディレクトリはプロジェクトの
  フォルダ、引数は **.ofd のパスとグループ名**で、標準出力・標準エラーを
  タブ内のログへ流す。終了コードと所要時間も出す。

#### できないことは理由を出して断る

| 状況 | 出すもの |
|---|---|
| 行が未選択 / スクリプト未割当 | どちらなのかを名指しする |
| スクリプトが消えている | パスを添えて「見つかりません」 |
| プロジェクトが未保存 | 「渡す .ofd のパスが決まらない」と理由を書く |
| 言語が LSF | Lumerical 本体が要ることを説明する (実行はしない) |
| Python が PATH に無い | python3 / python のどちらも無い、と明示する |
| 実行中に再度押した | 多重起動させない |

#### 検証 (selftest — 12 checks)

スクリプト未指定なら .ofdx に `"script"` の文字列が 1 度も現れないこと、
指定すれば往復すること、**キーを削った古い形の .ofdx を読むと空になり
他のフィールドは読めること** (旧ファイル互換)。

### 音源: 畳み込み設定を実データへ繋ぎ、出せない形式は選べなくする (2026-08-11)

音源タブの「畳み込み設定」は可聴化タブの機能を並べた画面だが、どこにも
繋がっていなかった。受音点は mock の固定 4 点 (P1_center … P4_balcony)、
出力チャネルは 6 種類、HRTF データベースは 4 種類が選べる状態で、
**どれ 1 つ実現できない**ものだった。

繋いだもの:

- **入力 WAV** = 可聴化タブのドライ音源 (`auralizationDryFile`) そのもの。
  どちらの画面で編集しても同じモデルを書く。
- **受音点** = プロジェクトの受音点リスト。名前・無効フラグ・割り当て済みの
  RIR ファイル名まで出す (固定の 4 点を消した)。

選べなくしたもの (理由をツールチップに書いて項目ごと無効化):

| 項目 | 理由 |
|---|---|
| バイノーラル (HRTF) | HRTF データベースを同梱していない |
| Ambisonics / 5.1ch / 22.2ch | デコーダが無い (エンジンが出せるのはモノとステレオ) |
| HRTF データベース 4 種 | いずれも第三者データで同梱していない |
| 直接畳み込み / 分割畳み込み | エンジンは FFT 重畳加算で固定。差が出るのは実時間処理の遅延と CPU 負荷で、オフラインのレンダリングでは結果が変わらない |

#### 項目は消さずに無効化する

「選べない選択肢を消す」と、利用者は**対応予定が無いのか自分が見落として
いるのか**分からない。項目は残したままフラグから Enabled を落とし、理由を
ツールチップに書く方式にして、共有ヘルパー `tabhelp::disableComboItems()` に
した (他のタブでも同じ問題が出るため — .claude/rules/gui.md の「共有ヘルパーは
コピーせず共有ヘッダへ」)。

### 回路: 抽出した集中定数モデルを SPICE サブサーキットとして書き出す (2026-08-11)

回路系タブは SPICE ネットリストの**取込**を持っていた (`io/SpiceNetlist` の
リーダ) が、書出は「SPICE サブサーキット書出」ボタンごと未実装だった。
抽出した等価回路を SPICE へ持って行けないと、回路屋の手元で使えない。

`io/SpiceNetlist` に writer を足した:

- 結果ページの集中定数モデル (直列 / 並列 + R・L・C) を 2 端子の `.subckt`
  にする。直列は 1 → n1 → n2 → 2 と数珠つなぎ、並列は全素子を 1-2 間に置く。
- **値は指数表記で書く**。SPICE の接尾辞は使わない — `M` がミリかメガかで
  読み手によって解釈が割れる (リーダ側で実際に踏んでいる落とし穴) ので、
  自分が書くときは曖昧さを持ち込まない。
- 0 以下の素子は書かない。全部 0 なら空の `.subckt` を作らず、理由を返す。

#### 往復テストで分かったこと

自前のリーダで読み直す往復テストを書いたら落ちた。**リーダは `.subckt` …
`.ends` の中身を展開しない仕様**なので、書いたものをそのまま `parse()` しても
素子は出てこないのが正しい。テストの方を実態に合わせ、

1. `parse()` すると `skippedSubckts == 1` で素子は空になること (仕様どおり)
2. `.subckt` / `.ends` の 2 行を外せば素子行が正しく解釈できること

の 2 段で確かめるようにした。書き手と読み手が同じリポジトリにあるので、
2 の往復が通れば「自分で解釈できる書式で書けている」ことは保証できる。

### 車内音響: 3D モデルを読んで車室寸法に使う (2026-08-11)

車内音響タブの「3Dモデル」欄はパスを覚えるだけで、ファイルを開いてもいな
かった。下の音響モード計算は寸法の手入力だけを使っていたので、CAD を持って
いても手で測り直す必要があった。

ジオメトリタブと同じ `io/MeshImporter` を通し、取り込んだ形状の**外接直方体**を
L × W × H として使うようにした。置き換える前に確認ダイアログで
「三角形の枚数」「新しい寸法」「今の寸法」を並べて見せる — 手入力した値を
黙って上書きしない。

読めない形式は理由を出す:

- **STEP / IGES は読めない** (CAD カーネルが要る)。拡張子で判定して
  「STL / OBJ / PLY へ変換してから取り込んでください」と出す。
- 外接直方体の 1 軸でも厚みが 0 なら寸法に使えない (平面的なモデル) と断る。

取り込んだ後は「外接直方体なので実際の車室より大きめに出ます」と添える。
車室は箱ではないので、ここを黙っていると寸法をそのまま信じられてしまう。

吸音内装のチェックは未反映のまま残した — 内装ごとの吸音率データを持って
いないので、Sabine の等価吸音力を出すには公表値の出所が要る。

### 室内音響: 可聴化のドライ音源を自分で作れるようにする (2026-08-11)

室内音響タブの「可聴化」節は、ソース音源 (クリック / 音声サンプル /
音楽 (anechoic) / カスタム WAV) も出力形式のチェックもどこにも繋がっていな
かった。⊕ 畳み込みだけが実装済みの経路を呼んでいて、その入力となるドライ
音源は可聴化タブでしか指定できない、という状態だった。

**ソース音源**:

- **クリック** — 帯域制限クリックを**その場で生成**して WAV に書き、可聴化
  タブと共通のドライ音源 (`OperaAcousticSettings::auralizationDryFile`) に
  設定する。実体は `acoustics/core/TestSignal` (窓関数法 = Hann 窓 × 理想
  帯域通過のインパルス応答 + 直流除去)。1 サンプルのデルタを使わないのは、
  ナイキストまで一様なスペクトルが再生系の帯域外で折り返し歪みになるため。
  生成後は帯域・窓長・タップ数・fs・ピークを出す (何を作ったかを黙らない)。
  fs は「音響解析のサンプリング周波数」に合わせる。
- **カスタム WAV…** — 手元の素材を同じモデルへ書く (可聴化タブの
  「ドライ音源」欄と同一データ)。
- **音声サンプル / 音楽 (anechoic)** — 無響録音は第三者のデータで同梱でき
  ないので選択不可にし、理由を出す。

現在のドライ音源のファイル名を節の中に出すので、可聴化タブへ行かなくても
何が入っているか分かる。

**出力形式**: 畳み込みはドライ音源をモノにまとめ、RIR の各チャネルへ掛ける
実装なので、**出力チャネル数は RIR のチャネル数そのもので、選ぶものではない**。
モノ / ステレオのチェックは「これから書き出される形式」の表示に変え (RIR の
実ファイルを読んでチャネル数を取る)、RIR 未設定・読めない・3 ch 以上も
それぞれ文言で出す。バイノーラル (HRTF データベース) と Ambisonics
(デコーダ) は同梱していないので選択不可のまま、理由を添える。

検証は `tests/acoustics/test_testsignal.cpp` (41 checks)。通過域リップル
0.015 dB、阻止域 −55.3 dB、遷移帯域幅が窓長に反比例 (2 倍の窓で 0.506 倍)、
Σh = 0 が相対 1e-12 以内、線形位相 (中心対称) を実測している。詳細は
`docs/opera-acoustics-validation.md` §16。

### レンズ設計: スポットダイアグラムと光線収差図を実光線追跡で出す (2026-08-11)

レンズエディタタブの「解析プロット」8 個のボタンは全部が無効だった。近軸諸元と
3 次収差 (ザイデル和) までは実計算していたが、そこから先 — 実際に光線を追って
像面でどこに落ちるか — は無かった。3 次収差は 4 次の波面収差までの打ち切りなので、
明るい系や広角では実際の結像と平気で数倍ずれる。

`src/optics/RayTrace` を新設して、**近似せずに**二次曲面との交点を閉形式で解き、
ベクトル形のスネルの法則で屈折させる順次光線追跡を実装した (Spencer & Murty,
JOSA 52, 672 (1962) / Welford §4)。

- 交点は `d = A/(B + √(B²−C·A))` の形で解く。**先に頂点の接平面へ運んでから**
  解くのが要点で、遠くの点から解くと凹面で球の反対側を掴む (実際に踏んだ)。
- 面は二次曲面 (コーニック定数つき) を一般形で扱う。
- 全反射・けられ (有効半径超え)・交わらない光線は失敗として返す。
  「それらしい点」を返さない。
- 入射瞳は絞りを近軸で物体空間へ結像して求める。実光線が絞りを通る位置まで
  反復して合わせてはいない (既知の近似。ヘッダに明記した)。
  (2026-12-25 訂正: 絞りより前に屈折面があるとき、入射瞳径 (EPD) に結像の倍率を
  掛けていて、光束が指定と違う太さになっていた。EPD はそのまま使う。)

レンズエディタでは「⊙ Spot Diagram」と「📐 Ray Fan」が押せるようになった。
スポットは縦横同スケールの散布図 (エアリー円つき — 回折限界の目安)、レイファンは
子午/球欠を軸上と視野端で重ねた折れ線。数値は RMS / 最大スポット半径 [µm]、
追跡本数と失敗本数、エアリー半径。**像面が近軸焦点からずれているときは
その旨を出す** — 既定の Cooke triplet は像面が近軸焦点の 46 mm 手前にあり、
スポットは離焦が支配的になる (黙って「RMS 2.4 mm」とだけ出すと設計が悪いと
誤解される)。残る 6 種 (MTF / 包絡エネルギー / 像面湾曲図 / 歪曲格子 / 色収差 /
波面) は無効のまま理由を出す。

検証は `ofdx_selftest` の `raytrace` (15 checks)。判定はすべて厳密解との比較:

- **球面のアプラナート点** (物体が中心から R·n'/n、像が R·n/n') では、
  半球に近い開口まで含めて**厳密に一点へ集まる** (RMS・最大半径とも 1e-9 mm
  未満)。油浸対物の原理そのもので、交点・屈折・有限物体距離を一度に検査する。
- 微小開口では近軸追跡 (y-nu) と一致し、主光線の像高は f'·tanθ に一致する。
- 平行平板の横ずれ = t·sinI(1 − cosI/(n cosI'))。像面で見た y のずれは
  これを cosI で割った値になる (この区別も判定に入れてある)。
- 3 次収差との突き合わせ: 単一球面の横収差は開口 → 0 で S_I/(2n'u') へ収束する。
  f/12.5 で 5 % 以内、開口を半分にすると差が 1/4 以下に縮む — 実光線追跡が
  3 次理論の焼き直しではなく、独立に解いていることの確認。
- 全反射・けられ・空の系はそれぞれの失敗として返る。

### レンズ設計: 波長サンプルを実際に使う (色収差) (2026-08-11)

システム諸元の「波長サンプル」は F / d / C の 3 つのバッジが並んでいるだけで、
「+ 追加」は無効、追跡は d 線単一だった。ガラスカタログは銘柄ごとに Sellmeier
係数を持っているので、波長ごとに屈折率を引き直すだけで色収差が出せる。

- 波長バッジを押すと削除、「+ 追加」で任意の波長を追加できるようにした
  (最後の 1 本は残す)。d 線に最も近いものを主波長として強調する。
- 「🌈 Chromatic Focal Shift」を有効化。波長を掃引してバックフォーカスの
  主波長からのずれを描き、選んだ波長を点で重ねる。F 線と C 線が入っていれば
  軸上色収差 (C − F) をそのまま出す。
- スポットダイアグラムを多色化した。**波長ごとに自分の重心へ寄せると色ずれ
  そのものが消える**ので、同じ視野の中では主波長の重心を共通の基準にする。
  合成 RMS (全波長) も併記する。
- レイファンは主波長 1 本のまま (波長を重ねると子午/球欠と混ざって読めない)。

屈折率の出所は 2 系統ある: **d 線はカタログの実測 nd、他の波長は Sellmeier**。
当てはめ式は実測 nd と 7e-4 ずれる銘柄が実際にあり (S-BSL7 / FD60 — 等価銘柄の
係数を借りているもの)、d 線を式で置き換えると既存の近軸諸元が動いてしまう。
色収差の曲線は基準点も含めて全点 Sellmeier で計算するので、曲線としては
自己整合している。この使い分けは画面の注記にも書いた。

検証は `ofdx_selftest` の `chromatic` (8 checks)。アッベ数の定義から導いた
閉形式と突き合わせる:

- N-BK7 の Sellmeier から出したアッベ数がカタログ記載の vd と 0.2 % 以内で
  一致する (64.14 対 64.17)。
- 薄い両凸単レンズ (d 線で f' = 50 mm) の F−C 間バックフォーカス差が
  **f/V·(n_d−1)²/((n_C−1)(n_F−1))** と 1e-6 以内で一致する。
- 教科書の f/V はその 1 次近似で、1 % 以内には入るが厳密ではない
  (N-BK7 で 0.6 % ずれる) — 「近似が近似であること」も判定に入れてある。
- 短波長ほど手前に結像する (正の単レンズの正常分散)。

### 光学: 面データをプロジェクトで共有し、解法の選択を効かせる (2026-08-11)

光解析タブの「光学系定義」は**固定の設計例 4 面** (52.5 / −43.3 / 絞り / 28.4) が
表示されるだけで、レンズエディタタブの面テーブル (Cooke triplet) とも無関係、
プロジェクトにも保存されなかった。レンズエディタの面テーブル自体もセッション内の
ローカル状態で、**ファイルを保存しても設計が残らなかった**。

- 面テーブルを `core/Project` の `OpticalOpts::lensSurfaces` へ移し、
  `.ofdx` の `optical.lens.surfaces` に保存するようにした。既定値
  (`defaultLensSurfaces()` = Cooke triplet) は両タブと selftest が共有する。
- **既定のままなら .ofdx にキーごと出さない** (絶対規則 2)。利用者が編集した
  ときだけ書き、旧ファイルはキーが無いので空 = 既定の設計例になる。
- 光解析タブの表はこの共有データを読む (表示のみ)。無効行はグレーで出す —
  行を隠すと面テーブルと食い違うため。
- 別ファイルを開いたらレンズエディタも読み直す (`Project::loaded`)。

あわせて「解法 (波動 / 幾何 / ハイブリッド)」の選択を効かせた。**幾何光学を
選ぶと下の波動ソルバー (FDTD / RCWA / BPM / FMM) の設定を無効化**し、
「外部カーネルは起動しない。順次光線追跡はレンズエディタの解析プロットで行う」
と理由を出す。設定できるのに効かない状態を作らないための処置で、ハイブリッド
連携そのもの (波動と幾何を繋ぐ境界条件) は未実装のまま明示している。

検証は `ofdx_selftest` の `lenssurf` (12 checks):

- 既定の設計例が OBJ から IMG までの 9 行で、絞りがちょうど 1 枚あること。
- 触っていないプロジェクトの `.ofdx` に `"lens"` の文字列が現れないこと
  (バイト増加なしの確認)。
- 曲率・ガラス・コメント (日本語)・有効フラグ・"Infinity" / "-" を含めて
  **全フィールドが逐語でラウンドトリップ**すること。
- `lens` ブロックを取り除いた旧世代の `.ofdx` を作って読み、テーブルが空
  (= 既定の設計例) になること。

### 電波伝搬: 環境の選択を経路損失の経験式に繋ぐ (2026-08-11)

チャネル解析タブの環境選択 (屋内 / 市街地 / 車内・車車間 / トンネル) は、
間取りファイル名の既定値を変えるだけだった。チャネル特性表は環境に関係なく
**見通し内の 2 波モデル**で計算しており、注記にも「環境モデルの選択は計算に
反映されません」と書いてあった。屋内でも市街地でも同じ数字が出るということで、
この表の使い道がほぼ無かった。

`src/em/RadioPropagation` に**公刊の経験式**を足した:

- **ITU-R P.1238-11** 屋内 — L = 20log10(f[MHz]) + N·log10(d[m]) − 28 + Lf。
  距離損失係数 N は場所で大きく変わるので入力にした (既定 30 = 屋内オフィスの
  代表値、自由空間は 20)。
- **奥村-秦 (Hata 1980)** の市街地 / 郊外 / 開放地と、**COST-231** の
  1.5–2 GHz 拡張。移動局高補正 a(hm) の大都市式も入れた。
- **対数距離モデル** (経路損失指数 n)。

環境の選択がこのどれを使うかを決め、受信電力・SNR・容量もその損失で計算する。
車内・車車間は見通しが基本なので 2 波モデルをそのまま使う。

**経験式は測定データの当てはめなので、適用範囲の外では値を出さない。**
`hataApplicable()` / `cost231Applicable()` を用意し、範囲外では「—」と
「範囲外で外挿すると数字の形をした嘘になる」旨を表に書く。トンネル・地下は
公表の経験式を持っていないので、はじめから出さずに理由を書く。

検証は `ofdx_selftest` の `propmodel` (25 checks)。原典の定義式そのものと、
独立実装との一致で判定する:

- 対数距離モデルの n = 2 が Friis と **厳密一致** (別実装どうしの交差検証)。
  n = 4 は距離 10 倍でちょうど 40 dB。
- ITU-R P.1238 の N = 20 が自由空間に一致する (定数 −28 の丸めぶん 0.44 dB
  以内)。N はそのまま dB/decade になり、階層貫通損は直接足される。
- 郊外 = 市街地 − 2[log10(f/28)]² − 5.4、開放地 = 市街地 − 4.78(log f)² +
  18.33 log f − 40.94 (どちらも原典の定義式)。市街地 > 郊外 > 開放地。
- 距離の傾きが (44.9 − 6.55·log10 hb) dB/decade。d = 1 km では距離項が
  消えるので、基地局高 2 倍の効果がちょうど 13.82·log10(2) dB になる。
- 代表例 (900 MHz / hb 30 m / hm 1.5 m / 1 km) で 126.4 dB。
- 適用範囲の判定が 2.4 GHz・100 m・基地局高 5 m を弾き、COST-231 が
  1.5–2 GHz だけを受けること。
- 距離や周波数が非正なら 0 を返す (それらしい損失を作らない)。

### EMC: 試験配置の偏波と金属床を予測に効かせる (2026-08-11)

放射エミッション予測のグランド反射は、サイト種別・測定距離・アンテナ高までは
既に配線してあったが、**偏波の切替と金属床 (PEC) の模擬**は表示だけだった。
偏波は反射係数の符号そのものなので、これが効かないのは物理的におかしい。

- **完全導体面の反射係数は境界条件から厳密に決まる — 水平偏波が Γ = −1、
  垂直偏波が Γ = +1。** `RadioPropagation::twoRayPathLossDb()` に反射係数の
  符号 (`gammaSign`) を足し (既定は従来どおり −1)、`groundEnhancement()` に
  偏波を渡せるようにした。
- 「水平/垂直偏波両方」のチェックは規格 (CISPR 16-2-3 / ANSI C63.4) の運用
  どおり **2 つの大きい方**を採る。
- 「金属床 (PEC) を模擬」を外すと反射そのものが無くなる (サイト種別に依らず
  増分 0)。
- ターンテーブルは far1d.log の**最大利得が方位の最大に当たる**ので、既に
  規格の運用と同じ。切ったときは「予測は方位の最大のままなので上振れ側の
  見積り」と出す (数字を偽らず、意味を説明する)。
- 残る未反映は「ケーブル配線を含む」だけ (ケーブルの等価放射モデルが要る)。

検証は `ofdx_selftest` の `radiated-emission` に 5 checks 追加:

- 既定の偏波が従来どおり水平で、値が 1 ビットも変わらないこと (回帰の番人)。
- アンテナ高を 0 に近づけると、水平偏波は像と打ち消して −40 dB 以下の深い
  ヌルになり、垂直偏波は同相合成で **20log10(2d/d1)** になること
  (6.02 dB から斜距離ぶんを引いた厳密値)。符号の違いがそのまま現れる。
- 「両偏波」が常に 2 つの最大値と一致し、6.02 dB の上限も破らないこと。
- 金属床を模擬しない設定では OATS でも反射が無いこと。

### 照明光学: 非順次レイトレーサを実装し配光量を実計算にした (2026-08-11)

`IlluminationTab` の「面の反射モデル (鏡面 / 拡散 / BSDF実測 / ABG)」は
**レイトレーサ本体が無いため表示だけ**で、配光量 (系の全光束・光学効率・
ビーム角・照度均斉度) は全行「—」だった。順次追跡 (`optics/RayTrace`) は
面の並び順が既知の結像系しか追えず、屈折しか扱わないので流用できない。

新規 `src/optics/IlluminationTrace` — Qt 非依存の非順次モンテカルロ追跡:

- 系は軸対称。光源 (ランバート点光源 / 正方チップ)、焦点に光源を置いた
  回転放物面リフレクタ、円板の拡散板、評価面 (照度グリッド) からなる。
  面の並び順を決めずに**毎回最近接交点を探す**ので、リフレクタ → 拡散板 →
  リフレクタのような戻りも扱える。
- 反射・散乱は 3 モデル。鏡面 (D' = D − 2(D·n̂)n̂)、拡散 (法線まわりの cos
  分布)、ABG (Harvey–Shack: BSDF(Δβ) = A/(B + Δβ^g) を方向余弦空間で
  鏡面方向のまわりにサンプリング。累積分布を Simpson 則で数表にして逆関数法)。
- エネルギーは光線の重みで運ぶ。反射率 ρ / 透過率 τ を掛けた残りを吸収へ
  積むので **Φ_out + Φ_abs = Φ_in が丸め誤差まで厳密**に閉じる。
- 放射方向は Halton 列、散乱は光線番号から決まるハッシュ乱数で、
  **状態を持たない = 同じ入力から必ずビット単位で同じ結果**が出る。

`.ofdx` に追加キー `illumination.trace` (リフレクタの焦点距離・開口半径・
反射率、拡散板の位置・半径・透過率、ABG の A/B/g、評価面の距離・半幅、
チップ寸法)。既定値のままならキー自体を書かないので旧 .ofdx とバイト一致。

検証は selftest の `illumtrace` (60 checks 追加) と `.ofdx` のラウンドトリップ
(`dispillum` に 4 checks 追加)。配光側はすべて閉形式との比較:

- ランバート点光源で I(θ) = I0 cosθ, I0 = Φ/π (先頭ビンは立体角平均の
  I0(1+cosΔ)/2)、ビーム角 = 120° (cosθ = 1/2)、後方へ 1 lm も出ないこと。
- 評価面の照度が余弦四乗則 E = I0cos⁴θ/D² に従うこと。セルは有限面積なので
  比較側もセル平均を数値積分して作り、cos³ と取り違えていないことも判定する。
- **焦点に光源を置いた回転放物面は厳密に視準される**。捕捉率は開口だけで
  決まり ((u²−1)/(u²+1))² (u = R/2f, u = 2 で 0.36)。反射光は θ = 0 に、
  直接光は θ < α = 53.13° に収まり、その外へは出ないこと。
- 反射率 ρ の吸収が (1−ρ)×捕捉率 になること、光束収支が閉じること。
- 拡散反射にすると視準が壊れ、鏡面では空だった広角へ光束が回ること
  (面の反射モデルが結果に効いていることの対比)。
- 円板 (拡散板) の捕捉率が sin²(半頂角) = 1/2、吸収が (1−τ)×捕捉率。
- ABG の累積分布が g = 2 の閉形式 ln(1+Δβ²/B)/ln(1+Δβmax²/B) と一致し、
  中央値も閉形式 √(B(√(1+Δβmax²/B)−1)) と一致すること。B を小さくすると
  ローブが鋭くなること。
- 同じ系を 2 回追跡して光束と全ビンがビット一致すること。

**追跡モデルに入っていないもの** (絶対規則 5 — 値を出さずに理由を出す):
TIR レンズ・導光板・蛍光体散乱 (チェックが入っていると計算しない)、
BSDF 実測 (測定データが無い)、実測レイデータ (取込が未実装)。幾何が不正
(R ≤ 2f、評価面が系の内側など) なときも理由を表に出す。色ムラ Δu'v' は
波長分解の追跡が、UGR は輝度分布が要るので「—」のまま。ABG は鏡面スパイクを
分離せず (TIS を別に持たない)、地平線を越える散乱は吸収に計上する。

配光曲線・照度分布の作図と IES LM-63 / EULUMDAT 書出のボタンは無効のまま
(データは揃ったので、残りは作図ウィジェットと書式の実装)。

### 照明光学: 配光の作図と IES LM-63 書出 (2026-08-11)

前項でレイトレーサが入って配光データが揃ったので、`IlluminationTab` で
無効化していた 4 ボタンのうち 3 つを実装した。

- **配光曲線 (極座標)** — 新規 `src/widgets/PolarPlot`。上向きを θ = 0 とした
  照明分野の慣行どおりに左右対称に描き、同心円は光度の等値線 (刻みは
  1/2/5×10ⁿ に丸める)、放射状の目盛は 30° ごと。**中心光度の半値の円を
  破線で重ねる**ので、ビーム角 (FWHM) が図の上で読める。
- **評価面の照度分布** — 既存の `widgets/FieldHeatmap` を再利用した
  (プロット部品を増やさない規則どおり)。0..1 正規化しか受けない部品なので
  カラーバーの凡例を差し替えられるようにし (`setLegend`)、**上端に実際の
  最大照度 [lx] を出す**。正規化した数字だけを見せない。
- **IES LM-63 書出** — 新規 `src/io/PhotometricIO` (書き + 読み)。

`PhotometricIO` は **IESNA LM-63-2002 / Type C / TILT=NONE** に限定した
読み書き。追跡結果からの変換 `fromTrace()` は鉛直角に**ビン中心**を並べる。
こうすると隣り合う角度の中点がちょうどビン境界に一致するので、
`integratedFlux()` が追跡の出した系の全光束を**厳密に**復元する。

読み側は**受け取ってはいけないファイルを断る**: `TILT=INCLUDE` (傾斜補正表を
無視すると光度が実際と食い違う)、測光型 B/A (座標系が違う)、角度数と光度数の
不一致。倍率 (candela multiplier) はファイル中の値に掛けてから返す。

ファイルには `[MORE]` 行で**値の出所** (モンテカルロ追跡の結果であって測定では
ないこと、鉛直角がビン中心であること、光源光束と系から出た光束と光出力比) を
書き込む。受け取った側が測定値と取り違えないようにするため。

検証は selftest の `photometric` (29 checks 追加):

- 書き出した光度がランバート面の I0cosθ に一致すること (すれすれのビンは
  立体角が小さく光線が数十本しか入らないので判定から外し、代わりに
  **90° より後ろが厳密に 0** であることを見る — 無い光を作っていないこと)。
- 立体角で積分すると**追跡が出した系の全光束を厳密に復元**すること。
- 書いて読み直すと角度・光度・キーワードが書式の桁まで一致すること。
- 吸収のある系 (反射率 0.85 の鏡) で (配光の光束)/(ランプ光束) が光学効率に
  一致すること = 光出力比が 1 未満になること。
- 倍率つきファイルの値が倍率適用後で返ること。
- TILT=INCLUDE / 測光型 B / 光度が足りないファイル / 存在しないファイルを
  拒否すること。書き側も角度数と光度数が食い違うデータを書かないこと。

**CIE 色度図と EULUMDAT (.ldt) は無効のまま。** 前者は等色関数から軌跡を
描く作図が、後者は書式の実装が残っている。EULUMDAT は項目数が多く、記憶で
書くと自分の読み手としか整合しないファイルを出しかねないので、規格の
記述を確認できるまで手を付けない (絶対規則 5)。

### 最適化: PSO / GA の最適化ループを実装した (2026-08-11)

`OptimizeTab` は「掃引」だけがカーネルを回し、**PSO / 随伴 / GA / ベイズ /
トポロジーの選択は表示だけ**だった。掃引 (決めた点を順に回す) と最適化
(前の世代の結果から次の点を決める) の違いは探索の器で、器そのものが無かった。

新規 `src/core/Optimizer` — Qt 非依存の箱制約付き微分なし最適化:

- **ask / tell** の形にしてある。目的関数の 1 回の評価が「カーネルを 1 回
  まわす」= 数秒〜数分の非同期処理なので、関数を渡して中で回す形にすると
  GUI が止まる。`ask()` が 1 世代ぶんの設計点を返し、`tell()` がその評価値を
  受け取る。GUI 側はこのループを世代ごとのシグナルで展開する。
- **PSO** は Clerc–Kennedy の収縮係数版 (IEEE Trans. Evol. Comput. 6, 58
  (2002))。φ = c₁+c₂ > 4 に対し χ = 2/|2−φ−√(φ²−4φ)| で、慣性重みを手で
  決めずに収束が保証される形。箱の外へ出た成分は境界へ貼り付けて速度を 0 に
  する (吸収壁)。
- **GA** は実数値符号化でトーナメント選択 + SBX 交叉 + 多項式突然変異
  (Deb & Agrawal 1995 / Deb & Goyal 1996)。最良個体を必ず残す (エリート保存)
  ので最良値は世代を追って悪くならない。
- **評価できなかった点は NaN** で `tell()` する。NaN は「最悪」として扱い、
  最良値・個体最良・トーナメントのいずれにも採らない (0 で埋めない —
  埋めると最小化では必ず最良になってしまう)。
- 乱数は seed から決まる splitmix64 だけで、外部状態を持たない。同じ seed と
  同じ評価値からは**同じ設計点の列**が出る。

GUI 側は変数表に**「対象量」の列**を足した。ここまで変数名は自由記入の
ラベルで実在の量に結び付いていなかったが、この列で平面波 θ / φ・メッシュ
分割の倍率・材料 εr への加算 (`SweepParam`) に結び付く。PSO / GA を選んで
実行すると、1 世代ぶんの設計点を `SweepRunner` の samples として一括実行し、
`OptimizeFom` で採点して次の世代を作る。**FoM の向き (最大化 / 最小化) は
`fomMaximizes()` から取る** — 呼び出し側で書くと必ずどこかで逆になる。
総ジョブ数 (個体数 × 世代) を実行前に出す。

検証は selftest の `optimizer` (37 checks 追加)。判定は**最適解が解析的に
分かっているテスト関数**との比較で、数値の丸写しではない:

- sphere Σxᵢ² (単峰・条件数 1)、Rosenbrock (1−x)²+100(y−x²)² (細い谷)、
  Rastrigin (局所解が格子状) の 3 つを PSO / GA の両方で。箱の中で無作為に
  取れば数十のオーダーになる値が、既知の最適点へ 4 桁以上落ちること。
  Rastrigin は**最寄りの局所解が f ≈ 1** なので f < 0.5 が大域解を捕まえた
  証拠になる。
- 最大化でも同じ点を見つけること、最良値が世代を追って悪くならないこと、
  すべての設計点が箱の中に収まること。
- 同じ seed で設計点の列がビット一致し、seed を変えると変わること。
- 半空間を「カーネルが落ちた」ことにして NaN を返すと、最良点が必ず評価
  できた側から出て、境界 x₀ = 0 に寄ること。有効評価の数が NaN を除いた数に
  一致すること。
- 初期値が 1 個体目の出発点になり、箱の外の初期値は丸められること。
- 変数 0 個 / 幅ゼロの箱 / 個体数 1 / 世代 0 / PSO で c₁+c₂ ≤ 4 を弾くこと。
  評価値の数が合わない `tell()` で世代を進めないこと。

**随伴・ベイズ・トポロジーは無効のまま。** 随伴はカーネルが感度を返さない
ので GUI 側だけでは実装できない (区分 B 寄り)、ベイズは代理モデル (GP)、
トポロジーは密度場 → 材料分布が残っている。Pareto 出力も現在の Optimizer が
単一目的なので無効のまま。

### 水中音響: 海面・吸収・距離範囲・送信指向性を .env に効かせた (2026-08-11)

`UnderwaterTab` の海面・損失項・指向性の節は**すべてローカル状態**で、
BELLHOP の .env にも .ofdx にも届いていなかった。BELLHOP の ENVFIL には
どれも対応する枠がある (SSP 行の SIGMA、SSPOPT の 4 文字目、受波器距離行の
始点、ALPHA1,2) ので、GUI 側だけで配線できる。

- **海面**: 有義波高 Hs から RMS 粗さ **σ = Hs/4** (レイリー海面) を作り、
  SSP 行の SIGMA として渡す。「鏡面」(既定) では σ = 0、「Bragg 散乱」を
  選んだときだけ粗さが入る。**両方チェックされたら鏡面が勝つ** (曖昧さを
  残さない)。導出した σ をタブに数字で出す。
- **体積吸収**: Thorp の式は SSPOPT の 4 文字目 `'T'`。選ぶと `'CVW'` が
  `'CVWT'` になる。
- **距離の下限**: 受波器距離行の始点。上限は従来どおり「最大距離」と同期。
- **送信指向性**: 指向性 / アレイを選ぶと射出角の扇を **±ビーム幅/2 と交差**
  させる (ray モデルでの指向性)。交差なので広いビームで扇が広がることはない。
  導出後の扇をタブに出す。

**幾何拡散のチェックは切り替え不可にした** — BELLHOP の解に内在するので、
外せるように見せるのは誤り。**散乱・海面反射損失のチェックは状態表示**に
変えた (実体は海面の節の σ で、同じ量に操作子を 2 つ作らないため)。

**既定値はすべて「従来の .env と 1 バイトも変わらない」側に置いた**
(絶対規則 2): 鏡面 (σ = 0)・吸収なし・距離下限 0・無指向。`bottomAlpha` の
ときと同じ方針で、利用者が明示的に選んだときだけ .env が変わる。0 を `"0.0"`
と書き続けるのも従来の出力と一致させるため。

`.ofdx` に追加キー `underwater.surface` / `underwater.tl` / `underwater.beam`。
既定値のままならキー自体を書かない。

検証は selftest の `bellhop` / `bathymetry` (17 checks 追加):

- 既定が鏡面 σ = 0・SSPOPT `'CVW'`・扇そのままであること。
- 吸収を選ぶと `'CVWT'` になり .env の SSPOPT 行に出ること。
- 波高 2 m + Bragg で σ = 0.5 m になり SIGMA 行に出ること。**鏡面のままなら
  波高を上げても何も変わらない**こと、両方選んだら鏡面が勝つこと。
- 距離の下限が受波器距離行の始点になること。
- ビーム幅 30° で扇が ±15° に絞られ、180° では既存の射出角範囲が残ること
  (交差を採っているので広がらない)。
- **新設定を触らなければ .env が既存の出力とビット一致**すること。
- `.ofdx` のラウンドトリップと、キーの無い旧ファイルで既定値のままになること。

**PE ソルバーの選択とそのパラメータは無効のまま** (カーネルが無い — 区分 B へ
書き換えた)。実測の指向パターンを与える BELLHOP の `.sbp` も未実装。

なお、`IlluminationTab` の **CIE 色度図は今回も見送った**。既存の等色関数は
Wyman et al. (2013) の解析近似で、積分量 (色度・CCT) には十分だが、
**波長ごとに正規化するスペクトル軌跡では末端が大きく外れる** (700 nm で
x = 0.568、実測の表では 0.735。380 nm も同様)。色度図はこの軌跡が図の骨格
なので、この近似のままでは描けない。描くには CIE 1931 等色関数の数表が要り、
データの出所とライセンスの確認が先になる。

### 遮音: 側路伝搬の改善案を合成 R'w に効かせた (2026-08-11)

`SoundproofTab`「側路伝搬」ページの改善案 4 項目 (浮き床 / 防振吊金具 /
制振テープ / 弾性分離) は**チェックしても何も起きず**、「▶ 改善後の R' を
再計算」ボタンも無効だった。改善量と対象経路はモックの文言に書いてある
(Ff +8 dB / Fd +6 dB / 柱 +3 dB / 梁 +5 dB) ので、合成則に足すだけで効く。

新規 `src/core/FlankingTransmission` — Qt 非依存の経路合成:

    R'w = −10·log10( Σ_i 10^(−(R_i + ΔR_i)/10) )      (EN 12354-1)

タブに埋め込みで書いていた合成式をここへ移し、改善量 ΔR を経路ごとに足せる
形にした (**表の入力値そのものは書き換えない** — 利用者が打った値は残す)。

梁の弾性分離だけは表に「梁」の経路が無いので、**接合部の経路である Df
(壁→床→壁) に計上する**ことにし、その旨を注記に書いた (解釈を数字の裏に
隠さない)。

画面には改善後の R'w と改善量に加えて、**合成後に最も弱い経路**を出す。
合成は透過率の和なので**最も弱い経路で頭打ちになり**、そこを直さない限り
全体は良くならない — 改善案を選んでも効果が小さいときに、その理由が
そのまま読めるようにした。ボタンは再計算を実行する (チェックの切替でも
即時に再計算される)。

検証は selftest の `flanking` (20 checks 追加)。判定は**合成則の恒等式**:

- 同じ R の経路が N 本なら **R − 10log10(N)** (2 本でちょうど 3.01 dB 悪化)。
- 10 dB 強い経路を足しても **10log10(1.1) = 0.414 dB** しか悪くならない。
- 経路を無限に良くすると、**その経路を外したのと同じ**に漸近する。
- `base_dB` が全改善を切ったときの合成に一致し、gain がその差であること。
- **直接透過が最も弱いときは側路をいくら直しても頭打ち**になり、最も弱い
  経路を直すと初めて大きく効くこと (改善量が 3 dB 以上変わる)。
- 経路ゼロ・全経路無効・非有限な R を「それらしい値」にせず落とすこと。

**経路別 R の予測 (Kij) は未実装のまま** — 要素の R・接合部の形状・振動
低減指数が要る。注記の主語をそこへ絞った。

### 伝送線路: タブ全体を準 TEM の閉形式で実計算にした (2026-08-11)

`TransmissionLineTab` は**タブ全体が設計モック**で、断面の寸法を入れる欄すら
無く、チェックもコンボもどこにも読まれていなかった。棚卸しでは「OpenFEM /
OpenPEEC で解ける」としていたが、**このタブが並べている線路は断面が標準形**
なので、任意断面の数値解を持ち出すのは過剰だった (しかも遅い)。

新規 `src/core/TransmissionLine` — Qt 非依存の準 TEM 閉形式:

| 断面 | 式 | 素性 |
|---|---|---|
| 同軸 | Z₀ = (η₀/2π)ln(b/a)/√εr | **厳密** |
| 平行 2 線 | Z₀ = (η₀/π)arccosh(D/d)/√εr | **厳密** |
| ストリップライン | Z₀ = (η₀/4)·K(k')/K(k)/√εr, k = tanh(πW/2b) | **厚みゼロで厳密** (Cohn 1954 の等角写像) |
| コプレーナ | Z₀ = 30π·K(k')/K(k)/√ε_eff, ε_eff = (εr+1)/2 | **厚みゼロ・基板無限厚で厳密** |
| マイクロストリップ | Hammerstad & Jensen (1980) | 近似 (数値解に 1% 級) |

完全楕円積分の比 K(k)/K(k') は **AGM** で求める — 級数の打ち切りではないので
k → 0 / 1 の端でも桁落ちしない。

損失は誘電損 (準 TEM の一般形。均質線路では α_d = β·tanδ/2 に厳密に戻る) と
導体損 (**同軸だけ厳密**、他は広線路近似。2026-12-25 訂正: 同軸とストリップラインが
2 倍だった。R を Z₀ の式から出す Wheeler の増分インダクタンス則と比べて直した)。**近似である線路はその旨を結果表の
「根拠」列に出す** — 細い線路で過小評価することを隠さない。複素 Z₀ は等価な
単位長 R/L/G/C から Z₀ = √((R+jωL)/(G+jωC)) で出す。S パラメータは一様線路の
標準形で、Touchstone `.s2p` へ 201 点掃引して書き出せる (`io/Touchstone`)。

GUI 側は断面の入力 (種別 + 寸法 + εr/tanδ/σ + 線路長 + 周波数 + 基準
インピーダンス) を新設し、`.ofdx` に追加キー `transmission_line` を足した
(既定値のままならキー自体を書かない)。γ と S パラメータのチェックは結果表に
出す行の取捨として効く。

**無効のまま残したもの** (絶対規則 5 — 理由を書く):
- **抽出手法の選択** — 準 TEM では V/I・電力・静電容量の 3 定義が一致する。
  値が変わらないのに選べるように見せない。差が出るのは非 TEM モード。
- **ポート数 3 以上** — 一様な線路 1 本は本質的に 2 ポート。
- **不連続部の 4 項目** — 等価回路モデル (等価 C/L・結合線路・時間領域畳み込み)。
- 導体厚 t の補正・高次モード・マイクロストリップの分散 ε_eff(f)。

検証は selftest の `tline` (55 checks 追加)。**厳密解が分かっている形状**との
比較が骨格:

- 同軸・平行 2 線が閉形式そのものに一致 (相対 1e-12)。同軸の Z₀ が b/a の比
  だけで決まること。
- **K(k)/K(k') が k = 1/√2 でちょうど 1** (自己補対称) — これを使って
  ストリップラインが厳密に η₀/4、CPW が厳密に 30π になることを判定する。
  (**2026-12-24 訂正**: この点では k = k' なので、ストリップラインの k と k' の
  取り違えを見逃していた。広い線路と細い線路の極限を加えて直した。)
- マイクロストリップは近似式なので**満たすべき性質**で見る: εr = 1 なら
  ε_eff = 1 厳密、ε_eff は (εr+1)/2 と εr の間、W/h に対し Z₀ 単調減少・
  ε_eff 単調増加、非常に広い線路で ε_eff → εr。
- 損失: 均質線路の誘電損が **β·tanδ/2 に厳密一致**、導体損が表皮効果の
  √f、誘電損が f に比例。無損失なら複素 Z₀ の虚部が厳密に 0。
- S パラメータ: 整合線路は無反射で位相が −βℓ、**半波長線路は Z₀ に依らず
  透過**、**1/4 波長変成器が Zin = Z₀²/50** になること、無損失で
  |S11|²+|S21)|² = 1、損失があると 1 未満。
- `.ofdx` のラウンドトリップ、既定値ではキーを書かないこと、キーの無い旧
  ファイルで既定値のままになること、`clear()` で戻ること。

### フォトニック回路: 受光器の雑音収支と、逆向きの誤記の修正 (2026-08-11)

`SchematicTab`「ノイズ・温度効果」を配線しようと中を読んだところ、
**熱光学シフトは以前から `runCircuitSim()` が実際に適用していた**のに、
チェックのラベルが「熱光学シフトを自動適用 **(未実装)**」になっていた。
棚卸しが警告している**逆向きの誤記**そのもの — 動くものを未実装と書けば
利用者はその機能に到達できない。ラベルから「(未実装)」を外した。

本当に配線されていなかったのは**雑音項の 4 チェック**の方だったので、
新規 `src/core/ReceiverNoise` (Qt 非依存) で受光器の雑音収支を実計算にした:

    I    = R·P + I_dark
    shot = 2q·I·B          thermal = 4k·T·B/R_L        RIN = rin·(R·P)²·B
    SNR  = (R·P)² / Σ      NEP = √(Σ/B)/R

**熱雑音の T は絶対温度**なので、上の「温度」欄が**熱光学シフトと熱雑音の
両方**に効く (温度を変えると共振波長も SNR も動く)。受光パワー・感度・
負荷抵抗・帯域・RIN の入力を新設し、光電流・雑音電流 (rms)・SNR・NEP と
**3 項の寄与比**を出す。

**位相雑音だけは無効のまま** — 強度雑音へ換算するには干渉計の遅延とレーザ
線幅が要る。**シミュレーションモードの「時間領域」「混合」も選べないように
した** (素子応答は周波数掃引で解いており、時間領域にはインパルス応答の
畳み込みが要る)。どちらも注記に理由を書いてある。

検証は selftest の `rxnoise` (29 checks 追加)。判定は**定義式そのもの**と、
そこから出る漸近形:

- 各項が 2qIB / 4kTB/R_L / rin(RP)²B に一致すること (相対 1e-12)。
- 熱雑音が**絶対温度に比例**し、**0 ℃ でゼロにならない**こと (摂氏と
  取り違えていないことの確認)、負荷抵抗に反比例すること。
- ショットは光電流に比例・熱は光に依らない・RIN はパワーの 2 乗。
- 帯域 2 倍で全項 2 倍 → **SNR がちょうど 3.01 dB 悪化**。
- 項を外すとちょうどその項だけ抜けること。ショット雑音限界の SNR が
  **R·P/(2qB)** に一致すること。
- 高パワー極限で **SNR が 1/(rin·B) で頭打ち**になり、光を 10 倍にしても
  改善しないこと (この設定では 65 dB)。
- 帯域ゼロ・負荷ゼロ・感度ゼロ・絶対零度以下を落とすこと。全項を外したら
  SNR を出さないこと。

### tidy3d: サブピクセル平均化・DFT 記録・優先度を生成スクリプトへ (2026-08-11)

`Tidy3dTab` のエクスポート設定は**自動 PML だけがスクリプトに届いて**おり、
サブピクセル平均化と DFT 記録、ジョブの優先度はどこにも読まれていなかった。
エクスポータは GUI 側 (`io/Tidy3dExporter`) にあるので、渡すだけで効く。

- **サブピクセル平均化** → `td.Simulation(subpixel=...)`。ただし**tidy3d 自身の
  既定が有効**なので、**外したときだけ `subpixel=False` を書く**。書かないこと
  とライブラリ既定を使うことは意味が同じで、こうすると**既定のスクリプトは
  従来と 1 バイトも変わらない** (絶対規則 2)。
- **DFT 記録** → モニターの種別そのもの。有効なら `td.FieldMonitor`
  (走行中に DFT を取る周波数領域モニター)、外すと `td.FieldTimeMonitor`
  (時間波形をそのまま記録) になり、`freqs=` も付かない。
- **優先度** → プロジェクトへ保存し、**スクリプトには注記として**書き出す。
  このスクリプトは送信までは行わない (`web.Job` を作るところで終わる) ので、
  優先度を渡す先を持たない。注記にもそう書いてある — 渡していないものを
  渡したように見せない。

`.ofdx` の `tidy3d` に追加キー (`subpixel` / `dft_monitors` / `priority`)。
**既定値と違うときだけ書く**ので旧 .ofdx ともバイト一致する。

検証は selftest の `tidy3d-export` (22 checks 追加):

- **既定では `subpixel` の語が 1 度も現れない**こと、周波数領域モニターが
  出ること、優先度の注記が無いこと。**既定値を明示代入してもスクリプトが
  1 バイトも変わらない**こと。
- 外すと `subpixel=False` が `td.Simulation(` の中に入ること。
- DFT を外すと `td.FieldTimeMonitor` へ変わり `td.FieldMonitor` が消え、
  **時間モニターに `freqs=` が付かない**こと。
- 優先度「高」で注記が出て、そこに「送信はしない」と書いてあること。
- **設定を戻すとスクリプトが最初と完全に一致する**こと (状態が残らない)。
- `.ofdx` のラウンドトリップ、既定値では追加キーを書かないこと、キーの無い
  旧ファイルで既定値のままになること。

**ローカル計算との比較機能は未実装のまま** — tidy3d の結果ファイル (クラウドが
返す HDF5) を読む経路が要る。

### 散乱/RCS: バイスタティック RCS と偏波散乱行列を far1d.log から (2026-08-11)

`ScatteringTab` の RCS 節は**単位の選択だけ**が結果表に効いており、モノ /
バイの選択と偏波散乱行列は読まれていなかった。棚卸しは「ofd_post の出力から
算出できる」としていたが、**何をどう読めば RCS になるのか**が要点だったので、
カーネル側の出力仕様を確認して詰めた:

- `post/outputFar1d.c` — far1d.log の単位ラベルは `NFeed ? "[dB]" : "[dBsm]"`。
- `sol/farfield.c` — 給電点が無いとき遠方界係数は `ffctr = k/(E_inc·√(4π))`。
- `sol/outputCross.c` — その係数で `|Eθ|²+|Eφ|²` を取ったものが RCS [m²]。

つまり**平面波入射で給電点が無い問題に限り、far1d.log の [dB] 列はそのまま
dBsm** で、`σ = 10^(dB/10)` で平方メートルに戻る (20log10 ではない — 20 で
割ると 10 倍ずれる)。**給電点がある問題では同じ列が入力電力で正規化された
相対利得**なので、RCS として読んではいけない。この判定を
`em::far1dIsRcs(hasPlanewave, feedCount)` として持たせ、条件を満たさないときは
値を出さずに理由を出す。

- **モノスタティック**のチェック → `<kernel>.log` の後方散乱断面積の表
  (従来からある実計算) の出し分け。
- **バイスタティック**のチェック → far1d.log から面・周波数ごとに
  後方 (入射角に最も近い点) / 最大 / 最大の角度 / 最小を出す。単位は上の
  選択に従う。
- **偏波散乱行列** → far1d.log の E-theta / E-phi 列 (`FarPattern` に追加)
  から、後方方向の co / cross 成分を出す。これは**入射させた偏波の列**なので、
  残る 2 要素には直交偏波でもう 1 回実行が要る — そう明記した。

検証は selftest の `far1d-rcs` (20 checks 追加):

- dBsm ↔ m² の往復と、**20log10 で読むとこの例で 10 倍ずれる**ことを名指しで
  固定 (取り違えの防止)。
- `far1dIsRcs` が平面波のみのときだけ true になること (給電点があれば false、
  平面波が無ければ false)。
- far1d.log の行を実際に読み、**E-theta が 4 列目・E-phi が 6 列目**
  (間の [deg] 列を飛ばす) であること、E-abs 列がそのまま平方メートルに戻る
  こと、最大 / 最小が正しい角度に来ること、−300 dB の交差偏波が実質ゼロに
  なること。
- **列が 6 個に満たない古い出力では偏波成分を空のままにする** (無い値を
  捏造しない)。

### 最適化: トポロジー最適化の密度場パラメータ化 (2026-08-12)

`OptimizeTab` のトポロジー節は「5 × 5 μm × 220nm」という**固定文字列の設計
領域**と、どこにも届かない解像度・フィルタ半径だけだった。棚卸しは「密度場
→ 材料分布は GUI 側で作れる」としていたので、その写像を実装した
(`core/DensityField`、Qt Core のみ):

    ρ --(密度フィルタ 半径 R)--> ρ̃ --(Heaviside 射影 β, η)--> ρ̄ --(閾値)--> 直方体

- **密度フィルタ**は Bruns & Tortorelli の円錐重み `w = max(0, R − d)` を
  行和 1 に正規化したもの。行和が 1 なので**定数場は境界でも厳密に不変**で、
  出力は必ず入力の最小値と最大値の間に入る (最大値原理)。**フィルタ直径 2R が
  最小形状寸法**になる。
- **射影**は Wang, Lazarov & Sigmund (2011) の平滑化 Heaviside。
  ρ = 0 と ρ = 1 は β・η に依らず**厳密に** 0 と 1 のまま (体積の端点が
  ずれない)、β → 0 で恒等写像、β → ∞ で閾値 η の階段関数になる。
- **矩形分解**は貪欲な極大矩形。重なりが無く、面積の合計は閾値以上の画素数に
  厳密に一致する。市松模様は 1 画素の矩形にしかならない (最悪形)。
- **初期密度場**は現在の形状を設計領域へラスタ化して作る。内外判定を持つのは
  直方体 (1)・楕円体 (2)・円柱 (11/12/13) だけなので、三角柱・角錐台・円錐台は
  **数を数えて飛ばし、その旨を画面に出す** (黙って無視しない)。

画面には画素数 = 設計変数の数、画素ピッチ、最小形状寸法、充填率、非離散度
M_nd、フィルタ + 射影後の密度場の図が出る。「密度場を形状へ変換」は設計領域に
完全に入っているユニットを矩形分解の直方体で置き換える。

**最適化の反復そのものは未実装**である。カーネルが感度 ∂FoM/∂ρ を返さないので
随伴法が組めず、画素数ぶん (既定でも 62 500 個) の設計変数を PSO / GA へ渡すのは
現実的ではない — この理由を注記に書いてある。画素数には上限 (250 000) を設け、
超えたときは警告だけ出して回すのではなく**計算そのものを止める** (GUI スレッドが
固まるため)。

検証は selftest の `density` (72 checks 追加):

- 格子: 5 μm を 20 nm で切ると**ちょうど 250 画素** (丸め誤差で 251 にならない)、
  割り切れないときは切り上げてピッチが解像度以下になり、画素が領域を余り無く
  埋めること。
- フィルタ: **定数場が不変**、最大値原理、1 画素が近傍へ滲んで単独では 1 に
  ならないこと、**半径が画素ピッチ未満なら恒等写像**であること。
- 射影: 端点 0 / 1 が厳密、η = 0.5 で中点が 0.5、β → 0 が恒等、β → ∞ が階段、
  単調増加。
- 指標: 二値で M_nd = 0、全部 0.5 で M_nd = 1、M_nd = 4ρ(1−ρ) の要素毎の一致。
- 矩形分解: 全面が 1 個、市松が画素数ぶん、任意の模様で**重なりが無く覆う集合が
  閾値以上の集合に厳密一致**すること。
- 往復: 画素境界に乗る直方体が **形状 → 密度場 → 形状で座標まで厳密に戻る**
  こと、戻したものを再ラスタ化すると同じ密度場になること。
- ラスタ化: 材料 0 は背景、**後のユニットが優先** (本家の重なり規則)、内接
  円柱の面積比が格子を細かくすると π/4 へ収束すること、内外判定を持たない
  形状が skipped として数えられること。

### 光: Raycast 節の追跡設定を実際の追跡へ配線 (2026-08-12)

`OpticalTab` の Raycast 節は「非順次レイトレーサが未実装のため」という注記の
ままだった。**レイトレーサ自体は 2026-08-11 に実装済み** (`optics/
IlluminationTrace`) なので、この注記は逆向きの誤記になっていた。棚卸しが警告
している型なので、注記を消して実際に配線した。

**放射方向のサンプリングを 4 方式に**した (`illum::Sampling`)。**どれも推定量
としては不偏**で、違うのは分散だけ:

- **QMC** (既定) — Halton 列で cos 分布から引く。ランバート光源では cos 分布
  そのものが重要度サンプリングなので全ての光線が等重み Φ/N。**従来の挙動と
  ビット単位で一致**する。
- **ジッタ** — √N × √N の層に分けて層内をずらす。重みは QMC と同じ。
- **一様** — 立体角に一様に引き、重み 2cosθ で cos を補う。素朴な方式で分散が
  最も大きい。**重みが揺らぐので放射光束の総和は Φ の推定値**になる。
- **重要度** — 評価面を見込む円錐 (sin²θ_c = F) の内と外へ光線を**あらかじめ
  配り分ける** (層化)。内へ配る割合を F より大きく (最低でも半分) 取り、重みで
  割り戻す。本数を決め打ちにするので**初期重みの総和は厳密に Φ のまま**で、
  光束収支も閉じたままになる。

あわせて打ち切りを設定可能にした: **最大反射回数** (従来 64 固定)、**最小
エネルギー [dB]** (従来 −90 dB 相当の固定値)、**拡散次数** (非鏡面の散乱回数の
上限、既定は制限なし)。**既定値はすべて従来の挙動と完全に一致**する。

`IlluminationOpts` → 系 の写像は照明タブと光タブで共有する
(`core/IlluminationScene`)。同じ設定から違う系が組み上がらないようにするため
で、理由は I18n キーではなく**識別子**で返し、各タブが自分の接頭辞の文言へ
割り当てる。

**偏波追跡・フレネル係数・分散追跡・光線図出力は理由を添えて無効**にした
(絶対規則 5)。追跡モデルの面は反射率 ρ・透過率 τ のスカラーで屈折率を持たず、
波長も追わず、光線の経路も保存しないため。

検証は selftest の `raysample` (38 checks) と `illumscene` (17 checks):

- **既定オプションが QMC とビット単位で一致**すること (従来の挙動の保存)。
- 4 方式すべてが**解析解 E(0) = Φ/(πD²) を再現**し、方式どうしの差も同じ幅に
  収まること (系統誤差が無い = 不偏)。
- 重要度サンプリングが**同じ光線数で評価面に当たる本数を 10 倍以上に増やす**
  こと (評価面の見込みが sin²θ ≈ 0.0098 の配置で)。
- 層化しても**放射光束が厳密に Φ のまま**で、収支が閉じること。一様方式だけは
  Φ の推定値になり、本数を 100 倍にすると誤差が縮むこと。
- 打ち切り: 回数を絞ると打ち切り本数と吸収が増えて**収支は閉じたまま**、
  反射率 1 の鏡は既定の回数では 1 lm も失わないこと、0 dB 閾値では反射光が
  1 本も出ないこと、**鏡面反射は拡散次数に数えない**こと。
- 共有写像: 実測レイデータ / 実測 BSDF / TIR・導光板・蛍光体が**識別子で理由を
  返す** (無言で 0 にしない)、面モデルの選択が正しく写ること、光線数の上限が
  効くこと、0 を渡すと上限が外れること、不正な焦点距離・開口半径が
  `traceBlocker` と同じ識別子で返ること。

### 電波伝搬: 複数 AP のカバレッジ格子 (2026-08-12)

`ChannelTab` の「基地局/AP の台数」はどこにも読まれておらず、カバレッジ図は
**常に中心 1 局**だった。1 局の図が距離依存を見るためのものだったのに対し、
複数局では**どの局に繋ぐか (最良サーバ)** と**他局が干渉になること**が本題に
なるので、そこを `em/RadioPropagation` に足した:

- `apRing(count, radius, h, eirp)` — count 局を半径 radius の円周上に等間隔で
  置く (1 局は中心)。**等間隔なので配置は回転対称**で、図もその対称性を持つ。
- `coverageMapMulti(...)` — 各点で
  C = max_k P_k / I = Σ_{k≠best} P_k / SINR = C/(I+N) を取る。
  **電力の和は dBm ではなく真値で足す** (dB のまま足すのは誤り)。
  カバー率は閾値以上の点の割合。

画面には配置半径・図に出す量 (受信電力 / SINR)・カバー判定の閾値を足した。
経路損失は 1 局のときと同じ 2 波モデルで、**AP が 1 局のときは従来の図と厳密に
一致する**。

**最良サーバは「最も近い局」ではなく「最も強い局」である。** 2 波モデルには
干渉のヌルがあるので、近い局がヌルに落ちて遠い局の方が強くなる点が実際に出る。
最初に書いた「最寄り = サーバ」の検証はここで落ちた — モデルの主張ではなく
図の見た目についての思い込みだった。selftest には**そうならない点が存在する
こと**を固定してある (「最寄りに直す」変更を防ぐため)。この事実は画面の注記
にも書いた。

検証は selftest の `radio-propagation` へ 26 checks 追加:

- **1 局を中心に置くと従来の `coverageMap` と 1 セルも違わない**こと。
  干渉源が無いので **SINR = C − N** が dB の引き算のまま成り立つこと。
- **同じ場所に N 局を重ねる**と、最良サーバの電力は 1 局と厳密に同じ (最大で
  あって和ではない) で、雑音が無視できる点では **SINR = −10log10(N−1)** が
  厳密に成り立つこと (N = 2, 3, 5)。
- 最良サーバがセルごとに**直接評価の argmax と一致**すること (図が別の式で
  描かれていないことの検査)。
- **局を増やしてもどの点でも受信電力は下がらない** (最大の単調性) こと、
  カバー率も下がらないこと。
- 回転対称な配置が**対称な図**を作ること。
- 閾値を下げ切れば 1.0、上げ切れば 0.0 になること、**EIRP を +10 dB すると
  受信電力もちょうど +10 dB** で、しかし**全局を一緒に上げても SINR はほぼ
  動かない** (干渉も一緒に上がるため) こと。
- AP が 0 局 / 格子が 0 点 / 周波数が 0 のときは**無効な格子を返す** (図を
  描かせない)。

### 最適化: Pareto フロント出力 (2026-08-12)

「Paretoフロント」のチェックはツールチップに「未実装」と書いたまま、どこにも
読まれていなかった。棚卸しは「多目的化 (現在の Optimizer は単一目的)」を残件と
していたが、**掃引の各点の結果 (`SweepResult`) はメモリにあり、`evaluateFom()`
はどの種別でも同じ点に対して呼べる**ので、最適化ループを多目的化しなくても
**同じ 1 回の掃引から 2 つ目の評価量を取れる**。そこを配線した。

新規 `core/ParetoFront` (Qt 非依存):

- `dominates(p, q, maxA, maxB)` — **両目的で以上、かつ少なくとも一方で真に良い**。
  向きは `fomMaximizes()` の値をそのまま渡す (**呼び出し側で符号を書かない**)。
- `front()` — 非劣解の添字。**入力順を保つ** (結果表の行と突き合わせるため)。
  **完全に同じ点どうしは互いに支配しないので、どちらも残す** (掃引で同点が
  出たとき「消えた点は何だったのか」が分からなくなるため)。
- `frontSortedByA()` — 作図用。並べ替えた列では**もう片方が単調**になる
  (これがトレードオフの定義そのもの)。
- `hypervolume()` — 参照点に対する改善面積。フロントの良さを 1 個の数にする。

画面には「第 2 の評価量」のコンボ (Pareto を外しているときは無効)、結果表の
「第 2 の評価量」「非劣解」の列、フロントの図 (`MiniPlot`) と、非劣解の数・
ハイパーボリュームの注記を足した。参照点は**両目的で最も悪い点**にしてある。

検証は selftest の `pareto` (32 checks 追加):

- 支配関係: 自分自身を支配しない、トレードオフの対はどちらも支配しない、
  **片方同値 + もう片方が良ければ支配する**、推移性、**同じ点は互いに支配
  しない**、無効な点は関わらない、最小化は符号の反転と同じ。
- フロント: 1 点がすべてを支配する集合ではフロントが 1 点、**厳密な
  トレードオフ曲線は全点が非劣解**、一般の集合では**フロントの点はどれにも
  支配されず・フロント外の点は必ずフロントの誰かに支配される** (この 2 つが
  定義そのもの)、添字が入力順、無効な点はどれだけ良い値でも入らない、
  同点は 2 つとも残る。
- 並べ替え: 第 1 目的が増えるなら**第 2 目的は必ず減る**。
- ハイパーボリューム: 1 点なら参照点との長方形、参照点より悪い点は寄与 0、
  **支配される点を足しても変わらず、非劣解を足すと必ず増える**、2 点の値が
  手計算 (4 + 4 = 8) と一致、最小化でも同じ面積。
- 向き: 4 つの `FomKind` が自分の向きを持っていること、「反射が小さく利得が
  大きい」点が支配し、「反射は小さいが利得も小さい」点はトレードオフに
  なること。

### 最適化: 制約条件 (対称性・最小製造ルール) を密度場へ (2026-08-12)

「制約条件」の 4 つのチェックは注記ごと「未実装」だった。密度場のパラメータ化
(2026-08-12) ができたので、そのうち**対称性**と**最小製造ルール**は実際に効かせ
られる。`core/DensityField` に足したもの:

- `symmetrize()` — 左右 / 上下 / 4 分割 / 90° 回転の各対称性へ**射影**する
  (鏡像との平均)。平均なので**結果は厳密に対称・2 回かけても 1 回と同じ・
  充填率は厳密に不変**。90° 回転は正方の画素格子でしか定義できないので、
  そうでなければ**何もせずに返し、画面に理由を出す** (黙って別のものにしない)。
- `minRunLength()` — 閾値化した場の行方向・列方向の**連なりの最短長**を実測する。
  材料側と背景側を別に返す (細い線と細い隙間は別の規則)。**端で切れている
  連なりは数えない** (領域の外が分からないため)。

**ここで 1 つ思い込みが落ちた。** 「フィルタ半径 R が最小形状寸法 2R を決める」
という教科書的な言い方をヘッダに書いていたが、**それは保証ではない**。フィルタは
対称なので、閾値 η のまわりで釣り合った模様 — 市松模様が典型 — は半径をいくら
大きくしても**コントラストが縮むだけで閾値をまたがず**、閾値化するとそのまま
市松に戻る。実測すると R = 1.5〜6 画素のどれでも最小連結長は 1 画素のままだった。
ヘッダの記述を「公称値であって保証ではない」に直し、**公称 2R と実測の両方を
画面に出す**ようにした (これが `minRunLength()` を別に持つ理由)。

検証は selftest の `density` へ 45 checks 追加:

- 対称性: 4 種類すべてで**本当に対称になる**こと、**冪等**であること、
  **充填率が厳密に不変**であること、既に対称な場は動かないこと、
  **乱数場は対称と判定されない**こと (判定が何でも true を返していない証拠)、
  90° 回転が非正方格子では何もしないこと。
- 最小連結長: 幅 6 画素の帯が 6 と測れること、**端で切れた連なりは数えない**
  こと、2 本の帯の隙間が背景側の最短として測れること、市松が両相とも 1 画素、
  一様な場には内側の連なりが無いこと。
- **公称 2R が保証でないことの実測**: 半径を上げるとコントラストは必ず縮むが
  0.5 をまたがず、閾値化した市松は**どの半径でも 1 画素のまま**であること、
  充填率が 0.5 のままであること。

### 光: ハイブリッド連携を波動 → 幾何 の橋渡しへ配線 (2026-08-12)

`OpticalTab` の「ハイブリッド連携 / FDTD↔Ray bridge」節は、注記ごと「未実装」
だった。**橋渡しの本体は何か**を詰めると、境界の界分布をそのまま光線束に置き
換えることはできない (回折が落ちる) が、**等価なガウシアンビーム 1 本に落とせば
回折の広がりを保ったまま遠方まで解析的に運べる**。そこを新規
`optics/GaussianBeam` (Qt 非依存) に実装した。

レイリー長 z_R = πw₀²n/λ、ビーム半径 w(z)、波面曲率 R(z)、発散半角 θ = λ/(πw₀n)、
Gouy 位相、ABCD (薄肉レンズ)、ISO 11146 の 2 次モーメントによる界分布からの
ウエスト測定。画面には**幾何光学が使える距離**も出す — w(z) が直線 θz に漸近する
のは z ≫ z_R なので、「直線近似の誤差が 1 % になる z」を閉形式
z = z_R/√((1+tol)²−1) で出して、それより手前は波動側で解くよう促す。

**「モード分解」と伝搬モデルの「BPM」「Physical Optics」は理由を添えて無効**に
した (モード分解には境界の界分布そのものの受け渡しが要り、残り 2 つは別の伝搬
計算が要る)。

検証は selftest の `gaussbeam` (37 checks 追加)。すべて閉形式の恒等式で判定する:

- **w(z_R) = √2 w₀** がちょうど成り立つこと、ウエストで w = w₀ が厳密、前後対称、
  単調に広がること、レイリー長が屈折率に比例すること。
- **ビームパラメータ積 w₀θ = λ/π** が w₀ に依らない不変量であること、遠方で
  w(z) → θz に漸近すること。
- **R(z) が z = z_R で最小になり、その値がちょうど 2z_R** であること (他のどの
  距離でもこれより小さくならないことも確認)、遠方で R → z。
- Gouy 位相が z_R でちょうど π/4、焦点の前後で**合計 π** 回ること。
- 幾何光学の適用距離が定義どおり (その z で直線近似の誤差がちょうど許容値)、
  許容を緩めると手前へ寄ること、**必ずレイリー長より遠い**こと。
- レンズ: 平行光が λf/(πw) に絞られること。ただし**教科書式は f ≪ z_R の極限**で、
  厳密解とのずれが**ちょうど 2 次の補正 f²/(2z_R²)** になること、f/z_R を 1/10 に
  すると ずれが 1/100 になること (2 次の収束) まで判定する。同じレンズを逆向きに
  かけると元のウエストに戻ること。
- 2 次モーメント: 理想ガウシアンから半径が戻ること、幅を 2 倍にすると測定値も
  2 倍、中心がずれても同じ、**強度の代わりに振幅を渡すと √2 倍ずれる**こと
  (取り違えの検出)、そして**裾を切ると必ず小さく出る**こと (D4σ の裾への敏感さ —
  ヘッダにも「窓はビーム径の 3 倍以上」と書いた)。

### 検証: 参照データとの突き合わせ (2026-08-12)

`VerificationTab` の「④ 周波数領域比較」は、比較ソルバの選択がどこにも読まれず、
実行ボタンも無効だった。棚卸しは「比較実行は Runner を呼ぶだけ」としていたが、
**比較ソルバをここから起動するのは各ソルバータブの仕事**で、二重に走らせる意味は
ない。ここが引き受けるべきなのは棚卸しがもう 1 か所で挙げていた
「**共通の観測量への換算**」の方だった。

新規 `core/SeriesCompare` (Qt 非依存) が揃えるのは 3 つ:

- **x 軸** — 参照を線形補間で載せ替える。**外挿はしない** (範囲外は落とす)。
- **単位** — 線形 / 電力 dB (10log10) / 振幅 dB (20log10) を明示的に受け取る。
  **既定値を置かない**のは、10 と 20 の取り違えが値を 2 乗ずらすため
  (far1d.log の dBsm で同じ罠を踏みかけた前例がある)。
- **範囲** — 重なりが 2 点に満たなければ **valid = false** を返して数字を作らない。
  重なりの割合も返し、半分を切ったら画面で警告する。

指標は最大差・RMS 差・**系統差 (bias)**・相対 L2・**相関**。**bias と相関を分けて
見る**のが要点で、「形は合っているが一定量ずれている」(正規化・校正の違い) と
「形そのものが違う」(物理が違う) を区別できる。この読み方も画面に書いた。

比較のもとは `<kernel>.log` の給電点掃引 (周波数 vs 反射 Ref[dB]) — 実行すれば
実際に出る物理量。参照側は **CSV (1 列目 = x、2 列目 = y)** で受け取るので、
ソルバーごとの出力書式に依存せず、実測値や文献値とも同じ手順で比べられる。

検証は selftest の `seriescmp` (34 checks 追加):

- 単位: **20 dB の電力は 100 倍・20 dB の振幅は 10 倍**、**電力 dB を振幅 dB と
  して読むと値がちょうど 2 乗ずれる**こと、往復が厳密に戻ること、0 が −inf で
  丸めた数にならないこと、同じ単位への変換が 1 ビットも動かさないこと。
- 載せ替え: 同じ軸なら**ビット一致の恒等**、**直線は補間で厳密に再現**される
  こと、**範囲外は外挿せず落とす**こと。
- 指標: 自分自身との比較で全指標が厳密に 0・相関が 1、**一定オフセットが
  そのまま bias**・相関は 1 のまま、**定数倍 k で相対 L2 がちょうど |k−1|**、
  符号反転で相関 −1、ぎざぎざ誤差では bias が素直な平均・rms がちょうど
  振幅・相関が 1 を割ること (点数が偶数なら bias だけ厳密に 0)。
- 重なり: 重ならない系列は**拒否する**こと、部分的な重なりが割合で出ること、
  重なった範囲だけで比較されること、1 点の系列は比較できないこと。
- 使い方: **線形と dB を揃えずに比べると大きく食い違い、揃えると厳密に一致する**
  こと。

### 光ソルバ: ソルバ間の数値の突き合わせ (2026-08-12)

`PhotonicsSolversTab` の「全ソルバ実行」は終了状態と生成ファイルまでで、
**数値の突き合わせは未実装**だった。前項で共通の換算 (`core/SeriesCompare`) が
できたので、ここへ載せた。

共通の観測量にできるのは**回折効率 (電力の反射率・透過率)** で、これを出すのは
RCWA と FMM。書式はカーネル側の writer (`OpenRCWA/sol/rcwa_bridge.cpp`) が正で、
`frequency[Hz],lambda[m],R_TE,T_TE,R_TM,T_TM`。読み手を `io/RcwaEfficiency` に
起こした (**列が足りない行・数字でない行は捨てる** — 0 で埋めない)。

全ソルバ実行のあとに出すのは 2 つ:

- **エネルギー保存の検算** — 無損失なら R + T = 1。最悪の |R+T−1| とその周波数を
  出し、カーネル側 CI と同じ 3e-3 を超えたら「次数の打ち切りか層の設定を見直す」
  と促す。
- **RCWA と FMM の突き合わせ** — 共通の周波数軸で R_TE を比べ、最大差・RMS・
  系統差・相関を出す。**FMM は RCWA と同一手法なので一致するのが正しい動作**で、
  そう画面に書いてある (差が出たら設定か実装の問題)。

**FDTD / BPM はこの比較に載せない。** `<kernel>.log` の反射 Ref[dB] は給電点から
見た整合 (ポート反射) で、RCWA の R は平面波の電力反射率 — 定義も規格化も違う。
**並べれば数字は出るが意味が無い**ので、載せない理由を画面に出す方を選んだ。

検証は selftest の `rcwaeff` (14 checks 追加):

- 見出し行を飛ばして 3 行が読めること、**列がカーネルの書き出し順どおり**に
  入ること、**λ×f が光速になる**こと (単位の取り違えの検出)。
- エネルギー誤差が両偏波の最悪値であること、その周波数が返ること、完全に
  保存する表では厳密に 0 になること。
- **列不足・数字でない行・コメント行は捨てる**こと、空ファイル・見出しだけ・
  存在しないファイルが何も返さないこと、空白区切りでも読めること。
- 読んだ表をそのまま `core/SeriesCompare` に載せて、**一様な 1e-4 の差が
  そのまま bias に出る**こと。

### アンテナ特性: 指向性を far2d の全球積分から (2026-08-12)

`AntennaCharTab` は切断面 (far1d) から出せる 5 項目まで配線済みで、**指向性は
「全球積分が要る」ため未実装**としていた。`KernelResultReader::readFar2d` は
(θ, φ) 格子を読めるので、積分そのものを `em/Directivity` に実装した。

    D = 4π U_max / ∮U dΩ,   Ω_A = ∮U dΩ / U_max,   D = 4π / Ω_A

**単位の規約を確認した。** カーネル (`OpenFDTD/post/outputFar2d.c`) は
`e[k] = 20*log10(e[k])` と書くので、far2d.log の E-abs[dB] は**電界振幅**の dB。
放射強度は U ∝ |E|² だから **10^(dB/10)** で線形へ戻す — **10 で割るのは
「電力の dB だから」ではなく「振幅の dB を 2 乗したから」**であり、far1d の
dBsm (中身が √σ なので結果的に同じ式) と理由が違う。

積分は θ ではなく **u = cosθ** で台形則を掛ける。dΩ = du dφ になって重み sinθ が
要らなくなり、**一様なパターンに対して厳密に 4π** を返す (D = 1 が厳密に出る)。
φ = 0 と φ = 360 はカーネルが両方書くが、台形則が端点に半分の重みを与えるので
**重複は自動的に 1 回分**になる。

**指向性はパターンの定数倍に不変**なので、遠方界がどう正規化されていても取り
出せる。逆に**放射効率はここからは出ない** (入力電力と放射電力の比なので形だけ
では決まらない) — 未反映の注記をその理由に書き換えた。

検証は selftest の `directivity` (25 checks 追加):

- 単位: +20 dB の振幅が**強度 100 倍**、3.01 dB が 2 倍。
- **等方性で D = 1 が厳密**に出ること (4×4 の粗い格子でも)、∮dΩ が厳密に 4π、
  D = 4π/Ω_A の定義が実装内で保たれていること。
- **微小ダイポール (U ∝ sin²θ) で D = 1.5**、ピークが θ = 90°。
  **格子を細かくすると誤差が単調に減る**こと (1° 刻みで 1e-4 未満)。
  u が極付近で詰まる非等間隔格子なので**次数をきれいに 2 とは主張しない**
  (実測 5.1e-3 → 6.1e-4 → 3.0e-4 → 7.6e-5)。
- **U ∝ cos²θ で D = 3**。
- **パターンを定数倍しても D が 1 ビットも変わらない**こと (これがあるから
  正規化に依らず出せる)。
- **φ の重複端点を二重に数えていない**こと (U = 1+cosφ で D = 2 になる —
  二重に数えると分母だけ増えて D が小さく出るので検出になる)。
- 半頂角 10° の円錐で Ω_A が閉形式 2π(1−cos10°) に一致すること。ただし
  **不連続な分布は 1 次でしか収束しない** (縁はどんな滑らかな求積でも解像
  できない) ので、刻みを半分にすると誤差も半分になることまで固定した
  (「ずれている = バグ」と読み違えないため)。
- 空のパターン・全ゼロ・個数の食い違いは**拒否する** (0/0 を作らない)。

### tidy3d: ローカル ↔ クラウドの結果差分 (2026-08-12)

`Tidy3dTab` の「ローカル ↔ クラウド比較」節はチェック 3 つとも未配線だった。
このタブは**スクリプトを書き出すだけで送信しない**ので、「ローカル CPU と並列
実行」と「完了時に通知」は**相手がいない** — 理由を添えて無効にした。実装できる
のは「結果差分の自動チェック」で、クラウド側の結果を**ファイルで受け取れば**
成り立つ。

参照 CSV の読み方は検証タブと同じなので、`io/SeriesCsv` へ**抽出して共有**した
(`.claude/rules/gui.md`「タブ間で共有できるヘルパーはコピーせず抽出」)。読み方の
規則は「空行と `#` を飛ばす / 区切りはカンマ・セミコロン・空白 / **数値に読めない
行は捨てる** (見出し行はこれで落ちる) / **x が降順なら昇順へ並べ替える**
(補間が昇順を前提にしている) / 同じ x は落とさない」。

あわせて、実行ログのファイル名を返す `runLogName()` が検証タブの file-local 関数
だったのを **`Runner::runLogName()` へ移した** — どのバイナリがどのログを書くかは
Runner の知識で、タブごとに書く話ではない。

検証は selftest の `seriescsv` (14 checks 追加):

- 見出し・コメント・空行を飛ばすこと、3 種類の区切りが効くこと。
- **数値でない行・列が足りない行を捨てる**こと (0 で埋めない)、2 点未満・空文字列・
  存在しないファイルが無効な系列になること。
- **降順の x を昇順へ並べ替え、y がその x について行く**こと、既に昇順なら
  触らないこと、**同じ x を黙って畳まない**こと。
- 列の選択が効くこと、無い列を指しても何も返さないこと。
- 返した系列が**そのまま `compare()` に載る**こと (共有部分としての目的)。

### 未実装ボタンに「なぜ押せないのか」を持たせた (2026-08-12)

棚卸し (`docs/unwired-inventory.md`) が自分で「次の改善点」と書いていた項目。
`markNotImplemented()` はツールチップが**「未実装」の一言だけ**で、利用者は
「対応予定が無いのか」「自分の操作が足りないのか」を区別できなかった。主語付き
注記 (`unwiredNote`) と同じ問題である。

`markNotImplemented(b, why)` へ理由を必須にし、**76 箇所すべて**に理由を付けた。
ツールチップは「未実装 — <何が足りないのか>」になる。よく使う理由は
`tabhelp::notimpl::` の 11 種類にまとめた:

| キー | 意味 |
|---|---|
| `kFormat` | 書き出す/読み込む外部書式の仕様が確認できていない |
| `kParser` | その書式の読み手 (パーサ) が無い |
| `kKernel` | カーネル側に対応する入力・出力が無い |
| `kData` | 同梱していないデータが要る |
| `kEngine` | その計算を行うエンジンが無い |
| `kAudio` | アプリは音声の入出力を持たない (依存を増やさない方針) |
| `kExternal` | 外部アプリの起動が要る |
| `kControl` | 実行中の中断・再開をソルバー起動側が持たない |
| `kReport` | 報告書の様式が決まっていない |
| `kPlot` | この図を描く実装が無い |
| `kModel` | その物理モデルが実装されていない |

**新しく足すときも必ず理由が要る。** selftest の `notimpl-reason` が
`src/**/*.cpp` を走査して**引数 1 個の呼び出しを検出**し、見つかったファイルと
行番号を出して落ちる (`unwired-subject` と同じ仕組み)。共有理由の文言が
I18n に登録されていること、ツールチップの書式が理由の差し込み口 `%1` を
持っていることも判定する。

検証は selftest の `notimpl-reason` (16 checks 追加)。`ofdx_selftest`
9911 checks / 0 failures、`ctest` 20/20。

### 光: 分散モデルの選択を実際の n(λ) へ (2026-08-12)

`OpticalTab` の「分散モデル」(Drude / Lorentz / Sellmeier) はコンボがどこにも
読まれていなかった。選んだモデルの **n(λ) を実際に描き**、そのモデルで決まって
いる値 (静的誘電率・共鳴での虚部・群屈折率・長波長極限) を数字で出すようにした。

新規 `optics/DispersionModels` に入れたのは **Lorentz と Sellmeier だけ**である。
**Drude は既にある** (`optics/PlasmaDispersion::drudePermittivity`) ので呼ぶだけ
にした — 同じ物理の実装を 2 つ持つと必ず食い違う。

- **Lorentz** ε(ω) = ε∞ + Δε·ω₀²/(ω₀²−ω²−iγω)。時間因子 exp(−iωt) なので
  **損失は正の虚部**。
- **Sellmeier** n²(λ) = 1 + ΣBᵢλ²/(λ²−Cᵢ)。**吸収を持たない透明域の式**なので、
  吸収帯では使えないことを画面に書いた。dn/dλ は**解析微分**で出す (数値差分に
  頼らない)。群屈折率 n_g = n − λ dn/dλ。
- 換算 ε → n+ik は k ≥ 0 の枝を採る (時間因子の規約と揃える)。

係数は「モデルの形を見るための代表値」で、**材料ごとの実測値は材料タブ
(`MaterialDispersion`) の担当**である — 注記にそう書いた。

検証は selftest の `dispmodel` (31 checks 追加):

- Lorentz: **ε(0) = ε∞ + Δε が厳密**、ε(∞) → ε∞、**共鳴で Re ε = ε∞ ちょうど・
  Im ε = Δε ω₀/γ ちょうど**、全周波数で**虚部が正** (損失の符号規約)、γ = 0 で
  虚部が厳密に 0、共鳴の下で ε が上がり上で下がること。
- Sellmeier: C = 0 の項は**波長に依らず n² = 1 + B**、その傾きが厳密に 0 で
  群屈折率が位相屈折率に一致すること。BK7 の公表係数で **d 線の n がカタログ値
  1.5168 と一致**、可視域で正常分散、**解析微分が中心差分と一致**、群屈折率が
  位相屈折率より大きいこと、**長波長極限が √(1+ΣB) に厳密一致**。極そのもの・
  非正の波長・n² < 0 では**値を返さない** (虚数を実数として返さない)。
- 換算: ε = 4 → n = 2 が厳密、ε = −1 → 純虚数、**n² = ε の往復**、損失のある ε で
  k > 0。
- Drude: 既存実装が閉形式と一致すること、無損失で **Re ε = 0 が ω = ωp/√ε∞** に
  来ること (二重実装をしていないことの確認も兼ねる)。

### 水中音響: 送波器の指向パターンを BELLHOP の .sbp へ (2026-08-12)

`UnderwaterTab` の「指向性」「ビーム幅」は射出角の扇 (ALPHA1,2) を ±幅/2 で
切るだけで、**ビーム内は一様**だった。扇で切るのは指向性の模擬としては粗く、
主ローブの外が完全に消えてしまう。BELLHOP は音源ビームパターンファイル
(.sbp) を読めるので、そこへ角度ごとの相対レベルを渡すようにした。

**書式は bellhopcxx (bellhopcuda) の読み手のソースで確認した**:

- `src/module/sbp.hpp` — 1 行目に点数、以降「角度 [deg] レベル [dB]」。
  角度は単調でなければ実行時エラー。`RunType[2] == '*'` のときだけ読む。
- **dB は `10^(dB/20)` で振幅に戻される** (`Preprocess`)。印字の見出しは
  Power (dB) だが**振幅の dB** である。半値点は振幅 1/√2 = 強度 1/2 で
  どちらも −3.01 dB になるので、「−3 dB 幅」の指定はそのまま通る。
- `src/trace.hpp` — 表の間は**振幅で線形補間**される。主ローブが数点しか
  無いと形が三角形に潰れるので、刻みは半値全幅の 1/8 以下にした。
- `src/util/ldio.hpp` — `Read(char*, 7)` が空白詰めするので、RunType を
  3 文字 (`'CG*'`) にしても 4 文字目以降は従来と同じ既定値になる。

新規 `core/SourceDirectivity` は**厳密な閉形式を 2 つ**持つ。開口の遠方界は
開口面の空間フーリエ変換なので、角度ではなく **sinθ の関数**として書いた。

- **ガウス開口** b = exp(−(ln2/2)·t²), t = sinθ/sin(θ₃/2) — ガウスのフーリエ
  変換はガウスなので**これは近似ではない**。サイドローブを持たない。
- **一様励振の直線開口** b = |sin(x)/x|, x = x₃·t — 第 1 ヌルは x = π、
  第 1 サイドローブは tan x = x の根。**根は記憶した数値を書かず二分法で
  その場で解く**。

`sbpPattern` を入れたときだけ .sbp を書き、そのとき**射出角の扇は絞らない**
(パターンが重み付けを持つため)。既定は無効で、**.env は従来とバイト一致**する。
サイドカーの `underwater.beam` も既定のままなら新しいキーを書かない。

~~**円形ピストン (Airy / 2J₁(u)/u) は入れていない。** J₁ が要り、狭いビーム
(θ₃ = 1°) では引数が u ≒ 185 まで伸びて級数展開が桁落ちし、C++17 の
`std::cyl_bessel_j` は MSVC に無い。特殊関数を自前で持ち込むより、厳密に
書ける 2 形に絞った (棚卸しにもそう記録した)。~~ → 2026-12-26 に `core/Bessel` を足して
円形ピストンを入れた (下の「水中音響: 円形ピストンの指向性」)。

検証は selftest の `sbp` (52 checks 追加):

- 二分法で解いた根が**定義式を満たす** (sin x/x = 1/√2、tan x = x)。そこから
  出る第 1 サイドローブが**一様開口の −13.26 dB** になること。
- 正規化: 5 通りの幅・両方の形で **b(0) = 1 が厳密**、**b(±θ₃/2) = 1/√2 が厳密**。
- 偶関数であること、主ローブ内で単調減少すること。
- ガウス: **ln b が sin²θ に厳密比例** (係数まで一致)、ヌルを持たないこと。
- 直線開口: **第 1 ヌルが sinθ = (π/x₃)·sin(θ₃/2) ちょうど**でそこで振幅 0、
  サイドローブのピーク高さが閉形式と一致、幅が広いとヌルが可視域から出ること。
- 等価幅: ガウスは可視域の数値積分と一致。**直線開口は裾が 1/y² でしか落ちない
  ので可視域だけでは足りない** — 相対的な欠損が**幅に比例して半分ずつ減る**
  こと、その絶対値が裾の式 sin²(θ₃/2)/x₃² で説明できること (5% 以内) を判定
  する。閉形式は幅 → 0 の極限であって、可視域の値ではない。
- 配線: 既定では .sbp を書かず RunType が 2 文字のまま、指向性だけでは従来
  どおり扇が絞られること、有効化で扇が絞られなくなり `'CG*'` と表が出ること、
  表の点数と行数・中央行が軸 0 dB・範囲が ±90° を含むこと、**無効に戻すと
  .env がバイト一致で戻ること**。

`ofdx_selftest` 9994 checks / 0 failures、`ctest` 20/20。

### 水中音響: TL 断面を 3D シーンへ重ねる (2026-08-12)

BELLHOP の解 (伝搬損失 TL) は水中音響タブの小窓と結果ペインの 2D 断面には
出ていたが、3D シーンには何も出ていなかった。**BELLHOP の解は距離 × 深度の
鉛直面そのもの**なので、`Viewport3D::setResultSlice()` (これまで FDTD の
HDF5 断面だけが使っていた「3 次元空間内の 1 平面」の仕組み) にそのまま載る。

- **`io/TlSlice`** (新規) が座標と値の対応づけだけを持つ。ウィジェットを
  include しないので selftest から直接判定できる。
  - x = 受波器距離 [m]、**y = 0** (2D 解に横の広がりは無い。面として描き、
    厚みを持たせない)、z = 深度を**下向き負** (海面 z = 0)。
  - `ShdField` の行 0 は海面側、`setResultSlice` の行 0 は「第 2 軸の +側」。
    第 2 軸は z で海面が最大なので**そのまま一致する** (反転しない)。
  - 値は **TL をそのまま渡さない**。TL は小さいほど大きい音で、ウィジェットは
    絶対値を最大で正規化して塗るので、そのままだと遠方が赤くなって裏返る。
    基準 (有効値の最大 = 最も静かな点) からの差へ直して渡す。
  - **レイの届かない格子 (`kNoField`) は NaN** にする。ウィジェットは有限でない
    値を透明にするので、下の海底が透ける。0 を入れて「無音」と塗るのは誤り。

- **`Viewport3D`** に海を描く。水中音響ドメインではシーンの範囲を .ofd の
  メッシュではなく**海** (距離 × 水深) から取り、海面・海底地形 (断面が無ければ
  平坦)・音源を同じ y = 0 の面の上に描く。ドメインへ入ったときだけ視点を
  z が画面縦になる向きへ倒す (斜めから見ると面が線にしか見えないため)。

- **深さの規則は `BellhopIO::bottomDepth()` / `sourceDepth()` に集約した。**
  以前は `envText()` の中だけにあり、3D 側で数え直すと**画面と .env が違う
  深さになる**。selftest が「純関数の値」と「実際に書かれた .env の RD 行」の
  一致を判定する。

**見た目について。** 50 km × 3 km の海は実際に平べったく、真横から見ると
細い帯になる。**縦方向の誇張は入れていない** — 断りなく縦に伸ばすと縮尺の
嘘になるため。読みやすい比率の TL 図は水中音響タブと 2D 断面にある。
**2026-08-12 追記: 縦倍率を選べるようにした。** ツールバーの「深さ ×」
(1 / 2 / 5 / 10 / 20 / 50。水中音響ドメインでのみ出る) が深さ方向だけを
引き伸ばす。**1 以外のときは「深さ方向 N 倍で表示しています (縮尺は等方では
ありません)」を画面に必ず出す** — 断りなく縦に伸ばした図は縮尺の嘘になる。
表示だけの操作子で、モデルにも .ofd/.ofdx にもカーネル入力にも触らない
(ドメインを離れると 1 に戻す)。倍率は海面・海底地形・音源・TL 断面のすべてに
同じように掛かる (`Viewport3D::zView()` 1 か所を通す)。

**3D の解そのものは別件。** bellhopcxx には BELLHOP3D があるので原理的には
可能だが、方位角の扇・2 次元地形 (.ati/.bty)・(x,y,z) の受波器グリッド・
3D の .shd 読み手が要る。ここで入れたのは**表示**であって 3D ソルバーではない
(棚卸しにもそう記録した)。

検証は selftest の `tlslice` (29 checks 追加): 面の置き方 (y = 0・x が距離・
z が下向き負・行 0 が海面)、値の向き (最も大きい音が最大値になること、遠方ほど
小さくなること)、届かない格子が NaN で基準に入らないこと、描けないもの
(無効な断面・幅ゼロ・一様な場・全て未到達) を描かないこと、そして
**3D シーンの深さが .env の RD 行と一致すること** (SSP 無し・SSP あり・
地形の方が深い の 3 通りと、音源深度の自動/明示/底より下)。

`ofdx_selftest` 10023 checks / 0 failures、`ctest` 20/20。

### 光 RCWA: 2D 格子・損失・分散・回折次数を orcwa へ (2026-11-01)

これまで GUI は `rcwa = <Nx> <Λx>` と `rcwalayer = <ε1> <ε2> <f> <厚さ>` だけを
書き、**Ny / Λy は「カーネル側に対応するキーが無い」ため無視**していた。
OpenRCWA 側 (PR #22) が `.ofd` 経路で 2D 格子・複素誘電率・Lorentz 分散・回折次数
ごとの効率に対応したので、GUI から渡せるようにした。キー書式はカーネルの
`OpenRCWA/sol/input_data.c` が正:

```
rcwa           = <Nx> <Λx[m]> [<Ny> <Λy[m]>]
rcwalayer      = <ε1'> <ε2'> <f> <厚さ[m]> [<ε1''> <ε2''> [<fy>]]
rcwadispersion = <層(1..)> <材質(1|2)> <ε∞> <ae> <be> <ce>   [rad/s]
```

- **モデル** (`core/Project.h`): `RcwaLayer` に `eps1i` / `eps2i` (損失 = 正) と
  `fill_y` (y 方向のフィル率、既定 1 = 1D 線格子)、`OpticalOpts` に `rcwa2d`
  (既定 false) と `rcwaPoles` (`RcwaPole`: 層・材質・ε∞・ae/be/ce [rad/s])。
- **書き出し** (`io/OfdIO`): `rcwa2d` か `fy < 1` の層があるときだけ `Ny Λy` を書く
  (`rcwaNeeds2D`)。GUI の既定は `rcwaNy = 11` なので、**無条件に書くと既存の
  プロジェクトがすべて 2D (次数 23 倍) になる** — これを避けるためのゲート。
  虚部は 0 でなければ組で、`fy` は 1 でなければ虚部の後に書く。分散極は層の後に
  `rcwadispersion` 行で書く。**既定値のままなら出力は従来と 1 バイトも変わらない**。
  FMM は x / y とも `fmmHarmonics`。
- **妥当性**: 実部が負の金属は**虚部 > 0 (損失あり) のときだけ**有効
  (カーネルは無損失の負誘電率も受けるが、GUI の既存規則「ε > 0」を崩さない
  最小の緩和)。極は層番号 1..層数・材質 1/2・be ≥ 0・ce ≥ 0。不正な極が 1 つでも
  あれば層が不正なときと同じく RCWA 行を丸ごと書かない (`isValidRcwaConfig`。
  実行前ゲート・エンジン選択も同じ関数)。
- **.ofdx**: `layer_list` の各層に `eps1i` / `eps2i` / `fill_y`、`rcwa` に
  `two_d` / `dispersion` を**既定値でないときだけ**追加 (旧ファイルとバイト一致)。
- **UI** (`OpticalTab`): 層テーブルに ε1'' / ε2'' / fy 列、「2D 格子 (Ny / Λy を
  使う)」チェック、分散材料 (Lorentz 極) のテーブル。`fy < 1` なのに 2D が
  オフなら「2D として書き出す」ことを知らせる (止めはしない)。説明文の
  「orcwa は 1D なので Ny / Λy は無視」「0 < f < 1 が必要」は事実でなくなったので
  書き換えた (カーネルは f = 0 / 1 の一様層も受け付けるようになった)。
- **回折次数** (`io/RcwaEfficiency`): カーネルの `rcwa_orders.csv`
  (`frequency[Hz],lambda[m],pol,m,n,R,T`、伝搬する次数だけ) を `rcwa::readOrders`
  で読む。全ソルバ実行の突き合わせ欄に、伝搬次数の数・0 次以外で最大の次数・
  **次数の和と合計 (rcwa_efficiency.csv) のずれ**を出す。

検証 (selftest 11258 → 11544 checks (+286)、`OFDX_ORCWA_BIN` があればさらに +9):

- `rcwa-ext`: 妥当性 (損失金属は有効・利得は無効・fy 範囲・極の各条件)、既定値で
  出力不変、虚部の組と fy の位置、`fy < 1` / `rcwa2d` / FMM での 2D 行、分散行と
  不正な極での出力不変、拡張キー入り `.ofd` の読み込み → 再シリアライズ、`.ofdx` の
  往復・既定値でキーを書かないこと・旧ファイルで既定値になること。
- `rcwaord`: 列の順序、次数の和 = 合計、和のずれの検出、最大次数、壊れた行を捨てる
  こと、存在しないファイル。
- `orcwa_integration` (実カーネル): GUI モデルで組んだ 2D 正方形柱が
  **TE = TM・R + T = 1・次数の和 = 合計**、Drude 薄膜 (分散) が R + T < 1。

### 光 RCWA: 入射角 θ, φ を orcwa へ (2026-11-01)

RCWA ページの「入射波 (θ, φ, ψ)」は**計算に反映されない入力**だった
(`unwired-inventory.md` の区分 B、理由「orcwa の入力キーに無い」)。実際には
orcwa は `.ofd` 経路でも斜め入射を解けて、角度を `planewave = θ φ pol` の θ φ から
取っていた。ただし **`planewave` は FDTD の平面波と同じ行で、θ の意味が違う**:

| | θ の意味 | 入射側の横波数 | 既定 |
|---|---|---|---|
| FDTD (`setup_planewave`) | 波が**来る**方向の球座標 | −k·sinθ·(cosφ, sinφ) | θ = 90° (`PlaneWave`) |
| RCWA (`rcwa_bridge.cpp`) | 法線からの入射角 (−90 < θ < 90) | +k0·n·sinθ·(cosφ, sinφ) | 0 |

このため、**波源タブで平面波を有効にしたまま RCWA を選ぶと、既定の θ = 90° で
orcwa が「theta must be within (-90, 90)」で止まっていた**。RCWA の角度を
`planewave` に書けば FDTD の平面波 (波源タブ・散乱タブで共有) を書き換えることに
なる。そこで OpenRCWA 側に RCWA 専用のキー `rcwaincidence = <θ> <φ>`
(`planewave` より優先、OpenRCWA#23) を足し、GUI は FDTD の `planewave` に触れずに
これを書く。

- **モデル** (`core/Project.h`): `OpticalOpts::rcwaTheta_deg` / `rcwaPhi_deg`
  (既定 0 / 0 = 法線入射)。`isValidRcwaIncidence` (有限値、−90 < θ < 90) と
  `rcwaWritesIncidence` (行を書く条件)。
- **書き出し** (`io/OfdIO`): RCWA 行を書くとき (`rcwaOut`) に、角度が既定以外
  **または FDTD の平面波が有効なとき**だけ `rcwaincidence` を書く。後者は
  `rcwaincidence = 0 0` を明示して、orcwa が planewave の θ (FDTD の意味) を
  拾わないようにするため。**既定 (法線入射・平面波無効) の出力は 1 バイトも
  変わらない**。平面波が有効な RCWA 入力だけは 1 行増える — この組合せは θ が
  範囲外なら orcwa が止まり、範囲内でも FDTD の角度を RCWA の角度として
  読み違えていた (画面の RCWA ページは θ = 0 を表示していた) ので、意図して
  変える。FMM は RCWA と同じ orcwa なので同じ角度を書く。
- **読み込み**: `rcwaincidence` は RCWA の角度へ入り、`planewave` は従来どおり
  FDTD の平面波へ入る (互いに混ざらない)。**.ofdx**: `rcwa.incidence`
  (`theta_deg` / `phi_deg`) を既定以外のときだけ書く。
- **画面**: θ / φ を配線し、FDTD の平面波とは別の設定であること・ψ は未対応
  (orcwa は TE / TM の両方を出す) を注記。θ が範囲外なら警告を出し、計算開始を
  止める (`run_rcwa_inc_err`、層スタックが不正なときと同じ扱い)。未配線の注記から
  θ / φ を外した (ψ・Truncation 法・TE/TM・出力チェックは引き続き未配線)。

検証 (selftest 11544 → 11696 checks (+152)、`OFDX_ORCWA_BIN` があればさらに +13):

- `rcwa-inc`: 妥当性 (±90 は無効、NaN / ∞ は無効)、書く条件の真理値表、既定値で
  出力不変、`rcwaincidence = 30 20` が層の後に出て planewave は出ないこと、
  読み戻しで値・FDTD 平面波が無効のまま・未知行に落ちないこと・バイト一致、
  平面波が有効なら `rcwaincidence = 0 0` を明示して planewave 行と FDTD の
  モデルは変えないこと、FDTD ソルバー / 不正な層では書かないこと、FMM でも
  書くこと、.ofdx のキーの有無・往復・旧ファイル。`compareProjects` に角度を追加
  したので既存のラウンドトリップ検査すべてで角度の往復も見る (増分の大半)。
- `orcwa_integration` (実カーネル): FDTD の平面波を有効 (θ = 90°) にしたまま
  RCWA の θ = 40°, φ = 30° を空気 / ガラス界面で解き、カーネルが止まらないこと、
  ログに角度が届くこと、**Fresnel 係数と 1e-6 以内**、R + T = 1。

### 光 RCWA: 円・楕円の層 (柱・穴) を orcwa へ (2026-12-19)

これまで `.ofd` 経路の RCWA 層は「1 周期に ε1 の矩形 1 つ」(`fill` / `fill_y`)
しか書けず、**円柱の柱・穴のフォトニック結晶やメタサーフェスは GUI から解けな
かった** (`.orcwa` + `orcwa_rcwa` 専用)。OpenRCWA 側 (PR #24) が `.ofd` 経路に
円・楕円のキーを足したので、GUI から渡せるようにした。キー書式はカーネルの
`OpenRCWA/sol/input_data.c` が正:

```
rcwashape  = <層(2..N−1)> circle  <cx[m]> <cy[m]> <r[m]>
rcwashape  = <層(2..N−1)> ellipse <cx[m]> <cy[m]> <rx[m]> <ry[m]>
rcwaraster = <n>     # 形状の層の格子の 1 軸のセル数 (4..1024、既定 64)
```

形状を持つ層は**形状の和集合の内側が ε1・外側が ε2** (その層の f / fy は使わない)。
形状は周期で折り返す (中心が端の円は隣の周期にも出る) ので、六方格子は
Λy = √3·Λx の長方形セルの中心と角に円を置けば書ける。カーネルは境界のセルを
形状が占める面積の割合で ε1 と ε2 を混ぜる (階段近似より Fourier 係数の収束が速い)。

- **モデル** (`core/Project.h`): `RcwaShape` (層・円/楕円・中心・半径 [nm])、
  `OpticalOpts::rcwaShapes` (既定は空) と `rcwaRaster` (既定 64)。妥当性は
  カーネルと同じ条件で `isValidRcwaShape` (層 2..N−1 — 先頭/末尾の半無限層は不可、
  有限値、0 < rx ≤ Λx、0 < ry ≤ Λy) と `isValidRcwaRaster` (4..1024)。
  層・分散極・形状・raster をまとめた `isValidRcwaOptions` を、.ofd 書き出し・
  実行前ゲート・エンジン選択・Runner の 4 か所で使う (以前の
  `isValidRcwaConfig(layers, poles)` を置き換え。不正な形状があれば層が不正な
  ときと同じく RCWA 行を丸ごと書かず、計算も開始しない)。
- **書き出し** (`io/OfdIO`): 形状は層・分散・入射角の後に `rcwashape` 行で書き、
  形状があれば 2D 格子 (`Ny Λy`) にする (`rcwaNeeds2D(const OpticalOpts&)`)。
  `rcwaraster` は 64 以外のときだけ書く。**形状が無く raster が 64 なら出力は
  従来と 1 バイトも変わらない**。FMM も同じ orcwa なので同じ行を書く。
- **読み込み**: 形状名・値の数がカーネルの書式に合わない `rcwashape` 行は
  未知の行として逐語保全する (黙って捨てない)。**.ofdx**: `rcwa.shapes`
  (`layer` / `type` = circle|ellipse / `cx_nm` / `cy_nm` / `rx_nm`、楕円だけ `ry_nm`)
  と `rcwa.raster` を既定以外のときだけ書く。
- **UI** (`OpticalTab`): 「円・楕円の層 (柱・穴)」節 — 層 / 中心 x / 中心 y /
  半径 / ry (空欄 = 円) のテーブル、追加 / 削除、「形状の格子」。不正な行は赤字で
  警告し、2D がオフなら「2D として書き出す」ことを知らせる。層構造タブ
  (`PhotonicsSolversTab`) の層表は形状を持つ層を「円・楕円 N 個 (内 / 外の εr)」と
  示す。

検証 (selftest 11696 → 11993 checks (+297)、`OFDX_ORCWA_BIN` があればさらに +21):

- `rcwa-shape`: 妥当性 (半無限層・層 0・2 層スタック・半径 0 / 負 / 周期超え、
  円は小さい方の周期まで、中心は周期外でも可、NaN、楕円の rx / ry、円は ry を
  見ない、raster 4 / 1024 / 3 / 1025)、既定で出力不変 (1D のまま・raster 64 は
  書かない)、円・楕円の行が m 単位で書かれ 2D になること、読み戻しで nm の値・
  未知行に落ちないこと・バイト一致、FMM、不正な形状 / raster / 層を削って
  形状が末尾に来たときに RCWA を書かないこと、知らない形状名の行の逐語保全、
  .ofdx のキーの有無・往復・旧ファイル。`compareProjects` に形状と raster を
  追加したので既存のラウンドトリップ検査すべてで往復も見る。
- `orcwa_integration` (実カーネル): GUI モデルで組んだ正方格子の中心の円柱が
  **法線入射で TE = TM (1e-6)・R + T = 1**、角に置いた円 (周期で 4 つに割れる) が
  中心の円と一致、楕円柱が **TE ≠ TM (複屈折) で R + T = 1**。
- 光タブのモード別節 (メタサーフェスのナノ構造・PhC の格子 / r/a) は .ofdx に
  保存されるだけで、この形状テーブルとは連動しない (`unwired-inventory.md`)。
  → PhC は下の節で配線した。

### 光 RCWA: PhC の格子から円・楕円の表を作る (2026-12-19)

光タブの PhC 節 (格子タイプ・格子定数 a・穴半径 r/a) は .ofdx に保存されるだけ
だった。RCWA は長方形の周期しか持たないので、格子を**長方形セルと円**に直して
「円・楕円の層」の表へ反映するボタンを PhC 節に置いた。**自動同期はしない**
(ボタンを押したときだけ書き換える。PhC の値を変えただけでは .ofd は 1 バイトも
変わらない)。

| 格子 | セル Λx × Λy | 円 (中心) | 最近接 / 配位 |
|---|---|---|---|
| 正方 | a × a | (a/2, a/2) | a / 4 |
| 三角 | a × √3a | (0, 0), (a/2, √3a/2) | a / 6 |
| ハニカム | a × √3a | 三角格子の各点から ±y に d/2 (d = a/√3) の 2 点 → 4 つ | a/√3 / 3 |

半径はすべて r = (r/a)·a。中心はセル内 [0, Λ) に置く (ハニカムの (0, −d/2) は
(0, Λy − d/2) に折り返す。カーネルは周期で折り返すので結果は同じ)。

- **モデル** (`core/Project.h`): 純関数 `rcwaLatticeCell(lattice, a, r/a, layer, &cell)`
  (a > 0、0 < r/a ≤ 1 — カーネルの r ≤ 周期 — を満たさなければ false で出力を
  変えない) と、`OpticalOpts` の PhC の値から反映する `applyRcwaLattice(o, layer)`。
  反映は周期 Λx / Λy と 2D フラグを設定し、**対象層の形状だけ**置き換える
  (他の層の形状、層の誘電率、次数 Nx / Ny は変えない)。戻り値 1 = 格子の値が不正、
  2 = 層が 2..N−1 でない — どちらも何も変えない。
- **UI** (`OpticalTab` の PhC 節): 「RCWA の対象層」(既定 2) と「RCWA の円・楕円表へ
  反映」ボタン、変換の説明 (円の内側 = 層の ε1、外側 = ε2。空気穴なら ε1 = 1、
  ε2 = 母材)、結果の表示 (「層 2 に円 2 個 (Λx = 300 nm, Λy = 519.615 nm) を反映
  しました」/ 不正なら赤字で理由)。押した時点で編集中の a・r/a を取り込んでから変換する。
- メタサーフェス節は半径の入力が無く、十字は orcwa の `.ofd` 経路に形状が無いので
  対象外 (`unwired-inventory.md`)。

検証 (selftest 11993 → 12033 checks (+40)、`OFDX_ORCWA_BIN` があればさらに +26):

- `rcwa-lattice`: 正方・三角・ハニカムのセルの大きさと円の数、**周期像を含めた
  最近接距離と配位数** (正方 a / 4、三角 a / 6、ハニカム a/√3 / 3 — ハニカムは
  4 つの円すべてで 3 配位)、充填率 (π(r/a)²、2π(r/a)²/√3、4π(r/a)²/√3)、円が
  セル内にあり半径 = (r/a)·a、不正値 (a ≤ 0、r/a = 0 / > 1、NaN、∞、未知の格子、
  出力先 null — 出力を変えない、r/a = 1 は可)、反映で周期と 2D が設定され対象層
  だけ置き換わり他の層の形状が残ること・2 回押しても増えないこと・結果が
  `isValidRcwaOptions` を満たすこと・`rcwashape` 行の数、範囲外の層 / 2 層スタック /
  不正な格子で何も変わらないこと、PhC の値だけでは .ofd が変わらないこと。
- `orcwa_integration` (実カーネル): PhC 節の三角格子 (空気穴、a = 300 nm、
  r/a = 0.3、ε = 4 のスラブ 200 nm) を反映して解くと、カーネルのログに円 2 つが
  届き、**R + T = 1 (1e-6)**、六回対称なので**法線入射で TE ≈ TM** (実測 7.5e-5。
  中心の円が欠けた長方形格子だと 6.6e-2 になるので 1e-3 で判定)。
- UI はオフスクリーンで、編集中の a が取り込まれること、状態表示、範囲外の層で
  赤字になり形状が変わらないことを確認 (一時的な検査プログラム。コミットしない)。

### 光 RCWA: 矩形の形状とメタサーフェスの単位セル (2026-12-22)

OpenRCWA (PR #25) が `.ofd` の `rcwashape` に矩形を足したので、メタサーフェス節
(柱 / 穴 / 十字) も PhC 節と同じくボタンで RCWA の形状表へ反映できるようにした:

```
rcwashape = <層(2..N−1)> rect <cx[m]> <cy[m]> <wx[m]> <wy[m]>   # wx, wy は全幅
```

- **モデル**: `RcwaShape::rect` (true なら `rx_nm` / `ry_nm` は半径ではなく**全幅**)。
  `.ofdx` は `type: "rect"`。寸法は `metaDiameter_nm` (柱 / 穴の直径、既定 200)、
  `metaCrossL_nm` / `metaCrossW_nm` (十字の腕の長さ / 幅、既定 300 / 100) で、
  **既定から変えたときだけ** `.ofdx` に書く (`metasurface.diameter_nm` /
  `cross_length_nm` / `cross_width_nm`)。
- **単位セル** (`rcwaMetaCell`): 周期 p の正方格子の中心に、柱・穴は円 1 つ、十字は
  矩形 2 つ (L × W と W × L)。`0 < D ≤ p`、`0 < W ≤ L ≤ p`。`applyRcwaMetasurface` が
  変える範囲は `applyRcwaLattice` と同じ (周期・2D フラグ・対象層の形状だけ)。
- **柱と穴は形状としては同じ円**で、違いは層の ε1 / ε2 の大小だけ。反映しても誘電率は
  変えず、選んだ構造と逆なら赤字で知らせる (`rcwaMetaContrastOk`。分散を与えた層は
  静的な値を使わないので判定しない)。
- **UI**: 形状の表に「種類」列 (円・楕円 / 矩形) を追加。矩形で ry / wy を空欄にすると
  正方形。メタサーフェス節は選んだ形で使う寸法だけ有効になる。
- 位相設計 (等位相 / 偏向 / 渦光) は反映しない (画面にも明記。`unwired-inventory.md`)。

検証 (selftest 12033 → 12121 checks (+88)、`OFDX_ORCWA_BIN` があればさらに +32):

- `rcwa-meta`: 矩形の範囲、`.ofd` のバイト往復と `.ofdx` の往復、単位セルの形、不正な
  寸法、対象層だけの置換、誘電率を変えないこと、ε の食い違いの判定、既定の寸法で
  `.ofdx` にキーが増えないこと、寸法だけでは `.ofd` が変わらないこと。
- `orcwa_integration` (実カーネル): 十字は法線入射で TE = TM と R + T = 1 (いずれも
  1e-6)。腕 1 本だけにすると TE ≠ TM (> 1e-3) なので、和集合が効いていることも分かる。

### 光 RCWA: メタサーフェスの位相ライブラリ (2026-12-22)

OpenRCWA (PR #26) が次数ごとの複素電場振幅 `rcwa_amplitudes.csv` を出すようになった
ので、メタサーフェス節で単位セルの寸法を振り、寸法 → 0 次透過率・透過位相の表、
グラフ、CSV を作れるようにした。

- **掃引** (`SweepKind::MetaSize`): 円の直径か十字の腕の長さ (幅は固定) を振り、
  `applyRcwaMetasurface` で対象層へ反映して orcwa を 1 点ずつ走らせる
  (`<作業ディレクトリ>/meta_sweep/`)。元のプロジェクトは変えない。範囲外の値が
  1 つでもあれば始めない。前回の複素振幅は実行前に消す (古い orcwa に替えたときに
  前回の値を読まない)。
- **位相** (`core/MetaPhase`): 入射と同じ偏波の成分の偏角。exp(−iωt)、基準は最後の
  界面。寸法の順に展開し、隣との差が 120° を超えたら点数を増やすよう知らせる。
  解けなかった点・振幅 0 の点は「失敗」のまま残し、値を補わない。
- 掃引範囲は既定 (100 → 300 nm、9 点) から変えたときだけ `.ofdx` に書く
  (`metasurface.sweep_from_nm` / `sweep_to_nm` / `sweep_points`)。
- `SweepRunner` は `base/` の先頭の `.ofd` を読んでいたので、名前を変えた後に古い
  入力を拾い得た。自分が書いたファイルを読むように直した。
- 起動直後、保存済みのスレッド数が掃引を行うタブに配られていなかったのも直した。
- 場所ごとの寸法の割り当ては次の節 (位相設計) で行う。

検証 (selftest 12121 → 12137 checks、`OFDX_ORCWA_BIN` があれば 12178):

- `meta-phase`: 17 列の読み取り、±180° をまたぐ展開、欠けた点、斜め入射の射影、
  層・寸法の範囲の拒否。
- `orcwa_integration` (実カーネル): ε1 = ε2 なら寸法によらず薄膜の解析解の位相に
  一致 (1e-3° 未満、TE / TM)。高屈折率の柱は直径とともに位相が単調に増える。

### 光 RCWA: メタサーフェスの位相設計 (2026-12-22)

保存するだけだった「位相設計」(等位相レンズ / 偏向 / 渦光) を、位相ライブラリから
場所ごとに寸法を割り当てる設計機能にした。

- **目標位相** (`core/MetaDesign`、exp(−iωt)、k = 2πn/λ、n は出射側): レンズ
  k(f − √(r²+f²))、偏向 k sinθ·x、渦光 ℓ·atan2(y, x)。円形開口の周期 p の格子点。
- **割り当て**: 目標の波面への寄与 √T cos(Δφ) が最大の寸法を、1 nm 刻みの線形補間を
  含む候補から選ぶ。失敗した点と 120° を超えて飛ぶ区間は補間しない。全体の位相の
  ずれは 1° 刻みで効率が最大のものにする。
- **効率の見積り** |Σ√T e^{iΔφ}|²/N² は局所周期近似 (隣との結合を無視)。画面にも
  見積りと明記。隣との位相差が 180° 以上になる条件は設計を断る。
- **偏向の検証**: 1 周期 (N 個、角度は sinθ = λ/(nNp) に丸める) をスーパーセルとして
  orcwa で解き、狙った次数・0 次・反対側の透過を表示する。Nx と格子は N 倍にする。
  他の層の縞 (fill) は同じ寸法の矩形にして周期に引きずられないようにする。
- 条件はライブラリを計算したときのものを使う (後から画面の周期などを変えても
  食い違わない)。条件が変わると前の設計と検証結果は消える。
- 出力は CSV と GDS (図形 = ε1 の領域、円は面積の等しい正 32 角形、0.1 nm 単位)。
- 設定は既定から変えたときだけ `.ofdx` に書く (`metasurface.aperture_um` / `focal_um` /
  `angle_deg` / `charge`)。`.ofd` は変わらない。

検証 (selftest 12137 → 12162 checks、`OFDX_ORCWA_BIN` があれば 12213):

- `meta-design`: 割り当てた位相の球面波を足し合わせると設計した焦点距離で軸上強度が
  最大、範囲や透過率が足りないと見積りが下がる、不正な条件の拒否、GDS の面積。
- `orcwa_integration`: ε = 6・高さ 900 nm の柱で ±15.8° の偏向を厳密に解くと、設計した
  次数へ 83 %、ほかの次数は最大 4 %。角度の符号を変えると反対の次数へ移る
  (見積りは 96 %。差は隣接の結合による)。

### 光 RCWA: 位相設計の光の分布 (2026-12-22)

割り当てた寸法から出る光の分布を、各格子点を点光源として足し合わせて表示する
(`metaDesignField`)。強度は理想 (同じ開口で透過率 1・位相誤差 0) のピークを 1 とする。

- レンズ: 焦点面の x 断面と光軸上の断面。ピーク強度・半値全幅・最も強い位置。
  開口が小さいと回折で焦点よりレンズ側が最も強くなる (焦点シフト) ので、2 % を
  超えてずれたら理由を表示する。
- 偏向 / 渦光: 遠方の xz 面内の角度分布。周期 p の点列は sinθ が λ/(np) ずれた方向を
  区別できず、同じ高さの見かけのピークを出すので |sinθ| ≤ λ/(2np) だけを示す
  (設計できる角度は必ずこの内側)。
- スカラー回折なので偏光・隣接の結合は含まない (画面にも明記)。

検証 (selftest 12162 → 12170 checks、`OFDX_ORCWA_BIN` があれば 12221): エアリー円盤の
半値全幅 (3 % 以内)、近軸の閉形式の焦点シフト、偏向の角度と開口で決まる幅、ℓ = 1 の
輪の角度と軸上の暗部、焦点の強度と効率の見積りの一致。

### 光 RCWA: 位相設計の波長依存と、分散のある出射側 (2026-12-22)

- 位相ライブラリを複数の波長で計算していれば、決めた配置を変えずに各波長で使った
  ときの焦点位置 / 偏向角 / 輪の角度とピーク強度を表で示す (`metaDesignSpectrum`)。
  ピーク強度はその波長で理想的に設計した場合を 100 % とする。位相を決められない
  寸法を含む波長は「求められません」とし、値を作らない。
- 出射側 (最後の層) に分散があっても、その波長で無損失の誘電体なら設計できる
  (`rcwaLosslessIndex`。式はカーネルの `layerEps` と同じ)。損失・金属は断る。

検証 (selftest 12170 → 12176 checks、`OFDX_ORCWA_BIN` があれば 12227): 位相が波長に
よらない配置で、偏向角が sinθ' = sinθ·λ/λ0、焦点距離が f·λ0/λ に従うこと。Lorentz 極の
屈折率、損失・負の誘電率の拒否。

### 光 RCWA: 斜め入射での位相設計 (2026-12-22)

- 入射面が xz (φ = 0° / 180°) なら斜め入射でも設計できる。入射光の位相
  k0 n_i sinθ_i · x を差し引いた分を構造に割り当てる。偏向の検証の 1 周期は
  n sinθ − n_i sinθ_i = ±λ/(N p) で決める。それ以外の φ と、入射側が損失・金属の
  場合は断る。
- 波長の表に、レンズは焦点の横ずれ、渦光は輪の中心の方向を加える (斜め入射だけ)。
- 曲げる角度が小さいと検証の 1 周期が長くなり、計算時間がほぼ 3 乗で増える。固有値
  問題の大きさが 2000 を超えるときは始めずに理由を出す (518 で約 30 秒)。これは
  垂直入射にも効く。

検証 (selftest 12176 → 12185 checks、`OFDX_ORCWA_BIN` があれば 12242): 20° 入射を
まっすぐ出す / 軸上に集光する設計、波長を変えたときの回折格子の式と焦点の横ずれ。
orcwa では 20° 入射 → −2.52° (N = 6) で、設計した次数へ 84 %、他の次数は最大 5 %。
その次数の TM の電場の向きから求めた角度も −2.52° で一致。

### 光 RCWA: レンズの効率の厳密な検証 (2026-12-22)

- 半径 r の付近を角度 atan(r/f) の偏向とみなし、縁より急な角度から最大 3 つの
  1 周期を orcwa で解いて、設計した方向への透過 (TE と TM の平均) を開口の面積で
  平均する (grating averaging。`metaLensCells` / `metaLensEfficiency`)。隣の構造との
  結合が入るので、局所周期近似の見積りより実際に近い。角度 0 では見積りにつなぐ。
- 垂直入射だけ。縁でも 1 周期が長すぎるレンズは始めずに断る。縁の角度が構造 3 個
  未満に当たるときは、解けた最も急な角度の値で代用したことを表示する。
- レンズ全体を一度に解くものではないので、円環の境目の影響は含まない。

検証 (selftest 12185 → 12189 checks、`OFDX_ORCWA_BIN` があれば 12246): 角度の選び方、
面積平均の閉形式。試算例 (直径 20 µm、f = 25 µm) は見積り 96.0 % に対し 85.6 %
(24.8° 74.3 %、16.3° 86.3 %、12.1° 87.5 %)。補間に使っていない 8.1° を別に解くと
90.7 % で、補間の予測 90.3 % と合う。

### 光 RCWA: 渦光の効率の厳密な検証 (2026-12-26)

- 半径 r の付近を円周方向への偏向 n sinθ = |ℓ|λ/(2πr) とみなし、レンズと同じ方法で
  平均する (`metaVortexCells` / `metaVortexEfficiency`)。レンズと逆に内側ほど急になる。
- 開口の大半は 1 周期が長すぎて解けないので、解けるうちで最も緩い角度と見積り
  (θ → 0) の間を直線でつなぐ。位相の折り返しは 1 周期に 1 か所で、その損失は sinθ に
  比例するため。直線でつないだ面積の割合は画面に出す。
- 1 周期が短すぎて向きを決められない中心は透過 0 と数え、その割合も出す。
- 垂直入射だけ。中心の特異点や方位による格子の向きの違いは含まない。

検証 (selftest 12189 → 12194 checks、`OFDX_ORCWA_BIN` があれば 12251): 周期の選び方、
面積の割合と平均の閉形式。試算例 (直径 20 µm、ℓ = 1) は見積り 95.7 % に対し 95.0 %
(34.0° 81.2 %、16.3° 86.3 %、8.0° 90.7 %)。つなぎに使っていない 5.9° (16 個) を別に
解くと 92.8 % で、直線の予測 92.1 % と 0.7 ポイント差。

### 光 RCWA: 任意の入射面での位相設計 (2026-12-26)

- 斜め入射の設計を φ = 0° / 180° 以外にも広げた。入射光の傾き n_i sinθ_i
  (cosφ, sinφ) の x、y 成分を両方差し引いて割り当てる (`MetaDesignSpec::incidentY`)。
- 波長の表に y 方向のずれを加える (入射光が y 方向に傾いているときだけ)。偏向は
  xz 面から外れる角度になる。
- 入射面が構造の対称面でないと 0 次光の一部が別の偏波に変わる。その分は波面を
  作らないので効率の見積りから除き (`MetaPhasePoint::copol`)、0.5 % 以上なら表示する。
- 偏向の厳密な検証は φ = 0° / 180° だけ。y 方向にも長い周期が要り、固有値問題が
  重くなりすぎる。レンズと渦光の検証は従来どおり垂直入射だけ。

検証 (selftest 12194 → 12200 checks、`OFDX_ORCWA_BIN` があれば 12261): φ = 60° で
設計した方向へ出ること、別の波長での方向余弦が x、y それぞれ回折格子の式に従うこと、
焦点が入射面に沿って動くこと。orcwa では θ = 20°、φ = 60° の 0 次光が設計で使う傾きの
向きへ出る (E・k = 0 が 5.5e-10 で成立)。φ = 0° と 180° の結果は左右対称。

### 光 RCWA: 斜め入射でのレンズ・渦光の効率の検証 (2026-12-26)

- 斜め入射では、構造が与える位相の傾き G = n ŝ − n_i ŝ_i の大きさも向きも場所で
  変わる。格子に沿う 4 方向 (±x, ±y) の偏向は 1 周期が 1 列で済むので orcwa で解き、
  間の方位は Gx²/G²、Gy²/G² の重みでつないで開口の面積で平均する
  (`metaObliqueCells` / `metaObliqueEfficiency`)。垂直入射の極限では従来の
  「TE と TM の平均」に一致する。垂直入射の計算は変えていない。
- 1 周期は常に x に並べ、入射面を φ − 方位へ回して解く (4 回対称の構造が前提)。
  開口への重みが 2 % に満たない向きは解かず、入射面が x か y 方向なら鏡像の向きも省く。
  1 方向あたり最大 3 個、合わせて最大 12 個。
- 効率は表示中の偏波で入れた光のうち、設計した次数へ行く電力 (出る偏波は問わない)。
- **つなぎ方の誤差**: θ = 20° で、45° 方向の勾配を N×N のセルで直接解いた値と比べた
  (曲げる量 0.69・0.87、最も条件の悪い方位)。方位ごとの差は 3〜19 ポイント (平均 8)、
  4 方位の平均では 1〜2 ポイント。格子ごと回して解く近似 (平均 12) より良い。

検証 (selftest 12645 → 12651 checks、`OFDX_ORCWA_BIN` があれば 12717): 垂直入射の極限、
面積平均、解く向きの選び方。orcwa では、入射面を回した 1 周期と、元の入射角のまま −y に
並べた 1 周期の透過が 5 桁一致 (TE 0.67635、TM 0.66996)。試算例 (θ = 20°、直径 20 µm、
次数 2): f = 25 µm のレンズは φ = 0° で見積り 95.5 % に対し 82.6 %、φ = 30° で 95.4 % に
対し 83.8 %。ℓ = 1 の渦光は φ = 30° で 95.2 % に対し 89.0 %。

### 光 RCWA: 検証の残り時間の表示 (2026-12-27)

- 位相設計の検証 (レンズ・渦光・偏向) の計算中に、経過時間と残り時間の目安を 1 秒ごとに
  出す。時間は固有値問題の大きさの 3 乗に比例するとみなす (`metaCheckRemaining`)。
- 初めの目安は 4 コア機の実測 (1.7e-7 秒 × 大きさ³) で、大きさ 300 以上の計算が
  終わるとその PC の速さに置き換える。早く置き換わるよう軽い計算から解く。小さい計算は
  3 乗に乗らない準備の時間が大半なので使わない (使うと 3 分 41 秒の検証で目安が 4 分から
  14 分へ跳ねた)。
- 解く順番だけの変更で、効率の値と結果の並びは変わらない。
- 検証の 1 周期の大きさは、FMM では専用の調和次数から求める (これまで RCWA の次数を
  使っていて、解く角度の選び方が実際の計算の重さと合わなかった)。

検証: 大きさ 130〜770 の実測で kMetaCheckRate の 3 乗則との差は 2 倍以内。画面からの試算 (直径 20 µm、
f = 25 µm、θ = 20°、9 個) は開始時の目安 約 5 分に対し実際は 3 分 11 秒。効率は順番を
変える前と同じ表示 (82.6 %、渦光 89.0 %)。selftest に大きさ・上限・残り時間の
3 checks を追加。

### 光 RCWA: 位相ライブラリの計算時間の目安 (2026-12-27)

- 既定の次数 (RCWA 11、FMM 15) では位相ライブラリに数時間かかる (17 点で、RCWA は波長
  11 点のとき約 10 時間、FMM は波長 1 点でも約 6 時間の見積り)。始める前に目安を常に表示し、
  30 分を超えるときは次数を下げるよう案内する。次数の既定値は変えていない。
- その次数で下の位相設計を検証できない (1 周期の下限の構造 3 個が大きさ 2000 を超える)
  ときは、使える次数の上限 (縦横同じなら 8) をあわせて出す。ライブラリを何時間も計算した
  後で分かるのを避ける。
- 計算中は経過時間と残り時間を出す。1 点終わるごとに実測の平均で見直す。
- FMM を選んだときの検証を画面から実行し、同じ次数の RCWA とレンズ・偏向・渦光 (斜め
  入射) の表示が全項目で一致することを確かめた (RCWA の次数欄には別の値を入れた状態)。

検証: 次数 6、寸法 5 点、波長 3 点で、目安 約 2 分に対し実際は 78 秒。中止と、RCWA 以外を
選んだときに目安が消えることも確認。selftest に次数の上限の 1 check を追加。

### 光 RCWA: 位相ライブラリの点を同時に解く (2026-12-27)

- `orcwa` はスレッドを増やしてもほとんど速くならない (大きさ 338 で 1 スレッド 3.2 秒、
  4 スレッド 3.3 秒) ので、1 スレッドの実行を並べる。同時に解く数はツールバーのスレッド
  数・論理コア数・16 のうち最小で、メモリの見積り (1 本 40 + 3.7e-4·大きさ² MB、大きさ
  338 と 578 の実測から) の合計を 4 GB までに抑える (`metaParallelRuns`)。
- `SweepRunner` に `SweepConfig::parallel` (既定 1 = 従来どおり順番) を追加した。結果は点の
  番号順に並ぶ。中止したときは先頭から続いている分だけを残す (途中が抜けると位相の
  展開を誤るため)。並列にするのは位相ライブラリだけで、他の掃引は変えていない。
- 残り時間は、計算中の各点の経過と未着手の点数から求める (`metaSweepRemaining`)。

検証: 次数 6、寸法 9 点、波長 3 点で、順番に解くと 96 秒、4 点同時で 28 秒。全点の
複素振幅の CSV が一致。selftest に 4 checks (`OFDX_ORCWA_BIN` があればさらに、並列と順番の
ライブラリの一致): 同時に解く数の上限、残り時間、起動した瞬間に失敗する点が続いても
1 回だけ終わり結果が番号順に並ぶこと。

### 光 RCWA: 位相設計の検証も同時に解く (2026-12-27)

- レンズ・渦光の検証の 1 周期 (最大 12 個) を、位相ライブラリと同じ決め方
  (`metaParallelRuns`、大きさは最も重い 1 周期) で同時に解く。並べるときは重い順に始める
  (重い計算が最後に 1 つだけ残らない)。1 つずつのときは従来どおり軽い順。
- 1 周期ごとに `steering/cell_NN/` で解き、検証のフォルダー全体を終わるまで占有する。
  1 つ失敗したら残りを止めて理由を出す。
- 所要時間は最も重い 1 個より短くはならない。

検証 (画面から、4 コア、4 スレッド設定): 斜め入射のレンズ (θ = 20°、9 個) が 154 秒 →
64 秒、渦光 (6 個) が 16 秒 → 6 秒。レンズ・渦光・偏向とも結果の表示は順番に解いたときと
同じ。計算中の中止と、設計条件の入力で結果を捨てること、どちらの後も `orcwa` が残らない
ことを確認。selftest に、重さの違う計算を並べたときの残り時間の 1 check を追加。

### 光 RCWA: 斜め入射の検証で格子の対角 (45°) の向きも解く (2026-12-28)

- 斜め入射のレンズ・渦光の検証は縦横の向きだけを解き、間の向きをつないでいた。格子の
  対角に並べた 1 周期 (長さ N·p/√2、幅 √2·p、N は偶数) も解き、45° ごとに cos² でつなぐ。
- 円の柱・穴だけの構造が対象 (後に十字などへ拡張。下の節)。十字と、他の層に縞や矩形がある場合は、45° 回した矩形を
  `.ofd` に書けないので従来の方法のままにし、画面にその割合を出す。1 周期が重すぎて
  解けない向きも同じ。
- 垂直入射の検証 (TE と TM の平均) は変えていない。同じ理由で高めに出ている可能性がある。

検証: 間の向き (格子の (2,1), (3,1), (3,2) 方向) の 1 周期を直接解いた 40 例 (θ = 20°、
φ = 0 / 30°、曲げ量 λ/周期 = 0.55〜0.77、1 周期が構造 3.2〜4.5 個分) との差は、縦横だけでは平均 +4.9 ポイント
(平均誤差 5.4)、対角を足すと +2.1 (同 3.2)。例: レンズ (θ = 20°) 82.6 → 80.9 %、渦光
(θ = 20°、φ = 30°) 89.0 → 85.0 %。計算は 9 → 15 個で 64 → 94 秒、6 → 9 個で 6 → 23 秒
(4 コア)。対角の 1 周期は、同じ模様の正方形の周期を直接解いた値とも一致する (selftest)。

### 光 RCWA: 垂直入射の検証でも格子の対角 (45°) の向きを解く (2026-12-28)

- 垂直入射のレンズ・渦光の検証も、縦横に加えて対角の 1 周期を解く。曲げる向きは全方位に
  一様に散らばるので、縦横の値と対角の値を半分ずつ平均する (`metaAveragedEfficiency`)。
- 対象は斜め入射と同じ (円の柱・穴だけの構造)。解けないときは従来の値を出し、その旨を
  注意文で示す。

検証: 間の向き (格子の (2,1), (3,1), (3,2) 方向) の 1 周期を直接解いた 9 例 (垂直入射、
曲げ量 λ/周期 = 0.55〜0.77、寸法の並びをずらした 3 通り) との差は、縦横だけでは平均
+6.6 ポイント (平均誤差 8.1)、対角を足すと +3.1 (同 4.4)。例 (4 コア): 開口 10 µm・焦点
10 µm のレンズ 84.7 → 81.4 % (2 → 8 秒)、開口 20 µm・焦点 25 µm のレンズ 84.5 → 83.0 %
(5 → 21 秒)、開口 20 µm の渦光は開口の大半が緩い曲げなので 95.3 % のまま (220 → 225 秒)。
斜め入射の結果は変わらない。

### 光 RCWA: 傾いた矩形と、十字の構造の 45° の検証 (2026-12-28)

OpenRCWA (PR #27) が矩形の `rcwashape` に回転角を足したので、GUI でも書けるようにした:

```
rcwashape = <層(2..N−1)> rect <cx[m]> <cy[m]> <wx[m]> <wy[m]> [<角度[deg]>]
```

- **モデル**: `RcwaShape::angle_deg` (矩形だけ。中心のまわりの反時計回り)。0 なら `.ofd` にも
  `.ofdx` (`angle_deg`) にも書かないので、従来のファイルはバイト単位で変わらない。範囲の判定は
  カーネルと同じ (90° の倍数は縦横を入れ替え、それ以外は外接長方形の半幅 ≤ 周期)。
- **UI**: 形状の表に「角度」列。
- **レンズ・渦光の検証**: 十字の構造と、他の層に縞・矩形がある場合も、格子の対角の 1 周期を
  −45° 傾けた矩形で書いて解く。対角を解けないのは楕円の層があるときだけになった。
- **古い `orcwa`**: 角度つきの行をエラーにするので、それを見分けて縦横だけで解き直し、
  45° を解いていないことと新しい版が要ることを結果に添える。

検証: 間の向き ((2,1), (3,1), (3,2) 方向) の 1 周期を直接解いた 9 例 (十字、腕の幅 100 nm、垂直
入射) との差は、縦横だけでは平均 +11.8 ポイント (平均誤差 12.5)、対角を足すと +1.9 (同 5.2)。例:
開口 10 µm・焦点 10 µm のレンズ (4 コア) 68.8 → 62.3 % (3 → 6 秒)。対角の 1 周期と、同じ模様の
正方形の周期を直接解いた値との差は、次数 3 で 8 %、次数を 8 まで上げると 2 % (`orcwa_integration`
で 10 % 以内を確認)。斜め入射のレンズ (θ = 20°、開口 5 µm・焦点 5 µm) は 15 個を 115 秒で解いて
60.0 % (見積り 86.8 %)。傾いた矩形は `rcwaraster` の格子で近似するので、構造 4 個の 1 周期で
格子を 128 → 512 に変えると 0.9 ポイント動く (画面の検証が使う 256 からは 0.4 ポイント)。
円の柱の結果は変わらない。

### 光 RCWA: 位相設計の検証を既定の次数でも解く (2026-12-29)

OpenRCWA (PR #28〜#30) で `orcwa` が速くなったので、見積りと上限を測り直した。

- **1 周期の大きさの上限** (`kMetaMaxCellMatrix`): 2000 → 3100。使える次数の上限 (構造 3 個、
  縦横同じ) が 8 → 11 になり、既定の RCWA 11 のまま検証できる。FMM の既定 15 は、これまで
  どおり「11 以下に」と案内する。レンズ・渦光の 2 個目以降 (1100) と斜め入射の上限は変えていない。
- **所要時間の目安** (`kMetaCheckRate`): 1.7e-7 → 6e-8 (× 大きさ³ 秒)。並べたときの割合は
  1.5 → 1.3。実測 (4 コア、1 スレッド) は 2.5e-8〜3.3e-8 で、遅い PC の分の余裕を約 2 倍見た。
  Windows と同じ Eigen の固有値計算も Linux でビルドして測り、2 割ほど遅いだけだった。
- 大きさ 3082 の計算は 1 スレッドで 15 分、メモリ 3.3 GB (上限いっぱいの 1 個は並べずに解く)。
  古い `orcwa` ではこの数倍かかる。1 個だけの検証では途中で目安を見直せない。

### 計算の実行: 未保存のプロジェクトの作業場所を分ける (2026-12-26)

未保存のプロジェクトは一時領域の決まったフォルダー (`openfdtd-x` /
`openfdtd-x-acoustics`) で計算していた。アプリを同時に 2 つ開くと互いの入力と結果を
上書きし、**気づかないまま相手の計算結果を表示する**。φ = 0° と 30° の位相ライブラリを
同時に計算した確認作業で実際に起きた (効率 95.1 % が 71.4 % と表示された)。

- `kernel/ScratchDir.h` がロックファイルでプロセスごとに番号を取り、2 つ目以降は
  `openfdtd-x-2` のような別の場所を使う。1 つだけなら従来と同じ場所。
- 通常の計算・掃引・音響・相互検証・回路・スクリプトの 6 か所の決め打ちを集約した。
- 異常終了で残ったロックは、持ち主のプロセスが居なければ無効になる。
- 保存済みのプロジェクトは従来どおりファイルの隣で計算する (次節)。

### 計算の実行: 同じフォルダーでの同時計算を始めない (2026-12-26)

カーネルの出力名は決まっているので、同じファイルや同じフォルダーの別のファイルを
2 つのアプリで同時に計算すると結果が混ざる。`kernel/WorkDirLock.h` が計算のあいだだけ
フォルダーにロックファイル (`.openfdtd-x.lock`) を置き、使用中なら**前回の結果を消す
前に**理由を出して始めない。通常の計算・ポスト処理・掃引・メタサーフェスの確認・音響・
相互検証・回路 (抽出 / ngspice) が対象。

- 計算が終わり、結果を読み終えたら消える。異常終了で残っても次の実行で無効になる。
  別の PC が残したものだけは判定できないので、手で消す。
- 書き込めずロックを作れないフォルダーでは、従来どおり入力の書き込みエラーになる。
- 守るのは計算中だけ。**終わった後**に別のアプリが同じ場所で計算し直せば、結果の
  ファイルは新しいものに置き換わる。スクリプトタブの Python も対象外。

### ベッセル関数と、包絡エネルギーの回折限界 (2026-12-26)

- `core/Bessel` に整数次の第 1 種ベッセル関数 Jₙ を足した。C++17 の
  `std::cyl_bessel_j` が MSVC に無いため、円形開口 (エアリー / 円形ピストン) を扱う
  箇所が見送られていた。ベッセルの積分表示 Jₙ(x) = (1/π)∫₀^π cos(nτ − x sinτ) dτ を
  台形則で計算する。被積分関数は周期関数の 1 周期分なので誤差が指数的に減り、級数と
  違って大きな引数 (θ₃ = 1° の円形ピストンで u ≒ 185) でも桁落ちしない。
  外部コード・数表は使っていない。
- レンズエディタの包絡エネルギーに、回折限界の基準線 (収差の無い円形瞳のエアリー
  包絡 1 − J₀² − J₁²、x = πr/(λF#)) を灰色で重ねた。MTF と同じく幾何 (光線) と並べる
  作法で、**このレンズ自身の回折を含んだ値ではない**ことを画面に書く。80 % 半径と
  第 1 暗環の内側の割合 (約 83.8 %) を数値で出す。暗環の位置は 1.22 を書かずに
  J₁ の第 1 零点から求める。

検証 (selftest `bessel` 28 checks): 冪級数 (long double) と 1e-14、Neumann の和
J₀² + 2ΣJₙ² = 1 (x = 37.3 / 185 / 640.5) と漸化式、Hankel の漸近形 (x = 1000)、
J₀' = −J₁、零点。エアリー包絡は閉形式を導関数 2J₁²/x の数値積分と 1e-10 で突き合わせ、
逆関数 (割合 → 半径) と F 値への比例を確かめた。水中音響の円形ピストンは別の変更で
扱う (`core/SourceDirectivity` の注記はそのまま)。

### 水中音響: 円形ピストンの指向性 (2026-12-26)

- ソナーの指向性に「円形ピストン」を足した (ガウス開口・直線開口に続く 3 つ目の形)。
  無限バフル中の一様な円形ピストンの遠方界 b = |2J₁(u)/u| で、`core/Bessel` の J₁ を使う。
  半値点 u₃ (≒ 1.6163) は 2J₁(u)/u = 1/√2 を二分法で、第 1 サイドローブ
  (−17.57 dB) は J₂ の零点から求め、記憶した定数を書かない。第 1 ヌル・サイドローブ・
  等価幅 (32/(3π u₃)·sin(θ₃/2)) の表示と .sbp の表は同じ式から出す。
- .sbp は鉛直面の断面 (BELLHOP は 2D) を渡す。円形ピストンの形はビーム軸まわりに
  軸対称なので、断面として渡すことに近似は無い。
- `.ofdx` は `underwater.beam.directivity` を 2 のまま書き、追加キー
  `aperture: "piston"` を足す。既存キーの値の範囲 (0..2) は広げない。旧版で開くと
  「アレイ」(直線開口) として読まれる — 主ローブの幅は同じで、サイドローブだけ違う。
  アレイ・指向性は従来どおり aperture を書かない (バイト一致)。

検証 (selftest 12714 → 12731 checks、`sbp-piston`): 根が定義式を満たすこと、
サイドローブの根で |2J₁(u)/u| が極大 (中心差分)、どの幅でも軸で 1・±θ₃/2 で 1/√2
(θ₃ = 1° で ±90° 端は u ≒ 185)、報告した第 1 ヌルで振幅が 0、等価幅を
Simpson 積分 (u ≤ 200、裾の残りは相対 4e-5) と 1e-4 で突き合わせ、.sbp の註釈、
`.ofdx` の往復と、アレイのとき aperture を書かないこと。画面は一時プログラムで撮り、
12° のビームで第 1 ヌル 14.35° (= asin(3.8317/1.6163 · sin 6°)) を確かめた。

### .ofd: コメント行が保存で消えていた (2026-12-26)

- `#` で始まる行 (本家サンプル 23 本の `#plot3dgeom = 1` のような、無効化したキー) を
  `OfdIO::parse` が捨てていたため、GUI で保存すると — GUI から計算を実行したときも —
  利用者のコメントが消えていた。形状の名前 (`name =` 行) と同じ種類の取りこぼし。
- 直した: コメント行は extraLines に入れ、`end` の直前に読んだ順で書き戻す。
  **位置は元の場所から `end` の直前へ移る** (書き出しは GUI のモデルから組み立てる
  ので、元の行間を覚えていない)。カーネルはコメントをどこにあっても読み飛ばすので
  解釈は変わらない。保存内容のプレビューでは「保持した行」として強調される。
- `end` より後ろの行は従来どおり読まない。GUI が書いたファイルにはコメントが無いので
  バイト一致。

検証 (selftest): 全サンプルで元ファイルのコメント行が読んだ順のまま書き出しに
現れること、2 回目の保存で動いたり重複したりしないこと。

### 最適化タブ: ベイズ最適化 (2026-12-28)

- 手法「ベイズ」は「代理モデル (GP) が未実装」で、実行できなかった。`core/Optimizer` に
  `Method::Bayesian` を足し、PSO / GA と同じ ask / tell の形で配線した。
  - 1 世代目はラテン超方格の初期点。初期値があれば 1 点目に使う。
  - 2 世代目以降はガウス過程 (等方 RBF、変数は [0,1]・評価値は標準化) の代理モデルで
    期待改善量 EI が最大の点を選ぶ (Jones–Schonlau–Welch 1998、Rasmussen–Williams 2006)。
  - 長さ尺度は対数周辺尤度が最大の値を格子から選ぶ。
  - 1 世代の「個体数」ぶんは kriging believer で選ぶ。選んだ点に予測平均を仮の観測値
    として足し、コレスキー因子を 1 行延ばして次を選ぶ。
  - 学習点は評価値の良い順に最大 200 点。計算量を抑えて GUI を止めないため。
  - 評価できなかった点 (NaN) は学習に使わない。有効な点が 2 未満なら初期設計に戻る。
- 残り: 随伴 (カーネルが感度を返さない) とトポロジー (反復を回す感度が無い)。

検証 (selftest 13031 → 13041、ctest 32 → 33):
- selftest `optimizer`:
  - 初期設計がラテン超方格になる (各変数の区画に 1 点ずつ)、初期値を使う、全点 NaN の
    世代を越える。
  - sphere 3 変数を 4 点 × 10 世代で 0.0066。同じ 40 回のラテン超方格は 1.9 なので、
    閾値を「0.05 未満かつ LHS の 1/10 未満」とした。
  - 同じ seed で同じ列になる。最大化、一部 NaN でも進む。
  - 1 変数の多峰関数 sin(3x) + 0.3x² では、局所解 (x ≈ 1.53) に捕まらず大域最小
    x ≈ −0.491 に 0.05 以内で届く。
- ctest `gui.optimize_bayes` (新規): ベイズを選ぶと実行ボタンが「最適化を実行」で押せる、
  個体数・世代数が出る、ベイズのヒントが出る、「ループなし」と言われない。

### 伝送線路: マイクロストリップのギャップと開放端 (2026-12-26)

- 不連続部に「ギャップ (直列結合)」を足した (`core/Discontinuity`)。同じ幅の線路が間隔 s で
  切れている対称ギャップを、並列 C_P — 直列 C_S — 並列 C_P の π 形回路で表す
  (Kirschning, Jansen, Koster 1983)。C_P は開放端容量 C_end から決まるので、開放端の
  延長長 Δl (同 1981) も計算して表に出す。表には独立な Hammerstad の Δl との差も並べる。
- 式は Qucs の技術文書と `msgap.cpp` / `msopen.cpp` で係数と単位を確かめた
  (コードは写していない)。適用範囲は W/h 0.1〜3、εr 6〜13、s/h ≥ 0.2、0.2〜18 GHz で、
  外れたら「参考値 — 適用範囲外」と出す (既定の FR4 は εr 4.4 なので範囲外)。
- 図のギャップの線は |S11| ではなく通過 |S21| (直列容量なので周波数とともに上がる)。
- `.ofdx` は `transmission_line.discontinuity` に追加キー `gap` / `gap_s_mm` を、ギャップを
  既定から変えたときだけ書く (ベンド / ステップだけのファイルはバイト一致)。
- 残り: T 分岐・クロス (3 / 4 ポートの回路網が要る)、幅の違う非対称ギャップ
  (画面の入力が 1 本の線路の幅しか持たない)。

検証 (ctest `circuit.discontinuity` 64 → 115 checks、selftest 12731 → 12751):
- 開放端の Δl を手計算 (W/h = 10、εe = 8 で 0.4389·h) と突き合わせた。Hammerstad の式とは
  細い線路で 6%、W/h = 10 で 12% 離れる。どちらも誤差 2% 前後と言うが基準が別で、互いの差の
  上限ではない (最初に 5% で突き合わせて落ち、手計算で転記は正しいと確かめた)。15% で並べて
  桁や係数の転記誤りだけを拾う。
- 間隔を広げると C_S → 0、C_P → C_end (2 つの開放端に戻る)。C_S は間隔に対して単調減少。
- S は Y 行列からの別経路 (S = (I − zY)(I + zY)⁻¹) と 1e-12 で一致、無損失、対称。
  低周波の |S21| は 2·Z₀·ω·C_S と 1e-4 で一致 (直列容量だけが効く)。
- 適用範囲の判定 (FR4、30 GHz、間隔 0)。タブ: 5 行増えること、FR4 で範囲外表示、保存、注記。
  .ofdx の往復と、キーの無い旧ファイルで既定値。

### ソルバー設定タブ: 精度スライダからメッシュを細かくする (2026-12-28)

- 「メッシュ精度スライダからメッシュを作り直すこと」は「.ofd に局所細分化のキーが無い」
  ことを理由に未実装としていた。その理由は誤りだった。本家の `xmesh = x0 d1 x1 d2 …` は
  区間ごとの分割数を持つので、非均一な格子をそのまま表せる (ジオメトリタブの
  自動細分化と同じ)。
- 「この精度でメッシュを細かくする」ボタンを配線した (電磁 / 光ドメインのみ)。
  - プロジェクトの最高周波数 (frequency1 / frequency2) と、材料の最大 √(εr·μr)
    (分散性材料は ε∞) から、媒質中の最短波長 λ を出す。
  - セル幅が λ/N を超える区間だけ分割数を ceil(区間長 / (λ/N)) へ増やす
    (`core/MeshRefine` の `refineToMaxSpacing`)。
  - 節点は動かさず、粗くはしない。利用者が局所的に細かくした区間を消さないため。
  - 押す前にセル数の変化と隣接セル比を確認ダイアログで見せる。
- 残り (未実装欄): メッシュを粗くすること。

検証 (selftest 13031 → 13036、ctest 32 → 33):
- selftest `mesh-refine`: 粗い区間だけ細かくして節点を保つ、隣接セル比と最小セル、
  割り切れる長さで余分に増えない、粗くしない (ビット等価)、不正な入力の拒否。
- ctest `gui.solver_mesh_accuracy` (新規):
  - 3 GHz・εr 4 で λ/10 = 5.0 mm。0.1 m の 4 分割が 21 分割になり、確認ダイアログに
    64 → 9,261 セルが出る。
  - Cancel で変わらない。2 回目は変更なしと表示する。精度を下げても粗くしない。
  - メッシュが無ければ理由を出す。

### .ofd: 形状の名前 (name = 行) が保存で消えていた (2026-12-26)

- 本家サンプルは geometry の次の行に `name = 反射器` と書く (tests/data の 35 行)。
  `OfdIO::parse` はこの行を読み飛ばしていたため、GUI で開いて保存すると — **GUI から
  計算を実行したときも .ofd を書き直すので** — 名前が全部消えていた。yagi.ofd を
  GUI から実行した後の差分で発覚した。`Geometry.h` の注記は「name = 行で書く」と
  言っていたが、書き手は行末の ` # 名前` を出していた。
- 直した: `name =` 行は直前の行で追加した形状に付け (`Geometry::nameLine = true`)、
  同じ形で書き戻す。GUI で付けた名前は従来どおり行末の ` # 名前` なので、GUI が書いた
  ファイルはバイト一致のまま。付け先の無い `name =` 行 (先頭、形状以外の行の後、
  既に行末の名前がある形状の後) は捨てずに extraLines に残す。
- 残る差: `#` で始まるコメント行は前節のとおり残るが `end` の直前へ移る。
  数値の書式 (`200e6` → `200000000`) も変わる。どちらもカーネルの解釈は同じ。

検証 (selftest): 全サンプルで元ファイルの `name =` 行の並びが書き出しにそのまま
現れること、2 回目の保存がバイト一致すること。`geometry-names`: 2 つの書き方の
往復、行末の名前を後続行で上書きしないこと、付け先の無い行を残すこと。

### 屋外騒音タブ: 空気吸収・地面効果・植栽と住宅群・気象補正 (ISO 9613-2) (2026-12-28)

- 伝搬経路の A_atm / A_gr / C_met はチェックがあっても計算に効かない「未実装」だった。
  `acoustics/core/EnvironmentalNoise` (C++14) に次を足し、予測へ組み込んだ。
  - `airAbsorptionDbPerM`: ISO 9613-1:1993 の空気吸収係数。酸素・窒素の緩和周波数と
    古典吸収の和で、飽和水蒸気圧は附属書 B。
  - `groundAttenuationSimple`: ISO 9613-2 §7.3.2 の簡易法 4.8 − (2h_m/d)(17 + 300/d)。
  - `meteorologicalCorrection`: §8 の C_0 [1 − 10(h_s + h_r)/d_p]。C_0 は新しい入力欄で、
    C_met のチェックが ON のときだけ使える。
- 予測は L_ref − A_div − A_atm − A_gr − A_bar − C_met。
  - L_ref は基準距離で既知のレベルなので、A_atm / A_gr / C_met は A_div と同じく
    基準距離との差として入る。
  - 障壁の陰では §7.4 に従い A_bar = D_z − A_gr (負なら 0) として、地面効果と二重に
    数えない。
  - 空気吸収は画面に書いてある 20 ℃・70% で、評価周波数の α を使う。
  - `SiteModel` の新しい項は既定 OFF なので、既存の呼び出しの結果は変わらない。
- A_misc も同じく配線した (附属書 A)。
  - 植栽 (`foliageAttenuation`): 表 A.1 を、評価周波数に最も近いオクターブ帯で引く。
    10〜20 m は固定値、20〜200 m は dB/m × d_f (200 m を超える分は 200 m の値)。
  - 住宅群 (`housingAttenuation`): 0.1·B·d_b を 10 dB まで。
  - どちらも入力した経路上の値そのもの (基準距離との差にはしない)。入力欄は A_misc の
    チェックが ON のときだけ有効。
- 未実装のまま (注記に明示): 工場敷地 A_site、住宅の列による付加項 A_hous,2、簡易法の
  指向補正 D_Ω、地面効果の一般法 (帯域ごと)、発生源モデル。

検証 (selftest 13031 → 13049、ctest 32 → 33):
- selftest `environmental-noise`:
  - α を ISO 9613-2 表 2 の 6 条件 × 8 オクターブと突き合わせ、丸め幅 (0.06 dB/km
    または 0.5%) で一致。15 ℃・80%・1 kHz は 4.151 で丸めの境目。
  - 500 Hz・20 ℃・70% の手計算値 (1e-12)。
  - A_gr の値・0 への切り捨て・遠方で 4.8 dB、C_met の値と近距離で 0。
  - 新しい項が既定 OFF で従来どおり、全項 ON の予測が内訳の和と一致、基準距離で
    L_ref、等レベル距離の探索、障壁の陰で D_z − A_gr。
  - 植栽の表の値・dB/m・200 m の頭打ち・最も近い帯域の選び方、住宅群の式と 10 dB の
    頭打ち、予測への組み込み。
- ctest `acoustics.outdoor_noise` (新規): タブのチェックで A_atm / A_gr / C_met の
  内訳が出入りし、予測値がその分だけ動く。C_0 欄は C_met が OFF の間は無効。
  A_misc は植栽 100 m + 住宅群 B 30%・50 m で 6.5 dB (12 checks)。

### 伝送線路: マイクロストリップの T 分岐 (2026-12-27)

- 不連続部に「T 分岐 (3 ポート)」を足した (`core/Discontinuity` の `teeEquiv` /
  `teeSParameters`)。主線路はこの線路 (両側とも同じ幅)、分岐は幅 W3。等価回路は
  Hammerstad, "Computer-Aided Design of Microstrip Couplers with Accurate Discontinuity
  Models", IEEE MTT-S Digest pp. 54–56 (1981) — 参照面の移動 d (主線路) / d₂ (分岐)、
  主線路側の理想変成器 (巻数比の 2 乗 n²)、接合点の並列サセプタンス B_T。係数は Qucs の
  技術文書 (式 11.207–11.224) と `mstee.cpp` で確かめた (コードは写していない。Qucs の
  `Z0` は 50 Ω ではなく真空の波動インピーダンス)。
- S は接合点から見た各ポートのコンダクタンス g = 1/(n²·Z) の星形として閉形式で出す
  (S_kk = −1 + 2g_k/(jB + Σg)、S_jk = 2√(g_j g_k)/(jB + Σg))。各ポートはその腕の Z₀ を基準に
  するので、理想の並列接続 (n² = 1、B_T = 0) なら 3 本とも同じ Z で S11 = −1/3。表の根拠の
  列にはその理想値を並べ、寄生分の効きが読めるようにした。参照面までの線路は含まない。
- 出典に適用範囲の明記が無いので、最初の高次モードの遮断 f_p = 0.4·Z/h [GHz, mm] より下を
  目安にし、上は「参考値 — 適用範囲外」と出す。変成比が負へ向かう高い周波数では Qucs と
  同じく下限で止める。
- `.ofdx` は `transmission_line.discontinuity` に追加キー `tee` / `tee_w3_mm` を、既定から
  変えたときだけ書く (ベンド / ステップ / ギャップだけのファイルはバイト一致)。
- 残り: クロス (4 ポート)、主線路の幅が分岐の両側で違う T 分岐 (式は対応しているが
  画面の入力が 1 本の線路の幅しか持たない)、非対称ギャップ。

検証 (ctest `circuit.discontinuity` 115 → 154 checks、selftest 12850 → 12856):
- 手計算 (PowerShell で式を打ち直した値。εr 9.8、h 0.635 mm、3 本とも 50 Ω・εe 6.6、5 GHz):
  f_p、d、d₂、n²、B_T を 1e-12 で。
- 閉形式の S を Qucs の別の形 (n₁ = n_a²(1 + 1/n_b² + jBz) ほか、全ポート同じ基準) と
  3 通り (対称 / 分岐が細い / 主線路の左右が違う) で 1e-12 で一致。腕ごとの基準でも相反・無損失。
- 理想の並列接続で S11 = −1/3・S21 = S31 = 2/3、低周波極限で理想に戻る、f_p より上は範囲外、
  変成比の下限、不正な入力の拒否。タブ: 8 行増えること、根拠の列、注記、`.ofdx` の往復と
  キーの無い旧ファイルで既定値。

### 遮音タブ: 経路別 R の予測 (EN 12354-1 簡易法) (2026-12-28)

- 「側路伝搬」の経路別 R は入力値だけで、「EN 12354-1 (Kij) による経路別 R の予測は未実装」
  だった。床が仕切壁の下を通る剛な接合部について、Dd・Ff (床)・Df (床) を簡易法で予測し、
  ボタンで表へ入れられるようにした (`core/FlankingTransmission` の `kij` / `massLawRw` /
  `pathRw`)。
  - R_ij = (R_i + R_j)/2 + ΔR + K_ij + 10 log10(S_s / (l_0 l_f))。
  - K_ij は附属書 E の剛な接合の経験式 (十字: 直進 8.7 + 17.1M + 5.7M²、曲がり 8.7 + 5.7M²、
    T: 5.7 + 14.1M + 5.7M²、5.7 + 5.7M²、M = log10(m'仕切壁 / m'床))。
  - 要素の R_w が空なら附属書 B の質量則 37.5 log10 m' − 42 (m' < 150 kg/m² は範囲外として
    理由を出し、ボタンを止める)。
- 扱わないもの (注記と未実装欄に明記): K_ij の下限 K_ij,min、弾性層のある接合部・軽量要素、
  内装の改善量 ΔR (改善案は従来どおり別に足す)、天井・柱の経路 (入力のまま)、詳細法。

検証 (selftest 13031 → 13037、ctest 32 → 33):
- selftest `flanking`: M = 0 で K_ij が定数項、M = 1 で 31.5 / 14.4 / 25.5 / 11.4 dB、
  不正な面密度の拒否、質量則と範囲の端、経路の式 (面積比・ΔR)、仕切壁 400・床 350 kg/m²・
  十字・S 10 m²・l_f 4 m の手計算値 (PowerShell、1e-12)。
- ctest `acoustics.soundproof_flanking` (新規): 既定の予測の表示、ボタンで Dd・Ff・Df だけが
  書き換わり合成 R'w が 53.5 dB に追随、軽い床で R_w が空なら理由を出してボタンを止め、
  R_w を入れると計算に戻る。

### 伝送線路: マイクロストリップのクロス (2026-12-27)

- 不連続部に「クロス (4 ポート)」を足した (`core/Discontinuity` の `crossEquiv` /
  `crossSParameters`)。この線路 (ポート 1・3) と幅 W2 の線路 (ポート 2・4) が交差する。
  等価回路は Gupta, Garg, Bahl, Bhartia "Microstrip Lines and Slotlines" 2nd ed. (1996) /
  Garg, Bahl "Microstrip discontinuities" Int. J. Electronics 45(1) (1978) — 各ポートに並列 C、
  各ポートから中点 (1・3 側 / 2・4 側) へ直列 L、2 つの中点の間に L_c (出典の補正 0.8 倍込み)。
  係数は Qucs の技術文書 (式 11.226–11.231) と `mscross.cpp` で確かめた (コードは写していない)。
- 式は εr = 9.9 の基板の値なので、ほかの基板では C に Z_L(9.9)/Z_L(εr)·√(εe(εr)/εe(9.9)) を
  掛ける (各幅の線路を εr = 9.9 と実際の εr でタブと同じ `tline::analyze` で解く。Qucs と
  同じく周波数ごと)。
- **C は線路として数えた分からの超過容量なので幅の組み合わせで負になり** (W1/h = W2/h = 1 で
  −8.25 pF/m)、L_c はふつう負 (出典の注記どおり)。どちらも式そのものの性質で、値はそのまま
  出して注記で説明する。素子が負でも回路はリアクタンスだけなので S は無損失。
- S は中点 2 つを Kron 縮約した 4×4 の Y から、各線路の Z₀ を基準に出す。根拠の列には
  寄生分の無い 4 本の並列接続の値を並べる。適用範囲は C が W/h 0.3〜3、L が 0.5〜2 (各 5%)。
- `.ofdx` は `transmission_line.discontinuity` に追加キー `cross` / `cross_w2_mm` を、既定から
  変えたときだけ書く。
- 残り: 線路の幅が交差の両側で違う T 分岐・クロス (式は対向する腕の平均幅で近似できるが、
  画面の入力が 1 本の幅しか持たない)、非対称ギャップ。

検証 (ctest `circuit.discontinuity` 154 → 192 checks、selftest 12856 → 12859):
- 手計算 (PowerShell で式を打ち直した値。h 1 mm、W1 1 mm、W2 2 mm): C₁、C₂、L₁、L₂、L_c。
  補正は C だけに掛かること、超過容量が負になる点 (−8.25 pF/m)。
- S を別経路 (6 節点の Y にポート電流を入れて解いた Z → S) と 3 周波数で 1e-12 で一致。
  相反・無損失・各線路の両端の入れ替えで対称。低周波極限で 4 本の並列接続 (S11 = −1/2、
  S_jk = 1/2) に戻る。範囲判定と不正な入力の拒否。タブ: 8 行増えること、根拠の列、注記、
  `.ofdx` の往復とキーの無い旧ファイルで既定値。

### 公差タブ: Sobol' 列のサンプリング (2026-12-28)

- モンテカルロのサンプリング法「Sobol系列」は選べない (灰色) ままだった。`core/MonteCarlo` に
  `Method::Sobol` を足して選べるようにした: Gray 符号順の Sobol' 列に、seed から作る変数ごとの
  32 ビットのデジタルシフトを掛け、各点を区間の中央 (+0.5/2^32) に置く (0 ちょうどを分位関数へ
  渡さない)。方向数は、次元 1 が van der Corput、次元 2〜16 が GF(2) 上の原始多項式 (次数順の
  先頭 15 本) と自前で探索した初期値 m_k。探索は次元を 1 つずつ足し、既に決めた全次元との 2D
  射影の t 値 (2^1〜2^12 点、GF(2) の階数で判定) の和が最小の組を全候補から選ぶ貪欲法
  (Joe-Kuo 2008 と同じ考え方)。公開表 (Joe-Kuo の new-joe-kuo-6.21201) は BSD 型ライセンスで
  表示義務が付くため、`docs/licensing-review.md` の方針 (第三者由来の断片を持ち込まない・
  新たな表示義務を作らない) に合わせて写さなかった。質は同程度: 2^10 点で全 120 組の
  t の最大 4 (公開表 5)、t の和 234 (233)。変数が 16 個を超えるとサンプルを作らず理由を出す。
- 同じタブの文言が、モンテカルロを実装した後も「モンテカルロは未実装」のままだった
  (冒頭の説明・歩留まりのバッジ・結果の注記)。実行で FoM の分布と歩留まりが出ることに改めた
  (感度分析は未実装のまま明記)。

検証 (selftest 13030 → 13040):
- シフトは X_i ⊕ X_0 で消えるので、それで教科書の先頭の点 (次元 1: 0.5, 0.75, 0.25, …、
  次元 2: 0.5, 0.25, 0.75, …、次元 16: 0.5, 0.75, 0.25, 0.875) と一致すること。
- 2^8 点で 16 変数すべてが [0,1) の 256 等分に 1 点ずつ。次元 1・2 は (0,2) 列として
  2^a × 2^(8−a) のどの箱にも 1 点ずつ (方向数の漸化式の検査)。2^10 点で全 120 組が
  t ≤ 4 のネット (表の質の番人)。
- 0 と 1 ちょうどを出さない、seed ごとに決定的でシフトが変わる、17 変数は空、
  正規分布でも有限で平均が中心に寄る。

### 公差タブ: 要因表の編集を .ofdx に保存する (2026-12-28)

- 要因表 (有効・中心・σ / 半幅) の編集は「プロジェクトへの保存は未実装」で、
  ドメインを切り替えたりファイルを開き直したりすると既定値に戻っていた。
- 編集した行だけを `Project::toleranceSources()` に持ち、.ofdx の追加キー
  `tolerance.sources` (domain・key・enabled・center・spread の配列) に保存する。
  - 表を作り直すとき (ドメイン変更・ファイル読込) に既定値へ重ねる。
  - 行はドメインと要因の識別子 (I18n キー) で引く。表示言語に依存しない。
  - 1 行も編集していなければキー自体を書かない。.ofd も .ofdx もバイト一致。
  - `Project::clear()` で空に戻る。キーの無い旧 .ofdx は既定値のまま読める。
- 不正な σ (0 以下) は従来どおり受け付けず、保存値も変えない。

検証 (selftest 13040 → 13052、ctest 32 → 33):
- selftest `tolerance-sources`: 既定で空・.ofd がバイト一致・キーを書かない、
  2 行のラウンドトリップ、既存セクションの横に書かれる、clear()、旧 .ofdx。
- ctest `gui.tolerance_save` (新規): 表の編集が 1 行として入る、不正な σ は入らない、
  チェックを外すと同じ行に入る、保存 → 別 Project に読み直すと表に戻る。

### 伝送線路: 幅の違う 2 本の間のギャップ (2026-12-28)

- ギャップに「ギャップの先の線路幅 W2」を足した (`core/Discontinuity` の `gapEquivAsym` /
  `gapSParametersAsym`)。既定は「同じ幅」(0) で、従来の対称ギャップのまま。幅を入れると
  この線路と幅 W2 の線路の間のギャップになる。
- 式は対称ギャップと同じ Kirschning-Jansen-Koster (1983 / Kirschning 学位論文 1984) の非対称版。
  幅の比 r = 太い側/細い側 に依る Q5 = 1.23/(1 + 0.12(r − 1)^0.9) と、細い側 Q3・太い側 Q4 で
  各側の C_P がその側の開放端容量から決まる。式は細い側を 1 として書かれているので、太い側が
  この線路なら入れ替えて解き結果を戻す。r = 1 で対称の式そのものに戻る。係数は Qucs 技術文書
  (式 11.193–11.201) と `msgap.cpp` で確かめた (コードは写していない)。
- S は両側の C_P が違う π 形回路を、各側の線路の Z₀ を基準に出す。表の行数は変えず、C_P の
  行が「この線路側 / W2 側」の 2 値になる。
- 適用範囲は対称の範囲に加えて両側の W/h が 0.1〜3、幅の比 ≤ 3。間隔が s/h 0.2 より狭いと
  細い側の C_P が負になる (Q2 + Q3 < 0)。回路はリアクタンスだけで解けるので、範囲外の参考値と
  してそのまま出し、注記で説明する (最初は「C_P > 0」を有効条件にしていたため、既定の FR4・
  間隔 0.2 mm で幅を入れると表から黙ってギャップの行が消えた — タブのテストで発見)。
- `.ofdx` は追加キー `gap_w2_mm` を 0 以外のときだけ書く (対称ギャップのファイルはバイト一致)。

検証 (ctest `circuit.discontinuity` 192 → 223 checks、selftest 12917 → 12920):
- 手計算 (PowerShell で式を打ち直した値。εr 9.8、h 0.635、W1 0.3 / W2 0.6 mm、s 0.2 mm):
  C_S、両側の C_P、両側の C_end を 1e-15 pF で。
- 両側を入れ替えると C_P が入れ替わり C_S は同じ。同じ幅なら対称の式と C・S とも一致。
- S を基準が両側で違う ABCD → S の別経路と 3 周波数で 1e-12 で一致、無損失。
- 幅の比 3 超・FR4 は範囲外、狭い間隔で細い側の C_P が負でも解けて無損失、不正な入力の拒否。
  タブ: 幅を入れると C_P が 2 値の行になり行数は同じ、保存と読み戻し、0 に戻すと対称に戻る。

### 遮音タブ: 素床の床衝撃音の予測 (EN 12354-2 附属書 B) (2026-12-28)

- 「床衝撃音」ページは素床の Ln,w (実測値 / 公表値) から床仕上げの ΔLw を引くだけで、
  素床が空なら「未計算」だった (「EN 12354-2 による素床 Ln,w の予測は未実装」と表示)。
- 素床の欄が空のとき、床下地が RC スラブなら EN 12354-2:2000 附属書 B (ISO 12354-2:2017
  附属書 C) の Ln,eq,0,w = 164 − 35 log10(m'/1 kg/m²) で予測するようにした
  (`core/ImpactSound`、Qt 非依存)。m' はスラブ厚 × 2300 kg/m³ (150 mm → 345、200 mm →
  460 kg/m²)。式の適用範囲は均質な重い床の 100〜600 kg/m² で、木造合板はその外なので予測せず
  「素床の Ln,w を入力してください」と理由を出す。実測値 / 公表値を入れればそちらが勝つ。
- 側路の補正 K (床と側壁の面密度から表で決まる) は含まないことを計算の説明に明記した
  (現場の L'n,w は数 dB 大きくなり得る)。天井・衝撃源の選択は引き続き計算に入らない
  (ヒントの文言をそう改めた)。

検証 (selftest 13030 → 13036、ctest 32 → 33):
- selftest `impact`: m' = 100 で 164 − 70 = 94 dB、10 倍で 35 dB 下がる、範囲の端
  (100 / 600 kg/m²)、不正な面密度の拒否、面密度 = 厚さ × 密度、RC 150 / 200 mm の手計算値
  (PowerShell、1e-12)。
- ctest `acoustics.impact_sound` (新規): 既定 (RC 150 mm、カーペット ΔLw 25) で 50.2 dB、
  RC 200 mm で 45.8 dB、木造は未計算、素床 78 dB を入れると 53.0 dB。

### 伝送線路: 主線路の両側で幅の違う T 分岐 (2026-12-28)

- T 分岐に「主線路の反対側 (ポート 2) の幅 Wb」を足した。既定は「同じ幅」(0) で従来のまま。
  幅を入れるとポート 1 側はこの線路、ポート 2 側は幅 Wb の線路になる。
- 式 (Hammerstad 1981) は元から腕 a・b を別々に持つ形 (`teeEquiv` の wa / wb と各腕の Z_L・εe)
  なので、`core/Discontinuity` は変えずタブから両側の線路を解いて渡すだけ。分岐の参照面までの
  線路は広い側の W/2 から測る。適用範囲の目安は両側の高次モード遮断の低い方。
- 表の行数は変えず、Z₀・参照面の移動・変成比の行が両側の値 (「この線路側 / Wb 側」) になる。
  S は各腕の線路の Z₀ を基準にする (ポート 2 は Wb の線路の Z₀)。
- `.ofdx` は追加キー `tee_wb_mm` を 0 以外のときだけ書く (従来の T 分岐のファイルはバイト一致)。
- クロスは対応しない: 出典 (Gupta ほか / Garg-Bahl) の式は向かい合う腕が同じ幅
  (ポート 1・3 が W1、2・4 が W2) の形だけで、向かい合う腕で幅が違う形の式が無い。
  「未実装」の欄はこの理由を書いた形に改めた。

検証 (ctest `circuit.discontinuity` 223 → 238 checks、selftest 12920 → 12923):
- 両側を入れ替えると a・b の変成比・参照面の移動・遮断が入れ替わり、分岐側 (d2・B_T) は同じ。
  分岐の線路は広い側から測る。範囲は両側の遮断の低い方。
- タブ: 幅を入れると 3 行が両側の値になり行数は同じ、1 GHz で範囲内、保存と読み戻し、
  0 に戻すと同じ幅に戻る。selftest: 同じ幅ならキーを書かない、往復、旧ファイルは既定値。

### 本体の窓: プロジェクトを開くのに 10 秒以上かかっていた (2026-12-28)

- 症状: ドメインが変わらないファイルを開くだけで 11〜19 秒、ドメインが変わるファイルでは
  28 秒固まっていた (コンテナ・offscreen の実測。室のメッシュの有無には関係しない)。
- 原因は 2 つ。
  1. `Theme::apply` が、内容が同じでも毎回 `qApp->setStyleSheet` を呼んでいた。Qt は内容を
     比べず、本体の窓の約 1.1 万個のウィジェットを塗り直す。しかも差し替えの場合、1 つの
     ウィジェットを階層の深さの回数 (平均 10 回強) 塗り直す (`QStyleSheetStyle::repolish`。
     Qt 6.4.2 のソースで確かめた。6.8.3 と 6.12.1 でも、差し替えだけ回数が増えることを実測した)。
  2. `.ofdx` のドメインが今と違うと、読み込みの途中の `setActiveDomain` が通知を出し、全タブの
     作り直しと当て直しが 2 回走っていた (1 回目は読みかけの内容)。
- 直し方: 同じ内容なら当て直さない。差し替えは「外す → 当てる」の 2 段にする (1 つにつき
  2 回で済む)。`Project::load` は読み終わってから `loaded` → `domainChanged` → `changed` を
  1 回ずつ出す (ドメインが変わらないときの従来の順と同じ)。
- Windows の Qt 6.8 では `QStyleHints::setColorScheme` (OS の明暗の指定) も、同じ値でもテーマの
  変更として扱われ、アイコンのキャッシュを捨てて窓を塗り直す (CI の Windows で見つかった)。
  明暗が変わるときだけ頼む。
- 実測 (Release、同じコンテナで他に何も動かさずに 1 回ずつ):

  | 操作 | 前 | 後 |
  |---|---|---|
  | 起動 (窓が出るまで) | 11.9 秒 | 3.8 秒 |
  | 電磁波のファイルを開く (同じドメイン) | 11.5 秒 | 0.4 秒 |
  | 電磁波 → 音響のホールを開く | 28.3 秒 | 2.9 秒 |
  | 同じホールを開き直す | 16.4 秒 | 0.3 秒 |
  | ドメインの切り替え | 14.3〜14.5 秒 | 3.0〜4.7 秒 |

- 当て直しに頼っていたコンボボックスも直した。Qt は最初に表示したときの幅を覚えるので、
  当て直しが無くなると、別のプロジェクトを開いたとき長い材料名や受音点名が切れる
  (`tabhelp::contentsCombo` で幅を中身に追従させる)。
- 解析グループの表は 6 列目に「削除」を置くのに 5 列しか無く、ボタンが行に入らず、開くたびに
  表の左上へ重なって溜まっていた (1 回に 6〜12 個)。列を足し、文字が切れない幅にした。
- 残り: 起動とドメインの切り替えの 3〜5 秒は、中身が変わる当て直し 1 回分と、全タブの構築・
  作り直しの時間。これより縮めるなら、開いていないタブを後回しにするのが次の手 (未着手)。

検証 (ctest `gui.project_open` 47 checks。Windows は OS の明暗を見る 1 件が加わり 48。
直す前のコードでは 10 件落ちる):
- 届いた `StyleChange` の数で、当て直しが同じドメインでは 0 回、ドメインとテーマの変更では
  1 回であること。1 ウィジェットあたりの回数が階層の深さに比例しないこと。通知の順と回数、
  通知の時点で `.ofdx` まで読み終わっていること。開き直してもウィジェットが増えないこと。
- ドメイン別のアクセント色がパレット・スタイルシート・実行ボタンの画素に出ること。
- 旧版と新版で、4 ドメインのエキスパート表示の全ページの画像 (窓とページ全体、728 枚) を
  比べた。違いは解析グループの表 (上の修正) と、左の一覧が先頭から表示されること (旧版は
  作り直しが 2 回走り、先頭の見出しが少し隠れていた) だけ。続けて 51 回開き (4 ドメインの間の
  16 通りの移り変わりをすべて含む)、開いた直後に保存した `.ofd` / `.ofdx` が旧版とバイト一致。

### メッシュの室の角での回折 (2026-12-29)

三角形メッシュの室 (ADR-0019) で、L 字の角やバルコニー・舞台の縁を回り込む音を幾何音響で
計算できるようにした。これまで回折するのは障害物の稜線だけで、室の角の影は無音だった。

- 音響ソルバータブの幾何音響の欄に「室の角でも回折する (メッシュの室)」を足した
  (`.ofdx` の `acoustic.ga.diffraction_room_edges`、既定オフ。オフではキーを書かない)。
  稜線の回折がオンのときだけ選べる。
- 計算は OpenAcoustics 側 (検証 (R) の room edge)。対応したソルバーが要る。
- 残り: 曲がった面に沿って回り込む音、壁の吸音を入れた回折 (剛な角として計算する)。

検証: selftest `ga-ofdx:` に 3 判定 (既定では書かない・保存・読み戻し)。

### メッシュの室の通し検証と、見つけた 2 件の修正 (2026-12-29)

三角形メッシュの室を、画面の操作だけで 取り込み → 設定 → 保存と開き直し → 低域・高域の
ソルバー (OpenAcoustics の実物) → 合成 → 実測 RIR 分析・室内音響タブ まで通した。

- L 字の室 (8 × 6 × 3 m) を、OBJ の取り込みと「室の一部」の直方体の 2 通りで作って比べた。
  低域の RIR はビット一致、残響時間 T20・T30 は 6 帯域とも差 0.01 秒以内。1 kHz の T20 は
  0.70 秒 (Eyring の式で 0.69 秒)。かまぼこ天井のひな形も最後まで通る。
- 直した 1: ソルバーの注意 (`solver.log` の `warning:` の行) が画面に出ていなかった。結果が
  無音になったときの注意も見えなかった。実行ログへ写し、件数を状態欄と合成の結果に出す。
- 直した 2: 合成の間、画面が約 2.2 秒止まっていた (主に標本化周波数の変換)。別スレッドに
  移した (最長 0.03〜0.07 秒)。出力はバイト一致。合成の途中で入力かプロジェクトが変わったら、
  結果を使わない。一括実行で合成に失敗したとき、前回の合成結果を設定し直すこともなくなった。

検証: ctest `geometry.room_mesh` に 6 判定 (注意の表示、一括実行、合成中の操作の禁止、
途中の変更)。実ソルバーでの通しは CI に入っていない (バイナリを同梱していないため)。
