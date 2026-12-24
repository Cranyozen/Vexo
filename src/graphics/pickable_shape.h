#pragma once

#include "../base/brep_utils.h"
#include "../base/mesh_utils.h"
#include "../base/xcaf.h"
#include <TDocStd_Document.hxx>
#include <TNaming_Builder.hxx>
#include <XCAFDoc_DocumentTool.hxx>
#include <XCAFDoc_GraphNode.hxx>
#include <XCAFDoc.hxx>
#include <gsl/util>
#if OCC_VERSION_HEX >= 0x070900
#include <XCAFDoc_Editor.hxx>
#endif
#include <algorithm>
#include <Precision.hxx>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Vertex.hxx>
#include <XCAFPrs_AISObject.hxx>
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakeVertex.hxx>
#include <BRep_Tool.hxx>
#include <BRepTools.hxx>
#include <Poly_Triangulation.hxx>
#include <Select3D_SensitivePoint.hxx>
#include <Select3D_SensitiveSegment.hxx>
#include <Select3D_SensitiveTriangulation.hxx>
#include <SelectMgr_Selection.hxx>
#include <StdSelect_BRepOwner.hxx>
#include <TopoDS.hxx>
#include <TopExp_Explorer.hxx>
#include <array>
#include <numeric>
#include <vector>

namespace Vexo {

// Mesh importers store one triangulation per part. Build local selection
// primitives on demand, without changing the displayed or exported shape.
class PickableShape : public XCAFPrs_AISObject {
public:
    using XCAFPrs_AISObject::XCAFPrs_AISObject;

