// Project.cpp
#include "Project.h"
#include "../io/OfdIO.h"

#include <QFileInfo>
#include <QSignalBlocker>
#include <cmath>
#include <utility>

using namespace ofd;

// ── 光ドメイン: TPA / パワースイープ入力の妥当性 ─────────────────────────────
bool ofd::isValidTpaBeta(double beta_cmGW)
{
    return beta_cmGW > 0.0 && std::isfinite(beta_cmGW);
}

bool ofd::isValidPowerSweepRange(double pmin_W, double pmax_W)
{
    return pmin_W > 0.0 && pmax_W >= pmin_W &&
           std::isfinite(pmin_W) && std::isfinite(pmax_W);
}

// ── 光ドメイン: RCWA 層スタックの妥当性 ─────────────────────────────────────
bool ofd::isValidRcwaLayer(const RcwaLayer &layer)
{
    // 実部が負 (金属) は損失 (虚部 > 0) があるときだけ受け付ける。
    // カーネルは「実部も虚部もゼロ」と「負の虚部 (利得)」だけを弾く。
    auto epsOk = [](double re, double im) {
        return std::isfinite(re) && std::isfinite(im) && im >= 0.0 &&
               (re > 0.0 || im > 0.0);
    };
    return epsOk(layer.eps1, layer.eps1i) && epsOk(layer.eps2, layer.eps2i) &&
           std::isfinite(layer.fill) && layer.fill >= 0.0 && layer.fill <= 1.0 &&
           std::isfinite(layer.fill_y) && layer.fill_y >= 0.0 && layer.fill_y <= 1.0 &&
           std::isfinite(layer.thickness_nm) && layer.thickness_nm >= 0.0;
}

bool ofd::isValidRcwaPole(const RcwaPole &pole, int nLayers)
{
    return pole.layer >= 1 && pole.layer <= nLayers &&
           (pole.side == 1 || pole.side == 2) &&
           std::isfinite(pole.einf) && std::isfinite(pole.ae_rad_s) &&
           std::isfinite(pole.be_rad_s) && pole.be_rad_s >= 0.0 &&
           std::isfinite(pole.ce_rad_s) && pole.ce_rad_s >= 0.0;
}

bool ofd::isValidRcwaConfig(const QVector<RcwaLayer> &layers,
                            const QVector<RcwaPole> &poles)
{
    if (!isValidRcwaStack(layers)) return false;
    for (const RcwaPole &q : poles)
        if (!isValidRcwaPole(q, layers.size())) return false;
    return true;
}

bool ofd::isValidRcwaIncidence(double theta_deg, double phi_deg)
{
    return std::isfinite(theta_deg) && std::isfinite(phi_deg) &&
           theta_deg > -90.0 && theta_deg < 90.0;
}

bool ofd::rcwaWritesIncidence(double theta_deg, double phi_deg, bool planewaveEnabled)
{
    return planewaveEnabled || theta_deg != 0.0 || phi_deg != 0.0;
}

bool ofd::rcwaNeeds2D(bool rcwa2d, const QVector<RcwaLayer> &layers)
{
    if (rcwa2d) return true;
    for (const RcwaLayer &l : layers)
        if (l.fill_y < 1.0) return true;
    return false;
}

bool ofd::rcwaNeeds2D(const OpticalOpts &o)
{
    return rcwaNeeds2D(o.rcwa2d, o.rcwaLayerList) || !o.rcwaShapes.isEmpty();
}

