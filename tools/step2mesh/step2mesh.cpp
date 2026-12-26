// step2mesh.cpp — STEP / IGES / BREP を三角形メッシュ (OBJ) へ変換する。
//
// GUI 本体から切り離した実行ファイル (docs/adr/0016-step-import.md)。
// OpenCASCADE (LGPL-2.1 + 例外条項) をリンクするのはこのツールだけで、GUI は
// カーネルと同じく QProcess で起動する。Qt 非依存 / C++17。
//
//   ofdx_step2mesh --in model.step --out model.obj
//                  [--deflection mm] [--angle deg] [--no-parallel]
//                  [--max-triangles n]
//
// 出力:
//   OBJ    … **単位は m**。ファイルが mm / inch / m のどれで書かれていても
//            OCCT が mm へ換算したものを 1e-3 倍する。部品 (ソリッド) ごとに
//            `g` 行で分け、名前はアセンブリの経路 "親/子" (重複は " #2" …)
//            部品の色は stdout の "ofdx:color=#RRGGBB 部品名" (色のある部品だけ)
//   stdout … "ofdx:キー=値" の行だけ (io/CadConverter が読む)
//   stderr … 失敗の理由
// 終了コード: 0 成功 / 2 引数 / 3 読めない / 4 形状が無い / 5 三角形化の失敗 /
//             6 書けない / 7 三角形が多すぎる
#include <BRepGProp.hxx>
#include <BRepMesh_IncrementalMesh.hxx>
#include <BRepTools.hxx>
#include <BRep_Builder.hxx>
#include <BRep_Tool.hxx>
#include <GProp_GProps.hxx>
#include <IGESCAFControl_Reader.hxx>
#include <IGESData_GlobalSection.hxx>
#include <IGESData_IGESModel.hxx>
#include <Message.hxx>
#include <Message_Messenger.hxx>
#include <Poly_Triangulation.hxx>
#include <Quantity_Color.hxx>
#include <STEPCAFControl_Reader.hxx>
#include <Standard_Failure.hxx>
#include <TCollection_AsciiString.hxx>
#include <TCollection_HAsciiString.hxx>
#include <TColStd_SequenceOfAsciiString.hxx>
#include <TDF_LabelSequence.hxx>
#include <TDataStd_Name.hxx>
#include <TDocStd_Document.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Face.hxx>
#include <XCAFApp_Application.hxx>
#include <XCAFDoc_ColorTool.hxx>
#include <XCAFDoc_DocumentTool.hxx>
#include <XCAFDoc_ShapeTool.hxx>

#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <set>
#include <string>
#include <utility>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#endif