    // Adapted from fougue/mayo#431. Style dispatch rebuilds the face drawers.
    void DispatchStyles(Standard_Boolean sync = Standard_False) override
    {
        dispatchProductStyles(sync);
        m_hasUnboundedFaces = false;
        BRepUtils::forEachSubFace(Shape(), [this](const TopoDS_Face& face) {
            if (TopExp_Explorer(face, TopAbs_WIRE).More() || BRep_Tool::Surface(face).IsNull())
                return;

            TopLoc_Location loc;
            const auto mesh = BRep_Tool::Triangulation(face, loc);
            if (mesh && mesh->NbTriangles() > 0)
                return;

            double u0, u1, v0, v1;
            BRepTools::UVBounds(face, u0, u1, v0, v1);
            if (Precision::IsInfinite(u0) || Precision::IsInfinite(u1)
                    || Precision::IsInfinite(v0) || Precision::IsInfinite(v1)) {
                CustomAspects(face)->SetHidden(true);
                m_hasUnboundedFaces = true;
            }
        });
    }

protected:
    void ComputeSelection(const Handle(SelectMgr_Selection)& out, int mode) override
    {
        const auto type = AIS_Shape::SelectionType(mode);
        // Compound selection bypasses hidden child drawers in OCCT.
        if (m_hasUnboundedFaces && type == TopAbs_COMPOUND)
            return AIS_ColoredShape::ComputeSelection(out, 0);
        if ((type != TopAbs_VERTEX && type != TopAbs_EDGE && type != TopAbs_FACE)
                || Shape().IsNull() || Shape().ShapeType() != TopAbs_FACE
                || BRepUtils::isGeometric(TopoDS::Face(Shape())))
            return XCAFPrs_AISObject::ComputeSelection(out, mode);

        TopLoc_Location loc;
        auto mesh = BRep_Tool::Triangulation(TopoDS::Face(Shape()), loc);
        if (!mesh)
            return;
        if (mesh != source || loc != location) {
            source = mesh;
            location = loc;
            buildFeatures();
        }
        if (type == TopAbs_VERTEX) {
            for (const auto& point : corners) {
                auto vertex = BRepBuilderAPI_MakeVertex(point).Vertex();
                auto owner = new StdSelect_BRepOwner(vertex, this, 8, true);
                auto hit = new Select3D_SensitivePoint(owner, point);
                hit->SetSensitivityFactor(5);
                out->Add(hit);
            }
        }
        else if (type == TopAbs_EDGE) {
            for (const auto& line : lines) {
                BRepBuilderAPI_MakeEdge edge(line.first, line.second);
                if (!edge.IsDone())
                    continue;
                auto owner = new StdSelect_BRepOwner(edge.Edge(), this, 6, true);
                auto hit = new Select3D_SensitiveSegment(owner, line.first, line.second);
                hit->SetSensitivityFactor(4);
                out->Add(hit);
            }
        }
        else {
            for (const auto& patch : patches) {
                auto face = BRepUtils::makeFace(patch);
                auto owner = new StdSelect_BRepOwner(face, this, 2, true);
                out->Add(new Select3D_SensitiveTriangulation(owner, patch, TopLoc_Location()));
            }
        }
    }

private:
    void dispatchProductStyles(bool sync)
    {
#if OCC_VERSION_HEX >= 0x070900
        const auto product = GetLabel();
        if (XCaf::isShapeSimple(product) && XCaf::hasDenseLayers(product)) {
            // XCAFPrs resolves every layer name against the entire layer table.
            // Supply a transient style-only view of the same TopoDS shapes.
            // The real document retains all native, bidirectional layer links.
            Handle(TDocStd_Document) styles = new TDocStd_Document("BinXCAF");
            XCAFDoc_DocumentTool::Set(styles->Main());
            auto shapes = XCAFDoc_DocumentTool::ShapeTool(styles->Main());
            auto colors = XCAFDoc_DocumentTool::ColorTool(styles->Main());
            auto layers = XCAFDoc_DocumentTool::LayerTool(product);
            const auto root = shapes->NewShape();
            shapes->SetShape(root, XCaf::shape(product));
            NCollection_DataMap<Handle(XCAFDoc_VisMaterial), Handle(XCAFDoc_VisMaterial)> materials;
            auto copyStyle = [&](const TDF_Label& src, const TDF_Label& dst) {
                XCAFDoc_Editor::CloneMetaData(src, dst, &materials, true, false, false, true, false);
                Handle(XCAFDoc_GraphNode) links;
                if (!src.FindAttribute(XCAFDoc::LayerRefGUID(), links)) return;
                for (int i = 1; i <= links->NbFathers(); ++i) {
                    if (layers->IsVisible(links->GetFather(i)->Label())) return;
                }
                if (links->NbFathers()) colors->SetVisibility(dst, false);
            };
            const auto originalColors = XCAFDoc_DocumentTool::ColorTool(product);
            if (originalColors->IsColorByLayer(product))
                return XCAFPrs_AISObject::DispatchStyles(sync);
            copyStyle(product, root);
            for (const auto& sub : XCaf::shapeSubs(product)) {
                if (originalColors->IsColorByLayer(sub))
                    return XCAFPrs_AISObject::DispatchStyles(sync);
                const auto dst = root.NewChild();
                TNaming_Builder(dst).Generated(XCaf::shape(sub));
                copyStyle(sub, dst);
            }
            auto restore = gsl::finally([&] { SetLabel(product); });
            SetLabel(root);
            return XCAFPrs_AISObject::DispatchStyles(sync);
        }
#endif
        XCAFPrs_AISObject::DispatchStyles(sync);
    }

    bool m_hasUnboundedFaces = false;
    Handle(Poly_Triangulation) source;
    TopLoc_Location location;
    std::vector<gp_Pnt> corners;
    std::vector<std::pair<gp_Pnt, gp_Pnt>> lines;
    std::vector<Handle(Poly_Triangulation)> patches;