bool ofd::isValidRcwaShape(const RcwaShape &shape, int nLayers,
                           double periodX_nm, double periodY_nm)
{
    double rx = shape.rx_nm;
    double ry = (shape.ellipse || shape.rect) ? shape.ry_nm : shape.rx_nm;
    if (!(shape.layer >= 2 && shape.layer <= nLayers - 1 &&
          std::isfinite(shape.cx_nm) && std::isfinite(shape.cy_nm) &&
          std::isfinite(rx) && std::isfinite(ry) && rx > 0.0 && ry > 0.0))
        return false;
    if (shape.rect && shape.angle_deg != 0.0) {
        if (!std::isfinite(shape.angle_deg)) return false;
        const double a = std::fabs(std::remainder(shape.angle_deg, 180.0));   // 0..90
        if (std::fabs(a - 90.0) < 1e-9) {          // カーネルは縦横を入れ替えて解く
            std::swap(rx, ry);
        } else if (a >= 1e-9) {
            const double t = a * 3.14159265358979323846 / 180.0;
            const double c = std::cos(t), s = std::sin(t);
            return 0.5 * (rx * c + ry * s) <= periodX_nm
                   && 0.5 * (rx * s + ry * c) <= periodY_nm;
        }
    }
    return rx <= periodX_nm && ry <= periodY_nm;
}

bool ofd::isValidRcwaRaster(int raster)
{
    return raster >= 4 && raster <= 1024;
}

bool ofd::rcwaLatticeCell(int lattice, double a_nm, double rOverA, int layer,
                          RcwaLatticeCell *out)
{
    if (!out || !std::isfinite(a_nm) || !(a_nm > 0.0) ||
        !std::isfinite(rOverA) || !(rOverA > 0.0) || rOverA > 1.0)
        return false;
    const double r = rOverA * a_nm;
    const double s3 = std::sqrt(3.0);
    auto circle = [layer, r](double cx, double cy) {
        RcwaShape sh;
        sh.layer = layer;
        sh.cx_nm = cx; sh.cy_nm = cy;
        sh.rx_nm = sh.ry_nm = r;
        return sh;
    };
    RcwaLatticeCell c;
    switch (lattice) {
    case 0:   // 三角: 長方形セルの角と中心
        c.periodX_nm = a_nm;
        c.periodY_nm = s3 * a_nm;
        c.shapes = { circle(0.0, 0.0), circle(0.5 * a_nm, 0.5 * s3 * a_nm) };
        break;
    case 1:   // 正方: 中心
        c.periodX_nm = c.periodY_nm = a_nm;
        c.shapes = { circle(0.5 * a_nm, 0.5 * a_nm) };
        break;
    case 2: { // ハニカム: 三角格子の各点に y 方向に d = a/√3 離れた 2 点
        const double d = a_nm / s3;
        const double yc = 0.5 * s3 * a_nm;
        c.periodX_nm = a_nm;
        c.periodY_nm = s3 * a_nm;
        // (0, −d/2) は周期で (0, Λy − d/2) に折り返して表のセル内に置く
        c.shapes = { circle(0.0, 0.5 * d), circle(0.0, c.periodY_nm - 0.5 * d),
                     circle(0.5 * a_nm, yc - 0.5 * d),
                     circle(0.5 * a_nm, yc + 0.5 * d) };
        break;
    }
    default:
        return false;
    }
    *out = c;
    return true;
}

// セルの周期と形状を o の RCWA 設定へ反映する (対象層の形状だけ置き換える)
static int applyRcwaCell(OpticalOpts &o, int layer, const RcwaLatticeCell &c)
{
    if (layer < 2 || layer > o.rcwaLayerList.size() - 1)
        return 2;
    o.rcwaPeriodX = c.periodX_nm;
    o.rcwaPeriodY = c.periodY_nm;
    o.rcwa2d = true;
    QVector<RcwaShape> kept;
    for (const RcwaShape &sh : o.rcwaShapes)
        if (sh.layer != layer) kept.push_back(sh);
    o.rcwaShapes = kept + c.shapes;
    return 0;
}

int ofd::applyRcwaLattice(OpticalOpts &o, int layer)
{
    RcwaLatticeCell c;
    if (!rcwaLatticeCell(o.phcLattice, o.phcA_nm, o.phcRoverA, layer, &c))
        return 1;
    return applyRcwaCell(o, layer, c);
}

