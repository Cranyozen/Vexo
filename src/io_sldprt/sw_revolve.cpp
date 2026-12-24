// SPDX-License-Identifier: BSD-2-Clause
// Restricted neutral binary XT reader for analytic solids and spline patches.
// Field conventions: Parasolid XT Format Reference (2006), schema 13006.
// SW framing: github.com/blussyya/sldprt-format-research/blob/main/format/3-parasolid-body.md
#include "sw_revolve.h"
#include <GeomAPI_IntSS.hxx>
#include <gp_Vec2d.hxx>
#include <GeomAPI_ProjectPointOnCurve.hxx>
#include <GeomAPI_ProjectPointOnSurf.hxx>
#include <TColStd_Array2OfReal.hxx>
#include <Geom2d_BSplineCurve.hxx>
#include <Geom_Plane.hxx>
#include <Geom_CylindricalSurface.hxx>
#include <Geom_SphericalSurface.hxx>
#include <GeomAPI_Interpolate.hxx>
#include <TColgp_HArray1OfPnt.hxx>
#include <BRep_Builder.hxx>
#include <BRep_Tool.hxx>
#include <ShapeFix_Face.hxx>
#include <ShapeFix_Edge.hxx>
#include <TopoDS_Compound.hxx>
#include <TopoDS_Edge.hxx>
#include <gp_Cone.hxx>
#include <ElCLib.hxx>
#include <TopExp_Explorer.hxx>
#include <Geom_BSplineCurve.hxx>

#include <Geom_BSplineSurface.hxx>
#include <cstdlib>
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakeWire.hxx>
#include <BRepBuilderAPI_MakeSolid.hxx>
#include <BRepBuilderAPI_Sewing.hxx>
#include <BRepTools.hxx>
#include <BRepLib.hxx>
#include <TopoDS_Solid.hxx>
#include <TopoDS_Shell.hxx>
#include <gp_Pln.hxx>
#include <gp_Cylinder.hxx>
#include <gp_Lin.hxx>
#include <gp_Circ.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakePolygon.hxx>
#include <BRepPrimAPI_MakeRevol.hxx>
#include <BRepMesh_IncrementalMesh.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <GProp_GProps.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Wire.hxx>
#include <TopoDS_Face.hxx>
#include <string>
#include <gp_Ax2.hxx>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <map>
#include <set>
#include <stdexcept>
#include <string_view>

