// test_reverberation.cpp — 人工 RIR による EDT / T20 / T30 の検証。
// RT = 0.5 / 1.0 / 2.0 / 3.0 s、ノイズなし / 低ノイズ (-60 dB) /
// 高ノイズ (-35 dB) で ±5% 以内。動的範囲不足ケースでは valid = false。
#include <cstdio>
#include <limits>
#include <vector>

#include "../../src/acoustics/core/AcousticMetrics.h"
#include "../../src/acoustics/core/DirectSoundDetector.h"
#include "../../src/acoustics/core/RirAnalyzer.h"
#include "test_common.h"

using namespace ofd::acoustics;

namespace {

// 人工 RIR を生成し、直接音検出 → 指標計算まで行う
AcousticMetricsSet analyzeSynthetic(double rt, double noiseDb, unsigned seed) {
    testutil::SyntheticRirSpec spec;
    spec.rt60 = rt;
    spec.noiseFloorDb = noiseDb;
    spec.seed = seed;
    std::vector<double> h = testutil::makeSyntheticRir(spec);
    ArrayView<const double> hv(h.data(), h.size());
    DirectSoundResult d = detectDirectSound(hv, spec.sampleRateHz);
    CHECK(d.found);
    return computeAcousticMetrics(hv, spec.sampleRateHz, d.sampleIndex);
}

void expectRt(const MetricValue &m, double rt, const char *name) {
    CHECK(m.valid);
    if (!m.valid) {
        std::printf("  %s invalid: %s\n", name, m.warning.c_str());
        return;
    }
    CHECK_REL(m.value, rt, 0.05); // ±5%
}

void testAccuracy(double rt, double noiseDb, unsigned seed) {
    AcousticMetricsSet m = analyzeSynthetic(rt, noiseDb, seed);
    expectRt(m.edt, rt, "EDT");
    expectRt(m.t20, rt, "T20");
    expectRt(m.t30, rt, "T30");
    std::printf("  RT=%.2f noise=%.0f dB: EDT=%.4f (%+.2f%%)  "
                "T20=%.4f (%+.2f%%)  T30=%.4f (%+.2f%%)\n",
                rt, noiseDb, m.edt.value, 100.0 * (m.edt.value - rt) / rt,
                m.t20.value, 100.0 * (m.t20.value - rt) / rt, m.t30.value,
                100.0 * (m.t30.value - rt) / rt);
}

} // namespace

