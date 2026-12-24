#pragma once

#include "../base/task_progress.h"
#include <QFile>
#include <QMatrix4x4>
#include <charconv>
#include <cmath>
#include <utility>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace Vexo {

// Read-only overview for large, explicit AP203 BRep assemblies. This index
// never enters XCAF. Only explicit edge endpoints are used, so curved edges
// become chords and closed curves with coincident endpoints are omitted.
class StepWirePreview {
    using Text = std::string_view;
    using Matrix = QMatrix4x4;
    struct Instance { int product; int transform; };
    struct Unsupported {};
    Text m_file;
    std::vector<unsigned> m_offsets;
    std::unordered_map<int, std::vector<Instance>> m_children;
    std::unordered_set<int> m_products, m_placed;
    std::vector<QVector3D> m_lines;
    const TaskProgress* m_task = nullptr;
    unsigned m_work = 0;

    void check() {
        if (++m_work > 30000000 || ((m_work & 4095) == 0 && m_task->isAbortRequested()))
            throw Unsupported{};
    }
    static bool starts(Text s, Text prefix) { return s.substr(0, prefix.size()) == prefix; }
    static int number(Text s) {
        int id = 0;
        if (s.empty()) throw Unsupported{};
        const auto parsed = std::from_chars(s.data(), s.data()+s.size(), id);
        if (parsed.ec != std::errc{} || id < 1 || id > 16000000)
            throw Unsupported{};
        return id;
    }
    Text entity(int id) const {
        if (size_t(id) >= m_offsets.size() || !m_offsets[id]) throw Unsupported{};
        const auto tail = m_file.substr(m_offsets[id]);
        const auto n = tail.find(';');
        if (n == Text::npos || n > 2000000) throw Unsupported{};
        return tail.substr(0, n);
    }
    static int next(Text& s) {
        const auto pos = s.find('#');
        if (pos == Text::npos) throw Unsupported{};
        s.remove_prefix(pos+1);
        return number(s);
    }
    void index() {
        size_t pos = m_file.find("DATA;");
        if (pos == Text::npos || pos > 65536 ||
                m_file.substr(0,pos).find("CONFIG_CONTROL_DESIGN") == Text::npos) throw Unsupported{};
        pos += 5;
        for (;;) {
            check();
            pos = m_file.find_first_not_of(" \t\r\n", pos);
            if (pos == Text::npos) throw Unsupported{};
            if (starts(m_file.substr(pos), "ENDSEC;")) break;
            if (m_file[pos++] != '#') throw Unsupported{};
            const auto eq = m_file.find('=', pos);
            if (eq == Text::npos || eq-pos > 9) throw Unsupported{};
            const int id = number(m_file.substr(pos,eq-pos));
            const auto end = m_file.find(';', eq+1);
            if (end == Text::npos) throw Unsupported{};
            const auto s = m_file.substr(eq+1,end-eq-1);
            pos = end+1;
            if (size_t(id) >= m_offsets.size()) m_offsets.resize(size_t(id)+1);
            if (m_offsets[id]) throw Unsupported{};
            m_offsets[id] = unsigned(eq+1);
            if (starts(s,"INVISIBILITY") || starts(s,"CONTEXT_DEPENDENT_INVISIBILITY")
                    || starts(s,"EXTERNAL_SOURCE") || starts(s,"DOCUMENT_FILE")) throw Unsupported{};
            if (starts(s,"SHAPE_REPRESENTATION(") || starts(s,"ADVANCED_BREP_SHAPE_REPRESENTATION(")
                    || starts(s,"MANIFOLD_SURFACE_SHAPE_REPRESENTATION(")) m_products.insert(id);
            if (starts(s,"(REPRESENTATION_RELATIONSHIP(")) {
                if (s.find("REPRESENTATION_RELATIONSHIP_WITH_TRANSFORMATION(")==Text::npos)
                    throw Unsupported{};
                auto refs = s;
                const int child = next(refs), parent = next(refs);
                m_children[parent].push_back({child,next(refs)});
                m_placed.insert(child);
            }
            else if (starts(s,"SHAPE_REPRESENTATION_RELATIONSHIP(")) {
                auto refs = s;
                const int parent = next(refs), child = next(refs);
                m_children[parent].push_back({child,0});
                m_placed.insert(child);
            }
        }
    }
    QVector3D vector(int id) const {
        auto s = entity(id);
        if (!starts(s,"CARTESIAN_POINT(") && !starts(s,"DIRECTION(")) throw Unsupported{};
        s.remove_prefix(s.rfind('(')+1);
        QVector3D v;
        for (int i=0; i<3; ++i) {
            const auto pos = s.find_first_not_of(" ,\r\n\t+");
            if (pos == Text::npos) throw Unsupported{};
            const auto result = std::from_chars(s.data()+pos, s.data()+s.size(), v[i]);
            if (result.ec != std::errc{} || !std::isfinite(v[i]) || std::abs(v[i]) > 1.e12f)
                throw Unsupported{};
            s.remove_prefix(result.ptr-s.data());
        }
        return v;
    }
    Matrix axes(int id) const {
        auto s = entity(id);
        if (!starts(s,"AXIS2_PLACEMENT_3D(")) throw Unsupported{};
        const auto origin = vector(next(s));
        const auto z = vector(next(s)).normalized();
        const auto y = QVector3D::crossProduct(z,vector(next(s))).normalized();
        if (y.isNull()) throw Unsupported{};
        Matrix mat;
        mat.setColumn(0,QVector4D(QVector3D::crossProduct(y,z),0));
        mat.setColumn(1,QVector4D(y,0));
        mat.setColumn(2,QVector4D(z,0));
        mat.setColumn(3,QVector4D(origin,1));
        return mat;
    }
    void topology(int id, const Matrix& loc, std::unordered_set<int>& seen, int depth) {
        check();
        if (depth > 15 || m_lines.size() >= 6000000) throw Unsupported{};
        auto s = entity(id);
        if (starts(s,"ORIENTED_EDGE(")) {
            const int edge = next(s);
            if (!seen.insert(edge).second) return;
            auto curve = entity(edge);
            if (!starts(curve,"EDGE_CURVE(")) return;
            auto a = entity(next(curve)), b = entity(next(curve));
            const auto p = loc.map(vector(next(a))), q = loc.map(vector(next(b)));
            if (p != q) {
                m_lines.push_back(p);
                m_lines.push_back(q);
            }
            return;
        }
        if (!starts(s,"MANIFOLD_SOLID_BREP(") && !starts(s,"BREP_WITH_VOIDS(")
                && !starts(s,"SHELL_BASED_SURFACE_MODEL(") && !starts(s,"OPEN_SHELL(")
                && !starts(s,"CLOSED_SHELL(") && !starts(s,"ORIENTED_CLOSED_SHELL(")
                && !starts(s,"ADVANCED_FACE(") && !starts(s,"FACE_OUTER_BOUND(")
                && !starts(s,"FACE_BOUND(") && !starts(s,"EDGE_LOOP(")) return;
        while (s.find('#') != Text::npos) topology(next(s),loc,seen,depth+1);
    }
    void product(int id, const Matrix& loc, int depth) {
        check();
        if (depth > 48 || !m_products.count(id)) throw Unsupported{};
        auto s = entity(id);
        std::unordered_set<int> seen;
        while (s.find('#') != Text::npos) topology(next(s),loc,seen,0);
        const auto children = m_children.find(id);
        if (children == m_children.end()) return;
        for (const auto& instance : children->second) {
            auto placement = loc;
            if (instance.transform) {
                auto tr = entity(instance.transform);
                if (!starts(tr,"ITEM_DEFINED_TRANSFORMATION(")) throw Unsupported{};
                const auto from = axes(next(tr));
                placement *= axes(next(tr)) * from.inverted();
            }
            product(instance.product,placement,depth+1);
        }
    }
public:
    std::vector<QVector3D> read(const QString& path, const TaskProgress* task) {
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly) || file.size() < (512LL<<20) || file.size() > 0x7fffffff)
            return {};
        const auto size = file.size();
        auto bytes = file.map(0,size);
        if (!bytes) return {};
        m_file = Text(reinterpret_cast<const char*>(bytes),size_t(size));
        m_task = task;
        try {
            index();
            if (m_products.size() != m_placed.size()+1 || m_children.empty()) return {};
            for (int id : m_products)
                if (!m_placed.count(id)) product(id,Matrix(),0);
        }
        catch (const Unsupported&) { return {}; }
        return std::move(m_lines);
    }
};
} // namespace Vexo