namespace Vexo::IO::Sw {
namespace {
using Word = std::uint32_t;
void require(bool ok)
{
    if (!ok)
        throw std::runtime_error("Unsupported Parasolid geometry");
}

struct Cursor {
    const Buffer& bytes;
    size_t pos = 0;
    const unsigned char* take(size_t count) {
        require(count <= bytes.size()-pos);
        const auto data = bytes.data()+pos;
        pos += count;
        return data;
    }
    Word byte() { return *take(1); }
    Word small() { const auto p = take(2); return (Word(p[0])<<8) | p[1]; }
    Word big() { const auto p = take(4); return (Word(p[0])<<24) | (Word(p[1])<<16) | (Word(p[2])<<8) | p[3]; }
    Word little() { const auto p = take(4); return (Word(p[3])<<24) | (Word(p[2])<<16) | (Word(p[1])<<8) | p[0]; }
    Word ref() {
        const Word n = small();
        require(n > 0 && n < 32768);
        return n-1;
    }
    double real() {
        std::uint64_t bits = big();
        bits = (bits<<32) | big();
        double v;
        std::memcpy(&v, &bits, 8);
        require(std::isfinite(v));
        return v;
    }
    std::string_view text(size_t n) { return {reinterpret_cast<const char*>(take(n)), n}; }
    void header(bool history) {
        require(big() == 0x50530000);
        auto desc = text(small());
        require(desc.find(history ? ": TRANSMIT FILE (deltas)" : ": TRANSMIT FILE (partition)") == 0);
        auto schema = text(big());
        require(schema.size() == 23 && schema.substr(11) == "_33103_13006");
        require(small() == 230 && big() == 0);
    }
};

Buffer section(Cursor& file)
{
    constexpr unsigned char guid[] = {0x23,0x1d,0xd5,0x71,0xda,0x81,0x48,0xa2,
                                      0xa8,0x58,0x98,0xb2,0x1b,0x89,0xef,0x99};
    const auto size = file.little();
    require(size >= 32 && size <= file.bytes.size()-file.pos);
    const auto end = file.pos+size;
    require(!std::memcmp(file.take(16), guid, sizeof(guid)));
    Buffer result;
    while (file.pos+8 < end) {
        const Word length = file.little();
        const Word packed = file.little();
        require(length && length <= 1024*1024-result.size() && packed > 6 && file.pos+packed <= end-8);
        const auto p = file.take(packed);
        require(p[0] == 0x78 && !(p[1]&32) && (256*p[0]+p[1])%31 == 0);
        const size_t start = result.size();
        result.resize(start+length);
        require(inflateRaw(result.data()+start, length, p+2, packed-6));
        Word a = 1, b = 0;
        for (size_t i = start; i < result.size(); ++i) {
            a = (a+result[i])%65521;
            b = (b+a)%65521;
        }
        file.pos -= 4;
        require(file.big() == (b<<16 | a));
    }
    require(file.pos+8 == end && file.big() == 0 && file.big() == 0);
    return result;
}

// Only accept edits producing the field order used below. Unknown types,
// custom extensions and larger graphs go to the existing mesh reader.
std::string layout(Cursor& c, Word type)
{
    static const std::map<Word, std::string> base = {
        {12,"dppppppffpppupuu" "ppppppp"}, {13,"dpppppppp"}, {14,"dpfpppppcppppp"},
        {15,"dpppp"}, {16,"dpfppppppp"}, {17,"pppppppppc"}, {18,"dpppppfp"},
        {19,"dpppppc"}, {29,"dppppv"}, {30,"dpppppcvv"}, {31,"dpppppcvvvf"}, {50,"dpppppcvvv"},
        {51,"dpppppcvvfv"}, {52,"dpppppcvvfffv"}, {70,"dpppddddp"}, {74,"dpp*"},
        {79,"c*"}, {80,"ppdUUUUUUUUpLLLLLLLLLLLLLLu*"}, {81,"dppppppp*"},
        {82,"d*"}, {83,"f*"}, {84,"c*"}, {86,"v*"},
        {38,"dpppppcpppppp"}, {40,"ffdffffv*"}, {41,"ccv*"}, {45,"f*"},
        {53,"dpppppcvvfv"}, {124,"dpppppcpp"}, {125,"ffffffffuccccccccccccpppp"},
        {126,"llnndduuddlllunppppp"}, {127,"n*"}, {128,"f*"}, {133,"dpppppcpvvff"},
        {134,"dpppppcpp"}, {135,"up"}, {136,"ndndullluppp"}, {137,"dpppppcpppf"},
        {141,"pppp"}, {204,"uf*"},
        {101,"ppppppplpdd"}
    };
    static const std::map<Word, std::string> edited = {
        {12,"dpppppppppffpppupuupppppppppdppppdp"}, {19,"dpppppcp"},
        {70,"dulpppdddpp"}, {74,"ddpp*"}, {101,"pppppppppplppdddppp"}
    };
    const auto it = base.find(type);
    require(it != base.end());
    const auto& fields = it->second;
    // Intersection extensions are schema-specific. Match their full definitions.
    if (type == 204) {
        require(c.byte() == 2 && c.text(c.byte()) == "INTERSECTION_DATA" &&
                c.text(c.byte()) == "Intersection data" && c.text(c.byte()) == "uv_type" &&
                c.big() == 1 && c.small() == 0x0175 && c.text(c.byte()) == "values" &&
                c.big() == 2 && c.small() == 0x0166 && c.byte() == 1);
        return fields;
    }
    const auto count = c.byte();
    if (type == 38) {
        require(count == 12 && c.text(12) == "CCCCCCCCCCCA" &&
                c.text(c.byte()) == "intersection_data" && c.small() == 204 &&
                !c.ref() && c.byte() == 'Z');
        return fields;
    }
    if (type == 41) {
        require(count == 3 && c.text(2) == "CI" && c.text(c.byte()) == "term_use" &&
                c.big() == 1 && c.small() == 0x0163 && c.text(2) == "CZ");
        return fields;
    }
    if (!edited.count(type)) {
        require(count == 255);
        return fields;
    }
    std::string result;
    size_t offset = 0;
    for (;;) {
        const auto op = c.byte();
        if (op == 'Z')
            break;
        if (op == 'C' || op == 'D') {
            require(offset < fields.size());
            if (op == 'C')
                result += fields[offset];
            ++offset;
        }
        else {
            require(op == 'A' || op == 'I');
            c.take(c.byte());
            const auto pointerClass = c.small();
            require(c.ref() == 0);
            if (!pointerClass)
                require(c.byte() == 1);
            result += pointerClass ? 'p' : char(c.byte());
        }
        require(result.size() <= 40);
    }
    if (type == 74 && offset == 3)
        result += '*';
    require(result == edited.at(type) && count == result.size()-(type == 74));
    return result;
}

struct Node {
    Word type = 0;
    std::array<double, 40> f{};
    std::vector<double> values;
    int link(int i) const { return int(f[i]); }
    gp_XYZ xyz(int i) const { return {f[i],f[i+1],f[i+2]}; }
};

struct Graph {
    std::map<int, Node> nodes;
    std::map<Word, int> counts;
    const Node& get(int id, Word type) const {
        const auto it = nodes.find(id);
        require(it != nodes.end() && it->second.type == type);
        return it->second;
    }
    void read(Cursor& c) {
        c.header(false);
        std::map<Word, std::string> layouts;
        for (;;) {
            const auto type = c.small();
            if (type == 1) {
                require(!c.ref() && c.pos == c.bytes.size());
                break;
            }
            auto& spec = layouts[type];
            if (spec.empty())
                spec = layout(c,type);
            const bool variable = spec.back() == '*';
            const Word length = variable ? c.big() : 0;
            require(length <= 65536 && nodes.size() < 4096);
            const int id = c.ref();
            require(id && !nodes.count(id));
            Node& node = nodes[id];
            node.type = type;
            ++counts[type];
            size_t index = 0;
            for (size_t i = 0; i < spec.size(); ++i) {
                const auto k = spec[i];
                const bool array = variable && i+2 == spec.size();
                const Word repeat = array ? length : 1;
                for (Word j = 0; j < repeat*(k == 'v' ? 3 : 1); ++j) {
                    double value = 0;
                    switch (k) {
                    case 'p': value = c.ref(); break;
                    case 'n': value = c.small(); break;
                    case 'd': value = c.big(); break;
                    case 'v': case 'f': value = c.real(); break;
                    default: value = c.byte(); break;
                    }
                    if (!array)
                        node.f.at(index++) = value;
                    else if (type == 45 || type == 127 || type == 128)
                        node.values.push_back(value);
                }
                if (array)
                    break;
            }
        }
    }
};

struct Ring {
    double z;
    double radius;
};

TopoDS_Shape build(Graph& g)
{
    const auto& world = g.get(1,101);
    const int bodyId = world.link(2);
    const auto& body = g.get(bodyId,12);
    require(g.counts[101] == 1 && g.counts[12] == 1 && g.counts[13] == 2 &&
            g.counts[51] && g.counts[14] <= 256 && g.counts[14] == g.counts[50]+g.counts[51]+g.counts[52]);
    const int shellId = body.link(19);
    const auto& shell = g.get(shellId,13);
    require(shell.link(2) == bodyId && !shell.link(3) && g.get(shell.link(7),19).link(6) == 'S');
    const auto& base = g.get(body.link(20),51);
    const gp_Pnt origin(base.xyz(7)*1000);
    const gp_Dir axis(base.xyz(10));
    const gp_Dir radial = gp_Ax2(origin,axis).XDirection();
    constexpr double tol = 1e-6; // mm
    auto axial = [&](const gp_XYZ& xyz) {
        const gp_Vec delta(origin, gp_Pnt(xyz*1000));
        require(delta.Crossed(gp_Vec(axis)).Magnitude() < tol);
        return delta.Dot(gp_Vec(axis));
    };
    std::map<int,Ring> rings;
    std::map<int,std::vector<int>> adjacent;
    std::set<int> faces, loops, fins;
    std::vector<int> ends;
    auto connect = [&](int a, int b) {
        require(a != b);
        adjacent[a].push_back(b);
        adjacent[b].push_back(a);
    };
    for (int id = shell.link(4); id;) {
        const Node& face = g.get(id,14);
        require(faces.insert(id).second && face.link(6) == shellId);
        const auto it = g.nodes.find(face.link(7));
        require(it != g.nodes.end());
        const auto& surface = it->second;
        require((surface.type == 50 || surface.type == 51 || surface.type == 52) &&
                surface.link(2) == id && axis.IsParallel(gp_Dir(surface.xyz(10)), 1e-9));
        const double z = gp_Vec(origin,gp_Pnt(surface.xyz(7)*1000)).Dot(gp_Vec(axis));
        if (surface.type != 50)
            axial(surface.xyz(7));
        std::vector<int> boundary;
        for (int l = face.link(5); l;) {
            const Node& loop = g.get(l,15);
            const int f = loop.link(2);
            const Node& fin = g.get(f,17);
            require(loops.insert(l).second && loop.link(3) == id && fins.insert(f).second &&
                    fin.link(1) == l && fin.link(2) == f && fin.link(3) == f);
            int key = fin.link(6);
            Ring r{};
            if (key) {
                const auto& twin = g.get(fin.link(5),17);
                require(twin.link(5) == f && twin.link(6) == key && !fin.link(4));
                const auto& edge = g.get(key,16);
                const auto& circle = g.get(edge.link(6),31);
                require(circle.link(2) == key && axis.IsParallel(gp_Dir(circle.xyz(10)), 1e-9));
                r = {axial(circle.xyz(7)), circle.f[16]*1000};
                require(r.radius > tol && r.radius < 1e8);
            }
            else {
                // A degenerate loop at a conical tip carries a vertex only.
                require(surface.type == 52 && !fin.link(5));
                key = -fin.link(4);
                const auto& vertex = g.get(-key,18);
                r = {axial(g.get(vertex.link(5),29).xyz(5)), 0};
                ends.push_back(key);
            }
            if (surface.type == 50)
                require(std::abs(r.z-z) < tol);
            else if (surface.type == 51)
                require(std::abs(r.radius-surface.f[13]*1000) < tol);
            else {
                const double slope = surface.f[14]/surface.f[15];
                const double along = axis.Dot(gp_Dir(surface.xyz(10)))*(r.z-z);
                require(std::abs(r.radius-surface.f[13]*1000-along*slope) < tol);
            }
            rings[key] = r;
            boundary.push_back(key);
            l = loop.link(4);
        }
        if (boundary.size() == 1 && surface.type == 50) {
            const int center = -id;
            rings[center] = {z,0};
            ends.push_back(center);
            boundary.push_back(center);
        }
        require(boundary.size() == 2);
        connect(boundary[0],boundary[1]);
        id = face.link(3);
    }
    require(int(faces.size()) == g.counts[14] && int(loops.size()) == g.counts[15] &&
            int(fins.size()) == g.counts[17] && g.counts[16] == g.counts[31] &&
            int(fins.size()) == 2*g.counts[16]+g.counts[18]);
    if (!ends.empty()) {
        require(ends.size() == 2);
        connect(ends[0],ends[1]);
    }
    BRepBuilderAPI_MakePolygon profile;
    int first = rings.begin()->first, current = first, previous = 0;
    std::set<int> visited;
    do {
        require(visited.insert(current).second && adjacent.at(current).size() == 2);
        const auto& r = rings.at(current);
        profile.Add(origin.Translated(gp_Vec(axis)*r.z + gp_Vec(radial)*r.radius));
        const auto& next = adjacent.at(current);
        const int other = next[0] == previous ? next[1] : next[0];
        previous = current;
        current = other;
    } while (current != first);
    require(visited.size() == rings.size());
    profile.Close();
    BRepBuilderAPI_MakeFace sectionFace(profile.Wire(), true);
    require(sectionFace.IsDone() && BRepCheck_Analyzer(sectionFace.Face()).IsValid());
    BRepPrimAPI_MakeRevol revolve(sectionFace.Face(), gp_Ax1(origin,axis));
    require(revolve.IsDone());
    auto solid = revolve.Shape();
    require(solid.ShapeType() == TopAbs_SOLID && BRepCheck_Analyzer(solid).IsValid());
    GProp_GProps properties;
    BRepGProp::VolumeProperties(solid,properties);
    require(std::abs(properties.Mass()) > 1e-12);
    if (properties.Mass() < 0)
        solid.Reverse();
    BRepMesh_IncrementalMesh mesh(solid, 0.01, false, 0.12);
    require(mesh.IsDone());
    return solid;
}