int main() {
    const double rts[4] = {0.5, 1.0, 2.0, 3.0};

    // ── ノイズなし ──
    std::printf("== noiseless ==\n");
    for (int i = 0; i < 4; ++i) testAccuracy(rts[i], -1000.0, 11u + i);

    // ── 低ノイズ (-60 dBFS) ──
    std::printf("== noise floor -60 dB ==\n");
    for (int i = 0; i < 4; ++i) testAccuracy(rts[i], -60.0, 22u + i);

    // ── 高ノイズ (-35 dBFS): 動的範囲不足 → T20/T30 は valid=false ──
    std::printf("== noise floor -35 dB (insufficient range) ==\n");
    {
        AcousticMetricsSet m = analyzeSynthetic(2.0, -35.0, 33u);
        CHECK(!m.t30.valid);
        CHECK(!m.t30.warning.empty());
        CHECK(m.t30.quality == AnalysisQuality::Invalid);
        CHECK(!m.t20.valid);
        CHECK(!m.t20.warning.empty());
        std::printf("  T30 warning: %s\n", m.t30.warning.c_str());
    }

    // ── RirAnalyzer 統合パイプライン (全帯域) ──
    std::printf("== RirAnalyzer full-band ==\n");
    {
        testutil::SyntheticRirSpec spec;
        spec.rt60 = 1.0;
        spec.noiseFloorDb = -60.0;
        std::vector<double> h = testutil::makeSyntheticRir(spec);

        RirAnalyzerConfig cfg;
        cfg.bandSet = BandSet::FullBandOnly;
        RirAnalyzer analyzer(cfg);
        AcousticResult<RirAnalysisResult> r = analyzer.analyze(
            ArrayView<const double>(h.data(), h.size()), spec.sampleRateHz);
        CHECK(r.success());
        if (r.success()) {
            const RirAnalysisResult &res = r.value();
            CHECK(res.directSound.found);
            CHECK(res.preprocess.nonFiniteCount == 0);
            CHECK(!res.preprocess.clippingDetected);
            CHECK(res.preprocess.dynamicRangeDb > 40.0);
            CHECK(res.bands.size() == 1);
            if (res.bands.size() == 1) {
                expectRt(res.bands[0].metrics.t30, spec.rt60, "T30(full)");
                expectRt(res.bands[0].metrics.t20, spec.rt60, "T20(full)");
            }
            CHECK(res.overallQuality != AnalysisQuality::Invalid);
            // 未校正なので絶対 SPL は valid にならない
            CHECK(!res.absoluteSplDb.valid);
        }
    }

    // ── RirAnalyzer 帯域分割 (既存互換 6 帯域, ゼロ位相) ──
    std::printf("== RirAnalyzer Compat6 bands ==\n");
    {
        testutil::SyntheticRirSpec spec;
        spec.rt60 = 1.0;
        std::vector<double> h = testutil::makeSyntheticRir(spec);

        RirAnalyzerConfig cfg;
        cfg.bandSet = BandSet::Compat6;
        cfg.zeroPhaseFiltering = true;
        RirAnalyzer analyzer(cfg);
        AcousticResult<RirAnalysisResult> r = analyzer.analyze(
            ArrayView<const double>(h.data(), h.size()), spec.sampleRateHz);
        CHECK(r.success());
        if (r.success()) {
            const RirAnalysisResult &res = r.value();
            CHECK(res.bands.size() == 6);
            // 白色雑音×指数包絡なので各帯域とも同じ RT になるはず。
            // 帯域分割後は統計ゆらぎが増えるため 1 kHz / 2 kHz 帯で確認。
            for (std::size_t b = 3; b <= 4 && b < res.bands.size(); ++b) {
                CHECK(res.bands[b].filterOk);
                const MetricValue &t30 = res.bands[b].metrics.t30;
                CHECK(t30.valid);
                if (t30.valid) {
                    CHECK_REL(t30.value, spec.rt60, 0.05);
                    std::printf("  band %s: T30=%.4f (%+.2f%%)\n",
                                res.bands[b].band.label.c_str(), t30.value,
                                100.0 * (t30.value - spec.rt60) / spec.rt60);
                }
            }
        }
    }

    // ── 直接音の後の無音の隙間 (ITDG) ──
    // 雑音の無い RIR (合成・幾何音響) では直接音と最初の反射の間が完全な
    // 無音になる。分析終了点を「平滑化包絡がノイズ基準 + margin を最初に
    // 下回った点」だけで決めると、隙間の中で打ち切って高い帯域の T30 が無効に
    // なっていた (2026-11-01 実測: 20 ms で 2k/4k、40 ms で 1k〜4k)。
    // 隙間の無い RIR の直接音と残響の尾の間に無音を差し込む (尾のサンプルは
    // そのまま後ろへずらす) ので、直接音も尾もエネルギーも同じ — 隙間の
    // 長さによらず T30 は変わらないはず (減衰の傾きは尾だけで決まる)
    std::printf("== silent gap after the direct sound ==\n");
    {
        testutil::SyntheticRirSpec spec;
        spec.rt60 = 1.5;
        spec.durationSeconds = 3.0;
        spec.directDelaySeconds = 0.05;
        // 尾は直接音より弱くする (RMS 0.02 = −34 dB)。終了点の探索は帯域包絡の
        // 最大点より後ろから始まるので、尾の最初の 5 ms が直接音より強いと
        // 隙間は探索範囲に入らず、従来の規則でも落ちない (RMS 0.05 では 0 件、
        // 0.02 では 6 隙間 × 6 帯域のうち 17 件が無効になるのを実測して選んだ)
        spec.decayNoiseRms = 0.02;
        spec.seed = 12345u;
        const std::vector<double> base = testutil::makeSyntheticRir(spec);
        const std::size_t d0 =
            static_cast<std::size_t>(spec.directDelaySeconds * spec.sampleRateHz + 0.5);

        RirAnalyzerConfig cfg;
        cfg.bandSet = BandSet::Compat6;
        RirAnalyzer analyzer(cfg);
        double ref[6] = {0, 0, 0, 0, 0, 0};
        const double gapsMs[6] = {0.0, 10.0, 20.0, 40.0, 80.0, 150.0};
        for (int g = 0; g < 6; ++g) {
            const std::size_t gap =
                static_cast<std::size_t>(gapsMs[g] * 1e-3 * spec.sampleRateHz + 0.5);
            std::vector<double> h(base.size() + gap, 0.0);
            for (std::size_t i = 0; i <= d0; ++i) h[i] = base[i];          // 直接音まで
            for (std::size_t i = d0 + 1; i < base.size(); ++i) h[i + gap] = base[i];
            AcousticResult<RirAnalysisResult> r = analyzer.analyze(
                ArrayView<const double>(h.data(), h.size()), spec.sampleRateHz);
            CHECK(r.success());
            if (!r.success()) continue;
            const std::vector<BandMetricsResult> &bands = r.value().bands;
            CHECK(bands.size() == 6);
            std::printf("  gap %3.0f ms:", gapsMs[g]);
            for (std::size_t b = 0; b < bands.size() && b < 6; ++b) {
                const MetricValue &t30 = bands[b].metrics.t30;
                CHECK(t30.valid);
                if (!t30.valid) {
                    std::printf(" %s=INVALID", bands[b].band.label.c_str());
                    continue;
                }
                std::printf(" %s=%.4f", bands[b].band.label.c_str(), t30.value);
                if (g == 0) {
                    ref[b] = t30.value;
                    // 1 つの雑音実現の帯域 T30 のばらつき (ISO 3382-2 で 125 Hz
                    // 約 7%) を見込んで、隙間なしの値は ±15% で入力の T と照合
                    CHECK_REL(t30.value, spec.rt60, 0.15);
                } else {
                    CHECK_REL(t30.value, ref[b], 0.005);
                }
            }
            std::printf("\n");
        }
    }

    // ── 校正状態: Absolute のときのみ絶対 SPL が valid ──
    {
        testutil::SyntheticRirSpec spec;
        spec.rt60 = 0.5;
        std::vector<double> h = testutil::makeSyntheticRir(spec);
        RirAnalyzerConfig cfg;
        cfg.bandSet = BandSet::FullBandOnly;
        cfg.calibration = CalibrationState::Absolute;
        cfg.calibrationOffsetDb = 94.0;
        RirAnalyzer analyzer(cfg);
        AcousticResult<RirAnalysisResult> r = analyzer.analyze(
            ArrayView<const double>(h.data(), h.size()), spec.sampleRateHz);
        CHECK(r.success());
        if (r.success()) CHECK(r.value().absoluteSplDb.valid);
    }

    // ── エラー系: 短すぎる入力 / 非有限値 ──
    {
        std::vector<double> shortSig(100, 0.0);
        shortSig[10] = 1.0;
        RirAnalyzer analyzer;
        AcousticResult<RirAnalysisResult> r = analyzer.analyze(
            ArrayView<const double>(shortSig.data(), shortSig.size()),
            48000.0);
        CHECK(!r.success());
        CHECK(r.errorCode() == AcousticErrorCode::InputTooShort);
    }
    {
        testutil::SyntheticRirSpec spec;
        spec.rt60 = 0.5;
        std::vector<double> h = testutil::makeSyntheticRir(spec);
        h[1000] = std::numeric_limits<double>::quiet_NaN();
        RirAnalyzer analyzer;
        AcousticResult<RirAnalysisResult> r = analyzer.analyze(
            ArrayView<const double>(h.data(), h.size()), spec.sampleRateHz);
        CHECK(!r.success());
        CHECK(r.errorCode() == AcousticErrorCode::NonFiniteSample);
    }

    return testutil::summary("test_reverberation");
}