    void buildFeatures()
    {
        corners.clear();
        lines.clear();
        patches.clear();
        // Weld duplicate positions across normal and texture seams.
        std::vector<int> index(source->NbNodes() + 1);
        std::vector<gp_Pnt> points;
        {
            struct Node { std::array<double,3> pos; int id; };
            std::vector<Node> nodes;
            nodes.reserve(source->NbNodes());
            for (int i = 1; i <= source->NbNodes(); ++i) {
                const auto p = source->Node(i);
                nodes.push_back({{p.X(),p.Y(),p.Z()},i});
            }
            std::sort(nodes.begin(), nodes.end(), [](const Node& a, const Node& b) {
                return a.pos == b.pos ? a.id < b.id : a.pos < b.pos;
            });
            const Node* first = nullptr;
            for (const auto& node : nodes) {
                if (!first || node.pos != first->pos)
                    first = &node;
                index[node.id] = first->id;
            }
            // Keep the first occurrence order, including across normal seams.
            points.reserve(nodes.size());
            for (int i = 1; i <= source->NbNodes(); ++i) {
                if (index[i] == i) {
                    index[i] = int(points.size());
                    points.push_back(source->Node(i).Transformed(location.Transformation()));
                }
                else
                    index[i] = index[index[i]];
            }
        }
        struct Side { int a, b, face; };
        std::vector<Side> sides;
        std::vector<std::array<int,3>> triangles;
        std::vector<gp_Vec> normals;
        std::vector<int> parent;
        const size_t count = source->NbTriangles();
        sides.reserve(3 * count);
        triangles.reserve(count);
        normals.reserve(count);
        parent.reserve(count);
        auto root = [&](int i) {
            while (parent[i] != i) {
                parent[i] = parent[parent[i]];
                i = parent[i];
            }
            return i;
        };
        for (int i = 1; i <= source->NbTriangles(); ++i) {
            int a,b,c;
            source->Triangle(i).Get(a,b,c);
            a = index[a]; b = index[b]; c = index[c];
            auto normal = gp_Vec(points[a], points[b]).Crossed(gp_Vec(points[a], points[c]));
            if (normal.Magnitude() <= gp::Resolution())
                continue;
            normal.Normalize();
            const int n = int(triangles.size());
            triangles.push_back({a,b,c});
            normals.push_back(normal);
            parent.push_back(n);
            for (int k = 0; k < 3; ++k) {
                auto key = std::minmax(triangles[n][k], triangles[n][(k+1)%3]);
                sides.push_back({key.first, key.second, n});
            }
        }
        std::vector<bool> used(points.size());
        std::sort(sides.begin(), sides.end(), [](Side x, Side y) {
            if (x.a != y.a) return x.a < y.a;
            if (x.b != y.b) return x.b < y.b;
            return x.face < y.face;
        });
        // Replay unions in triangle order so patch order stays deterministic.
        std::vector<std::array<int,3>> adjacent(triangles.size(), {-1,-1,-1});
        for (size_t i = 0; i < sides.size();) {
            const auto [a,b,face] = sides[i++];
            bool sharp = true;
            while (i < sides.size() && sides[i].a == a && sides[i].b == b) {
                const int n = sides[i++].face;
                const double dot = normals[n].Dot(normals[face]);
                sharp = dot < 0.965926;
                if (dot > 0.9999985) {
                    const auto& tri = triangles[n];
                    for (int k = 0; k < 3; ++k) {
                        const auto key = std::minmax(tri[k], tri[(k+1)%3]);
                        if (key.first == a && key.second == b)
                            adjacent[n][k] = face;
                    }
                }
            }
            if (!sharp)
                continue;
            if (points[a].Distance(points[b]) <= Precision::Confusion())
                continue;
            lines.emplace_back(points[a], points[b]);
            used[a] = used[b] = true;
        }
        for (size_t i = 0; i < points.size(); ++i)
            if (used[i])
                corners.push_back(points[i]);

        sides = std::vector<Side>();
        normals = std::vector<gp_Vec>();
        for (int i = 0; i < int(triangles.size()); ++i)
            for (int other : adjacent[i])
                if (other >= 0)
                    parent[root(i)] = root(other);
        adjacent = std::vector<std::array<int,3>>();
        std::vector<int> heads(triangles.size(), -1), next(triangles.size());
        for (int i = int(triangles.size())-1; i >= 0; --i) {
            int& head = heads[root(i)];
            next[i] = head;
            head = i;
        }
        index.assign(points.size(), 0);
        std::vector<int> nodes;
        for (int head : heads) {
            if (head < 0) continue;
            nodes.clear();
            int size = 0;
            for (int i = head; i >= 0; i = next[i]) {
                ++size;
                for (int v : triangles[i]) {
                    if (!index[v]) {
                        nodes.push_back(v);
                        index[v] = int(nodes.size());
                    }
                }
            }
            Handle(Poly_Triangulation) patch = new Poly_Triangulation(int(nodes.size()), size, false);
            for (int v : nodes)
                MeshUtils::setNode(patch, index[v], points[v]);
            int j = 0;
            for (int i = head; i >= 0; i = next[i]) {
                auto [a,b,c] = triangles[i];
                MeshUtils::setTriangle(patch, ++j, Poly_Triangle(index[a], index[b], index[c]));
            }
            for (int v : nodes)
                index[v] = 0;
            patches.push_back(patch);
        }
    }
};
} // namespace Vexo