 // Planar trimmed faces and full cylindrical walls. Reject partial arcs,
 // shared surfaces and incomplete shells instead of filling missing trims.
TopoDS_Shape trimmedSolid(Graph& g)
{
    require(g.counts[12] == 1 && g.counts[13] == 2 && g.counts[14] <= 300 &&
            g.counts[14] == g.counts[50]+g.counts[51] && g.counts[17] == 2*g.counts[16]);
    const auto& body = g.get(g.get(1,101).link(2),12);
    const int shell = body.link(19);
    const auto& sh = g.get(shell,13);
    require(g.get(sh.link(7),19).link(6) == 'S' && !sh.link(3));
    BRepBuilderAPI_Sewing sewing(1e-6);
    std::set<int> faces, loops, fins;
    for (int id = sh.link(4); id;) {
        const auto& face = g.get(id,14);
        require(faces.insert(id).second && face.link(6) == shell);
        require(g.nodes.count(face.link(7)));
        const auto& surf = g.nodes.at(face.link(7));
        require(surf.link(2) == id && (surf.type == 50 || surf.type == 51));
        const gp_Ax3 frame(gp_Pnt(surf.xyz(7)*1000), gp_Dir(surf.xyz(10)), gp_Dir(surf.xyz(13+(surf.type==51))));
        const gp_Pln plane(frame);
        std::vector<std::pair<double,TopoDS_Wire>> wires;
        std::vector<double> heights;
        for (int l = face.link(5); l;) {
            const auto& loop = g.get(l,15);
            require(loops.insert(l).second && loop.link(3)==id);
            const int first = loop.link(2);
            int f = first;
            BRepBuilderAPI_MakePolygon polygon;
            TopoDS_Wire wire;
            do {
                const auto& fin = g.get(f,17);
                require(fins.insert(f).second && fin.link(1)==l);
                const auto& other = g.get(fin.link(5),17);
                require(other.link(5)==f && other.link(6)==fin.link(6));
                const auto& edge = g.get(fin.link(6),16);
                if (fin.link(4)) {
                    require(surf.type==50);
                    const auto& vertex = g.get(fin.link(4),18);
                    const gp_Pnt point(g.get(vertex.link(5),29).xyz(5)*1000);
                    const auto& line = g.get(edge.link(6),30);
                    require(plane.Distance(point)<1e-6 &&
                            gp_Lin(gp_Pnt(line.xyz(7)*1000),gp_Dir(line.xyz(10))).Distance(point)<1e-6);
                    polygon.Add(point);
                }
                else {
                    require(f == first && fin.link(2)==first);
                    const auto& circle = g.get(edge.link(6),31);
                    const gp_Pnt center(circle.xyz(7)*1000);
                    const double radius = circle.f[16]*1000;
                    require(radius>1e-6 && radius<1e7 && frame.Direction().IsParallel(gp_Dir(circle.xyz(10)),1e-9));
                    if (surf.type==51) {
                        require(gp_Lin(frame.Axis()).Distance(center)<1e-6 &&
                                std::abs(radius-surf.f[13]*1000)<1e-6);
                        heights.push_back(gp_Vec(frame.Location(),center).Dot(gp_Vec(frame.Direction())));
                    }
                    else {
                        require(plane.Distance(center)<1e-6);
                        const gp_Circ ring(gp_Ax2(center,frame.Direction()),radius);
                        wire = BRepBuilderAPI_MakeWire(BRepBuilderAPI_MakeEdge(ring).Edge()).Wire();
                    }
                }
                const int next = fin.link(2);
                require(g.get(next,17).link(3)==f);
                f = next;
            } while (f != first);
            if (surf.type==50) {
                if (wire.IsNull()) {
                    polygon.Close();
                    wire = polygon.Wire();
                }
                BRepBuilderAPI_MakeFace disk(plane,wire,true);
                require(disk.IsDone());
                GProp_GProps prop;
                BRepGProp::SurfaceProperties(disk.Face(),prop);
                wires.emplace_back(std::abs(prop.Mass()), BRepTools::OuterWire(disk.Face()));
            }
            l = loop.link(4);
        }
        if (surf.type==50) {
            require(!wires.empty());
            std::sort(wires.begin(),wires.end(),[](const auto& a,const auto& b){return a.first>b.first;});
            BRepBuilderAPI_MakeFace patch(plane,wires.front().second,true);
            for (size_t i=1;i<wires.size();++i)
                patch.Add(TopoDS::Wire(wires[i].second.Reversed()));
            require(patch.IsDone() && BRepCheck_Analyzer(patch.Face()).IsValid());
            sewing.Add(patch.Face());
        }
        else {
            require(heights.size()==2);
            const auto limits = std::minmax(heights[0],heights[1]);
            require(limits.second-limits.first>1e-6);
            sewing.Add(BRepBuilderAPI_MakeFace(gp_Cylinder(frame,surf.f[13]*1000),
                       0.,2*std::acos(-1.),limits.first,limits.second).Face());
        }
        id = face.link(3);
    }
    require(int(faces.size())==g.counts[14] && int(loops.size())==g.counts[15] &&
            int(fins.size())==g.counts[17]);
    sewing.Perform();
    require(!sewing.NbFreeEdges() && !sewing.NbMultipleEdges() && !sewing.NbDeletedFaces() &&
            sewing.SewedShape().ShapeType()==TopAbs_SHELL);
    auto solid = BRepBuilderAPI_MakeSolid(TopoDS::Shell(sewing.SewedShape())).Solid();
    require(BRepLib::OrientClosedSolid(solid) && BRepCheck_Analyzer(solid).IsValid());
    GProp_GProps props;
    BRepGProp::VolumeProperties(solid,props);
    require(props.Mass()>1e-10);
    BRepMesh_IncrementalMesh mesh(solid,0.01,false,0.12);
    require(mesh.IsDone());
    return solid;
}

const Node& record(const Graph& g, int id)
{
    const auto it = g.nodes.find(id);
    require(it != g.nodes.end());
    return it->second;
}

gp_Pnt vertexPoint(const Graph& g, const Node& fin)
{
    return gp_Pnt(g.get(g.get(fin.link(4),18).link(5),29).xyz(5)*1000);
}

gp_Ax3 axes(const Node& n)
{
    return gp_Ax3(gp_Pnt(n.xyz(7)*1000),gp_Dir(n.xyz(10)),gp_Dir(n.xyz(n.type==50 ? 13 : 14)));
}

// XT homogeneous tuples contain weighted coordinates followed by w.
// Keep spline parameters in their native domain, converting only XYZ to mm.
struct KnotVector {
    TColStd_Array1OfReal knots;
    TColStd_Array1OfInteger mult;
    KnotVector(const Graph& g, int k, int m, int n, int degree, bool periodic)
        : knots(1,n), mult(1,n)
    {
        const auto& values=g.get(k,128).values;
        const auto& counts=g.get(m,127).values;
        require(values.size()==n && counts.size()==n);
        for (int i=1; i<=n; ++i) {
            knots(i)=values[i-1];
            mult(i)=int(counts[i-1]);
            require(i==1 || knots(i)>knots(i-1));
            const bool end=!periodic && (i==1 || i==n);
            require(mult(i)>0 && mult(i)<=degree+int(end));
        }
        if (periodic)
            require(mult(1)==mult(n));
    }
};

Handle(Geom_BSplineSurface) nurbsSurface(const Graph& g, const Node& owner)
{
    const auto& s=g.get(owner.link(7),126);
    require(s.f[2]>=1 && s.f[2]<=25 && s.f[3]>=1 && s.f[3]<=25 &&
            s.f[4]>s.f[2] && s.f[5]>s.f[3] && s.f[4]*s.f[5]<=21845 &&
            s.f[8]>=2 && s.f[8]<=s.f[4]+1 && s.f[9]>=2 && s.f[9]<=s.f[5]+1 &&
            s.f[0]<=1 && s.f[1]<=1 && s.f[10]<=1 && s.f[14]==3+s.f[10]);
    const int nu=s.link(4), nv=s.link(5), dim=s.link(14);
    const auto& data=g.get(s.link(15),45).values;
    require(data.size()==nu*nv*dim);
    KnotVector u(g,s.link(18),s.link(16),s.link(8),s.link(2),s.link(0));
    KnotVector v(g,s.link(19),s.link(17),s.link(9),s.link(3),s.link(1));
    TColgp_Array2OfPnt points(1,nu,1,nv);
    TColStd_Array2OfReal weights(1,nu,1,nv);
    for (int i=1; i<=nu; ++i) {
        for (int j=1; j<=nv; ++j) {
            const int p=((i-1)*nv+j-1)*dim;
            const double weight=dim==4 ? data[p+3] : 1.;
            require(weight>1e-12 && weight<1e12);
            weights(i,j)=weight;
            points(i,j).SetCoord(data[p]*1000/weight,data[p+1]*1000/weight,data[p+2]*1000/weight);
            require(points(i,j).XYZ().Modulus()<1e7);
        }
    }
    Handle(Geom_BSplineSurface) result=new Geom_BSplineSurface(points,weights,u.knots,v.knots,
        u.mult,v.mult,s.link(2),s.link(3),s.link(0),s.link(1));
    require(!s.link(11) || result->IsUClosed());
    require(!s.link(12) || result->IsVClosed());
    return result;
}

TopoDS_Edge trimmedSpline(const Graph& g, const Node& trim, const Node& basis,
                          const gp_Pnt& a, const gp_Pnt& b)
{
    const auto& s=g.get(basis.link(7),136);
    require(trim.type==133 && s.f[0]>=1 && s.f[0]<=25 && s.f[1]>s.f[0] && s.f[1]<=4096 &&
            s.f[7]<=1 && s.f[2]==3+s.f[7] && s.f[3]>=2 && s.f[3]<=s.f[1]+1 && s.f[5]<=1);
    const auto& data=g.get(s.link(9),45).values;
    const int n=s.link(1), dim=s.link(2);
    require(data.size()==dim*n);
    KnotVector kv(g,s.link(11),s.link(10),s.link(3),s.link(0),s.link(5));
    TColgp_Array1OfPnt poles(1,n);
    TColStd_Array1OfReal weights(1,n);
    for (int i=1; i<=n; ++i) {
        const int p=dim*(i-1);
        const double weight=dim==4 ? data[p+3] : 1.;
        require(weight>1e-12 && weight<1e12);
        weights(i)=weight;
        poles(i).SetCoord(data[p]*1000/weight,data[p+1]*1000/weight,data[p+2]*1000/weight);
        require(poles(i).XYZ().Modulus()<1e7);
    }
    Handle(Geom_BSplineCurve) line=new Geom_BSplineCurve(poles,weights,kv.knots,kv.mult,s.link(0),s.link(5));
    double lo=trim.f[14], hi=trim.f[15];
    if (line->IsPeriodic()) {
        if (hi<lo)
            hi+=line->Period();
        require(hi>lo && hi-lo<=line->Period());
        line->Segment(lo,hi);
        lo=line->FirstParameter();
        hi=line->LastParameter();
    }
    require(lo<hi && lo>=line->FirstParameter() && hi<=line->LastParameter());
    auto e=BRepBuilderAPI_MakeEdge(line,lo,hi).Edge();
    if (line->Value(lo).Distance(b)<1e-6 && line->Value(hi).Distance(a)<1e-6)
        e.Reverse();
    else
        require(line->Value(lo).Distance(a)<1e-6 && line->Value(hi).Distance(b)<1e-6);
    return e;
}

Handle(Geom_Surface) intersectionSupport(const Graph& g, int id)
{
    const auto& n=record(g,id);
    if (n.type==124)
        return nurbsSurface(g,n);
    if (n.type==50)
        return new Geom_Plane(axes(n));
    if (n.type==51)
        return new Geom_CylindricalSurface(axes(n),n.f[13]*1000);
    if (n.type==53)
        return new Geom_SphericalSurface(gp_Ax3(gp_Pnt(n.xyz(7)*1000),gp_Dir(n.xyz(11)),
                                                gp_Dir(n.xyz(14))),n.f[10]*1000);
    throw std::runtime_error("Unsupported intersection surface");
}

// Match a unique open branch to both topological vertices, then check the
// trimmed curve against both supports before allowing it into a shared wire.
TopoDS_Edge surfaceIntersection(const Handle(Geom_Surface)& x, const Handle(Geom_Surface)& y,
                                const gp_Pnt& a, const gp_Pnt& b)
{
    constexpr double tol=1e-6;
    require(a.Distance(b)>tol);
    GeomAPI_IntSS solver(x,y,1e-8);
    require(solver.IsDone() && solver.NbLines()<=64);
    TopoDS_Edge result;
    for (int i=1; i<=solver.NbLines(); ++i) {
        const auto line=solver.Line(i);
        GeomAPI_ProjectPointOnCurve p(a,line), q(b,line);
        if (!p.NbPoints() || !q.NbPoints() || p.LowerDistance()>tol || q.LowerDistance()>tol)
            continue;
        require(result.IsNull() && !line->IsClosed());
        const double first=p.LowerDistanceParameter(), last=q.LowerDistanceParameter();
        for (int j=1; j<32; ++j) {
            const auto pt=line->Value(first+(last-first)*j/32.);
            for (const auto& support : {x,y}) {
                GeomAPI_ProjectPointOnSurf projection(pt,support);
                require(projection.NbPoints() && projection.LowerDistance()<tol);
            }
        }
        result=BRepBuilderAPI_MakeEdge(line,std::min(first,last),std::max(first,last)).Edge();
        if (first>last)
            result.Reverse();
    }
    require(!result.IsNull());
    return result;
}

// Plane UV coordinates are lengths. Cylinders use radians and axial length.
TopoDS_Edge uvEdge(const Graph& g, const Node& fin, int surface,
                   const Handle(Geom_Surface)& support, const gp_Pnt& a, const gp_Pnt& b,
                   const gp_Pnt2d* previous=nullptr, gp_Pnt2d* next=nullptr)
{
    const auto& trim=g.get(fin.link(7),133);
    const auto& sp=g.get(trim.link(7),137);
    require(sp.link(7)==surface && trim.f[14]!=trim.f[15]);
    const auto& s=g.get(g.get(sp.link(8),134).link(7),136);
    require(s.f[0]>=1 && s.f[0]<=25 && s.f[1]>s.f[0] && s.f[1]<=4096 &&
            s.f[7]<=1 && s.f[2]==2+s.f[7] && s.f[3]>=2 && s.f[3]<=s.f[1]+1 && s.f[5]<=1);
    const auto& data=g.get(s.link(9),45).values;
    const int n=s.link(1), dim=s.link(2);
    require(data.size()==dim*n);
    KnotVector kv(g,s.link(11),s.link(10),s.link(3),s.link(0),s.link(5));
    TColgp_Array1OfPnt2d poles(1,n);
    TColStd_Array1OfReal weights(1,n);
    for (int i=1; i<=n; ++i) {
        weights(i)=dim==3 ? data[dim*i-1] : 1.;
        require(weights(i)>1e-12 && weights(i)<1e12);
    }
    double scale=1000, scaleV=1000, offset=0;
    if (auto cylinder=Handle(Geom_CylindricalSurface)::DownCast(support); !cylinder.IsNull()) {
        const auto frame=axes(g.get(surface,51));
        scale=1;
        offset=cylinder->Position().XDirection().AngleWithRef(frame.XDirection(),frame.Direction());
        const double tau=2*std::acos(-1.);
        offset-=tau*std::floor((data.front()/weights(1)+offset)/tau);
    }
    else if (support->IsKind(STANDARD_TYPE(Geom_BSplineSurface)))
        scale=scaleV=1;
    else
        require(support->IsKind(STANDARD_TYPE(Geom_Plane)));
    for (int i=1; i<=n; ++i) {
        const int pos=dim*(i-1);
        poles(i).SetCoord(data[pos]*scale/weights(i)+offset,data[pos+1]*scaleV/weights(i));
        require(poles(i).XY().Modulus()<1e9);
    }
    Handle(Geom2d_BSplineCurve) uv=new Geom2d_BSplineCurve(poles,weights,kv.knots,kv.mult,s.link(0),s.link(5));
    double lo=trim.f[14], hi=trim.f[15];
    if (uv->IsPeriodic()) {
        const double period=uv->Period();
        if (hi<lo)
            hi+=period;
        require(hi>lo && hi-lo<=period);
        uv->Segment(lo,hi);
        lo=uv->FirstParameter();
        hi=uv->LastParameter();
    }
    require(lo<hi && lo>=uv->FirstParameter() && hi<=uv->LastParameter());

    const auto start=uv->Value(lo), end=uv->Value(hi);
    const auto p=support->Value(start.X(),start.Y()), q=support->Value(end.X(),end.Y());
    const bool reversed=p.Distance(b)<1e-6 && q.Distance(a)<1e-6;
    require(reversed || (p.Distance(a)<1e-6 && q.Distance(b)<1e-6));
    // Translate a whole pcurve, preserving its winding and control polygon.
    // Wrapping individual poles would change the shape at a seam.
    if (previous) {
        const auto origin=reversed ? end : start;
        const double du=support->IsUPeriodic() ? support->UPeriod() : 0;
        const double dv=support->IsVPeriodic() ? support->VPeriod() : 0;
        const double dx=du ? du*std::round((previous->X()-origin.X())/du) : 0;
        const double dy=dv ? dv*std::round((previous->Y()-origin.Y())/dv) : 0;
        if (dx || dy)
            uv->Translate(gp_Vec2d(dx,dy));
    }
    if (next)
        *next=uv->Value(reversed ? lo : hi);
    auto e=BRepBuilderAPI_MakeEdge(uv,support,lo,hi).Edge();
    require(BRepLib::BuildCurve3d(e,1e-8));
    if (reversed)
        e.Reverse();
    return e;
}

// Follow one branch of the intersection by solving the second cylinder's
// equation along each generator of the first. Reject tangencies and wraps.
TopoDS_Edge crossEdge(const Graph& g, const Node& c, const gp_Pnt& a, const gp_Pnt& b)
{
    const auto& chart=g.get(c.link(9),40);
    require(chart.f[2]>=2 && chart.f[2]<=65536);
    g.get(c.link(10),41);
    g.get(c.link(11),41);
    const auto& x=g.get(c.link(7),51);
    const auto& y=g.get(c.link(8),51);
    const auto frame=axes(x);
    const gp_Vec d(frame.Direction()), z(axes(y).Direction());
    require(std::abs(d.Dot(z))<1e-12 && x.f[13]>0 && y.f[13]>x.f[13]);
    const gp_Circ ring(frame.Ax2(),x.f[13]*1000);
    const gp_Pnt center(y.xyz(7)*1000);
    const double u=ElCLib::Parameter(ring,a);
    const double span=std::remainder(ElCLib::Parameter(ring,b)-u,2*std::acos(-1.));
    const double radius=y.f[13]*1000;
    const double sign=gp_Vec(center,a).Dot(d)>0 ? 1 : -1;
    constexpr int n=129;
    Handle(TColgp_HArray1OfPnt) points=new TColgp_HArray1OfPnt(1,n);
    for (int i=1; i<=n; ++i) {
        const gp_Pnt p=ElCLib::Value(u+span*(i-1)/(n-1),ring);
        const gp_Vec v(center,p);
        const double h=v.Dot(d);
        const double det=radius*radius-(v-z*v.Dot(z)-d*h).SquareMagnitude();
        require(det>1e-12);
        points->SetValue(i,p.Translated(d*(sign*std::sqrt(det)-h)));
    }
    require(points->Value(1).Distance(a)<1e-6 && points->Value(n).Distance(b)<1e-6);
    GeomAPI_Interpolate interp(points,false,1e-10);
    interp.Perform();
    require(interp.IsDone());
    const auto& line=interp.Curve();
    for (int i=0; i<2*n; ++i) {
        const auto p=line->Value(line->FirstParameter()+(line->LastParameter()-line->FirstParameter())*i/(2*n));
        require(std::abs(gp_Lin(frame.Axis()).Distance(p)-ring.Radius())<1e-6 &&
                std::abs(gp_Lin(axes(y).Axis()).Distance(p)-radius)<1e-6);
    }
    return BRepBuilderAPI_MakeEdge(line).Edge();
}

gp_Ax2 axesCircle(const Node& n)
{
    return gp_Ax2(gp_Pnt(n.xyz(7)*1000),gp_Dir(n.xyz(10)),gp_Dir(n.xyz(13)));
}

TopoDS_Shape complexBodies(Graph& g)
{
    const double tau=2*std::acos(-1.);
    TopoDS_Compound result;
    BRep_Builder builder;
    builder.MakeCompound(result);
    std::set<int> bodies, faces, loops, fins;
    std::map<int,TopoDS_Edge> intersections;
    for (int body=g.get(1,101).link(2); body; body=g.get(body,12).link(13)) {
        require(bodies.insert(body).second);
        const int shell=g.get(body,12).link(19);
        const auto& sh=g.get(shell,13);
        require(sh.link(2)==body && !sh.link(3) && g.get(sh.link(7),19).link(6)=='S');
        BRepBuilderAPI_Sewing sewing(1e-5);
        const size_t before=faces.size();
        for (int id=sh.link(4); id; id=g.get(id,14).link(3)) {
            const auto& face=g.get(id,14);
            require(faces.size()<512 && faces.insert(id).second && face.link(6)==shell);
            const auto& s=record(g,face.link(7));
            require((s.type>=50 && s.type<=53) || s.type==124);
            std::vector<std::vector<int>> rings;
            gp_XYZ sum(0,0,0);
            int count=0;
            for (int l=face.link(5); l; l=g.get(l,15).link(4)) {
                const auto& loop=g.get(l,15);
                require(loops.insert(l).second && loop.link(3)==id);
                rings.emplace_back();
                int f=loop.link(2);
                do {
                    const auto& fin=g.get(f,17);
                    require(fins.insert(f).second && fin.link(1)==l && g.get(fin.link(2),17).link(3)==f);
                    if (fin.link(6)) {
                        const auto& mate=g.get(fin.link(5),17);
                        require(mate.link(5)==f && mate.link(6)==fin.link(6));
                    }
                    if (fin.link(4)) {
                        sum+=vertexPoint(g,fin).XYZ();
                        ++count;
                    }
                    rings.back().push_back(f);
                    f=fin.link(2);
                } while (f!=loop.link(2));
            }
            require(!rings.empty());
            if (s.type==52 || (s.type==51 && !count)) {
                require(rings.size()==2);
                const gp_Ax3 frame(gp_Pnt(s.xyz(7)*1000),gp_Dir(s.xyz(10)),gp_Dir(s.xyz(s.type==52 ? 16 : 14)));
                std::vector<double> heights;
                const double angle=s.type==52 ? std::atan2(s.f[14],s.f[15]) : 0;
                for (const auto& ring : rings) {
                    require(ring.size()==1);
                    const auto& fin=g.get(ring.front(),17);
                    gp_Pnt p;
                    double r=0;
                    if (!fin.link(6)) {
                        require(s.type==52);
                        p=vertexPoint(g,fin);
                    }
                    else {
                        const auto& circle=g.get(g.get(fin.link(6),16).link(6),31);
                        p=gp_Pnt(circle.xyz(7)*1000);
                        r=circle.f[16]*1000;
                    }
                    const double h=gp_Vec(frame.Location(),p).Dot(gp_Vec(frame.Direction()));
                    require(gp_Lin(frame.Axis()).Distance(p)<1e-6 &&
                            std::abs(s.f[13]*1000+h*std::tan(angle)-r)<1e-6);
                    heights.push_back(h/std::cos(angle));
                }
                const auto lim=std::minmax(heights[0],heights[1]);
                if (s.type==51)
                    sewing.Add(BRepBuilderAPI_MakeFace(gp_Cylinder(frame,s.f[13]*1000),0,tau,lim.first,lim.second).Face());
                else
                    sewing.Add(BRepBuilderAPI_MakeFace(gp_Cone(frame,angle,s.f[13]*1000),0,tau,lim.first,lim.second).Face());
                continue;
            }
            Handle(Geom_Surface) surface;
            if (s.type==124) {
                require(rings.size()==1);
                surface=nurbsSurface(g,s);
            }
            else if (s.type==50)
                surface=new Geom_Plane(axes(s));
            else {
                require(count && rings.size()==1);
                const gp_Pnt center(s.xyz(7)*1000);
                const gp_Dir inward(sum/count-center.XYZ());
                if (s.type==51)
                    surface=new Geom_CylindricalSurface(gp_Ax3(center,gp_Dir(s.xyz(10)),inward.Reversed()),s.f[13]*1000);
                else
                    surface=new Geom_SphericalSurface(gp_Ax3(center,inward.Crossed(gp::DX()),inward.Reversed()),s.f[10]*1000);
            }
            std::vector<std::pair<double,TopoDS_Wire>> wires;
            for (const auto& ring : rings) {
                BRepBuilderAPI_MakeWire wire;
                gp_Pnt2d previous;
                bool connected=false;
                for (int f : ring) {
                    const auto& fin=g.get(f,17);
                    const auto& edge=g.get(fin.link(6),16);
                    const auto& curve=record(g,edge.link(6));
                    TopoDS_Edge e;
                    const bool hasUV=fin.link(4) && fin.link(7);
                    if (!fin.link(4)) {
                        require(ring.size()==1 && curve.type==31 && s.type==50);
                        e=BRepBuilderAPI_MakeEdge(gp_Circ(axesCircle(curve),curve.f[16]*1000)).Edge();
                    }
                    else {
                        const auto a=vertexPoint(g,g.get(fin.link(3),17)), b=vertexPoint(g,fin);
                        const auto& basis=curve.type==133 ? record(g,curve.link(7)) : curve;
                        if (fin.link(7)) {
                            require(s.type==50 || s.type==51 || s.type==124);
                            e=uvEdge(g,fin,face.link(7),surface,a,b,connected ? &previous : nullptr,&previous);
                        }
                        else if (curve.type==31) {
                            const gp_Circ circle(axesCircle(curve),curve.f[16]*1000);
                            if (curve.link(6)==fin.link(9))
                                e=BRepBuilderAPI_MakeEdge(circle,a,b).Edge();
                            else
                                e=TopoDS::Edge(BRepBuilderAPI_MakeEdge(circle,b,a).Edge().Reversed());
                        }
                        else if (basis.type==38) {
                            require(basis.link(7)==face.link(7) || basis.link(8)==face.link(7));
                            auto& stored=intersections[fin.link(6)];
                            if (stored.IsNull()) {
                                const auto& x=record(g,basis.link(7));
                                const auto& y=record(g,basis.link(8));
                                if (x.type==51 && y.type==51 && x.f[13]<y.f[13] &&
                                    std::abs(axes(x).Direction().Dot(axes(y).Direction()))<1e-12)
                                    e=stored=crossEdge(g,basis,a,b);
                                else
                                    e=stored=surfaceIntersection(intersectionSupport(g,basis.link(7)),
                                                                 intersectionSupport(g,basis.link(8)),a,b);
                            }
                            else
                                e=TopoDS::Edge(stored.Reversed());
                        }
                        else if (basis.type==134)
                            e=trimmedSpline(g,curve,basis,a,b);
                        else {
                            require(basis.type==30);
                            const gp_Lin line(gp_Pnt(basis.xyz(7)*1000),gp_Dir(basis.xyz(10)));
                            require(line.Distance(a)<1e-6 && line.Distance(b)<1e-6);
                            e=BRepBuilderAPI_MakeEdge(a,b).Edge();
                        }
                    }
                    connected=hasUV;
                    wire.Add(e);
                    require(wire.IsDone());
                }
                if (s.type==50) {
                    BRepBuilderAPI_MakeFace disk(gp_Pln(axes(s)),wire.Wire(),true);
                    GProp_GProps p;
                    BRepGProp::SurfaceProperties(disk.Face(),p);
                    wires.emplace_back(std::abs(p.Mass()),BRepTools::OuterWire(disk.Face()));
                }
                else {
                    auto w=wire.Wire();
                    ShapeFix_Edge fix;
                    for (TopExp_Explorer it(w,TopAbs_EDGE); it.More(); it.Next())
                        fix.FixAddPCurve(TopoDS::Edge(it.Current()),surface,TopLoc_Location(),false,1e-7);
                    auto patch=BRepBuilderAPI_MakeFace(surface,w,true).Face();
                    ShapeFix_Face heal(patch);
                    heal.SetPrecision(1e-6);
                    heal.Perform();
                    require(BRepCheck_Analyzer(heal.Face()).IsValid());
                    sewing.Add(heal.Face());
                }
            }
            if (s.type==50) {
                std::sort(wires.begin(),wires.end(),[](const auto& a,const auto& b){return a.first>b.first;});
                BRepBuilderAPI_MakeFace patch(gp_Pln(axes(s)),wires.front().second,true);
                for (size_t i=1; i<wires.size(); ++i)
                    patch.Add(TopoDS::Wire(wires[i].second.Reversed()));
                require(BRepCheck_Analyzer(patch.Face()).IsValid());
                sewing.Add(patch.Face());
            }
        }
        sewing.Perform();
        require(!sewing.NbFreeEdges() && !sewing.NbMultipleEdges() && !sewing.NbDeletedFaces() &&
                sewing.SewedShape().ShapeType()==TopAbs_SHELL);
        auto solid=BRepBuilderAPI_MakeSolid(TopoDS::Shell(sewing.SewedShape())).Solid();
        require(BRepLib::OrientClosedSolid(solid) && BRepCheck_Analyzer(solid).IsValid());
        size_t recovered=0;
        for (TopExp_Explorer it(solid,TopAbs_FACE); it.More(); it.Next())
            ++recovered;
        require(recovered==faces.size()-before);
        GProp_GProps props;
        BRepGProp::VolumeProperties(solid,props);
        require(std::isfinite(props.Mass()) && props.Mass()>1e-10);
        builder.Add(result,solid);
    }
    require(bodies.size()==g.counts[12] && faces.size()==g.counts[14] &&
            loops.size()==g.counts[15] && fins.size()==g.counts[17]);
    BRepMesh_IncrementalMesh mesh(result,0.01,false,0.12);
    require(mesh.IsDone());
    return result;
}

// A detached closed loft can survive simplification of its sides to planes.
// Only expose a patch when the solid's own loops certify every boundary.
TopoDS_Shape splinePreview(Graph& g)
{
    require(g.counts[124] == 1);
    const auto& support = g.get(g.get(1,101).link(4),124);
    require(support.link(2) == 1);
    const auto& s = g.get(support.link(7),126);
    require(!s.link(0) && !s.link(1) && s.link(2)==3 && s.link(3)==3 &&
            s.f[4]>=4 && s.f[4]<=512 && s.f[5]==4 && s.f[8]>=2 && s.f[8]<=s.f[4] &&
            s.f[9]==2 && !s.link(10) && s.link(11) && !s.link(12) && s.link(14)==3);
    const int nu = s.link(4), nk = s.link(8);
    const auto& xyz = g.get(s.link(15),45).values;
    const auto& mult = g.get(s.link(16),127).values;
    const auto& knots = g.get(s.link(18),128).values;
    require(xyz.size()==12*nu && mult.size()==nk && knots.size()==nk &&
            g.get(s.link(17),127).values == std::vector<double>({4,4}) &&
            g.get(s.link(19),128).values == std::vector<double>({0,1}));
    TColgp_Array2OfPnt poles(1,nu,1,4);
    for (int i=1; i<=nu; ++i) {
        for (int j=1; j<=4; ++j) {
            const int k = (i-1)*12+(j-1)*3;
            poles(i,j).SetCoord(xyz[k]*1000,xyz[k+1]*1000,xyz[k+2]*1000);
            require(poles(i,j).XYZ().Modulus()<1e7);
        }
    }
    TColStd_Array1OfInteger mu(1,nk), mv(1,2);
    TColStd_Array1OfReal tu(1,nk), tv(1,2);
    mv.Init(4);
    tv(1)=0;
    tv(2)=1;
    std::vector<int> breaks;
    for (int i=1; i<=nk; ++i) {
        mu(i)=int(mult[i-1]);
        tu(i)=knots[i-1];
        require(i==1 || tu(i)>tu(i-1));
        require((i==1 || i==nk) ? mu(i)==4 : (mu(i)>=1 && mu(i)<=3));
        if (mu(i)>=3)
            breaks.push_back(i);
    }
    require(breaks.size()>=4 && breaks.size()<=65);
    Handle(Geom_BSplineSurface) base = new Geom_BSplineSurface(poles,tu,tv,mu,mv,3,3);
    require(base->IsUClosed());

    constexpr double tol = 1e-6;
    BRepBuilderAPI_Sewing sewing(tol);
    std::set<int> used;
    std::map<int,int> mates;
    int shell = 0;
    for (size_t k=1; k<breaks.size(); ++k) {
        auto patch = Handle(Geom_BSplineSurface)::DownCast(base->Copy());
        patch->Segment(tu(breaks[k-1]),tu(breaks[k]),0,1);
        const int last = patch->NbUPoles();
        const gp_Pnt corners[] = {patch->Pole(1,1),patch->Pole(last,1),
                                  patch->Pole(last,4),patch->Pole(1,4)};
        int match = 0;
        for (const auto& item : g.nodes) {
            const auto& face = item.second;
            if (face.type!=14 || !face.link(5))
                continue;
            const auto& loop = g.get(face.link(5),15);
            if (loop.link(4) || !loop.link(2))
                continue;
            int f = loop.link(2);
            std::set<int> ids;
            for (int j=0; j<4; ++j) {
                const auto& fin = g.get(f,17);
                if (!fin.link(4))
                    break;
                const auto& vertex = g.get(fin.link(4),18);
                const gp_Pnt pt(g.get(vertex.link(5),29).xyz(5)*1000);
                for (int c=0; c<4; ++c)
                    if (pt.Distance(corners[c])<tol)
                        ids.insert(c);
                f = fin.link(2);
            }
            if (ids.size()==4 && f==loop.link(2)) {
                require(!match);
                match=item.first;
            }
        }
        require(match && used.insert(match).second);
        const auto& face = g.get(match,14);
        if (!shell) {
            shell=face.link(6);
            const auto& body=g.get(g.get(shell,13).link(2),12);
            require(body.link(19)==shell);
        }
        require(face.link(6)==shell && g.get(g.get(shell,13).link(7),19).link(6)=='S');
        const auto& plane = g.get(face.link(7),50);
        const gp_Pln pl(gp_Pnt(plane.xyz(7)*1000),gp_Dir(plane.xyz(10)));
        for (int i=1; i<=last; ++i)
            for (int j=1; j<=4; ++j)
                require(pl.Distance(patch->Pole(i,j))<tol);
        const auto& loop = g.get(face.link(5),15);
        require(loop.link(3)==match);
        std::set<int> sides;
        int f=loop.link(2);
        for (int j=0; j<4; ++j) {
            const auto& fin=g.get(f,17);
            const auto& mate=g.get(fin.link(5),17);
            require(fin.link(1)==face.link(5) && mate.link(5)==f && mate.link(6)==fin.link(6) &&
                    g.get(fin.link(2),17).link(3)==f);
            const auto& edge=g.get(fin.link(6),16);
            const auto& trim=g.get(edge.link(6),133);
            const gp_Pnt a(trim.xyz(8)*1000), b(trim.xyz(11)*1000);
            require(g.nodes.count(trim.link(7)));
            const auto point = [&](const Node& use) {
                const auto& vertex=g.get(use.link(4),18);
                return gp_Pnt(g.get(vertex.link(5),29).xyz(5)*1000);
            };
            const auto startPoint=point(fin);
            const auto endPoint=point(mate);
            require(((a.Distance(startPoint)<tol && b.Distance(endPoint)<tol) ||
                     (a.Distance(endPoint)<tol && b.Distance(startPoint)<tol)) &&
                    endPoint.Distance(point(g.get(fin.link(3),17)))<tol);
            const auto& curve=g.nodes.at(trim.link(7));
            int side=-1;
            for (int c=0; c<4; ++c) {
                const auto& x=corners[c];
                const auto& y=corners[(c+1)%4];
                if ((a.Distance(x)<tol && b.Distance(y)<tol) ||
                    (b.Distance(x)<tol && a.Distance(y)<tol))
                    side=c;
            }
            require(side>=0 && sides.insert(side).second);
            if (side%2==0) {
                require(curve.type==30);
                const gp_Lin line(gp_Pnt(curve.xyz(7)*1000),gp_Dir(curve.xyz(10)));
                const auto start=patch->Pole(1,side==0 ? 1 : 4);
                const gp_Vec axis(start,patch->Pole(last,side==0 ? 1 : 4));
                require(axis.Magnitude()>tol);
                double prev=-1;
                for (int i=1; i<=last; ++i) {
                    const auto pt=patch->Pole(i,side==0 ? 1 : 4);
                    const double dist=gp_Vec(start,pt).Dot(axis)/axis.Magnitude();
                    require(line.Distance(pt)<tol && dist>=0 && dist>prev && dist<=a.Distance(b)+tol);
                    prev=dist;
                }
            }
            else {
                require(curve.type==134 && trim.f[14]==0 && trim.f[15]==1);
                const auto& spline=g.get(curve.link(7),136);
                require(spline.f[0]==3 && spline.f[1]==4 && spline.f[2]==3 && spline.f[3]==2 &&
                        !spline.link(5) && !spline.link(7) &&
                        g.get(spline.link(10),127).values==std::vector<double>({4,4}) &&
                        g.get(spline.link(11),128).values==std::vector<double>({0,1}));
                const auto& ctrl=g.get(spline.link(9),45).values;
                require(ctrl.size()==12);
                const int row=side==1 ? last : 1;
                const bool reverse=a.Distance(patch->Pole(row,1))>tol;
                for (int h=0; h<4; ++h) {
                    const gp_Pnt pt(ctrl[3*h]*1000,ctrl[3*h+1]*1000,ctrl[3*h+2]*1000);
                    require(pt.Distance(patch->Pole(row,reverse ? 4-h : h+1))<tol);
                }
                mates[f]=fin.link(5);
            }
            f=fin.link(2);
        }
        sewing.Add(BRepBuilderAPI_MakeFace(patch,1e-7).Face());
    }
    for (const auto& pair : mates)
        require(mates.count(pair.second) && mates.at(pair.second)==pair.first);
    sewing.Perform();
    auto result=sewing.SewedShape();
    require(!result.IsNull() && result.ShapeType()==TopAbs_SHELL && !sewing.NbMultipleEdges() &&
            !sewing.NbDeletedFaces() && sewing.NbFreeEdges()==2*int(used.size()) &&
            BRepCheck_Analyzer(result).IsValid());
    BRepMesh_IncrementalMesh mesh(result,0.01,false,0.12);
    require(mesh.IsDone());
    return result;
}
} // namespace

TopoDS_Shape readRevolution(const Buffer& partition)
{
    Cursor file{partition};
    const Buffer main = section(file);
    Cursor c{main};
    Graph graph;
    graph.read(c);
    // Accept only the saved head of the ordinary partition. We do not
    // apply edits from historical or alternate branches to that head.
    const Buffer history = section(file);
    require(file.pos == partition.size());
    Cursor h{history};
    h.header(true);
    require(h.small() == 3 && h.byte() == 255);
    const auto root = h.ref(), stage = h.ref();
    const auto& world = graph.get(1,101);
    require(root == Word(graph.nodes.rbegin()->first+1) && stage == root+1 &&
            h.big() == world.f[13] && h.small() == 4 && h.byte() == 255 && h.ref() == stage);
    h.take(8+17);
    require(h.big() == world.f[14]);
    if (graph.counts[124]) {
        const char* preview = std::getenv("VEXO_SW_SPLINE_PREVIEW");
        if (preview && std::string_view(preview)=="1")
            return splinePreview(graph);
    }
    if (graph.counts[38] || graph.counts[137] || graph.counts[124])
        return complexBodies(graph);
    if (graph.counts[30] || (graph.counts[51] > 2 && !graph.counts[52]))
        return trimmedSolid(graph);
    return build(graph);
}
} // namespace Vexo::IO::Sw
