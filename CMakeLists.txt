cmake_minimum_required(VERSION 3.21)
project(OpenFDTD_X
    VERSION 1.0.0
    DESCRIPTION "Multi-Domain FDTD GUI (EM / Optical / Acoustic / Underwater)"
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

# MSVC: ソースは UTF-8 (日本語コメント・文字列)。/utf-8 を付けないと日本語
# ロケール (コードページ 932) の PC で UTF-8 の文字列リテラルが Shift-JIS と
# して誤読され C2001 / C2017 になる (英語ロケールの CI では警告 C4819 止まりで
# 顕在化しない)。個別ターゲットの指定に漏れ (テスト生成ツール等) があったので
# 全ターゲットへ一律に付ける。
if(MSVC)
    add_compile_options(/utf-8)
endif()

# 日本語版 MSVC + Ninja のヘッダ依存 (docs/windows-cuda-mpi-build.md
# 「日本語版 MSVC のヘッダ依存」)。cl は /showIncludes の行頭をコンソールの
# 出力コードページで書き、CMake はそれを構成時のコードページで rules.ninja
# に記録する。リンク工程はリンク中だけコンソールを UTF-8 にするので、UTF-8
# でないコンソールで構成・ビルドすると大半の .obj で依存が記録されず、
# ヘッダを変えても再コンパイルされない (実測で 360 個中 318 個)。英語版
# MSVC は接頭辞が ASCII なので起きない。検出できる構成時に警告する。
if(MSVC AND CMAKE_GENERATOR MATCHES "Ninja" AND CMAKE_CL_SHOWINCLUDES_PREFIX)
    string(REGEX MATCH "[^ -~]" _ofdx_nonascii "${CMAKE_CL_SHOWINCLUDES_PREFIX}")
    if(_ofdx_nonascii)
        execute_process(COMMAND chcp.com OUTPUT_VARIABLE _ofdx_chcp
                        ERROR_QUIET RESULT_VARIABLE _ofdx_chcp_rc)
        string(REGEX MATCH "[0-9]+" _ofdx_cp "${_ofdx_chcp}")
        if(_ofdx_cp AND NOT _ofdx_cp STREQUAL "65001")
            message(WARNING
                "非英語版の MSVC を、UTF-8 でないコンソール (コードページ "
                "${_ofdx_cp}) で Ninja 構成しています。この組み合わせでは "
                "ヘッダの依存が記録されず、ヘッダを変えても .cpp が再コンパイル "
                "されません。`chcp 65001` してから構成とビルドをやり直して "
                "ください (既存の build は一度 --clean-first で作り直す)。"
                "tools/update-and-build.ps1 は自動でそうします。\n"
                "Non-English MSVC with Ninja is being configured from a non-UTF-8 "
                "console (code page ${_ofdx_cp}). Header dependencies will not be "
                "recorded, so header edits will not trigger rebuilds. Run "
                "`chcp 65001`, then configure and build again (rebuild an "
                "existing build directory once with --clean-first).")
        endif()
    endif()
endif()

# Qt6 Widgets is the only hard requirement (classic C++ Qt, NOT QML/Quick).
find_package(Qt6 REQUIRED COMPONENTS Widgets)
# Qt6::Network は「あれば使う」— 海洋データセットの直接ダウンロードだけに
# 使う。qt6-base-dev / Homebrew qt / Windows の Qt 6.8 いずれにも同梱
# されているが、見つからない構成でもビルドは通り、その場合ダイアログは
# 従来どおり「配布ページを開く + 手動取込」だけになる。
find_package(Qt6 COMPONENTS Network QUIET)

option(USE_HDF5   "Enable HDF5 time-series export"            OFF)
option(USE_LIBIGL "Use libigl for STL import + voxelization"  OFF)
option(BUILD_TESTS "Build the .ofd round-trip self test"      ON)
# STEP / IGES の変換ツール ofdx_step2mesh (OpenCASCADE 7.6 以上が要る)。GUI は
# これをリンクせず QProcess で起動するだけなので、OFF でも GUI は完全に動く
option(BUILD_STEP2MESH "Build the STEP/IGES to mesh converter (needs OpenCASCADE)" OFF)
option(BUILD_OPENUWA "Build the OpenUWA standalone underwater app" ON)

if(USE_HDF5)
    find_package(HDF5 REQUIRED COMPONENTS C)
endif()

if(USE_LIBIGL)
    include(FetchContent)
    set(LIBIGL_GLFW OFF CACHE BOOL "")
    set(LIBIGL_IMGUI OFF CACHE BOOL "")
    set(LIBIGL_OPENGL OFF CACHE BOOL "")
    set(LIBIGL_PNG OFF CACHE BOOL "")
    FetchContent_Declare(libigl
        GIT_REPOSITORY https://github.com/libigl/libigl.git
        GIT_TAG v2.5.0
    )
    FetchContent_MakeAvailable(libigl)
endif()

set(CORE_SOURCES
    src/core/Project.cpp
    src/core/LoadPlacement.cpp
    src/core/LoadPlacement.h
    src/core/Project.h
    src/core/Domain.h
    # コンポーネントライブラリの部品表とドメイン許可表 (ヘッダのみ)。
    # ComponentsTab / Viewport3D / selftest が共有する (二重管理の防止)
    src/core/ComponentCatalog.h
    # 外部音響ソルバー起動前の入力点検 (室外の音源・受音点など) —
    # AcousticSolverTab と selftest が共有する
    src/core/AcousticPreflight.cpp
    src/core/AcousticPreflight.h
    # 直方体でない室 (ADR-0017) の埋め草の計算と内外判定
    src/core/RoomFill.cpp
    src/core/RoomFill.h
    # 三角形メッシュの室 (ADR-0019) の点検・部位分け・格子合わせ
    src/core/RoomMesh.cpp
    src/core/RoomMesh.h
    # 曲がった壁・天井の室のひな形 (ADR-0019)
    src/core/RoomTemplate.cpp
    src/core/RoomTemplate.h
    # 左ナビのタブキー → カテゴリ対応表 (ヘッダのみ)。
    # MainWindow::buildLeftNav / selftest が共有する (二重管理の防止)
    src/core/NavCatalog.h
    src/core/Material.h
    src/core/Geometry.h
    src/core/Source.h
    src/core/MeshAxis.h
    src/core/PostOpts.h
    # ポスト作図の前提条件 (給電点/観測点/frequency1・2 の有無) — Qt Core のみ。
    # 出典は本家 post/ のコード。チェックしても図が出ない項目を UI で言うため
    src/core/PostPrereq.cpp
    src/core/PostPrereq.h
    src/core/GlassCatalog.cpp
    src/core/GlassCatalog.h
    src/core/RoomAcoustics.cpp
    src/core/RoomAcoustics.h
    # 受音点別 RIR WAV の自動割当 (可聴化タブ⑤の補助) — Qt Core のみ。
    # 対応規則 (完全一致 / rir 接頭接尾 / 唯一の rir.wav) を selftest から
    # テーブル駆動で検証する
    src/core/RirAutoAssign.cpp
    src/core/RirAutoAssign.h
    src/core/OperaHalls.h
    src/core/ProjectTemplates.cpp
    src/core/ProjectTemplates.h

    # FDTD 設定の検証計算 (メッシュ解像度計画 / 吸収境界の設計反射率 /
    # 収束履歴の解析 / 安定条件・分解能の判定) — Qt 非依存。
    # VerificationTab の計算実体で、selftest から解析解と直接突き合わせる
    src/core/FdtdVerification.cpp
    src/core/FdtdVerification.h

    # 製造ばらつきの入力分布 (正規/一様/レイリーの解析形) — Qt 非依存。
    # ToleranceTab の計算実体で、selftest からモーメント・被覆確率を検証する
    src/core/ToleranceStats.cpp
    src/core/ToleranceStats.h

    # 製造ばらつきのサンプリング (乱数 / ラテン超方格) と結果統計。
    # ToleranceStats が入力分布、こちらが標本と FoM 側 — Qt 非依存。
    src/core/MonteCarlo.cpp
    src/core/MonteCarlo.h

    # 音源の向き文字列 ("-Z 30°" 等) → 単位ベクトル。
    # 3D シーンの法線矢印と音源タブが共用する
    src/core/AimDirection.cpp
    src/core/AimDirection.h

    # デシベル量のエネルギー加算と寄与分析 (車内音響の騒音源の寄与) —
    # Qt 非依存。selftest から解析値 (等レベル 2 源で +3.01 dB 等) と照合する
    src/core/LevelSum.cpp
    src/core/LevelSum.h

    # 細分化領域 → 非均一メッシュ (xmesh/ymesh/zmesh の区間を割って分割数を
    # 増やす)。GeometryTab「自動細分化」の実体で、selftest から検証する
    src/core/MeshRefine.cpp
    src/core/MeshRefine.h

    # 微分を使わない箱制約付き最適化 (PSO / 実数値 GA) — Qt 非依存。
    # OptimizeTab の PSO / GA 手法の実体で、selftest から解析的に最適解が
    # 分かっているテスト関数と突き合わせる
    src/core/Optimizer.cpp
    src/core/Optimizer.h
    # トポロジー最適化の密度場パラメータ化 (フィルタ/射影/矩形分解) — Qt Core のみ
    src/core/DensityField.cpp
    src/core/DensityField.h
    # IlluminationOpts → レイトレースの系 (照明タブと光タブで共有)
    src/core/IlluminationScene.cpp
    src/core/IlluminationScene.h
    # 2 目的の非劣解集合 (Pareto フロント) — Qt 非依存
    src/core/ParetoFront.cpp
    src/core/ParetoFront.h
    # 系列どうしの突き合わせ (共通の軸・共通の単位へ揃える) — Qt 非依存
    src/core/SeriesCompare.cpp
    src/core/SeriesCompare.h
    # 整数次の第 1 種ベッセル関数 (円形開口: エアリー / 円形ピストン) — Qt 非依存
    src/core/Bessel.cpp
    src/core/Bessel.h
    # 送波器の指向パターン (BELLHOP .sbp の元) — Qt 非依存
    src/core/SourceDirectivity.cpp
    src/core/SourceDirectivity.h
    # BELLHOP の TL 断面 → 3D シーンの鉛直面 (座標と値の対応づけ)
    src/io/TlSlice.cpp
    src/io/TlSlice.h

    # 側路伝搬 (flanking) の経路合成 — Qt 非依存。SoundproofTab の合成 R'w と
    # 改善案の効果の計算実体で、selftest から合成則の恒等式と照合する
    src/core/FlankingTransmission.cpp
    src/core/FlankingTransmission.h
    src/core/ImpactSound.cpp
    src/core/ImpactSound.h

    # 伝送線路の準 TEM 解析 (閉形式の Z0 / eps_eff / γ / S パラメータ) —
    # Qt 非依存。TransmissionLineTab の計算実体で、selftest から厳密解
    # (同軸・平行 2 線・等角写像) と突き合わせる
    src/core/EyeDiagram.cpp
    src/core/TransmissionLine.cpp
    src/core/CoupledLines.cpp
    src/core/CoupledLines.h
    src/core/Discontinuity.cpp
    src/core/Discontinuity.h
    src/core/TransmissionLine.h

    # 受光器 (フォトダイオード) の雑音収支 (ショット / 熱 / RIN) — Qt 非依存。
    # SchematicTab「ノイズ・温度効果」の計算実体で、selftest から定義式と
    # 漸近形 (RIN 支配の SNR 頭打ち) を検証する
    src/core/ReceiverNoise.cpp
    src/core/ReceiverNoise.h

    # 実材料の分散 (公刊 Sellmeier) — Qt 非依存。selftest からも直接検証する
    src/optics/MaterialDispersion.cpp
    src/optics/MaterialDispersion.h

    # 多層薄膜の特性行列法 (Abeles) — Qt 非依存。ThinFilmTab の計算実体で、
    # selftest から解析解 (フレネル / 単層無反射 / 四分の一波長積層) と照合する
    src/optics/ThinFilmStack.cpp
    src/optics/ThinFilmStack.h
    # ニードル法 (層の挿入による薄膜設計) — ThinFilmTab の最適化設計
    src/optics/NeedleDesign.cpp
    src/optics/NeedleDesign.h

    # 薄膜の FDTD 検証 (入力の組み立てと S パラメータの表の読み取り)
    src/optics/FilmFdtd.cpp
    src/optics/FilmFdtd.h

    # 多層膜の周期記法 (Macleod 記法 `(H L)^12 H`) のパーサ — Qt 非依存
    src/optics/FilmNotation.cpp
    src/optics/FilmNotation.h

    # 自由キャリア (Drude / Soref-Bennett) の Δn・Δα — Qt 非依存。
    # MultiphysicsTab のプラズマ効果節の計算実体 (selftest から極限値と照合)
    src/optics/PlasmaDispersion.cpp
    src/optics/PlasmaDispersion.h

    # SAR の定義式と電波防護指針の指針値 (ICNIRP 2020 / IEEE C95.1 / FCC) —
    # Qt 非依存。SarTab の計算・規格値の実体 (selftest から手計算値と照合)
    src/em/SarMetrics.cpp
    src/em/SarMetrics.h

    # 見通し内リンクの電波伝搬モデル (Friis / 2 波 / 熱雑音 / Shannon) —
    # Qt 非依存。ChannelTab のチャネル特性表の計算実体で、selftest から
    # ITU-R P.525 の式・自由空間極限と照合する
    src/em/RadioPropagation.cpp
    src/em/RadioPropagation.h

    # EMC 規格の公表限度値 (CISPR 32 / FCC §15.109) とシールド遮蔽効果・
    # 挿入損失・ESD 電流の古典式 — Qt 非依存。EmcTab の数値の実体で、
    # selftest から規格値・定義式と照合する
    src/em/EmcStandards.cpp
    src/em/EmcStandards.h

    # 集中定数 RLC の |Z(f)| (直列/並列の解析式) — Qt 非依存。
    # CircuitSolversTab の結果ページの計算実体
    src/em/LumpedRlc.cpp
    src/em/LumpedRlc.h

    # 反射係数 Γ / S11 / VSWR とスミスチャートの目盛円 — Qt 非依存。
    # PlotPanel のスミスチャート表示の計算実体
    src/em/Reflection.cpp
    src/em/Reflection.h

    # 遠方界 (利得) → 測定距離での電界強度 [dBμV/m] の換算 — Qt 非依存。
    # EmcTab の放射エミッション予測の計算実体
    src/em/RadiatedEmission.cpp
    src/em/RadiatedEmission.h

    # レーダ断面積 (RCS) の単位換算 (m² / dBsm / λ² / πa²) — Qt 非依存。
    # ScatteringTab が <kernel>.log の cross section を表示するのに使う
    src/em/MieSphere.cpp
    src/em/MieSphere.h
    src/em/PatternMetrics.cpp
    src/em/PatternMetrics.h
    # 遠方界の全球積分から指向性 (far2d を使う) — Qt 非依存
    src/em/Directivity.cpp
    src/em/Directivity.h
    src/em/RadarCrossSection.cpp
    src/em/RadarCrossSection.h

    # ソルバ選定の目安 (電気サイズ / 分解能 / Schroeder 周波数 / Thorp 吸収) —
    # Qt 非依存。SolverSelectorTab の数値の計算実体
    src/core/SolverSelection.cpp
    src/core/SolverSelection.h

    src/io/OfdIO.cpp
    src/io/OfdPreview.cpp
    src/io/RefractiveIndexDb.cpp
    src/io/OfdIO.h
    src/io/ActivationCurve.cpp
    src/io/ActivationCurve.h
    src/io/BeamPatternCsv.cpp
    # 実測 n,k テーブルの取込 (材料Explorer)。波長の単位は推測した根拠ごと返す
    src/io/NkCsv.cpp
    src/io/NkCsv.h
    # 吸音率 α の取込 (室内音響)。NRC の定義 (ASTM C423) もここに閉じ込める
    src/io/AbsorptionCsv.cpp
    src/io/AbsorptionCsv.h
    # ボクセル化結果の断面 (プレビュー描画の計算側 — 絵と数を一致させる)
    src/io/VoxelSlice.cpp
    src/io/VoxelSlice.h
    # 形状・観測点を断面へ投影する (H5アニメの重ね描きの計算側)。
    # 断面と交わらないものは描かない判断もここに持つ
    src/io/SliceOverlay.cpp
    src/io/SliceOverlay.h
    # 取込メッシュの 3D プレビューの投影 (どこに写るかを決める側)
    src/io/MeshProjection.cpp
    src/io/MeshProjection.h
    # 断面上の直線に沿った線積分 (非一様格子・行 0 = +側 の規約込み)
    src/io/SliceLineIntegral.cpp
    src/io/SliceLineIntegral.h
    # ASCII DXF の 2D 輪郭 (LINE / LWPOLYLINE のみ) — 遮音の仕切壁面積
    src/io/DxfOutline.cpp
    src/io/DxfOutline.h
    # 直交する複数断面を互いの交線で小片に切り分ける (3D の前後判定)
    src/io/SlicePieces.cpp
    src/io/SlicePieces.h
    src/io/BellhopIO.cpp
    src/io/BellhopIO.h
    # BELLHOP の到達ファイル (.arr) 読み取りと受信インパルス応答の合成。
    # 水中の可聴化の入口 — selftest から合成結果を直接検証する
    src/io/ArrReader.cpp
    src/io/ArrReader.h
    # 回路パラメータ抽出ソルバ (OpenPEEC / OpenFEM) の入力生成。
    # CircuitSolversTab と selftest が共有する
    src/io/CircuitIO.cpp
    src/io/CircuitIO.h
    # SPICE ネットリスト (.cir/.sp) の読み取り → 集中定数素子 (R/L/C)。
    # 取り込んだ素子は .ofd の load 行としてカーネルまで届く
    src/io/GerberIO.cpp
    src/io/KicadPcb.cpp
    src/io/PcbBoard.cpp
    src/io/PcbPeec.cpp
    src/io/SpiceDeck.cpp
    src/io/SpiceDeck.h
    src/io/PcbBoard.h
    src/io/PcbPeec.h
    src/io/PhotonicNetlistIO.cpp
    src/io/PhotonicNetlistIO.h
    src/io/StrokePath.h
    src/io/SpiceNetlist.cpp
    src/io/SpiceNetlist.h
    src/io/BathymetryIO.cpp
    src/io/BathymetryIO.h
    # 配布ページ (HTML) からデータファイルへのリンクを抜き出す (Qt Core のみ)。
    # OeDownloadManager と selftest が共有する
    src/io/PageLinkScanner.cpp
    src/io/PageLinkScanner.h
    src/io/ShdReader.cpp
    src/io/ShdReader.h
    src/io/Touchstone.cpp
    src/io/Touchstone.h
    src/io/Tidy3dExporter.cpp
    src/io/Tidy3dExporter.h
    src/io/H5Writer.cpp
    src/io/H5Writer.h
    # 動画書き出しの純関数 (時間範囲→フレーム番号 / ffmpeg 引数の組み立て) —
    # ffmpeg を起動せずに selftest から検証するため GUI から切り離してある
    src/io/MovieExport.cpp
    src/io/MovieExport.h

    # 取込メッシュの修復 (頂点溶接 / 縮退三角形除去 / 法線統一) —
    # MeshDiagnostics の検出に対する修復側。selftest から直接検証する
    src/io/MeshRepair.cpp
    src/io/MeshRepair.h

    # 取込メッシュの主軸検出 (面積重み付き慣性主軸 + Jacobi 固有値分解)
    src/io/MeshAxes.cpp
    src/io/MeshAxes.h

    src/io/H5Reader.cpp
    src/io/H5Reader.h
    src/io/KernelResultReader.cpp
    src/io/KernelResultReader.h
    # 3D メッシュ取込 (STL バイナリ/ASCII, OBJ, PLY ascii/binary) — 自前パーサ。
    # 旧名 StlImporter (型別名として残してある)
    src/io/MeshImporter.cpp
    src/io/MeshImporter.h
    # STEP / IGES の変換ツール (外部プロセス) の引数・報告・探索
    src/io/CadConverter.cpp
    src/io/CadConverter.h
    # 取込メッシュの位相・幾何検査 (重複頂点 / 縮退三角形 / 境界・非多様体辺 /
    # 法線の向き) — Qt Widgets 非依存。GeometryTab「ジオメトリ検査」の検出側の
    # 実体で、selftest から既知メッシュの厳密な期待値と突き合わせる
    src/io/MeshDiagnostics.cpp
    src/io/MeshDiagnostics.h
    src/io/Voxelizer.cpp
    src/io/Voxelizer.h

    # カーネルの作図出力 (.ev2) のパーサ + QPainter 描き直し。
    # 形式は post/ev2d.c の出力そのまま — selftest が parse を直接検証する
    src/io/EvReader.cpp
    src/io/EvReader.h

    # GDSII (Calma Stream) の最小限の読み書き。外部ライブラリを足さない
    # 方針のため自前実装 — selftest が REAL8 のビット列と往復を検証する
    src/io/GdsIO.cpp
    src/io/GdsIO.h
    # GDS の多角形 → FDTD の直方体 (水平スラブ分解 + 押し出し)。
    # LayoutGDSTab の「FDTD へ渡す」の実体で、selftest から面積保存を検証する
    src/io/GdsGeometry.cpp
    src/io/GdsGeometry.h

    src/kernel/Runner.cpp
    src/kernel/Runner.h
    src/kernel/ChildProcess.h
    src/kernel/ScratchDir.h
    src/kernel/WorkDirLock.h

    # パラメータを振って同じカーネルを N 回まわす司会進行
    # (入射角スイープ)。カーネルは 1 実行 1 planewave なので
    # スイープは GUI 側の役目 — selftest が plan/collect を直接検証する
    src/kernel/SweepRunner.cpp
    src/kernel/SweepRunner.h

    # 掃引結果 → 目的関数 (FoM) の評価と最良点の選択。最適化タブの「掃引」の
    # 判断部分で、最大化/最小化の向きもここに集約する (呼び出し側に書かない)
    src/kernel/OptimizeFom.cpp
    src/kernel/OptimizeFom.h

    # 光導波路の断面固有モード (FDE) ソルバ — Qt 非依存。
    # selftest から解析解 (スラブ導波路の厳密解) と直接突き合わせる
    src/optics/FdeModeSolver.cpp
    src/optics/FdeModeSolver.h

    # フォトニック集積回路の回路レベル解析 (S 行列で素子を接続) — Qt 非依存。
    # SchematicTab の計算実体で、selftest からリング共振器の閉形式・
    # FSR = λ²/(ng L) と直接突き合わせる
    src/optics/CircuitImpulse.cpp
    src/optics/DampedLeastSquares.cpp
    src/optics/DistortionGrid.cpp
    src/optics/FieldCurvature.cpp
    src/optics/EncircledEnergy.cpp
    src/optics/Mtf.cpp
    src/optics/PhaseNoise.cpp
    src/optics/PhotonicCircuit.cpp
    src/optics/PhotonicCircuit.h

    # 曲がり導波路の共形変換と重なり積分 (Heiblum-Harris / Marcuse) —
    # Qt 非依存。ModeSolverTab の曲げ節の計算実体
    src/optics/BendWaveguide.cpp
    src/optics/BendWaveguide.h

    # 分散モデルの最小二乗フィットと診断 (残差 / 因果律 / 受動性) —
    # Qt 非依存。MaterialExplorerTab のフィット・診断表の計算実体
    src/optics/DispersionFit.cpp
    src/optics/DispersionFit.h
    # 分散モデルの閉形式 (Lorentz / Sellmeier)。Drude は PlasmaDispersion にある
    src/optics/DispersionModels.cpp
    src/optics/DispersionModels.h

    # CIE 表色系の測色計算 (等色関数は Wyman et al. 2013 の解析近似) —
    # Qt 非依存。IlluminationTab の測色表の計算実体
    src/optics/Colorimetry.cpp
    src/optics/Colorimetry.h

    # 光源スペクトルモデル (IlluminationOpts → 分光分布 → 測色量)
    src/optics/SourceSpectrum.cpp
    src/optics/SourceSpectrum.h

    # ディスプレイ / AR-VR 光学の解析式 (導波路 FOV・射出円錐・環境光CR) —
    # Qt 非依存。DisplayOpticsTab の評価表の計算実体
    src/optics/DisplayMetrics.cpp
    src/optics/DisplayMetrics.h

    # 順次光学系の近軸光線追跡 (y-nu) — Qt 非依存。
    # LensEditorTab の近軸諸元 / EFFL・PIMH・ISFN オペランドの計算実体
    src/optics/ParaxialTrace.cpp
    src/optics/ParaxialTrace.h
    src/optics/SeidelAberration.cpp
    src/optics/SeidelAberration.h

    # 順次光学系の実光線追跡 (厳密なスネルの法則) — Qt 非依存。
    # LensEditorTab のスポットダイアグラム / 光線収差図の計算実体
    src/optics/RayTrace.cpp
    src/optics/RayTrace.h
    # 実光線追跡による波面収差 (OPD) と Zernike 展開 — LensEditorTab の波面マップ
    src/optics/Wavefront.cpp
    src/optics/Wavefront.h

    # 非順次 (照明系) モンテカルロ・レイトレーサ — Qt 非依存。
    # IlluminationTab の配光量 (全光束・光学効率・ビーム角・均斉度) の計算実体
    src/optics/IlluminationTrace.cpp
    src/optics/IlluminationTrace.h
    # 波動 → 幾何 の橋渡し (ガウシアンビームの伝搬) — Qt 非依存
    src/optics/GaussianBeam.cpp
    src/optics/GaussianBeam.h

    # 配光ファイル (IES LM-63) の読み書き — 照明設計ソフトへの受け渡し。
    # selftest からも直接検証するため CORE_SOURCES に置く
    src/io/PhotometricIO.cpp
    src/io/PhotometricIO.h
    # orcwa の rcwa_efficiency.csv (書式はカーネルの writer が正)
    src/io/RcwaEfficiency.cpp
    src/io/RcwaEfficiency.h
    # メタサーフェスの位相ライブラリ (寸法 → 0 次透過率と位相)
    src/core/MetaPhase.cpp
    src/core/MetaPhase.h
    # 位相設計 (場所ごとの寸法の割り当て)
    src/core/MetaDesign.cpp
    src/core/MetaDesign.h
    # 参照データの (x, y) CSV — 検証タブと tidy3d タブで共有
    src/io/SeriesCsv.cpp
    src/io/SeriesCsv.h
    # 1/3 オクターブ帯域スペクトルの CSV 書出 (上の読み手で読み戻せる形式)
    src/io/BandSpectrumCsv.cpp
    src/io/BandSpectrumCsv.h

    # 音響編集・解析エンジン (audio-editor.jsx) — Qt 非依存の GUI 層 DSP。
    # selftest からも直接検証するため CORE_SOURCES に置く
    src/audio/AudioEditEngine.cpp
    src/audio/AudioEditEngine.h

    # 時間波形 → 窓関数つきスペクトル (ofd_post の feed.log / point.log を
    # 周波数領域で見るための後処理) — Qt 非依存。窓は AudioEditEngine の
    # ライブラリ、FFT は音響コアのものを使う (再実装しない)
    src/core/WaveformSpectrum.cpp
    src/core/WaveformSpectrum.h
)

set(GUI_SOURCES
    src/MainWindow.cpp
    src/MainWindow.h
    src/DomainBar.cpp
    src/DomainBar.h
    src/RightDock.cpp
    src/RightDock.h
    src/TabNavigator.cpp
    src/TabNavigator.h
    src/CenterPane.cpp
    src/CenterPane.h
    src/I18n.cpp
    src/I18n.h
    src/Theme.cpp
    src/Theme.h

    src/widgets/SectionBox.cpp
    src/widgets/SectionBox.h
    # 表示中のタブを計算書 (HTML / PDF) にする
    src/widgets/TabReport.cpp
    src/widgets/TabReport.h
    src/widgets/MiniPlot.cpp
    src/widgets/OfdPreviewDialog.cpp
    src/widgets/RefractiveIndexDialog.cpp
    src/widgets/MiniPlot.h
    # 配光曲線 (極座標) — IlluminationTab の配光表示
    src/widgets/PolarPlot.cpp
    src/widgets/PolarPlot.h
    src/widgets/FieldHeatmap.cpp
    src/widgets/FieldHeatmap.h
    src/widgets/MeshPreview.cpp
    src/widgets/MeshPreview.h
    src/widgets/UnitNav.cpp
    src/widgets/UnitNav.h
    src/widgets/Viewport3D.cpp
    src/widgets/Viewport3D.h
    src/widgets/PlotPanel.cpp
    src/widgets/PlotPanel.h
    src/widgets/LogConsole.cpp
    src/widgets/LogConsole.h
    src/widgets/EvCanvas.cpp
    src/widgets/EvCanvas.h
    src/widgets/EvViewer.cpp
    src/widgets/EvViewer.h
    src/widgets/AudioWaveformView.cpp
    src/widgets/AudioWaveformView.h

    # タブ間で共有する GUI ヘルパー (品質バッジ / 波形包絡線 / テキスト保存)
    src/tabs/TabHelpers.cpp
    src/tabs/TabHelpers.h
    src/tabs/TimeText.h

    src/tabs/GeneralTab.cpp
    src/tabs/GeneralTab.h
    src/tabs/MeshTab.cpp
    src/tabs/MeshTab.h
    src/tabs/MaterialTab.cpp
    src/tabs/MaterialTab.h
    src/tabs/GeometryTab.cpp
    src/tabs/GeometryTab.h
    # 形状タブの「室をモデルから作る (音響)」(ADR-0019)
    src/tabs/RoomMeshSection.cpp
    src/tabs/RoomMeshSection.h
    src/tabs/SourceTab.cpp
    src/tabs/SourceTab.h
    src/tabs/Post1Tab.cpp
    src/tabs/Post1Tab.h
    src/tabs/Post2Tab.cpp
    src/tabs/Post2Tab.h
    src/tabs/MetaPhasePanel.cpp
    src/tabs/MetaPhasePanel.h
    src/tabs/MetaDesignPanel.cpp
    src/tabs/MetaDesignPanel.h
    src/tabs/OpticalTab.cpp
    src/tabs/OpticalTab.h
    src/tabs/AcousticTab.cpp
    src/tabs/AcousticTab.h
    src/tabs/UnderwaterTab.cpp
    src/tabs/UnderwaterTab.h
    src/tabs/Tidy3dTab.cpp
    src/tabs/Tidy3dTab.h
    src/tabs/GlassCatalogTab.cpp
    src/tabs/GlassCatalogTab.h
    src/tabs/RoomAcousticsTab.cpp
    src/tabs/RoomAcousticsTab.h

    # Workbench 拡張タブ (design mock 全カテゴリ)
    src/tabs/SolverRegionTab.cpp
    src/tabs/SolverRegionTab.h
    src/tabs/MonitorsTab.cpp
    src/tabs/MonitorsTab.h
    src/tabs/PerFaceBCTab.cpp
    src/tabs/PerFaceBCTab.h
    src/tabs/ComponentsTab.cpp
    src/tabs/ComponentsTab.h
    src/tabs/MaterialExplorerTab.cpp
    src/tabs/MaterialExplorerTab.h
    src/tabs/LensEditorTab.cpp
    src/tabs/LensEditorTab.h
    src/tabs/LayoutGDSTab.cpp
    src/tabs/LayoutGDSTab.h
    src/tabs/SchematicTab.cpp
    src/tabs/SchematicTab.h
    src/tabs/PhotonicsSolversTab.cpp
    src/tabs/PhotonicsSolversTab.h
    src/tabs/AcousticSourceTab.cpp
    src/tabs/AcousticSourceTab.h
    src/tabs/OceanEnvironmentTab.cpp
    src/tabs/OceanEnvironmentTab.h
    src/tabs/SoundproofTab.cpp
    src/tabs/SoundproofTab.h
    src/tabs/OutdoorNoiseTab.cpp
    src/tabs/OutdoorNoiseTab.h
    src/tabs/CabinAcousticsTab.cpp
    src/tabs/CabinAcousticsTab.h
    src/tabs/UltrasoundTab.cpp
    src/tabs/UltrasoundTab.h
    src/tabs/FamilySolverTab.cpp
    src/tabs/FamilySolverTab.h
    src/tabs/SolverSelectorTab.cpp
    src/tabs/SolverSelectorTab.h
    src/tabs/VerificationTab.cpp
    src/tabs/VerificationTab.h
    src/tabs/OptimizeTab.cpp
    src/tabs/OptimizeTab.h
    src/tabs/ToleranceTab.cpp
    src/tabs/ToleranceTab.h
    src/tabs/ScriptsTab.cpp
    src/tabs/ScriptsTab.h
    src/tabs/MultiphysicsTab.cpp
    src/tabs/MultiphysicsTab.h
    src/tabs/AnalysisGroupsTab.cpp
    src/tabs/AnalysisGroupsTab.h
    src/tabs/DatasetsTab.cpp
    src/tabs/DatasetsTab.h
    src/tabs/H5ViewerTab.cpp
    src/tabs/H5ViewerTab.h
    src/tabs/InteropTab.cpp
    src/tabs/InteropTab.h
    src/tabs/AntennaCharTab.cpp
    src/tabs/AntennaCharTab.h
    src/tabs/TransmissionLineTab.cpp
    src/tabs/TransmissionLineTab.h
    src/tabs/ScatteringTab.cpp
    src/tabs/ScatteringTab.h
    src/tabs/CircuitSolversTab.cpp
    src/tabs/CircuitSolversTab.h

    # 応用画面 (em-applications.jsx / optical-applications.jsx)
    src/tabs/EmcTab.cpp
    src/tabs/EmcTab.h
    src/tabs/SarTab.cpp
    src/tabs/SarTab.h
    src/tabs/ChannelTab.cpp
    src/tabs/ChannelTab.h
    src/tabs/ThinFilmTab.cpp
    src/tabs/ThinFilmTab.h
    src/tabs/IlluminationTab.cpp
    src/tabs/IlluminationTab.h
    src/tabs/DisplayOpticsTab.cpp
    src/tabs/DisplayOpticsTab.h

    # ダイアログ (app.jsx / ansys-workflow.jsx のモーダル)
    src/dialogs/RunDialog.cpp
    src/dialogs/RunDialog.h
    src/dialogs/CloudDialog.cpp
    src/dialogs/CloudDialog.h
    src/dialogs/AppGalleryDialog.cpp
    src/dialogs/AppGalleryDialog.h
    src/dialogs/ResourceDialog.cpp
    src/dialogs/ResourceDialog.h
    src/dialogs/KernelPathDialog.cpp
    src/dialogs/KernelPathDialog.h
    src/dialogs/GettingStartedDialog.cpp
    src/dialogs/GettingStartedDialog.h

    # オペラ音響分析 (実測RIR分析) — Qt アダプターと分析タブ
    src/acoustics/qt/QtAcousticAdapter.cpp
    src/acoustics/qt/QtAcousticAdapter.h
    src/acoustics/qt/AcousticResultModel.cpp
    src/acoustics/qt/AcousticResultModel.h
    src/acoustics/qt/AcousticReportBuilder.cpp
    src/acoustics/qt/AcousticReportBuilder.h
    src/tabs/RirAnalysisTab.cpp
    src/tabs/RirAnalysisTab.h

    # フェーズ3〜5 — 歌唱分析 / 可聴化タブと外部音響ソルバーランナー
    src/tabs/VocalAnalysisTab.cpp
    src/tabs/VocalAnalysisTab.h
    src/tabs/AuralizationTab.cpp
    src/tabs/AuralizationTab.h
    src/kernel/AcousticRunner.cpp
    src/kernel/AcousticRunner.h

    # handoff2 デザイン差分 (audio-editor.jsx / pic-tools.jsx / opera-analysis.jsx)
    src/tabs/AudioEditorTab.cpp
    src/tabs/AudioEditorTab.h
    src/tabs/ModeSolverTab.cpp
    src/tabs/ModeSolverTab.h
    src/tabs/AcousticSolverTab.cpp
    src/tabs/AcousticSolverTab.h

    resources/openfdtd.qrc
)

# ── 共有 GUI ライブラリ ─────────────────────────────────────────────────────
# 本体 (openfdtd_x) と水中音響の分離アプリ (openuwa) が同じタブ実装を使うため、
# main.cpp を除く全 GUI/コアを一度だけコンパイルして両方からリンクする。
qt_add_library(ofdx_gui STATIC ${CORE_SOURCES} ${GUI_SOURCES})
target_include_directories(ofdx_gui PUBLIC src)
target_link_libraries(ofdx_gui PUBLIC Qt6::Widgets)
if(Qt6Network_FOUND)
    target_link_libraries(ofdx_gui PUBLIC Qt6::Network)
    target_compile_definitions(ofdx_gui PUBLIC OFD_USE_NETWORK)
endif()

if(USE_HDF5)
    target_link_libraries(ofdx_gui PUBLIC ${HDF5_C_LIBRARIES})
    target_include_directories(ofdx_gui PUBLIC ${HDF5_INCLUDE_DIRS})
    target_compile_definitions(ofdx_gui PUBLIC OFD_USE_HDF5)
endif()

if(USE_LIBIGL)
    target_link_libraries(ofdx_gui PUBLIC igl::core)
    target_compile_definitions(ofdx_gui PUBLIC OFD_USE_LIBIGL)
endif()

if(MSVC)
    target_compile_options(ofdx_gui PRIVATE /utf-8 /W3)
else()
    target_compile_options(ofdx_gui PRIVATE -Wall -Wextra)
endif()

# ── 本体 GUI ────────────────────────────────────────────────────────────────
# ── STEP / IGES 変換ツール (任意) ───────────────────────────────────────────
if(BUILD_STEP2MESH)
    # OCCT の版ファイルは完全一致しか認めないので、下限はここで確かめる
    find_package(OpenCASCADE REQUIRED)
    if("${OpenCASCADE_MAJOR_VERSION}.${OpenCASCADE_MINOR_VERSION}" VERSION_LESS 7.6)
        message(FATAL_ERROR "BUILD_STEP2MESH needs OpenCASCADE 7.6 or later")
    endif()
    # OCCT 7.8 で交換用ツールキットの名前が変わった (TKSTEP → TKDESTEP)
    if(TARGET TKDESTEP)
        set(OFDX_OCCT_LIBS TKDESTEP TKDEIGES)
    else()
        set(OFDX_OCCT_LIBS TKXDESTEP TKXDEIGES TKSTEP TKIGES)
    endif()
    list(APPEND OFDX_OCCT_LIBS TKXSBase TKXCAF TKLCAF TKCDF TKMesh TKBO TKPrim
        TKTopAlgo TKGeomAlgo TKBRep TKG3d TKMath TKernel)
    function(ofdx_link_occt target)
        target_include_directories(${target} SYSTEM PRIVATE ${OpenCASCADE_INCLUDE_DIR})
        target_link_libraries(${target} PRIVATE ${OFDX_OCCT_LIBS})
        # Qt 非依存なので moc を通さない
        set_target_properties(${target} PROPERTIES AUTOMOC OFF)
    endfunction()
    add_executable(ofdx_step2mesh tools/step2mesh/step2mesh.cpp)
    ofdx_link_occt(ofdx_step2mesh)
endif()

qt_add_executable(openfdtd_x src/main.cpp)
target_link_libraries(openfdtd_x PRIVATE ofdx_gui)

# ── OpenUWA: 水中音響 分離アプリ (OpenUWA-Underwater.html) ──────────────────
# ドメインタブを持たず水中固定。共有タブ (海洋環境/伝搬解析/音源/H5/連携) を
# そのまま再利用する派生シェル。
# BUILD_OPENUWA=OFF でこのターゲットだけを外せる (共有コード側には分岐を入れない)。
if(BUILD_OPENUWA)
    qt_add_executable(openuwa
        src/main_uwa.cpp
        src/UnderwaterWindow.cpp
        src/UnderwaterWindow.h
    )
    target_link_libraries(openuwa PRIVATE ofdx_gui)
    if(MSVC)
        target_compile_options(openuwa PRIVATE /utf-8 /W3)
    else()
        target_compile_options(openuwa PRIVATE -Wall -Wextra)
    endif()
    set_target_properties(openuwa PROPERTIES
        WIN32_EXECUTABLE ON
        MACOSX_BUNDLE    ON
    )
endif()

set_target_properties(openfdtd_x PROPERTIES
    WIN32_EXECUTABLE ON
    MACOSX_BUNDLE    ON
)

# ── Acoustic analysis core (Qt-free, strict C++14) ──────────────────────────
# 音響コアは意図的に C++14 に固定する (プロジェクト全体の C++17 とは独立)。
# Qt には一切リンクしない。
add_library(ofdx_acoustic_core STATIC
    src/acoustics/core/AcousticFdtdEstimator.cpp
    src/acoustics/core/AcousticMetrics.cpp
    # ラインアレイ / サブアレイの遠方界指向性合成 (音源タブのアレイページ)
    src/acoustics/core/ArrayDirectivity.cpp
    src/acoustics/core/BandFilter.cpp
    src/acoustics/core/SpeechTransmissionIndex.cpp
    src/acoustics/core/SoundStrength.cpp
    src/acoustics/core/ConvolutionEngine.cpp
    # 有理比ポリフェーズ Kaiser 窓 sinc リサンプラ (負債 #12) —
    # 可聴化の fs 不一致時に RIR をドライ側 fs へ変換する実体
    src/acoustics/core/Resampler.cpp
    # 低域 FDTD + 高域 幾何音響 のハイブリッド RIR 合成 (音源パルスの
    # 逆フィルタ + 相補な線形位相クロスオーバー)
    src/acoustics/core/HybridRir.cpp
    # 統計モデルの受聴位置 RIR (直接音 + 離散反射 + 帯域別指数減衰の拡散音)
    # — ホール解析タブの「各席の可聴化」が使う
    src/acoustics/core/StatisticalRir.cpp
    src/acoustics/core/Fft.cpp
    src/acoustics/core/FormantEstimator.cpp
    src/acoustics/core/VocalAnalyzer.cpp
    src/acoustics/core/DirectSoundDetector.cpp
    src/acoustics/core/NoiseFloorEstimator.cpp
    src/acoustics/core/ReflectionDetector.cpp
    src/acoustics/core/RirAnalyzer.cpp
    src/acoustics/core/SchroederDecay.cpp
    # 指数掃引正弦波 (ESS) の生成と逆畳み込み (Farina 2000) —
    # 実測 IR 取り込みの入口。線形応答と高調波を時間軸で分離する
    src/acoustics/core/SweepDeconvolution.cpp
    # 可聴化のドライ音源として使う帯域制限クリック (窓関数法) —
    # 無響の音声/音楽素材は同梱できないので、こちらで作れる音源を用意する
    src/acoustics/core/TestSignal.cpp
    # 建築遮音 (質量則/コインシデンス, ISO 717, ASTM E413, ASHRAE, STI) —
    # SoundproofTab の計算実体。selftest から規格の不変量と直接突き合わせる
    src/acoustics/core/SoundInsulation.cpp
    # 直方体室の音響固有モード (Rayleigh の閉形式) — CabinAcousticsTab の実体
    src/acoustics/core/RoomModes.cpp
    # 屋外騒音伝搬 (ISO 9613-2 幾何拡散 / 前川チャート / 環境基準) —
    # OutdoorNoiseTab の計算実体
    src/acoustics/core/EnvironmentalNoise.cpp
    # 集束超音波の軸上音場 (O'Neil 1949 の閉形式) と MI / Gol'dberg 数 —
    # UltrasoundTab の焦点音圧計算の実体
    src/acoustics/core/FocusedField.cpp
    src/acoustics/io/WavReader.cpp
    src/acoustics/io/WavWriter.cpp
)
target_include_directories(ofdx_acoustic_core PUBLIC src)

# GUI (QtAcousticAdapter 経由) から C++14 コアを利用する
target_link_libraries(ofdx_gui PUBLIC ofdx_acoustic_core)
set_target_properties(ofdx_acoustic_core PROPERTIES
    AUTOMOC               OFF
    CXX_STANDARD          14
    CXX_STANDARD_REQUIRED ON
    CXX_EXTENSIONS        OFF
)
if(MSVC)
    target_compile_options(ofdx_acoustic_core PRIVATE /utf-8 /W3)
else()
    target_compile_options(ofdx_acoustic_core PRIVATE -Wall -Wextra)
endif()

# ── Acoustic C API (stable C ABI over the core, C++14) ──────────────────────
add_library(ofdx_acoustic_c_api STATIC
    src/acoustics/c_api/openfdtd_x_acoustics.cpp
    src/acoustics/c_api/openfdtd_x_acoustics.h
)
target_link_libraries(ofdx_acoustic_c_api PUBLIC ofdx_acoustic_core)
set_target_properties(ofdx_acoustic_c_api PROPERTIES
    AUTOMOC               OFF
    CXX_STANDARD          14
    CXX_STANDARD_REQUIRED ON
    CXX_EXTENSIONS        OFF
)
if(MSVC)
    target_compile_options(ofdx_acoustic_c_api PRIVATE /utf-8 /W3)
else()
    target_compile_options(ofdx_acoustic_c_api PRIVATE -Wall -Wextra)
endif()

# ── Self test: .ofd round-trip against ../data/sample ───────────────────────
if(BUILD_TESTS)
    # QtAcousticAdapter は GUI 層 (C++17 + Qt) だが Widget に依存しないため、
    # 校正オフセットのゲート規則などを selftest から直接検証できる。
    qt_add_executable(ofdx_selftest ${CORE_SOURCES}
        src/acoustics/qt/QtAcousticAdapter.cpp
        src/acoustics/qt/QtAcousticAdapter.h
        # 一括レポート (AcousticReportBuilder) は Widget 非依存なので、
        # 未実行の明示・決定性 (同一入力 → 同一バイト列) を selftest で検証する
        # (I18n はレポートの見出し文言に使う — GUI_SOURCES 側なのでここで足す)
        src/I18n.cpp
        src/I18n.h
        src/acoustics/qt/AcousticResultModel.cpp
        src/acoustics/qt/AcousticResultModel.h
        src/acoustics/qt/AcousticReportBuilder.cpp
        src/acoustics/qt/AcousticReportBuilder.h
        # 可聴化の RIR サンプルレート注記 (rirSampleRateNotes) は 3 タブが
        # 共有する文言生成なので、GUI を起こさず selftest から検証する
        src/tabs/TabHelpers.cpp
        src/tabs/TabHelpers.h
        # MiniPlot の軸範囲 (MiniPlot::autoRange、静的な純関数) を検証する。
        # Widget のインスタンスは作らないので QApplication は要らない
        src/widgets/MiniPlot.cpp
        src/widgets/MiniPlot.h
        tests/selftest.cpp)
    target_include_directories(ofdx_selftest PRIVATE src)
    target_link_libraries(ofdx_selftest PRIVATE Qt6::Widgets ofdx_acoustic_core)
    if(USE_HDF5)
        # selftest は CORE_SOURCES (H5Writer/H5Reader を含む) を自前で
        # コンパイルするため、HDF5 の定義とリンクをここにも与える
        target_link_libraries(ofdx_selftest PRIVATE ${HDF5_C_LIBRARIES})
        target_include_directories(ofdx_selftest PRIVATE ${HDF5_INCLUDE_DIRS})
        target_compile_definitions(ofdx_selftest PRIVATE OFD_USE_HDF5)
    endif()
    set_target_properties(ofdx_selftest PROPERTIES
        WIN32_EXECUTABLE OFF
        MACOSX_BUNDLE    OFF
    )
endif()

# ── Acoustics tests (CTest) ──────────────────────────────────────────────────
if(BUILD_TESTS)
    enable_language(C)  # test_c_api.c は純 C (C99) としてコンパイルする
    enable_testing()

    # C++ 単体テスト (各 tests/acoustics/test_*.cpp → 個別実行ファイル)
    set(OFDX_ACOUSTIC_TESTS
        array
        bandfilter
        clarity
        clipping
        convolution
        direct_sound
        estimator
        fft
        formant
        inr
        sweep
        testsignal
        reflections
        reverberation
        sti
        strength
        vocal
        schroeder
        wav
        statrir
    )
    foreach(_t IN LISTS OFDX_ACOUSTIC_TESTS)
        add_executable(ofdx_test_${_t} tests/acoustics/test_${_t}.cpp)
        target_link_libraries(ofdx_test_${_t} PRIVATE ofdx_acoustic_core)
        set_target_properties(ofdx_test_${_t} PROPERTIES
            AUTOMOC               OFF
            CXX_STANDARD          14
            CXX_STANDARD_REQUIRED ON
            CXX_EXTENSIONS        OFF
        )
        add_test(NAME acoustics.${_t} COMMAND ofdx_test_${_t})
    endforeach()

    # C API テスト — 純 C (C99) としてコンパイルされることが検証項目
    add_executable(ofdx_test_c_api tests/acoustics/test_c_api.c)
    target_link_libraries(ofdx_test_c_api PRIVATE ofdx_acoustic_c_api)
    set_target_properties(ofdx_test_c_api PROPERTIES
        AUTOMOC             OFF
        C_STANDARD          99
        C_STANDARD_REQUIRED ON
        C_EXTENSIONS        OFF
    )
    add_test(NAME acoustics.c_api COMMAND ofdx_test_c_api)

    # ── 外部音響ソルバー疎結合 (フェーズ5) ────────────────────────────────
    # モックソルバー: 出力契約 (metadata.json / rir.wav / metrics.json /
    # solver.log) の実行可能な仕様を兼ねる純 C99 実行ファイル (ADR-0007)。
    add_executable(ofdx_mock_acoustic_solver
        tests/acoustics/mock_acoustic_solver.c)
    set_target_properties(ofdx_mock_acoustic_solver PROPERTIES
        AUTOMOC             OFF
        C_STANDARD          99
        C_STANDARD_REQUIRED ON
        C_EXTENSIONS        OFF
    )
    if(UNIX)
        # exp()/sqrt() のため (MSVC は libm 分離なし)
        target_link_libraries(ofdx_mock_acoustic_solver PRIVATE m)
    endif()

    # AcousticRunner 統合テスト: モック起動 → 進捗解析 → 契約検証 →
    # WavReader → RirAnalyzer (T30)。Qt 依存テストのため C++17 でよい
    # (音響コアの C++14 縛りの対象外)。AUTOMOC はグローバル設定 (ON) を
    # そのまま使う (AcousticRunner が Q_OBJECT を持つ)。
    qt_add_executable(ofdx_test_acoustic_runner
        tests/acoustics/test_acoustic_runner.cpp
        src/kernel/AcousticRunner.cpp
        src/kernel/AcousticRunner.h
    )
    target_include_directories(ofdx_test_acoustic_runner PRIVATE src)
    target_link_libraries(ofdx_test_acoustic_runner PRIVATE
        Qt6::Core ofdx_acoustic_core)
    set_target_properties(ofdx_test_acoustic_runner PROPERTIES
        WIN32_EXECUTABLE OFF
        MACOSX_BUNDLE    OFF
    )
    add_test(NAME acoustics.runner COMMAND ofdx_test_acoustic_runner
        $<TARGET_FILE:ofdx_mock_acoustic_solver>)

    # Fitzroy 残響式 (core/RoomAcoustics, rtFormula=2) の数値検証。
    # GUI コア (Qt 型を使う) のため ofdx_gui にリンクする (QApplication 不要)。
    qt_add_executable(ofdx_test_fitzroy tests/test_fitzroy.cpp)
    target_include_directories(ofdx_test_fitzroy PRIVATE src)
    target_link_libraries(ofdx_test_fitzroy PRIVATE ofdx_gui)
    set_target_properties(ofdx_test_fitzroy PROPERTIES
        WIN32_EXECUTABLE OFF
        MACOSX_BUNDLE    OFF
    )
    add_test(NAME roomac.fitzroy COMMAND ofdx_test_fitzroy)

    # 三角柱・錐台の外接範囲と、それを使う表示・形状変換
    qt_add_executable(ofdx_test_shape_bounds tests/test_shape_bounds.cpp)
    target_include_directories(ofdx_test_shape_bounds PRIVATE src)
    target_link_libraries(ofdx_test_shape_bounds PRIVATE ofdx_gui)
    set_target_properties(ofdx_test_shape_bounds PROPERTIES
        WIN32_EXECUTABLE OFF
        MACOSX_BUNDLE    OFF
    )
    add_test(NAME gui.shape_bounds COMMAND ofdx_test_shape_bounds)
    if(UNIX)
        set_tests_properties(gui.shape_bounds PROPERTIES
            ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    endif()

    # EMC / 屋外騒音 / 遮音設計の計算書 (タブを実際に動かして書き出す)
    qt_add_executable(ofdx_test_tab_report tests/test_tab_report.cpp)
    target_include_directories(ofdx_test_tab_report PRIVATE src)
    target_link_libraries(ofdx_test_tab_report PRIVATE ofdx_gui)
    set_target_properties(ofdx_test_tab_report PROPERTIES
        WIN32_EXECUTABLE OFF
        MACOSX_BUNDLE    OFF
    )
    add_test(NAME report.tab_report COMMAND ofdx_test_tab_report)
    if(UNIX)
        set_tests_properties(report.tab_report PROPERTIES
            ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    endif()

    # 外部プロセスの実行中にタブを消しても落ちないこと (kernel/ChildProcess.h)
    qt_add_executable(ofdx_test_tab_teardown tests/test_tab_teardown.cpp)
    target_include_directories(ofdx_test_tab_teardown PRIVATE src)
    target_link_libraries(ofdx_test_tab_teardown PRIVATE ofdx_gui)
    set_target_properties(ofdx_test_tab_teardown PROPERTIES
        WIN32_EXECUTABLE OFF
        MACOSX_BUNDLE    OFF
    )
    add_test(NAME gui.tab_teardown COMMAND ofdx_test_tab_teardown)
    if(UNIX)
        set_tests_properties(gui.tab_teardown PROPERTIES
            ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    endif()

    # 3D 表示の選択欄に出ている形式と、実際の描画が、起動直後から合うこと
    qt_add_executable(ofdx_test_viewport_style tests/test_viewport_style.cpp)
    target_include_directories(ofdx_test_viewport_style PRIVATE src)
    target_link_libraries(ofdx_test_viewport_style PRIVATE ofdx_gui)
    set_target_properties(ofdx_test_viewport_style PROPERTIES
        WIN32_EXECUTABLE OFF
        MACOSX_BUNDLE    OFF
    )
    add_test(NAME gui.viewport_style COMMAND ofdx_test_viewport_style)
    if(UNIX)
        set_tests_properties(gui.viewport_style PROPERTIES
            ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    endif()

    # 3D 表示の三角柱・角錐台・円錐台が、計算と同じ位置・大きさで描かれること
    qt_add_executable(ofdx_test_viewport_shapes tests/test_viewport_shapes.cpp)
    target_include_directories(ofdx_test_viewport_shapes PRIVATE src)
    target_link_libraries(ofdx_test_viewport_shapes PRIVATE ofdx_gui)
    set_target_properties(ofdx_test_viewport_shapes PROPERTIES
        WIN32_EXECUTABLE OFF
        MACOSX_BUNDLE    OFF
    )
    add_test(NAME gui.viewport_shapes COMMAND ofdx_test_viewport_shapes)
    if(UNIX)
        set_tests_properties(gui.viewport_shapes PROPERTIES
            ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    endif()

    # プロジェクトを開いたときの、配色の当て直しと読み込みの通知の回数
    qt_add_executable(ofdx_test_project_open tests/test_project_open.cpp)
    target_include_directories(ofdx_test_project_open PRIVATE src)
    target_link_libraries(ofdx_test_project_open PRIVATE ofdx_gui)
    set_target_properties(ofdx_test_project_open PROPERTIES
        WIN32_EXECUTABLE OFF
        MACOSX_BUNDLE    OFF
    )
    add_test(NAME gui.project_open COMMAND ofdx_test_project_open)
    if(UNIX)
        set_tests_properties(gui.project_open PROPERTIES
            ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    endif()

    # 回路・光回路のファイル (GDS 階層 / KiCad / Gerber / ネットリスト) の取込
    qt_add_executable(ofdx_test_circuit_files tests/test_circuit_files.cpp)
    target_include_directories(ofdx_test_circuit_files PRIVATE src)
    target_link_libraries(ofdx_test_circuit_files PRIVATE ofdx_gui)
    target_compile_definitions(ofdx_test_circuit_files PRIVATE
        OFDX_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/tests/data")
    set_target_properties(ofdx_test_circuit_files PROPERTIES
        WIN32_EXECUTABLE OFF
        MACOSX_BUNDLE    OFF
    )
    add_test(NAME import.circuit_files COMMAND ofdx_test_circuit_files)
    if(UNIX)
        set_tests_properties(import.circuit_files PROPERTIES
            ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    endif()

    # 遮音タブ「床衝撃音」の素床 Ln,w の予測 (core/ImpactSound — EN 12354-2 附属書 B)
    qt_add_executable(ofdx_test_impact_sound tests/test_impact_sound.cpp)
    target_include_directories(ofdx_test_impact_sound PRIVATE src)
    target_link_libraries(ofdx_test_impact_sound PRIVATE ofdx_gui)
    set_target_properties(ofdx_test_impact_sound PROPERTIES
        WIN32_EXECUTABLE OFF
        MACOSX_BUNDLE    OFF
    )
    add_test(NAME acoustics.impact_sound COMMAND ofdx_test_impact_sound)
    if(UNIX)
        set_tests_properties(acoustics.impact_sound PROPERTIES
            ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    endif()

    # SPICE の実行 (等価回路の挿入。PATH に ngspice があれば実行まで)
    qt_add_executable(ofdx_test_spice_deck tests/test_spice_deck.cpp)
    target_include_directories(ofdx_test_spice_deck PRIVATE src)
    target_link_libraries(ofdx_test_spice_deck PRIVATE ofdx_gui)
    set_target_properties(ofdx_test_spice_deck PROPERTIES
        WIN32_EXECUTABLE OFF
        MACOSX_BUNDLE    OFF
    )
    add_test(NAME circuit.spice_deck COMMAND ofdx_test_spice_deck)
    if(UNIX)
        set_tests_properties(circuit.spice_deck PROPERTIES
            ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    endif()

    # ソルバー設定タブの「この精度でメッシュを細かくする」(core/MeshRefine の refineToMaxSpacing)
    qt_add_executable(ofdx_test_solver_mesh_accuracy tests/test_solver_mesh_accuracy.cpp)
    target_include_directories(ofdx_test_solver_mesh_accuracy PRIVATE src)
    target_link_libraries(ofdx_test_solver_mesh_accuracy PRIVATE ofdx_gui)
    set_target_properties(ofdx_test_solver_mesh_accuracy PROPERTIES
        WIN32_EXECUTABLE OFF
        MACOSX_BUNDLE    OFF
    )
    add_test(NAME gui.solver_mesh_accuracy COMMAND ofdx_test_solver_mesh_accuracy)
    if(UNIX)
        set_tests_properties(gui.solver_mesh_accuracy PROPERTIES
            ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    endif()

    # 結合線路のクロストーク (core/CoupledLines)
    qt_add_executable(ofdx_test_coupled_lines tests/test_coupled_lines.cpp)
    target_include_directories(ofdx_test_coupled_lines PRIVATE src)
    target_link_libraries(ofdx_test_coupled_lines PRIVATE ofdx_gui)
    set_target_properties(ofdx_test_coupled_lines PROPERTIES
        WIN32_EXECUTABLE OFF
        MACOSX_BUNDLE    OFF
    )
    add_test(NAME circuit.coupled_lines COMMAND ofdx_test_coupled_lines)
    if(UNIX)
        set_tests_properties(circuit.coupled_lines PROPERTIES
            ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    endif()

    # 公差タブの要因表の編集を .ofdx に保存する (Project::toleranceSources)
    qt_add_executable(ofdx_test_tolerance_save tests/test_tolerance_save.cpp)
    target_include_directories(ofdx_test_tolerance_save PRIVATE src)
    target_link_libraries(ofdx_test_tolerance_save PRIVATE ofdx_gui)
    set_target_properties(ofdx_test_tolerance_save PROPERTIES
        WIN32_EXECUTABLE OFF
        MACOSX_BUNDLE    OFF
    )
    add_test(NAME gui.tolerance_save COMMAND ofdx_test_tolerance_save)
    if(UNIX)
        set_tests_properties(gui.tolerance_save PROPERTIES
            ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    endif()

    # 不連続部 (core/Discontinuity — マイクロストリップの直角ベンド / ステップ)
    qt_add_executable(ofdx_test_discontinuity tests/test_discontinuity.cpp)
    target_include_directories(ofdx_test_discontinuity PRIVATE src)
    target_link_libraries(ofdx_test_discontinuity PRIVATE ofdx_gui)
    set_target_properties(ofdx_test_discontinuity PROPERTIES
        WIN32_EXECUTABLE OFF
        MACOSX_BUNDLE    OFF
    )
    add_test(NAME circuit.discontinuity COMMAND ofdx_test_discontinuity)
    if(UNIX)
        set_tests_properties(circuit.discontinuity PROPERTIES
            ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    endif()

    # 遮音タブ「側路伝搬」の経路別 R の予測 (core/FlankingTransmission — EN 12354-1 簡易法)
    qt_add_executable(ofdx_test_soundproof_flanking tests/test_soundproof_flanking.cpp)
    target_include_directories(ofdx_test_soundproof_flanking PRIVATE src)
    target_link_libraries(ofdx_test_soundproof_flanking PRIVATE ofdx_gui)
    set_target_properties(ofdx_test_soundproof_flanking PROPERTIES
        WIN32_EXECUTABLE OFF
        MACOSX_BUNDLE    OFF
    )
    add_test(NAME acoustics.soundproof_flanking COMMAND ofdx_test_soundproof_flanking)
    if(UNIX)
        set_tests_properties(acoustics.soundproof_flanking PROPERTIES
            ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    endif()

    # 基板 → PEEC の導体網 (接続・直流抵抗。OFDX_PEEC_BIN があれば実カーネルも)
    qt_add_executable(ofdx_test_pcb_peec tests/test_pcb_peec.cpp)
    target_include_directories(ofdx_test_pcb_peec PRIVATE src)
    target_link_libraries(ofdx_test_pcb_peec PRIVATE ofdx_gui)
    set_target_properties(ofdx_test_pcb_peec PROPERTIES
        WIN32_EXECUTABLE OFF
        MACOSX_BUNDLE    OFF
    )
    add_test(NAME import.pcb_peec COMMAND ofdx_test_pcb_peec)
    if(UNIX)
        set_tests_properties(import.pcb_peec PROPERTIES
            ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    endif()

    # 屋外騒音タブの伝搬項 A_atm / A_gr / C_met (acoustics/core/EnvironmentalNoise — ISO 9613-2)
    qt_add_executable(ofdx_test_outdoor_noise tests/test_outdoor_noise.cpp)
    target_include_directories(ofdx_test_outdoor_noise PRIVATE src)
    target_link_libraries(ofdx_test_outdoor_noise PRIVATE ofdx_gui)
    set_target_properties(ofdx_test_outdoor_noise PROPERTIES
        WIN32_EXECUTABLE OFF
        MACOSX_BUNDLE    OFF
    )
    add_test(NAME acoustics.outdoor_noise COMMAND ofdx_test_outdoor_noise)
    if(UNIX)
        set_tests_properties(acoustics.outdoor_noise PROPERTIES
            ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    endif()

    # 形状タブの部品ごとの材料割当と小部品の除外 (タブを実際に動かす)
    qt_add_executable(ofdx_test_part_assignment tests/test_part_assignment.cpp)
    target_include_directories(ofdx_test_part_assignment PRIVATE src)
    target_link_libraries(ofdx_test_part_assignment PRIVATE ofdx_gui)
    set_target_properties(ofdx_test_part_assignment PROPERTIES
        WIN32_EXECUTABLE OFF
        MACOSX_BUNDLE    OFF
    )
    add_test(NAME geometry.part_assignment COMMAND ofdx_test_part_assignment)
    if(UNIX)      # 画面の無い環境でも動くように (Windows は既定のまま)
        set_tests_properties(geometry.part_assignment PROPERTIES
            ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    endif()

    # 形状タブの「室をモデルから作る」と、それを使う他のタブ (ADR-0019。タブを
    # 実際に動かし、計算はモックソルバーで回す)
    qt_add_executable(ofdx_test_room_mesh tests/test_room_mesh.cpp)
    target_include_directories(ofdx_test_room_mesh PRIVATE src)
    target_link_libraries(ofdx_test_room_mesh PRIVATE ofdx_gui)
    set_target_properties(ofdx_test_room_mesh PROPERTIES
        WIN32_EXECUTABLE OFF
        MACOSX_BUNDLE    OFF
    )
    add_test(NAME geometry.room_mesh COMMAND ofdx_test_room_mesh
        $<TARGET_FILE:ofdx_mock_acoustic_solver>)
    if(UNIX)
        set_tests_properties(geometry.room_mesh PROPERTIES
            ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    endif()

    # STEP / IGES の変換を通しで見る: 体積が閉形式で分かる CAD を作り、
    # ツールで変換し、GUI と同じ MeshImporter / MeshDiagnostics で読んで比べる
    if(BUILD_STEP2MESH)
        add_executable(ofdx_make_cad_samples tests/make_cad_samples.cpp)
        ofdx_link_occt(ofdx_make_cad_samples)
        qt_add_executable(ofdx_test_step2mesh tests/test_step2mesh.cpp)
        target_include_directories(ofdx_test_step2mesh PRIVATE src)
        target_link_libraries(ofdx_test_step2mesh PRIVATE ofdx_gui)
        set_target_properties(ofdx_test_step2mesh PROPERTIES
            WIN32_EXECUTABLE OFF
            MACOSX_BUNDLE    OFF
        )
        # 色のある STEP を実際のタブへ取り込む (割当の方式「色から」)
        add_test(NAME geometry.part_colors COMMAND ofdx_test_part_assignment
            $<TARGET_FILE:ofdx_step2mesh> $<TARGET_FILE:ofdx_make_cad_samples>)
        if(UNIX)
            set_tests_properties(geometry.part_colors PROPERTIES
                ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
        endif()
        add_test(NAME cad.step2mesh COMMAND ofdx_test_step2mesh
            $<TARGET_FILE:ofdx_step2mesh> $<TARGET_FILE:ofdx_make_cad_samples>
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/data/cad)
    endif()

    # 最適化タブの「ベイズ」手法 (core/Optimizer の Method::Bayesian)
    qt_add_executable(ofdx_test_optimize_bayes tests/test_optimize_bayes.cpp)
    target_include_directories(ofdx_test_optimize_bayes PRIVATE src)
    target_link_libraries(ofdx_test_optimize_bayes PRIVATE ofdx_gui)
    set_target_properties(ofdx_test_optimize_bayes PROPERTIES
        WIN32_EXECUTABLE OFF
        MACOSX_BUNDLE    OFF
    )
    add_test(NAME gui.optimize_bayes COMMAND ofdx_test_optimize_bayes)
    if(UNIX)
        set_tests_properties(gui.optimize_bayes PROPERTIES
            ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    endif()

    # Runner の MPI 統合テスト (実カーネルを mpiexec 経由で起動する)。
    # selftest は Runner の純関数だけを見るので、実際に mpiexec を起動して
    # 完走し結果が CPU 実行と一致するところはこちらで見る。実カーネルが
    # 要るため $OFDX_OFD_BIN が無ければテスト側が skip して 0 を返す。
    qt_add_executable(ofdx_test_runner_mpi tests/test_runner_mpi.cpp)
    target_include_directories(ofdx_test_runner_mpi PRIVATE src)
    target_link_libraries(ofdx_test_runner_mpi PRIVATE ofdx_gui)
    set_target_properties(ofdx_test_runner_mpi PROPERTIES
        WIN32_EXECUTABLE OFF
        MACOSX_BUNDLE    OFF
    )
    add_test(NAME kernel.runner_mpi COMMAND ofdx_test_runner_mpi
        ${CMAKE_CURRENT_SOURCE_DIR}/tests/data)

    # 人工 RIR 生成 CLI (wav はコミットせず実行時に生成する)
    add_executable(ofdx_generate_synthetic_rir
        tests/generators/generate_synthetic_rir.cpp)
    target_link_libraries(ofdx_generate_synthetic_rir PRIVATE ofdx_acoustic_core)
    set_target_properties(ofdx_generate_synthetic_rir PROPERTIES
        AUTOMOC               OFF
        CXX_STANDARD          14
        CXX_STANDARD_REQUIRED ON
        CXX_EXTENSIONS        OFF
    )
endif()
