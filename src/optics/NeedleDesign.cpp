// NeedleDesign.cpp — ニードル法による多層薄膜の設計 (層の挿入)
#include "optics/NeedleDesign.h"

#include <algorithm>
#include <cmath>

#include "optics/DampedLeastSquares.h"

namespace ofd {
namespace optics {
namespace {

using Stack = std::vector<NeedleLayer>;

bool stackOk(const NeedleProblem &p, const Stack &s)
{
    if (!p.valid) return false;
    for (const NeedleLayer &l : s)
        if (l.mat < 0 || l.mat >= p.materials || !(l.d_nm >= 0.0)) return false;
    return true;
}

// 評価点ごとの重みつき残差 √w (Q − goal)/tol
bool residuals(const NeedleProblem &p, const Stack &s, std::vector<double> &r)
{
    r.resize(p.points.size());
    std::vector<FilmLayer> film(s.size());
    for (size_t i = 0; i < p.points.size(); ++i) {
        const NeedleProblem::Point &pt = p.points[i];
        for (size_t j = 0; j < s.size(); ++j) {
            film[j] = pt.pal.mats[size_t(s[j].mat)];
            film[j].d_nm = s[j].d_nm;
        }
        double q = 0.0;
        int used = 0;
        for (Pol pol : { Pol::S, Pol::P }) {
            if (pt.target.pol == PolMode::S && pol == Pol::P) continue;
            if (pt.target.pol == PolMode::P && pol == Pol::S) continue;
            const FilmResponse f = filmResponse(pt.pal.n0, film, pt.pal.nsub,
                                                pt.pal.ksub, pt.lambda_nm,
                                                p.aoi_deg, pol);
            if (!f.valid) return false;
            q += (pt.target.q == Quantity::R) ? f.R : f.T;
            ++used;
        }
        r[i] = std::sqrt(pt.target.weight) * (q / used - pt.target.goal) / pt.target.tol;
    }
    return true;
}

double weightSum(const NeedleProblem &p)
{
    double w = 0.0;
    for (const NeedleProblem::Point &pt : p.points) w += pt.target.weight;
    return w;
}

// F² (評価できなければ負)
double merit2(const NeedleProblem &p, const Stack &s)
{
    std::vector<double> r;
    if (!residuals(p, s, r)) return -1.0;
    double ss = 0.0;
    for (double v : r) ss += v * v;
    return ss / weightSum(p);
}

// 層 at の深さ z に材料 mat を厚さ delta だけ差し込む。端 (z = 0 / d) では
// 厚さ 0 の層を作らず、隣が同じ材料ならそこへ足す
Stack inserted(const Stack &s, int at, double z, int mat, double delta)
{
    Stack out;
    auto add = [&out](int m, double d) {
        if (!(d > 0.0)) return;
        if (!out.empty() && out.back().mat == m) out.back().d_nm += d;
        else { NeedleLayer l; l.mat = m; l.d_nm = d; out.push_back(l); }
    };
    for (size_t j = 0; j < s.size(); ++j) {
        if (int(j) != at) { add(s[j].mat, s[j].d_nm); continue; }
        add(s[j].mat, z);
        add(mat, delta);
        add(s[j].mat, s[j].d_nm - z);
    }
    return out;
}

// 薄すぎる層を捨て、隣り合う同じ材料をまとめる
Stack cleaned(const Stack &s, double minThick)
{
    Stack out;
    for (const NeedleLayer &l : s) {
        if (l.d_nm < minThick) continue;
        if (!out.empty() && out.back().mat == l.mat) out.back().d_nm += l.d_nm;
        else out.push_back(l);
    }
    return out;
}

// 膜厚の追い込み (減衰最小二乗)
Stack refined(const NeedleProblem &p, const Stack &s, double lo, double hi,
              int iterations = 80)
{
    if (s.empty()) return s;
    std::vector<double> x0(s.size());
    for (size_t j = 0; j < s.size(); ++j)
        x0[j] = std::min(std::max(s[j].d_nm, lo), hi);
    DlsOptions o;
    o.maxIterations = iterations;
    o.tolerance = 1e-9;
    o.step.assign(s.size(), 1e-3);
    o.lower.assign(s.size(), lo);
    o.upper.assign(s.size(), hi);
    Stack work = s;
    const DlsResult r = solve([&](const std::vector<double> &x, std::vector<double> &res) {
        for (size_t j = 0; j < x.size(); ++j) work[j].d_nm = std::max(0.0, x[j]);
        return residuals(p, work, res);
    }, x0, o);
    Stack out = s;
    const std::vector<double> &x = (r.ok && r.x.size() == s.size()) ? r.x : x0;
    for (size_t j = 0; j < s.size(); ++j) out[j].d_nm = std::min(std::max(x[j], lo), hi);
    return out;
}

// 追い込み → 薄い層の除去 → 下限つきで再び追い込み
Stack polished(const NeedleProblem &p, const Stack &s, const NeedleOptions &o)
{
    return refined(p, cleaned(refined(p, s, 0.0, o.maxThick_nm), o.minThick_nm),
                   o.minThick_nm, o.maxThick_nm);
}

} // namespace

NeedleProblem buildNeedleProblem(const PaletteAtLambda &pal,
                                 const std::vector<TargetBand> &targets,
                                 double aoi_deg)
{
    NeedleProblem p;
    if (!pal || targets.empty() || !(aoi_deg >= 0.0 && aoi_deg < 90.0)) return p;
    p.aoi_deg = aoi_deg;
    for (const TargetBand &t : targets) {
        if (!(t.tol > 0.0) || !(t.weight > 0.0)
            || !(t.lam0_nm > 0.0) || !(t.lam1_nm > 0.0)) return p;
        const int ns = std::max(1, t.samples);
        const double lo = std::min(t.lam0_nm, t.lam1_nm);
        const double hi = std::max(t.lam0_nm, t.lam1_nm);
        for (int i = 0; i < ns; ++i) {
            NeedleProblem::Point pt;
            pt.lambda_nm = (ns == 1) ? 0.5 * (lo + hi) : lo + (hi - lo) * i / (ns - 1);
            pt.target = t;
            if (!pal(pt.lambda_nm, pt.pal)) { ++p.skipped; continue; }
            if (p.points.empty()) p.materials = int(pt.pal.mats.size());
            else if (p.materials != int(pt.pal.mats.size())) return p;
            p.points.push_back(pt);
        }
    }
    p.valid = !p.points.empty() && p.materials > 0;
    return p;
}

double needleMerit(const NeedleProblem &p, const Stack &stack)
{
    if (!stackOk(p, stack)) return -1.0;
    const double f2 = merit2(p, stack);
    return (f2 >= 0.0) ? std::sqrt(f2) : -1.0;
}

std::vector<NeedlePoint> needleProfile(const NeedleProblem &p, const Stack &stack,
                                       int perLayer)
{
    std::vector<NeedlePoint> out;
    if (!stackOk(p, stack) || perLayer < 1) return out;
    const double base = merit2(p, stack);
    if (base < 0.0) return out;
    // F² は δ について滑らかなので片側差分で足りる (打ち切り誤差は O(δ))
    const double delta = 1e-3;
    for (int m = 0; m < p.materials; ++m) {
        for (size_t j = 0; j < stack.size(); ++j) {
            if (stack[j].mat == m) continue;
            for (int i = 0; i <= perLayer; ++i) {
                NeedlePoint n;
                n.at = int(j);
                n.mat = m;
                n.z_nm = stack[j].d_nm * i / perLayer;
                const double f2 = merit2(p, inserted(stack, n.at, n.z_nm, m, delta));
                if (f2 < 0.0) continue;
                n.p = (f2 - base) / delta;
                out.push_back(n);
            }
        }
    }
    return out;
}

NeedleResult needleOptimize(const NeedleProblem &p, const Stack &start,
                            const NeedleOptions &opt)
{
    NeedleResult out;
    if (!stackOk(p, start) || start.empty() || !(opt.minThick_nm > 0.0)
        || !(opt.maxThick_nm > opt.minThick_nm) || opt.perLayer < 1
        || opt.tryBest < 1) return out;
    const double f0 = needleMerit(p, start);
    if (f0 < 0.0) return out;

    // 出発点の膜厚を追い込む。良くならなければ元の設計のまま始める
    Stack cur = start;
    double f = f0;
    {
        const Stack s = polished(p, start, opt);
        const double fs = s.empty() ? -1.0 : needleMerit(p, s);
        if (fs >= 0.0 && fs < f) { cur = s; f = fs; }
    }
    out.meritStart = f0;
    out.meritRefined = f;
    out.history.push_back(f);

    static const double kTry[] = { 2.0, 5.0, 10.0, 20.0, 40.0, 80.0 };
    out.stop = NeedleStop::InsertionLimit;
    while (out.insertions < opt.maxInsertions) {
        if (int(cur.size()) >= opt.maxLayers) { out.stop = NeedleStop::LayerLimit; break; }
        const std::vector<NeedlePoint> prof = needleProfile(p, cur, opt.perLayer);
        // 層と材料ごとの谷 (P < 0 の極小) を候補にする。隣り合う標本を並べて
        // 試しても同じ谷に落ちるだけなので 1 つに絞る
        std::vector<NeedlePoint> cand;
        // 1 nm 入れても F² が 1e-6 も減らない場所は差分の打ち切り誤差と区別でき
        // ないので「負」とは数えない
        const double pMin = -1e-6 * f * f;
        for (size_t i = 0; i < prof.size(); ++i) {
            const NeedlePoint &n = prof[i];
            if (!(n.p < pMin)) continue;
            auto lower = [&](size_t k) {
                return prof[k].at == n.at && prof[k].mat == n.mat && prof[k].p < n.p;
            };
            if ((i > 0 && lower(i - 1)) || (i + 1 < prof.size() && lower(i + 1))) continue;
            cand.push_back(n);
        }
        if (cand.empty()) { out.stop = NeedleStop::Optimal; break; }
        std::stable_sort(cand.begin(), cand.end(),
                         [](const NeedlePoint &a, const NeedlePoint &b) { return a.p < b.p; });
        if (int(cand.size()) > opt.tryBest) cand.resize(size_t(opt.tryBest));

        Stack best;
        double fBest = f;
        bool tooMany = false;
        for (const NeedlePoint &n : cand) {
            // 厚さ 0 からでは追い込みが進みにくいので、良い初期厚さを先に選ぶ
            Stack trial;
            double fTrial = -1.0;
            for (double d : kTry) {
                const Stack s = inserted(cur, n.at, n.z_nm, n.mat, d);
                const double v = needleMerit(p, s);
                if (v >= 0.0 && (fTrial < 0.0 || v < fTrial)) { fTrial = v; trial = s; }
            }
            if (fTrial < 0.0) continue;
            const Stack s = polished(p, trial, opt);
            const double v = s.empty() ? -1.0 : needleMerit(p, s);
            if (!(v >= 0.0 && v < fBest)) continue;
            if (int(s.size()) > opt.maxLayers) { tooMany = true; continue; }
            fBest = v;
            best = s;
        }
        if (best.empty() || !(fBest <= f * (1.0 - opt.minGain))) {
            out.stop = tooMany ? NeedleStop::LayerLimit : NeedleStop::NoGain;
            break;
        }
        cur = best;
        f = fBest;
        ++out.insertions;
        out.history.push_back(f);
    }
    out.stack = cur;
    out.meritEnd = f;
    out.valid = true;
    return out;
}

NeedleResult materialOptimize(const NeedleProblem &p, const Stack &start,
                              const NeedleOptions &opt)
{
    NeedleResult out;
    if (!stackOk(p, start) || start.empty() || !(opt.minThick_nm > 0.0)
        || !(opt.maxThick_nm > opt.minThick_nm) || opt.tryBest < 1) return out;
    const double f0 = needleMerit(p, start);
    if (f0 < 0.0) return out;
    Stack cur = start;
    double f = f0;
    {
        const Stack s = polished(p, start, opt);
        const double fs = s.empty() ? -1.0 : needleMerit(p, s);
        if (fs >= 0.0 && fs < f) { cur = s; f = fs; }
    }
    out.meritStart = f0;
    out.meritRefined = f;
    out.history.push_back(f);

    const NeedleProblem::Point &mid = p.points[p.points.size() / 2];
    const std::vector<FilmLayer> &ref = mid.pal.mats;
    const double lamRef = mid.lambda_nm;
    out.stop = NeedleStop::InsertionLimit;
    while (out.insertions < opt.maxInsertions) {
        struct Trial { double f; Stack s; };
        std::vector<Trial> trials;
        for (size_t j = 0; j < cur.size(); ++j)
            for (int m = 0; m < p.materials; ++m) {
                if (m == cur[j].mat) continue;
                // 光学膜厚を保って替える。それが極値 (傾き 0) に乗ると追い込み
                // が動かないので、八分の一波長刻みの厚さも試して良い方から始め、
                // 短く追い込んだ Merit で順位を付ける
                const double nm = ref[size_t(m)].n;
                Stack s = cur;
                s[j].mat = m;
                const double same = cur[j].d_nm * ref[size_t(cur[j].mat)].n / nm;
                double dBest = same, vBest = -1.0;
                for (int q = 0; q <= 4; ++q) {
                    s[j].d_nm = q ? q * lamRef / (8.0 * nm) : same;
                    const double v = needleMerit(p, s);
                    if (v >= 0.0 && (vBest < 0.0 || v < vBest)) { vBest = v; dBest = s[j].d_nm; }
                }
                s[j].d_nm = dBest;
                s = refined(p, cleaned(s, 0.0), 0.0, opt.maxThick_nm, 10);
                const double v = needleMerit(p, s);
                if (v >= 0.0) trials.push_back({ v, s });
            }
        std::stable_sort(trials.begin(), trials.end(),
                         [](const Trial &a, const Trial &b) { return a.f < b.f; });
        if (int(trials.size()) > opt.tryBest) trials.resize(size_t(opt.tryBest));
        Stack best;
        double fBest = f;
        for (const Trial &t : trials) {
            const Stack s = polished(p, t.s, opt);
            const double v = s.empty() ? -1.0 : needleMerit(p, s);
            if (v >= 0.0 && v < fBest) { fBest = v; best = s; }
        }
        if (best.empty() || !(fBest <= f * (1.0 - opt.minGain))) {
            out.stop = NeedleStop::NoGain;
            break;
        }
        cur = best;
        f = fBest;
        ++out.insertions;
        out.history.push_back(f);
    }
    out.stack = cur;
    out.meritEnd = f;
    out.valid = true;
    return out;
}

} // namespace optics
} // namespace ofd
