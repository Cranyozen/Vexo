// Standalone OCCT probe. Feed ASCII output from sw-surface.mjs on stdin.
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <GProp_GProps.hxx>
#include <Geom_BSplineSurface.hxx>
#include <STEPControl_Writer.hxx>
#include <TopoDS_Face.hxx>
#include <iostream>

int main() try {
    std::cin.exceptions(std::ios::failbit | std::ios::badbit);
    int u, v, ku, kv;
    std::cin >> u >> v >> ku >> kv;
    if (u < 4 || v < 4 || u > 100000 / v || ku < 2 || kv < 2 || ku > u || kv > v)
        return 1;
    TColStd_Array1OfInteger mu(1, ku), mv(1, kv);
    TColStd_Array1OfReal tu(1, ku), tv(1, kv);
    for (auto& x : mu) std::cin >> x;
    for (auto& x : tu) std::cin >> x;
    for (auto& x : mv) std::cin >> x;
    for (auto& x : tv) std::cin >> x;
    TColgp_Array2OfPnt poles(1, u, 1, v);
    for (int i = 1; i <= u; ++i) {
        for (int j = 1; j <= v; ++j) {
            double x, y, z;
            std::cin >> x >> y >> z;
            poles(i,j).SetCoord(x,y,z);
        }
    }
    Handle(Geom_BSplineSurface) surface =
        new Geom_BSplineSurface(poles, tu, tv, mu, mv, 3, 3);
    const TopoDS_Face face = BRepBuilderAPI_MakeFace(surface, 1e-7).Face();
    if (!BRepCheck_Analyzer(face).IsValid()) return 2;
    GProp_GProps props;
    BRepGProp::SurfaceProperties(face, props, 1e-8);
    std::cout << u << "x" << v << " closed U/V " << surface->IsUClosed()
              << "/" << surface->IsVClosed() << " area mm^2 " << props.Mass() << std::endl;
    STEPControl_Writer writer;
    if (writer.Transfer(face, STEPControl_AsIs) != IFSelect_RetDone) return 3;
    return writer.Write("servo-surface.step") == IFSelect_RetDone ? 0 : 4;
}
catch (const Standard_Failure& e) {
    std::cerr << e.GetMessageString() << std::endl;
    return 5;
}
catch (const std::ios_base::failure&) {
    return 6;
}
