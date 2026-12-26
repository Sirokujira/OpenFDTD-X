// test_step2mesh.cpp — STEP / IGES / BREP の変換 (ofdx_step2mesh) の通し検証。
//
// 引数: <ofdx_step2mesh> <ofdx_make_cad_samples> <tests/data/cad>
// 期待値は形の閉形式 (体積・寸法)。読むのは GUI と同じ MeshImporter /
// MeshDiagnostics なので、ツールと取込側の取り決めの食い違いもここで出る。
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QTemporaryDir>
#include <cmath>
#include <cstdio>

#include "io/CadConverter.h"
#include "io/MeshDiagnostics.h"
#include "io/MeshImporter.h"

using namespace ofd;

static int g_checks = 0, g_failures = 0;
static void check(bool ok, const QString &what)
{
    ++g_checks;
    if (ok) return;
    ++g_failures;
    std::fprintf(stderr, "FAIL: %s\n", qPrintable(what));
}

struct Run {
    int code = -1;
    QString err;
    CadReport rep;
    ImportedMesh mesh;
    MeshDiagnostics diag;
};

static QString g_tool, g_obj;

static Run convert(const QString &in, double defl = 0.01, double angle = 15.0,
                   const QStringList &extra = {})
{
    CadConvertOptions o;
    o.deflectionMm = defl;
    o.angleDeg = angle;
    Run r;
    QFile::remove(g_obj);
    QProcess p;
    p.start(g_tool, CadConverter::arguments(in, g_obj, o) + extra);
    if (!p.waitForFinished(60000)) return r;
    r.code = p.exitStatus() == QProcess::NormalExit ? p.exitCode() : -2;
    r.err = QString::fromUtf8(p.readAllStandardError());
    r.rep = CadConverter::parseReport(p.readAllStandardOutput());
    if (r.code == 0 && MeshImporter::load(g_obj, r.mesh)) r.diag = analyzeMesh(r.mesh);
    return r;
}

static bool near(double a, double b, double rel) { return std::fabs(a - b) <= rel * std::fabs(b); }