bool ofd::rcwaMetaCell(int metaShape, double period_nm, double diameter_nm,
                       double crossL_nm, double crossW_nm, int layer,
                       RcwaLatticeCell *out)
{
    // NaN は比較がすべて偽になるので、正の条件の否定で弾く
    if (!out || !std::isfinite(period_nm) || !(period_nm > 0.0)) return false;
    RcwaShape sh;
    sh.layer = layer;
    sh.cx_nm = sh.cy_nm = 0.5 * period_nm;
    RcwaLatticeCell c;
    c.periodX_nm = c.periodY_nm = period_nm;
    if (metaShape == 0 || metaShape == 1) {
        if (!(diameter_nm > 0.0 && diameter_nm <= period_nm)) return false;
        sh.rx_nm = sh.ry_nm = 0.5 * diameter_nm;
        c.shapes = { sh };
    } else if (metaShape == 2) {
        if (!(crossW_nm > 0.0 && crossW_nm <= crossL_nm && crossL_nm <= period_nm))
            return false;
        sh.rect = true;
        sh.rx_nm = crossL_nm; sh.ry_nm = crossW_nm;
        RcwaShape v = sh;
        v.rx_nm = crossW_nm; v.ry_nm = crossL_nm;
        c.shapes = { sh, v };
    } else {
        return false;
    }
    *out = c;
    return true;
}

int ofd::applyRcwaMetasurface(OpticalOpts &o, int layer)
{
    RcwaLatticeCell c;
    if (!rcwaMetaCell(o.metaShape, o.metaPeriod_nm, o.metaDiameter_nm,
                      o.metaCrossL_nm, o.metaCrossW_nm, layer, &c))
        return 1;
    return applyRcwaCell(o, layer, c);
}

bool ofd::rcwaMetaContrastOk(const OpticalOpts &o, int layer)
{
    if (layer < 1 || layer > o.rcwaLayerList.size()) return false;
    for (const RcwaPole &q : o.rcwaPoles)
        if (q.layer == layer) return true;
    const RcwaLayer &l = o.rcwaLayerList[layer - 1];
    return o.metaShape == 1 ? l.eps1 < l.eps2 : l.eps1 > l.eps2;
}

bool ofd::isValidRcwaOptions(const OpticalOpts &o)
{
    if (!isValidRcwaConfig(o.rcwaLayerList, o.rcwaPoles)) return false;
    if (!isValidRcwaRaster(o.rcwaRaster)) return false;
    for (const RcwaShape &s : o.rcwaShapes)
        if (!isValidRcwaShape(s, o.rcwaLayerList.size(), o.rcwaPeriodX,
                              o.rcwaPeriodY))
            return false;
    return true;
}

bool ofd::isValidRcwaStack(const QVector<RcwaLayer> &layers)
{
    if (layers.isEmpty()) return false;
    for (const RcwaLayer &l : layers)
        if (!isValidRcwaLayer(l)) return false;
    return true;
}

// ── 光ドメイン: 面テーブルの既定値 (Cooke triplet) ──────────────────────────
// mock (optics-tabs.jsx LensEditorTab) と同じ 3 群 3 枚。物体は無限遠、
// 第 2 行が絞り。**保存はしない** — 利用者が編集して初めて .ofdx へ入る。
QVector<ofd::LensSurfaceRow> ofd::defaultLensSurfaces()
{
    auto row = [](const char *type, const char *R, const char *thick,
                  const char *glass, const char *semiD, const char *comment) {
        LensSurfaceRow s;
        s.type = QString::fromUtf8(type);
        s.R = QString::fromUtf8(R);
        s.thick = QString::fromUtf8(thick);
        s.glass = QString::fromUtf8(glass);
        s.semiD = QString::fromUtf8(semiD);
        s.conic = QStringLiteral("0");
        s.comment = QString::fromUtf8(comment);
        return s;
    };
    return {
        row("OBJ", "Infinity", "Infinity", "AIR",     "-",    "Object"),
        row("STO", "Infinity", "5.00",     "AIR",     "6.00", "Stop"),
        row("STD", "50.230",   "3.260",    "N-LAK10", "7.10", "L1 front"),
        row("STD", "-83.430",  "1.250",    "AIR",     "7.05", "L1 back"),
        row("STD", "-39.270",  "1.000",    "N-SF10",  "6.30", "L2 front (neg)"),
        row("STD", "40.500",   "5.300",    "AIR",     "6.30", "L2 back"),
        row("STD", "83.430",   "3.260",    "N-LAK10", "7.50", "L3 front"),
        row("STD", "-50.230",  "42.100",   "AIR",     "7.50", "L3 back"),
        row("IMG", "Infinity", "-",        "-",       "7.65", "Image plane"),
    };
}