namespace {

struct Part {
    std::string  name;
    TopoDS_Shape shape;
    bool         solid = false;
    std::string  color;             // "#RRGGBB"、空 = 色なし
};

struct Args {
    std::string in, out;
    double deflection = 0.01;       // 弦高 [mm]
    double angleDeg = 15.0;
    bool   parallel = true;
    long long maxTriangles = 2000000;
};

int fail(int code, const std::string &why)
{
    std::fprintf(stderr, "%s\n", why.c_str());
    return code;
}

// 部品名を OBJ の g 行と "親/子" の経路に使える形にする
std::string cleanName(std::string s)
{
    for (char &c : s)
        if (static_cast<unsigned char>(c) < 0x20 || c == '/') c = (c == '/') ? '_' : ' ';
    // OBJ の読み手は連続する空白を 1 つにまとめる。ここでそろえておかないと、
    // 空白の数だけ違う 2 つの名前が読み込み側で 1 部品に合わさる
    std::string t;
    for (char c : s)
        if (c != ' ' || (!t.empty() && t.back() != ' ')) t += c;
    if (!t.empty() && t.back() == ' ') t.pop_back();
    return t;
}

std::string labelName(const TDF_Label &l)
{
    Handle(TDataStd_Name) n;
    if (!l.FindAttribute(TDataStd_Name::GetID(), n)) return std::string();
    return cleanName(TCollection_AsciiString(n->Get(), 0).ToCString());
}

std::string labelColor(const TDF_Label &l)
{
    if (l.IsNull()) return std::string();
    const Handle(XCAFDoc_ColorTool) ct = XCAFDoc_DocumentTool::ColorTool(l);
    Quantity_Color c;
    if (ct->GetColor(l, XCAFDoc_ColorSurf, c) || ct->GetColor(l, XCAFDoc_ColorGen, c))
        return Quantity_Color::ColorToHex(c).ToCString();
    return std::string();
}

// 部品の形 s (def の中のソリッド、または def 全体) の色。
// 面の色が全部同じならそれ、面に色が無ければソリッド → 部品の順に探す。
// 面ごとに色が違う部品は 1 色で代表できないので「色なし」にする
std::string shapeColor(const TDF_Label &def, const TopoDS_Shape &s,
                       const std::string &inherited)
{
    if (def.IsNull()) return std::string();
    const Handle(XCAFDoc_ShapeTool) st = XCAFDoc_DocumentTool::ShapeTool(def);
    auto own = [&](const TopoDS_Shape &x) {
        TDF_Label l;
        return st->FindSubShape(def, x, l) ? labelColor(l) : std::string();
    };
    std::string base = own(s);
    if (base.empty()) base = labelColor(def);
    if (base.empty()) base = inherited;
    std::string all;
    bool first = true;
    for (TopExp_Explorer e(s, TopAbs_FACE); e.More(); e.Next()) {
        std::string c = own(e.Current());
        if (c.empty()) c = base;
        if (!first && c != all) return std::string();
        all = c;
        first = false;
    }
    return first ? base : all;
}

// 形状をソリッドごとに分ける。ソリッドに属さない面が残れば「面だけ」の部品にする。
// place は組み立ての配置、forced は配置側に付いた色 (部品自身の色より優先)
void splitSolids(const TopoDS_Shape &shape, const std::string &name,
                 std::vector<Part> &out, const TopLoc_Location &place = TopLoc_Location(),
                 const TDF_Label &def = TDF_Label(), const std::string &forced = std::string(),
                 const std::string &inherited = std::string())
{
    auto color = [&](const TopoDS_Shape &s) {
        return forced.empty() ? shapeColor(def, s, inherited) : forced;
    };
    for (TopExp_Explorer e(shape, TopAbs_SOLID); e.More(); e.Next())
        out.push_back({ name, e.Current().Moved(place), true, color(e.Current()) });
    BRep_Builder b;
    TopoDS_Compound loose;
    b.MakeCompound(loose);
    bool any = false;
    for (TopExp_Explorer e(shape, TopAbs_FACE, TopAbs_SOLID); e.More(); e.Next()) {
        b.Add(loose, e.Current());
        any = true;
    }
    if (any) out.push_back({ name, loose.Moved(place), false, color(loose) });
}

// アセンブリをたどる。loc は親までの配置、inherited は親のアセンブリの色
void walk(const TDF_Label &label, const TopLoc_Location &loc,
          const std::string &path, std::vector<Part> &out,
          const std::string &inherited = std::string())
{
    TDF_Label def = label;
    TopLoc_Location here = loc;
    std::string name = labelName(label), forced;
    if (XCAFDoc_ShapeTool::IsReference(label)) {
        XCAFDoc_ShapeTool::GetReferredShape(label, def);
        here = loc * XCAFDoc_ShapeTool::GetLocation(label);
        forced = labelColor(label);
        // 配置側の名前は CAD が付けた通し番号や "=>[0:1:1:2]" のことが多いので、
        // 部品そのものの名前を優先する
        const std::string own = labelName(def);
        if (!own.empty()) name = own;
    }
    if (name.empty()) name = "part";
    const std::string full = path.empty() ? name : path + "/" + name;
    if (XCAFDoc_ShapeTool::IsAssembly(def)) {
        std::string c = forced.empty() ? labelColor(def) : forced;
        if (c.empty()) c = inherited;
        TDF_LabelSequence kids;
        XCAFDoc_ShapeTool::GetComponents(def, kids);
        for (int i = 1; i <= kids.Length(); ++i) walk(kids.Value(i), here, full, out, c);
        return;
    }
    TopoDS_Shape s = XCAFDoc_ShapeTool::GetShape(def);
    if (s.IsNull()) return;
    // GetShape(def) は定義側の配置を含む。その外側に組み立ての配置を掛ける
    splitSolids(s, full, out, here, def, forced, inherited);
}

std::string lowerExt(const std::string &p)
{
    const size_t dot = p.find_last_of('.');
    std::string e = (dot == std::string::npos) ? std::string() : p.substr(dot + 1);
    for (char &c : e) c = char(std::tolower(static_cast<unsigned char>(c)));
    return e;
}

int readParts(const Args &a, std::vector<Part> &parts, std::string &unit)
{
    const std::string ext = lowerExt(a.in);
    if (ext == "brep" || ext == "brp") {
        TopoDS_Shape s;
        BRep_Builder b;
        if (!BRepTools::Read(s, a.in.c_str(), b) || s.IsNull())
            return fail(3, "cannot read the BREP file");
        splitSolids(s, "part", parts);
        unit = "none";              // BREP は単位を持たない (mm とみなす)
        return 0;
    }

    Handle(TDocStd_Document) doc;
    XCAFApp_Application::GetApplication()->NewDocument("MDTV-XCAF", doc);
    if (ext == "step" || ext == "stp") {
        STEPCAFControl_Reader r;
        r.SetNameMode(true);
        r.SetColorMode(true);
        r.SetLayerMode(false);
        if (r.ReadFile(a.in.c_str()) != IFSelect_RetDone)
            return fail(3, "cannot read the STEP file (broken or not STEP)");
        TColStd_SequenceOfAsciiString len, ang, sol;
        r.ChangeReader().FileUnits(len, ang, sol);
        if (len.Length() > 0) unit = len.Value(1).ToCString();
        if (!r.Transfer(doc)) return fail(3, "the STEP file has no transferable shape");
    } else if (ext == "iges" || ext == "igs") {
        IGESCAFControl_Reader r;
        r.SetNameMode(true);
        r.SetColorMode(true);
        r.SetLayerMode(false);
        if (r.ReadFile(a.in.c_str()) != IFSelect_RetDone)
            return fail(3, "cannot read the IGES file (broken or not IGES)");
        Handle(IGESData_IGESModel) m = r.IGESModel();
        if (!m.IsNull() && !m->GlobalSection().UnitName().IsNull())
            unit = m->GlobalSection().UnitName()->ToCString();
        if (!r.Transfer(doc)) return fail(3, "the IGES file has no transferable shape");
    } else {
        return fail(3, "unsupported extension (step, stp, iges, igs, brep, brp)");
    }
    Handle(XCAFDoc_ShapeTool) st = XCAFDoc_DocumentTool::ShapeTool(doc->Main());
    TDF_LabelSequence roots;
    st->GetFreeShapes(roots);
    for (int i = 1; i <= roots.Length(); ++i)
        walk(roots.Value(i), TopLoc_Location(), std::string(), parts);
    return 0;
}

int run(const Args &a)
{
    std::vector<Part> parts;
    std::string unit;
    if (const int rc = readParts(a, parts, unit)) return rc;
    if (parts.empty()) return fail(4, "no solid or face in the file");

    // OBJ の読み手は同じ名前を 1 部品にまとめるので、名前を必ず一意にする
    std::set<std::string> used;
    for (Part &p : parts) {
        const std::string base = p.name;
        for (int k = 2; !used.insert(p.name).second; ++k)
            p.name = base + " #" + std::to_string(k);
    }

    // 部品どうしの共有を保ったまま一度に三角形化する
    BRep_Builder b;
    TopoDS_Compound all;
    b.MakeCompound(all);
    for (const Part &p : parts) b.Add(all, p.shape);
    BRepMesh_IncrementalMesh mesher(all, a.deflection, false,
                                    a.angleDeg * 3.14159265358979323846 / 180.0,
                                    a.parallel);
    if (!mesher.IsDone()) return fail(5, "tessellation failed");

    long long total = 0;
    int badFaces = 0;
    for (TopExp_Explorer e(all, TopAbs_FACE); e.More(); e.Next()) {
        TopLoc_Location l;
        Handle(Poly_Triangulation) t = BRep_Tool::Triangulation(TopoDS::Face(e.Current()), l);
        if (t.IsNull()) ++badFaces; else total += t->NbTriangles();
    }
    if (total == 0) return fail(5, "tessellation produced no triangle");
    if (total > a.maxTriangles)
        return fail(7, "too many triangles (" + std::to_string(total)
                       + "): increase the deflection or the angle");

    std::ofstream f(std::filesystem::u8path(a.out), std::ios::binary);
    if (!f) return fail(6, "cannot write the output file");
    f << "# ofdx_step2mesh (unit: m)\n";
    long long base = 1;
    double volume = 0.0;
    int solids = 0, surfaces = 0;
    char buf[128];
    for (const Part &p : parts) {
        f << "g " << p.name << "\n";
        if (p.solid) {
            GProp_GProps g;
            BRepGProp::VolumeProperties(p.shape, g);
            volume += std::fabs(g.Mass());
            ++solids;
        } else {
            ++surfaces;
        }
        for (TopExp_Explorer e(p.shape, TopAbs_FACE); e.More(); e.Next()) {
            const TopoDS_Face face = TopoDS::Face(e.Current());
            TopLoc_Location l;
            Handle(Poly_Triangulation) t = BRep_Tool::Triangulation(face, l);
            if (t.IsNull()) continue;
            const gp_Trsf tr = l.Transformation();
            for (int i = 1; i <= t->NbNodes(); ++i) {
                const gp_Pnt q = t->Node(i).Transformed(tr);
                std::snprintf(buf, sizeof buf, "v %.9g %.9g %.9g\n",
                              q.X() * 1e-3, q.Y() * 1e-3, q.Z() * 1e-3);
                f << buf;
            }
            // 面の向きが反転しているか、配置が鏡映なら頂点の順を入れ替えて
            // 法線を外向きに保つ
            const bool flip = (face.Orientation() == TopAbs_REVERSED) != tr.IsNegative();
            for (int i = 1; i <= t->NbTriangles(); ++i) {
                int n1, n2, n3;
                t->Triangle(i).Get(n1, n2, n3);
                if (flip) std::swap(n2, n3);
                f << "f " << base + n1 - 1 << ' ' << base + n2 - 1 << ' '
                  << base + n3 - 1 << '\n';
            }
            base += t->NbNodes();
        }
    }
    f.close();
    if (!f) return fail(6, "write error (disk full?)");

    for (const Part &p : parts)
        if (!p.color.empty())
            std::printf("ofdx:color=%s %s\n", p.color.c_str(), p.name.c_str());
    std::printf("ofdx:format=1\nofdx:unit=%s\nofdx:solids=%d\nofdx:surfaces=%d\n"
                "ofdx:triangles=%lld\nofdx:failed_faces=%d\nofdx:volume_m3=%.12g\n",
                unit.c_str(), solids, surfaces, total, badFaces, volume * 1e-9);
    return 0;
}

int realMain(const std::vector<std::string> &argv)
{
    Args a;
    for (size_t i = 0; i < argv.size(); ++i) {
        const std::string &k = argv[i];
        if (k == "--no-parallel") { a.parallel = false; continue; }
        if (i + 1 >= argv.size()) return fail(2, "missing value for " + k);
        const std::string &v = argv[++i];
        if (k == "--in") a.in = v;
        else if (k == "--out") a.out = v;
        else if (k == "--deflection") a.deflection = std::atof(v.c_str());
        else if (k == "--angle") a.angleDeg = std::atof(v.c_str());
        else if (k == "--max-triangles") a.maxTriangles = std::atoll(v.c_str());
        else return fail(2, "unknown option " + k);
    }
    if (a.in.empty() || a.out.empty() || !(a.deflection > 0.0)
        || !(a.angleDeg > 0.0 && a.angleDeg <= 180.0) || a.maxTriangles < 1)
        return fail(2, "usage: ofdx_step2mesh --in FILE --out FILE.obj "
                       "[--deflection mm] [--angle deg] [--no-parallel] "
                       "[--max-triangles n]");
    // OCCT の経過表示を stdout に混ぜない
    Message::DefaultMessenger()->ChangePrinters().Clear();
    try {
        return run(a);
    } catch (const Standard_Failure &e) {
        return fail(5, std::string("OpenCASCADE: ")
                       + (e.GetMessageString() ? e.GetMessageString() : "unknown error"));
    } catch (const std::exception &e) {
        return fail(5, e.what());
    }
}

} // namespace

#ifdef _WIN32
// 引数を UTF-8 で受ける (OCCT はパスを UTF-8 として扱う)
int wmain(int argc, wchar_t **argv)
{
    std::vector<std::string> v;
    for (int i = 1; i < argc; ++i) {
        const int n = WideCharToMultiByte(CP_UTF8, 0, argv[i], -1, nullptr, 0, nullptr, nullptr);
        std::string s(size_t(n > 0 ? n - 1 : 0), '\0');
        if (n > 1) WideCharToMultiByte(CP_UTF8, 0, argv[i], -1, &s[0], n, nullptr, nullptr);
        v.push_back(s);
    }
    return realMain(v);
}
#else
int main(int argc, char **argv)
{
    return realMain(std::vector<std::string>(argv + 1, argv + argc));
}
#endif
