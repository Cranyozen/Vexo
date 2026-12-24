// SPDX-License-Identifier: BSD-2-Clause
// Restricted neutral binary XT reader for a single coaxial solid.
// Field conventions: Parasolid XT Format Reference (2006), schema 13006.
// SW framing: github.com/blussyya/sldprt-format-research/blob/main/format/3-parasolid-body.md
#include "sw_revolve.h"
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
        throw std::runtime_error("Unsupported Parasolid revolution");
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
        {19,"dpppppc"}, {29,"dppppv"}, {31,"dpppppcvvvf"}, {50,"dpppppcvvv"},
        {51,"dpppppcvvfv"}, {52,"dpppppcvvfffv"}, {70,"dpppddddp"}, {74,"dpp*"},
        {79,"c*"}, {80,"ppdUUUUUUUUpLLLLLLLLLLLLLLu*"}, {81,"dppppppp*"},
        {82,"d*"}, {83,"f*"}, {84,"c*"}, {86,"v*"}, {101,"ppppppplpdd"}
    };
    static const std::map<Word, std::string> edited = {
        {12,"dpppppppppffpppupuupppppppppdppppdp"}, {19,"dpppppcp"},
        {70,"dulpppdddpp"}, {74,"ddpp*"}, {101,"pppppppppplppdddppp"}
    };
    const auto it = base.find(type);
    require(it != base.end());
    const auto& fields = it->second;
    const auto count = c.byte();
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
                    case 'd': value = c.big(); break;
                    case 'v': case 'f': value = c.real(); break;
                    default: value = c.byte(); break;
                    }
                    if (!array)
                        node.f.at(index++) = value;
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
    return build(graph);
}
} // namespace Vexo::IO::Sw