// ── 室内音響: 騒音源内訳の既定 4 行 (mock room-acoustics.jsx:697-709) ────────
// 後ろ 2 行 (外部交通騒音 / 照明トランス) は既定でチェック外し。
QVector<NoiseSourceRow> ofd::defaultNoiseSources()
{
    auto row = [](bool on, const char *name, double dBA, const char *measure) {
        NoiseSourceRow r;
        r.enabled = on;
        r.name = QString::fromUtf8(name);
        r.level_dBA = dBA;
        r.measure = QString::fromUtf8(measure);
        return r;
    };
    return {
        row(true,  "空調吹出口",   28, "消音器追加"),
        row(true,  "ダクト気流音", 24, "風速低減"),
        row(false, "外部交通騒音", 19, "外皮遮音"),
        row(false, "照明トランス", 15, "—"),
    };
}

// ── 回路系電磁解析: ポート定義の既定 3 行 ───────────────────────────────────
// 降圧コンバータ基板を想定した初期値 (抽出結果ではない)。利用者は
// CircuitSolversTab の表で編集・追加・削除でき、変更すると .ofdx に保存される。
QVector<CircuitPortRow> ofd::defaultCircuitPorts()
{
    auto row = [](const char *name, int kind, const char *net, const char *ref) {
        CircuitPortRow r;
        r.name = QString::fromUtf8(name);
        r.kind = kind;
        r.net = QString::fromUtf8(net);
        r.ref = QString::fromUtf8(ref);
        return r;
    };
    return {
        row("VIN",     CircuitPortRow::Lumped, "NET_VBUS", "GND"),
        row("VOUT",    CircuitPortRow::Lumped, "NET_VOUT", "GND"),
        row("SW_NODE", CircuitPortRow::Probe,  "NET_SW",   "GND"),
    };
}

// ── フォトニック回路: ネットリストの既定 5 行 ───────────────────────────────
// 2 入力 MZI + リング共振器 + 2 光検出器の初期構成 (計算結果ではない)。
QVector<PhotonicNetRow> ofd::defaultPhotonicNetlist()
{
    auto row = [](const char *from, const char *to, const char *wl) {
        PhotonicNetRow r;
        r.from = QString::fromUtf8(from);
        r.to = QString::fromUtf8(to);
        r.wavelength = QString::fromUtf8(wl);
        return r;
    };
    return {
        row("LASER1.out", "MZI1.in1", "1530~1570nm"),
        row("LASER2.out", "MZI1.in2", "1530~1570nm"),
        row("MZI1.out1",  "RING1.in", "—"),
        row("RING1.drop", "PD1.in",   "—"),
        row("RING1.thru", "PD2.in",   "—"),
    };
}

Project::Project(QObject *parent) : QObject(parent)
{
    clear();
    // 編集は全て changed() を経由する (タブの apply() → touch())。
    // 個々の編集箇所に印を付けて回るのではなく、ここ 1 箇所で拾う。
    connect(this, &Project::changed, this, [this] { setModified(true); });
}

