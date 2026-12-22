// make_cad_samples.cpp — ofdx_test_step2mesh が使う CAD ファイルを作る。
// 使い方: ofdx_make_cad_samples <出力ディレクトリ>
//
// 体積が閉形式で分かる形だけを使う。OCCT で書くので、OCCT に依らない
// ファイルは tests/data/cad/box_inch.step (規格の実体を直接並べたもの) が担う。
#include <BRepAlgoAPI_Cut.hxx>
#include <BRepBuilderAPI_Transform.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <BRepPrimAPI_MakeSphere.hxx>
#include <BRepTools.hxx>
#include <BRep_Builder.hxx>
#include <IGESControl_Writer.hxx>
#include <Interface_Static.hxx>
#include <STEPCAFControl_Writer.hxx>
#include <STEPControl_Writer.hxx>
#include <TCollection_ExtendedString.hxx>
#include <TDataStd_Name.hxx>
#include <TDocStd_Document.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS_Compound.hxx>
#include <XCAFApp_Application.hxx>
#include <XCAFDoc_DocumentTool.hxx>
#include <XCAFDoc_ShapeTool.hxx>
#include <gp_Ax2.hxx>
#include <gp_Trsf.hxx>

#include <string>

static bool step(const TopoDS_Shape &s, const std::string &path)
{
    STEPControl_Writer w;
    return w.Transfer(s, STEPControl_AsIs) == IFSelect_RetDone
           && w.Write(path.c_str()) == IFSelect_RetDone;
}

int main(int argc, char **argv)
{
    if (argc < 2) return 2;
    const std::string d = std::string(argv[1]) + "/";
    bool ok = true;

    const TopoDS_Shape sphere = BRepPrimAPI_MakeSphere(10.0).Shape();
    ok &= step(sphere, d + "sphere.step");
    // 穴の内面は向きが反転した面になる
    ok &= step(BRepAlgoAPI_Cut(BRepPrimAPI_MakeBox(20.0, 20.0, 10.0).Shape(),
                   BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(10, 10, -1), gp::DZ()), 5.0, 12.0).Shape()),
               d + "drilled.step");
    Interface_Static::SetCVal("write.step.unit", "M");
    ok &= step(sphere, d + "sphere_m.step");
    Interface_Static::SetCVal("write.step.unit", "MM");

    IGESControl_Writer ig("MM", 1);          // 1 = ソリッド (BRep) で書く
    ig.AddShape(BRepPrimAPI_MakeCylinder(5.0, 20.0).Shape());
    ig.ComputeModel();
    ok &= bool(ig.Write((d + "cylinder.igs").c_str()));
    ok &= bool(BRepTools::Write(BRepPrimAPI_MakeBox(10.0, 20.0, 30.0).Shape(),
                                (d + "box.brep").c_str()));
    // 閉じていない形 (箱から面を 1 枚だけ)
    ok &= step(TopExp_Explorer(BRepPrimAPI_MakeBox(10.0, 20.0, 30.0).Shape(),
                               TopAbs_FACE).Current(), d + "face.step");

    // 入れ子のアセンブリ: 機器 = 台 (直方体) + 対 (ピン 2 本。片方は移動 + 回転)
    Handle(TDocStd_Document) doc;
    XCAFApp_Application::GetApplication()->NewDocument("MDTV-XCAF", doc);
    Handle(XCAFDoc_ShapeTool) st = XCAFDoc_DocumentTool::ShapeTool(doc->Main());
    auto name = [](const TDF_Label &l, const char *n) {
        TDataStd_Name::Set(l, TCollection_ExtendedString(n, true));
    };
    const TDF_Label base = st->AddShape(BRepPrimAPI_MakeBox(40.0, 20.0, 5.0).Shape(), false);
    const TDF_Label pin = st->AddShape(BRepPrimAPI_MakeBox(2.0, 2.0, 10.0).Shape(), false);
    const TDF_Label pair = st->NewShape(), top = st->NewShape();
    name(base, "\xE5\x8F\xB0"); name(pin, "Pin"); name(pair, "Pair"); name(top, "Device");
    gp_Trsf t1, t2, t3;
    t1.SetTranslation(gp_Vec(5, 5, 0));
    t2.SetRotation(gp::OY(), M_PI / 2);      // z に長いピンを x に倒す
    t2.SetTranslationPart(gp_Vec(20, 10, 2));
    t3.SetTranslation(gp_Vec(0, 0, 5));
    st->AddComponent(pair, pin, TopLoc_Location(t1));
    st->AddComponent(pair, pin, TopLoc_Location(t2));
    st->AddComponent(top, base, TopLoc_Location());
    st->AddComponent(top, pair, TopLoc_Location(t3));
    st->UpdateAssemblies();
    STEPCAFControl_Writer w;
    ok &= w.Transfer(doc, STEPControl_AsIs) && w.Write((d + "assembly.step").c_str()) == IFSelect_RetDone;
    return ok ? 0 : 1;
}
