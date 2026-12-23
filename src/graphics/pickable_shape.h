#pragma once

#include "../base/brep_utils.h"
#include "../base/mesh_utils.h"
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
#include <map>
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
        XCAFPrs_AISObject::DispatchStyles(sync);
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
        std::map<std::array<double, 3>, int> ids;
        std::vector<int> index(source->NbNodes() + 1);
        std::vector<gp_Pnt> points;
        for (int i = 1; i <= source->NbNodes(); ++i) {
            auto p = source->Node(i);
            auto entry = ids.emplace(std::array<double,3>{p.X(), p.Y(), p.Z()}, int(points.size()));
            if (entry.second)
                points.push_back(p.Transformed(location.Transformation()));
            index[i] = entry.first->second;
        }
        struct Side { int face; bool sharp; };
        std::map<std::pair<int,int>, Side> sides;
        std::vector<std::array<int,3>> triangles;
        std::vector<gp_Vec> normals;
        std::vector<int> parent;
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
                auto entry = sides.emplace(key, Side{n,true});
                if (entry.second)
                    continue;
                auto& side = entry.first->second;
                double dot = normal.Dot(normals[side.face]);
                side.sharp = dot < 0.965926; // boundary or crease over 15 degrees
                if (dot > 0.9999985)
                    parent[root(n)] = root(side.face);
            }
        }
        std::vector<bool> used(points.size());
        for (const auto& [edge, side] : sides) {
            if (!side.sharp)
                continue;
            const auto [a,b] = edge;
            if (points[a].Distance(points[b]) <= Precision::Confusion())
                continue;
            lines.emplace_back(points[a], points[b]);
            used[a] = used[b] = true;
        }
        for (size_t i = 0; i < points.size(); ++i)
            if (used[i])
                corners.push_back(points[i]);

        std::map<int,std::vector<int>> groups;
        for (int i = 0; i < int(triangles.size()); ++i)
            groups[root(i)].push_back(i);
        for (const auto& group : groups) {
            std::map<int,int> nodes;
            for (int i : group.second)
                for (int v : triangles[i])
                    nodes.emplace(v, int(nodes.size()) + 1);
            Handle(Poly_Triangulation) patch = new Poly_Triangulation(int(nodes.size()), int(group.second.size()), false);
            for (auto [v,j] : nodes)
                MeshUtils::setNode(patch, j, points[v]);
            int j = 0;
            for (int i : group.second) {
                auto [a,b,c] = triangles[i];
                MeshUtils::setTriangle(patch, ++j, Poly_Triangle(nodes.at(a), nodes.at(b), nodes.at(c)));
            }
            patches.push_back(patch);
        }
    }
};
} // namespace Vexo