void Project::setModified(bool m)
{
    if (m_dirty == m) return;
    m_dirty = m;
    emit modifiedChanged(m_dirty);
}

void Project::clear()
{
    m_general = GeneralOpts{};
    for (int a = 0; a < 3; ++a) {
        m_mesh[a].nodes = { -0.05, 0.05 };
        m_mesh[a].divs  = { 20 };
    }
    m_materials.clear();
    m_loads.clear();
    m_geometries.clear();
    m_feeds.clear();
    m_planewave = PlaneWave{};
    m_probes.clear();
    m_post = PostOpts{};
    m_optical = OpticalOpts{};
    m_displayOptics = DisplayOpticsOpts{};
    m_illumination = IlluminationOpts{};
    m_acoustic = AcousticOpts{};
    // 既定の吸音バジェット (コンサートホール例, α は 125..4k Hz)
    auto absRow = [](int role, const char *name, double area,
                     std::initializer_list<double> a, double airA = 0) {
        AbsorptionRow r;
        r.role = role;
        r.name = QString::fromUtf8(name);
        r.area = area;
        int i = 0;
        for (double v : a) { if (i < 6) r.alpha[i] = v; ++i; }
        r.airA = airA;
        return r;
    };
    m_acoustic.absorption = {
        absRow(AbsorptionRow::Audience, "客席(満席)", 680,
               { 0.50, 0.65, 0.75, 0.80, 0.82, 0.83 }),
        absRow(AbsorptionRow::Ceiling,  "天井(音響)", 900,
               { 0.20, 0.25, 0.30, 0.35, 0.38, 0.40 }),
        absRow(AbsorptionRow::SideWall, "側壁(木)", 620,
               { 0.18, 0.16, 0.15, 0.15, 0.13, 0.10 }),
        absRow(AbsorptionRow::RearWall, "後壁(拡散)", 180,
               { 0.20, 0.22, 0.24, 0.25, 0.26, 0.28 }),
        absRow(AbsorptionRow::Floor,    "床(板)", 420,
               { 0.15, 0.12, 0.10, 0.10, 0.08, 0.07 }),
        // オルガン・反響板 (方向情報なしの Other 行 — Fitzroy では面積比配分)
        absRow(AbsorptionRow::Other,    "オルガン・反響板", 150,
               { 0.12, 0.12, 0.14, 0.15, 0.16, 0.18 }),
        absRow(AbsorptionRow::Air,      "空気吸収", 0,
               { 0, 0, 0, 0, 0, 0 }, 38),
    };
    m_operaAcoustic = OperaAcousticSettings{};
    m_underwater = UnderwaterOpts{};
    m_tline = TransmissionLineOpts{};
    m_underwater.ssp = { {0, 1525}, {100, 1510}, {500, 1490}, {1000, 1485},
                         {1500, 1488}, {3000, 1510}, {5000, 1540} };
    m_tidy3d = Tidy3dOpts{};
    // 細分化領域は既定で無し (利用者が GeometryTab で定義する)
    m_refineRegions.clear();
    // 公差の要因表の編集も持ち越さない
    m_toleranceSources.clear();
    // ポート定義 / フォトニックネットリストは既定行に戻す
    m_circuitPorts = defaultCircuitPorts();
    m_photonicNet = defaultPhotonicNetlist();
    // 抽出設定・基板・散乱スイープ・モニター一覧も持ち越さない
    m_circuit = CircuitOpts{};
    m_circuitBoard = CircuitBoard{};
    m_circuitSpice = CircuitSpice{};
    m_scattering = ScatteringOpts{};
    m_monitors = defaultMonitors(m_domain);
    m_analysisGroups = defaultAnalysisGroups(m_domain);
    m_extraLines.clear();
    m_ofdxExtra = QJsonObject();
    m_filePath.clear();
}

void Project::setActiveDomain(Domain d)
{
    if (m_domain == d) return;
    m_domain = d;
    emit domainChanged(d);
    emit changed();
}

