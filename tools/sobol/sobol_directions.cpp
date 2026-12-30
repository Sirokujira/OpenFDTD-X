// sobol_directions.cpp — core/MonteCarlo の Sobol' 方向数の初期値 (kSobolDims) を
// 作り直すための探索ツール。ビルドには含めない (手で 1 回コンパイルして実行する):
//
//   cl /utf-8 /O2 /EHsc sobol_directions.cpp && sobol_directions      (MSVC)
//   c++ -O2 -std=c++17 sobol_directions.cpp -o sd && ./sd             (GCC / Clang)
//
// 手順: GF(2) 上の原始多項式を次数順・a 昇順に 15 本取り (次元 2〜16)、次元を 1 つずつ
// 足すたびに、初期値 m_1..m_s (奇数、m_k < 2^k) の全候補のうち、既に決めた全次元との
// 2D 射影の t 値 (2^1〜2^12 点。生成行列の行の 1 次独立性で判定) の和が最小のものを選ぶ
// (同点は辞書順で先のもの)。出力の行をそのまま kSobolDims に貼る。数分かかる。
#include <cstdio>
#include <cstdint>
#include <vector>
typedef std::uint32_t u32;
static const int B = 32;
static const int MMAX = 12;            // 2^1..2^12 点の t 値を見る
// 次数 s の多項式 x^s + a_1 x^{s-1} + ... + a_{s-1} x + 1 (a = a_1..a_{s-1} のビット)
static bool primitive(int s, unsigned a) {
    // 多項式を整数で: bit s と bit 0 と a のビット
    unsigned p = (1u << s) | 1u;
    for (int l = 1; l <= s - 1; ++l) if ((a >> (s - 1 - l)) & 1u) p |= 1u << (s - l);
    // x の位数が 2^s - 1 なら原始的
    const unsigned order = (1u << s) - 1;
    unsigned x = 1;
    for (unsigned k = 1; k <= order; ++k) {
        x <<= 1; if (x & (1u << s)) x ^= p;
        if (x == 1) return k == order;
    }
    return false;
}
static std::vector<u32> dirs(int s, unsigned a, const std::vector<unsigned>& m) {
    std::vector<u32> v(B + 1, 0);
    if (s == 0) { for (int k = 1; k <= B; ++k) v[k] = 1u << (B - k); return v; }
    for (int k = 1; k <= B; ++k) {
        if (k <= s) v[k] = u32(m[k - 1]) << (B - k);
        else { u32 x = v[k - s] ^ (v[k - s] >> s);
               for (int l = 1; l <= s - 1; ++l) if ((a >> (s - 1 - l)) & 1u) x ^= v[k - l];
               v[k] = x; }
    }
    return v;
}
// 生成行列の行 r (r = 0..m-1): 各列 k の第 r ビット (上位から) → m ビットの行ベクトル
static u32 row(const std::vector<u32>& v, int r, int m) {
    u32 w = 0;
    for (int k = 1; k <= m; ++k) if ((v[k] >> (B - 1 - r)) & 1u) w |= 1u << (k - 1);
    return w;
}
static bool indep(std::vector<u32> rows) {
    for (size_t i = 0; i < rows.size(); ++i) {
        u32 piv = rows[i]; if (!piv) return false;
        u32 lb = piv & (~piv + 1);
        for (size_t j = i + 1; j < rows.size(); ++j) if (rows[j] & lb) rows[j] ^= piv;
    }
    return true;
}
static int tval(const std::vector<u32>& v1, const std::vector<u32>& v2, int m) {
    for (int t = 0; t <= m; ++t) {
        bool ok = true;
        for (int a = 0; a <= m - t && ok; ++a) {
            int b = m - t - a; std::vector<u32> rs;
            for (int r = 0; r < a; ++r) rs.push_back(row(v1, r, m));
            for (int r = 0; r < b; ++r) rs.push_back(row(v2, r, m));
            ok = indep(rs);
        }
        if (ok) return t;
    }
    return m;
}
int main() {
    // 原始多項式を次数順・a 昇順に並べる (次元 2..16 で 15 本)
    struct P { int s; unsigned a; };
    std::vector<P> polys;
    for (int s = 1; s <= 8 && polys.size() < 15; ++s)
        for (unsigned a = 0; a < (1u << (s - 1)) && polys.size() < 15; ++a)
            if (primitive(s, a)) polys.push_back({ s, a });
    std::vector<std::vector<u32>> done;
    done.push_back(dirs(0, 0, {}));
    for (const P& p : polys) {
        std::vector<unsigned> best; long bestScore = -1;
        // m_k は奇数で < 2^k。すべての組み合わせを辞書順に試す
        std::vector<unsigned> m(p.s, 1);
        for (;;) {
            std::vector<u32> v = dirs(p.s, p.a, m);
            long score = 0;
            for (const auto& w : done) for (int mm = 1; mm <= MMAX; ++mm) score += tval(w, v, mm);
            if (bestScore < 0 || score < bestScore) { bestScore = score; best = m; }
            int k = p.s - 1;
            while (k >= 0) { m[k] += 2; if (m[k] < (1u << (k + 1))) break; m[k] = 1; --k; }
            if (k < 0) break;
        }
        done.push_back(dirs(p.s, p.a, best));
        std::printf("{ %d, %u, {", p.s, p.a);
        for (size_t i = 0; i < best.size(); ++i) std::printf("%s%u", i ? ", " : " ", best[i]);
        std::printf(" } },   // score %ld\n", bestScore);
    }
    // 検証: 全組の最大 t
    int worst = 0;
    for (size_t i = 0; i < done.size(); ++i) for (size_t j = i + 1; j < done.size(); ++j)
        for (int mm = 1; mm <= MMAX; ++mm) { int t = tval(done[i], done[j], mm); if (t > worst) worst = t; }
    std::printf("worst t over all pairs (m<=%d): %d\n", MMAX, worst);
}