// 閉じた形: 正確な体積、外向きの法線、穴なし、寸法 [mm]
static void closed(const QString &name, const Run &r, double vol_mm3, double relMesh,
                   double dx, double dy, double dz)
{
    check(r.code == 0 && r.rep.valid, name + ": converted (" + r.err + ")");
    check(near(r.rep.volumeM3, vol_mm3 * 1e-9, 1e-9), name + ": CAD volume is the closed form");
    check(r.diag.watertight() && r.diag.inconsistentEdges == 0, name + ": watertight, consistent");
    check(r.diag.signedVolume > 0.0, name + ": normals point outwards");
    check(near(r.diag.signedVolume, vol_mm3 * 1e-9, relMesh), name + ": mesh volume");
    check(r.mesh.numTriangles == r.rep.triangles, name + ": every triangle was read");
    const double want[3] = { dx, dy, dz };
    for (int a = 0; a < 3; ++a)
        check(std::fabs((r.mesh.bbox[a + 3] - r.mesh.bbox[a]) * 1e3 - want[a]) < 0.03,
              name + QStringLiteral(": size along axis %1").arg(a));
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    if (argc < 4) return 2;
    g_tool = QString::fromLocal8Bit(argv[1]);
    QTemporaryDir tmp;
    g_obj = tmp.filePath("out.obj");
    const QDir d(tmp.path());
    check(QProcess::execute(QString::fromLocal8Bit(argv[2]), { tmp.path() }) == 0,
          "samples written");
    const double pi = 3.14159265358979323846;

    // OCCT に依らない STEP (規格の実体を直接並べたもの)、単位は inch
    {
        const Run r = convert(QDir(QString::fromLocal8Bit(argv[3])).filePath("box_inch.step"));
        closed("inch box", r, 6.0 * 25.4 * 25.4 * 25.4, 1e-6, 25.4, 50.8, 76.2);
        check(r.rep.unit.toUpper() == "INCH", "inch box: unit reported");
        check(r.rep.solids == 1 && r.rep.surfaces == 0, "inch box: one solid");
        check(r.rep.colors.size() == 1 && r.rep.colors.value("Inch Box") == 0xffff0000u,
              "inch box: red");
    }
    // 球: 弦高を 1/10 にすると体積の誤差が縮む (偏差の設定が効いている)
    {
        const double v = 4.0 / 3.0 * pi * 1000.0;
        const Run fine = convert(d.filePath("sphere.step"), 0.01);
        closed("sphere", fine, v, 5e-3, 20, 20, 20);
        const Run coarse = convert(d.filePath("sphere.step"), 0.1, 180.0);
        const Run mid = convert(d.filePath("sphere.step"), 0.01, 180.0);
        const double ec = std::fabs(coarse.diag.signedVolume * 1e9 / v - 1.0);
        const double em = std::fabs(mid.diag.signedVolume * 1e9 / v - 1.0);
        check(em < 0.3 * ec && mid.mesh.numTriangles > coarse.mesh.numTriangles,
              "sphere: smaller deflection is closer to the exact volume");
        // 同じ球を m で書いたファイル
        closed("sphere in metres", convert(d.filePath("sphere_m.step")), v, 5e-3, 20, 20, 20);
    }
    // 穴の内面 (向きが反転した面)
    closed("drilled block", convert(d.filePath("drilled.step")),
           20.0 * 20 * 10 - pi * 25 * 10, 5e-3, 20, 20, 10);
    closed("IGES cylinder", convert(d.filePath("cylinder.igs")), pi * 25 * 20, 1e-2, 10, 10, 20);
    closed("BREP box", convert(d.filePath("box.brep")), 6000.0, 1e-6, 10, 20, 30);

    // 入れ子のアセンブリ: 名前・階層・配置
    {
        const Run r = convert(d.filePath("assembly.step"));
        check(r.code == 0 && r.rep.solids == 3, "assembly: three solids");
        check(r.mesh.groupNames == QStringList({ QString::fromUtf8("Device/台"),
                                                 "Device/Pair/Pin", "Device/Pair/Pin #2" }),
              "assembly: names, path and unique suffix (" + r.mesh.groupNames.join(", ") + ")");
        const double box[3][6] = { { 0, 0, 0, 40, 20, 5 }, { 5, 5, 5, 7, 7, 15 },
                                   { 20, 10, 5, 30, 12, 7 } };
        const double vol[3] = { 4000, 40, 40 };
        for (int g = 0; g < 3 && g < r.mesh.groupNames.size(); ++g) {
            const ImportedMesh m = subMeshOfGroup(r.mesh, g);
            bool ok = true;
            for (int k = 0; k < 6; ++k) ok = ok && std::fabs(m.bbox[k] * 1e3 - box[g][k]) < 1e-3;
            check(ok, QStringLiteral("assembly: part %1 placed correctly").arg(g));
            check(near(analyzeMesh(m).signedVolume, vol[g] * 1e-9, 1e-5),
                  QStringLiteral("assembly: part %1 volume").arg(g));
        }
    }
    // 部品の色
    {
        const Run r = convert(d.filePath("colors.step"));
        const auto &c = r.rep.colors;
        check(r.code == 0 && r.mesh.groupNames.size() == 5, "colours: five parts");
        check(c.value("All/Whole") == 0xffc87828u, "colours: colour of the whole part");
        check(c.value("All/Faces") == 0xffc87828u, "colours: all faces alike");
        check(c.value("All/Placed") == 0xff008000u, "colours: the placement overrides the part");
        check(!c.contains("All/Mixed") && !c.contains("All/Plain") && c.size() == 3,
              "colours: mixed faces and no colour are both none");
    }
    // 閉じていない形は「面だけ」と報告する
    {
        const Run r = convert(d.filePath("face.step"));
        check(r.code == 0 && r.rep.solids == 0 && r.rep.surfaces == 1,
              "single face: reported as a surface, not a solid");
    }
    // パスに空白と日本語
    {
        const QString p = d.filePath(QString::fromUtf8("箱 1.step"));
        check(QFile::copy(d.filePath("drilled.step"), p) && convert(p).code == 0,
              "path with spaces and Japanese");
    }
    // 失敗は理由つきで返す
    {
        QFile f(d.filePath("junk.step"));
        check(f.open(QIODevice::WriteOnly) && f.write("not a step file\n") > 0, "junk written");
        f.close();
        const Run r = convert(f.fileName());
        check(r.code == 3 && !r.err.isEmpty() && !r.rep.valid, "junk file: rejected with a reason");
        check(convert(d.filePath("nothing.step")).code == 3, "missing file rejected");
        check(convert(d.filePath("sphere.step"), 0.01, 15, { "--max-triangles", "10" }).code == 7,
              "triangle limit enforced");
        check(!QFile::exists(g_obj), "no output file is left behind on failure");
        check(convert(d.filePath("sphere.step"), 0.0).code == 2, "zero deflection rejected");
    }
    std::printf("step2mesh: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