qint64 Project::totalCells() const
{
    qint64 n = 1;
    for (int a = 0; a < 3; ++a) n *= qMax(1, m_mesh[a].totalCells());
    return n;
}

double Project::estimatedMemoryMB() const
{
    // E/H 6成分 (double) + 媒質ID等の補助配列 ≈ 60 byte/cell
    return totalCells() * 60.0 / (1024.0 * 1024.0);
}

double Project::courantDt() const
{
    const double c0 = 2.99792458e8;
    double s = 0;
    for (int a = 0; a < 3; ++a) {
        const double d = m_mesh[a].minSpacing();
        if (d <= 0 || d >= 1e308) return 0;
        s += 1.0 / (d * d);
    }
    return (s > 0) ? 1.0 / (c0 * std::sqrt(s)) : 0;
}

// acoustic.ga.obstacles (未知キーとして保持) の geometry 番号を付け替える。
// remap が 0 を返した行は捨てる。
static void remapGaObstacles(QJsonObject &extra, int (*remap)(int geo, int at),
                             int at)
{
    QJsonObject ac = extra.value("acoustic").toObject();
    QJsonObject ga = ac.value("ga").toObject();
    if (!ga.value("obstacles").isArray()) return;
    QJsonArray kept;
    for (const QJsonValue &v : ga.value("obstacles").toArray()) {
        QJsonObject o = v.toObject();
        if (!v.isObject() || !o.value("geometry").isDouble()) {
            kept.append(v);              // 読めない行はそのまま (ソルバーが拒否する)
            continue;
        }
        const int geo = remap(o.value("geometry").toInt(), at);
        if (geo == 0 && o.value("geometry").toInt() == at + 1) continue;
        o["geometry"] = geo;
        kept.append(o);
    }
    if (kept.isEmpty()) ga.remove("obstacles");
    else                ga["obstacles"] = kept;
    if (ga.isEmpty()) ac.remove("ga");
    else              ac["ga"] = ga;
    if (ac.isEmpty()) extra.remove("acoustic");
    else              extra["acoustic"] = ac;
}

void Project::geometryInserted(int at)
{
    m_acoustic.geometryInserted(at);
    remapGaObstacles(m_ofdxExtra,
                     [](int g, int a) { return g >= a + 1 ? g + 1 : g; }, at);
}

void Project::geometryRemoved(int at)
{
    m_acoustic.geometryRemoved(at);
    remapGaObstacles(m_ofdxExtra, [](int g, int a) {
        return g == a + 1 ? 0 : g > a + 1 ? g - 1 : g;
    }, at);
}

bool Project::load(const QString &path, QString *err)
{
    {
        // 読み終わるまで知らせない。.ofdx のドメインが今と違うと、読み込みの
        // 途中の setActiveDomain() が通知を出し、各タブが読みかけの内容で一度
        // 作り直してから、下の通知でもう一度作り直すことになる。
        const QSignalBlocker quiet(this);
        clear();
        if (!OfdIO::load(path, *this, err)) return false;

        const QString ofdx = QFileInfo(path).path() + "/" +
                             QFileInfo(path).completeBaseName() + ".ofdx";
        if (QFileInfo::exists(ofdx))
            OfdxIO::load(ofdx, *this, nullptr);   // sidecar is optional
    }

    m_filePath = path;
    emit loaded();
    emit domainChanged(m_domain);
    emit changed();
    // 読み込み直後は未変更 (上の changed() で立った印を下ろす)
    setModified(false);
    return true;
}

bool Project::save(const QString &path, QString *err)
{
    if (!OfdIO::save(path, *this, err)) return false;

    const QString ofdx = QFileInfo(path).path() + "/" +
                         QFileInfo(path).completeBaseName() + ".ofdx";
    if (!OfdxIO::save(ofdx, *this, err)) return false;

    m_filePath = path;
    setModified(false);
    return true;
}
