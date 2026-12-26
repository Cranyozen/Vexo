// SPDX-License-Identifier: BSD-2-Clause
#include "io_sldprt_reader.h"
#include "sw_revolve.h"
#include <Standard_Failure.hxx>
#include <BRepBndLib.hxx>
#include <BRepGProp.hxx>
#include <Bnd_Box.hxx>
#include <GProp_GProps.hxx>
#include <TopExp_Explorer.hxx>
#include "puff/puff.h"
#include "../base/brep_utils.h"
#include "../base/caf_utils.h"
#include "../base/document.h"
#include "../base/filepath_conv.h"
#include "../base/mesh_utils.h"
#include "../base/messenger.h"
#include "../base/property_builtins.h"
#include "../base/task_progress.h"
#include <TDataStd_Name.hxx>
#include <cstdlib>
#if OCC_VERSION_HEX >= 0x070500
#include <XCAFDoc_VisMaterial.hxx>
#include <Image_Texture.hxx>
#endif
#include <BRep_Builder.hxx>
#include <TopoDS_Compound.hxx>
#include "../base/tkernel_utils.h"
#include <gp_Vec.hxx>
#include <algorithm>
#include <gp_Trsf.hxx>
#include <array>
#include <map>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <mutex>
#include <stdexcept>
#include <vector>
#ifdef VEXO_SW_XML
#include <QXmlStreamReader>
#include <sstream>
#endif

namespace Vexo::IO {

bool Sw::inflateRaw(unsigned char* out, unsigned long size, const unsigned char* in, unsigned long packed)
{
    static std::mutex mutex; // puff initializes fixed Huffman tables lazily
    std::lock_guard<std::mutex> lock(mutex);
    auto actual = size, consumed = packed;
    return puff(out, &actual, in, &consumed) == 0 && actual == size && consumed == packed;
}

namespace {
using Bytes = std::vector<unsigned char>;
using U32 = std::uint32_t;

U32 word(const unsigned char* p)
{
    return U32(p[0]) | U32(p[1]) << 8 | U32(p[2]) << 16 | U32(p[3]) << 24;
}

U32 checksum(const Bytes& data)
{
    U32 crc = 0xffffffffu;
    for (unsigned char byte : data) {
        crc ^= byte;
        for (int i = 0; i < 8; ++i)
            crc = (crc >> 1) ^ ((crc & 1) ? 0xedb88320u : 0u);
    }
    return ~crc;
}

// Supported local records use ZIP field offsets with nibble-swapped names.
// Only decompress explicitly requested streams. Never treat stream names as paths.
Bytes readStream(const Bytes& file, TaskProgress* progress,
                 std::string_view name = "Contents/DisplayLists")
{
    if (file.size() < 38 || word(file.data()+4) != 0x04000000)
        throw std::runtime_error("Unsupported SLDPRT container");
    Bytes data;
    // Padding can imitate local records. A directory entry must point back
    // to a matching local name, method, checksum and pair of lengths.
    for (size_t pos = 8; pos + 46 + name.size() <= file.size(); ++pos) {
        if ((pos & 65535) == 0 && TaskProgress::isAbortRequested(progress))
            return {};
        const auto dir = file.data() + pos;
        if (dir[6] != 20 || word(dir+4) != 0x140000 || word(dir+8) != 0x80006 ||
                (word(dir+28) & 0xffff) != name.size())
            continue;
        size_t i = 0;
        for (; i < name.size(); ++i) {
            const unsigned c = dir[46+i];
            if (((c >> 4) | ((c & 15) << 4)) != unsigned(name[i]))
                break;
        }
        if (i != name.size())
            continue;
        const size_t local = word(dir+42);
        if (local > file.size()-38 || local+38+name.size() > pos)
            continue;
        const auto p = file.data()+8+local;
        if (std::memcmp(p+4, dir+6, 24) || std::memcmp(p+30, dir+46, name.size()))
            continue;
        const size_t header = 30 + name.size() + (word(p+26) >> 16);
        unsigned long packed = word(p+18);
        unsigned long size = word(p+22);
        if (header + packed > pos-8-local)
            continue;
        if (!data.empty() || !size || size > 256u*1024*1024)
            throw std::runtime_error("Duplicate, empty or oversized SLDPRT display cache");
        if (name == "Contents/Config-0-Partition" && size > 2*1024*1024)
            throw std::runtime_error("Partition exceeds analytic reader budget");
        data.resize(size);
        if (!Sw::inflateRaw(data.data(), size, p+header, packed))
            throw std::runtime_error("Invalid SOLIDWORKS stream compression");
        if (checksum(data) != word(p+14))
            throw std::runtime_error("SLDPRT display checksum mismatch");
    }
    if (data.empty())
        throw std::runtime_error("No supported SLDPRT display cache");
    return data;
}

// https://github.com/blussyya/sldprt-format-research/blob/main/format/2-display-mesh.md
struct Face {
    const unsigned char* lengths;
    const unsigned char* points;
    const unsigned char* normals;
    size_t end = 0;
    SwAppearance appearance;
    const unsigned char* uv = nullptr;
    bool firstInBody = false;
    double threadRepeats = 1;
    U32 strips;
    U32 vertices;
};

bool readFace(const Bytes& data, size_t& offset, Face& face)
{
    size_t pos = offset;
    auto array = [&](U32 width, U32 kind, U32 count) -> const unsigned char* {
        if (data.size()-pos < 16)
            return nullptr;
        const auto p = data.data()+pos;
        if (word(p) != width || word(p+4) != kind || word(p+8) != 2 ||
                word(p+12) != count || count > (data.size()-pos-16)/width)
            return nullptr;
        pos += 16 + width*count;
        return p+16;
    };
    face.strips = word(data.data()+pos+12);
    face.lengths = array(4, 8, face.strips);
    if (!face.strips || !face.lengths || data.size()-pos < 16)
        return false;
    face.vertices = word(data.data()+pos+12);
    face.points = array(12, 100, face.vertices);
    face.normals = array(12, 100, face.vertices);
    if (!face.points || !face.normals || face.vertices < 3*face.strips)
        return false;
    const U32 edges = 2*(face.vertices-face.strips);
    if (!array(4, 8, edges))
        return false;
    const auto sections = array(4, 8, face.strips);
    if (!sections || !array(1, 8, edges))
        return false;
    U32 remaining = face.vertices;
    for (U32 i = 0; i < face.strips; ++i) {
        const U32 n = word(face.lengths+4*i);
        if (n < 3 || n > remaining || word(sections+4*i) != 2*n-2)
            return false;
        remaining -= n;
    }
    if (remaining)
        return false;
    offset = pos;
    return true;
}

double number(const unsigned char* p)
{
    const U32 bits = word(p);
    float f;
    std::memcpy(&f, &bits, 4);
    if (!std::isfinite(f))
        throw std::runtime_error("Invalid SLDPRT vertex or normal");
    return f;
}

double mm(const unsigned char* p)
{
    const double x = number(p);
    return std::abs(x) < 1e-12 ? 0 : x*1000;
}

struct Instance {
    size_t offset = 0;
    std::u16string part, path;
    bool hidden = false;
    SwAppearance appearance;
    gp_Trsf transform;
    std::vector<Face> faces;
};

double real64(const unsigned char* p)
{
    const std::uint64_t bits = word(p) | (std::uint64_t(word(p+4)) << 32);
    double value;
    std::memcpy(&value, &bits, 8);
    return value;
}

// The assembly cache stores UTF-16 instance paths and absolute poses.
// A repeated occurrence can omit its geometry and retain only its pose.
std::vector<Instance> instances(const Bytes& data)
{
    std::vector<Instance> result;
    for (size_t pos = 0; pos+4 < data.size(); ++pos) {
        const auto p = data.data()+pos;
        if (p[0] != 255 || p[1] != 254 || p[2] != 255 || !p[3] || p[3] == 255)
            continue;
        const size_t len = p[3];
        const size_t flag = pos+4+2*len;
        if (flag+33 > data.size() || data[flag] > 1)
            continue;
        const bool rotated = data[flag] == 1;
        const size_t translation = flag+1+(rotated ? 72 : 0);
        if (translation+32 > data.size() || real64(data.data()+translation+24) != 1)
            continue;
        std::u16string path;
        for (size_t i = 0; i < len; ++i)
            path.push_back(char16_t(p[4+2*i] | (p[5+2*i] << 8)));
        const auto start = path.rfind(u'/')+1;
        const auto at = path.find(u'@', start);
        if (at == path.npos || at <= start+2)
            continue;
        size_t end = at;
        while (end > start && path[end-1] >= u'0' && path[end-1] <= u'9')
            --end;
        if (end == at || end <= start+1 || path[end-1] != u'-')
            continue;
        double r[9] = {1,0,0, 0,1,0, 0,0,1};
        if (rotated) {
            for (int i = 0; i < 9; ++i)
                r[i] = real64(data.data()+flag+1+8*i);
        }
        const auto t = data.data()+translation;
        const double x = real64(t), y = real64(t+8), z = real64(t+16);
        if (!std::isfinite(x+y+z) || std::max({std::abs(x),std::abs(y),std::abs(z)}) > 1e6)
            continue;
        const gp_Mat matrix(r[0],r[3],r[6], r[1],r[4],r[7], r[2],r[5],r[8]);
        if (!(std::abs(std::abs(matrix.Determinant())-1) < 1e-6))
            continue;
        Instance inst;
        inst.offset = pos;
        inst.path = path;
        inst.part = path.substr(start,end-start-1);
        inst.transform.SetValues(r[0],r[3],r[6],x*1000, r[1],r[4],r[7],y*1000,
                                 r[2],r[5],r[8],z*1000);
        result.push_back(std::move(inst));
        if (result.size() > 100000)
            throw std::runtime_error("Too many SLDASM occurrences");
        pos = translation+31;
    }
    return result;
}

Bytes loadFile(const FilePath& filepath)
{
    std::ifstream input(filepath, std::ios::binary | std::ios::ate);
    const std::streamoff length = input.tellg();
    if (length <= 0 || length > 512*1024*1024)
        throw std::runtime_error("Cannot read SOLIDWORKS file or file exceeds 512 MiB");
    Bytes file(static_cast<size_t>(length));
    if (!input.seekg(0).read(reinterpret_cast<char*>(file.data()), length))
        throw std::runtime_error("Incomplete SOLIDWORKS file read");
    return file;
}

#ifdef VEXO_SW_XML
// Some small assemblies store no tessellation. Resolve only a flat set of
// same-directory parts. Never follow absolute swPath values from the XML.
std::vector<Instance> referencedParts(const FilePath& path, Bytes& data, TaskProgress* progress)
{
    const Bytes xml = readStream(loadFile(path), progress, "swXmlContents/COMPINSTANCETREE");
    QXmlStreamReader reader(QByteArray(reinterpret_cast<const char*>(xml.data()), int(xml.size())));
    std::vector<Instance> parts;
    data.clear();
    while (!reader.atEnd()) {
        reader.readNext();
        if (reader.tokenType() == QXmlStreamReader::DTD)
            throw std::runtime_error("Unexpected DTD in assembly");
        if (!reader.isStartElement() || reader.name() != QLatin1String("swReference"))
            continue;
        const auto attrs = reader.attributes();
        if (attrs.value("swSuppressed") == QLatin1String("YES"))
            continue;
        const auto name = attrs.value("swName").toString().toUtf8();
        if (name.isEmpty() || name.contains('/') || name.contains('\\') ||
            name.contains(':') || name.contains(char(0)) || parts.size() >= 128)
            throw std::runtime_error("Invalid or excessive SLDASM references");
        const FilePath part = path.parent_path() / std_filesystem::u8path(name.toStdString()+".SLDPRT");
        if (!std_filesystem::is_regular_file(std_filesystem::symlink_status(part)))
            throw std::runtime_error("Expected a local SLDPRT component");
        std::istringstream input(attrs.value("swTransform").toString().toStdString());
        input.imbue(std::locale::classic());
        double a[16];
        for (double& v : a) {
            if (!(input >> v) || !std::isfinite(v) || std::abs(v) > 1e6)
                throw std::runtime_error("Invalid SLDASM transform");
        }
        if (a[15] != 1)
            throw std::runtime_error("Unsupported SLDASM scale");
        Instance inst;
        inst.transform.SetValues(a[0],a[4],a[8],1000*a[12], a[1],a[5],a[9],1000*a[13],
                                 a[2],a[6],a[10],1000*a[14]);
        inst.hidden = attrs.value("swHidden") == QLatin1String("YES");
        inst.offset = data.size();
        inst.part = QString::fromUtf8(name).toStdU16String();
        const Bytes component = readStream(loadFile(part), progress);
        if (data.size()+component.size() > 256u*1024*1024 || TaskProgress::isAbortRequested(progress))
            throw std::runtime_error("SLDASM reading stopped");
        data.insert(data.end(), component.begin(), component.end());
        inst.path = inst.part + u"-" + attrs.value("swReferenceNumber").toString().toStdU16String();
        parts.push_back(std::move(inst));
    }
    if (reader.hasError() || parts.empty())
        throw std::runtime_error("No supported SLDASM references");
    return parts;
}
#endif

// Match each occurrence in the active configuration, following model IDs.
// An instance number is only unique inside its parent assembly.
#ifdef VEXO_SW_XML
void readAppearance(const Bytes& xml, std::vector<Instance>& parts)
{
    struct Reference {
        int model;
        bool hidden;
    };
    using Key = std::pair<int, std::u16string>;
    std::map<Key, Reference> refs;
    std::map<std::u16string, SwAppearance> colors;
    QXmlStreamReader parser(QByteArray(reinterpret_cast<const char*>(xml.data()), int(xml.size())));
    int owner = 0, root = 0;
    while (!parser.atEnd()) {
        parser.readNext();
        if (parser.tokenType() == QXmlStreamReader::DTD)
            return;
        if (!parser.isStartElement())
            continue;
        const auto a = parser.attributes();
        auto value = [&](const char* key) { return a.value(QLatin1String(key)).toString(); };
        if (parser.name() == QLatin1String("swModel"))
            owner = value("id").toInt();
        else if (parser.name() == QLatin1String("swConfiguration") &&
                 (!root || value("swMostRecentConfiguration") == QLatin1String("YES")))
            root = value("swModelRef").toInt();
        else if (parser.name() == QLatin1String("swReference")) {
            const auto name = value("swName") + QLatin1Char('-') + value("swReferenceNumber");
            refs[{owner, name.toStdU16String()}] = {
                value("swModelRef").toInt(), value("swHidden") == QLatin1String("YES") ||
                value("swSuppressed") == QLatin1String("YES")
            };
        }
        else if (parser.name() == QLatin1String("swProperty") && a.hasAttribute("swColor")) {
            std::istringstream input(value("swColor").toStdString());
            input.imbue(std::locale::classic());
            SwAppearance appearance;
            double unused;
            if (input >> appearance.rgb >> unused >> unused >> unused >> unused
                      >> appearance.specular >> appearance.shininess >> appearance.transparency &&
                    appearance.rgb >= 0 && appearance.rgb <= 0xffffff &&
                    appearance.transparency >= 0 && appearance.transparency <= 1 &&
                    appearance.specular >= 0 && appearance.specular <= 1 &&
                    appearance.shininess >= 0 && appearance.shininess <= 1)
                colors[value("swReference").toStdU16String()] = appearance;
        }
    }
    if (parser.hasError())
        return;
    for (Instance& part : parts) {
        int model = root;
        size_t start = 0;
        while (start < part.path.size()) {
            const auto at = part.path.find(u'@', start);
            if (at == part.path.npos)
                break;
            auto it = refs.find({model, part.path.substr(start, at-start)});
            if (it == refs.end())
                break;
            part.hidden |= it->second.hidden;
            model = it->second.model;
            const auto slash = part.path.find(u'/', at);
            if (slash == part.path.npos)
                break;
            start = slash+1;
        }
        auto color = colors.find(part.path);
        if (color != colors.end())
            part.appearance = color->second;
    }
}
#endif

// A display property has three COLORREFs, two short MFC strings, and
// ambient, diffuse, specular, shininess, transparency and reflection doubles.
bool visualString(const Bytes& data, size_t& pos, size_t end, std::u16string& out)
{
    if (end-pos < 4 || (word(data.data()+pos)&0xffffff) != 0xfffeff)
        return false;
    const size_t len = data[pos+3];
    pos += 4;
    if (len == 255 || len*2 > end-pos)
        return false;
    for (size_t i = 0; i < len; ++i, pos += 2)
        out.push_back(char16_t(data[pos] | (data[pos+1]<<8)));
    return true;
}

void readVisuals(const Bytes& data, Face& face, size_t end, SwAppearance& body)
{
    bool local = false;
    for (size_t i = face.end; i+18 <= end; ++i) {
        const auto p = data.data()+i;
        if (p[1] != 0x80 || word(p-4) != 0xffffffff || p[5] ||
                word(p+6) != 0 || word(p+10) != 0xc0c0c0)
            continue;
        size_t pos = i+14;
        std::u16string texture, material;
        if (!visualString(data,pos,end,texture) || !visualString(data,pos,end,material) ||
                end-pos < 48)
            continue;
        const auto values = data.data()+pos;
        const double spec = real64(values+16), shine = real64(values+24), alpha = real64(values+32);
        if (!(spec >= 0 && spec <= 1 && shine >= 0 && shine <= 1 && alpha >= 0 && alpha <= 1))
            continue;
        SwAppearance appearance;
        appearance.rgb = int(word(p+2));
        appearance.transparency = float(alpha);
        appearance.specular = float(spec);
        appearance.shininess = float(shine);
        appearance.metal = !material.empty();
        if (texture == u"Thread") {
            appearance.texture = SwTexture::Thread;
            if (end-pos >= 68 && word(values+48) == 1) {
                const double repeats = real64(values+60);
                if (repeats > 0 && repeats <= 10000)
                    face.threadRepeats = repeats;
            }
        }
        else if (texture == u"texture") {
            // Only accept a known local SW resource, never a model-supplied path.
            constexpr char16_t cast[] = u"cast.dds";
            const auto first = data.begin()+pos;
            const auto last = data.begin()+std::min(end,pos+2048);
            const auto pattern = reinterpret_cast<const unsigned char*>(cast);
            if (std::search(first,last,pattern,pattern+sizeof(cast)-2) != last)
                appearance.texture = SwTexture::Cast;
        }

        // Body properties follow an entity name and a zero word. A separate
        // face property (including a thread decal) overrides that default.
        bool bodyRecord = false;
        if (word(p-12) == 0) {
            for (size_t len = 0; len <= 254 && i >= face.end+16+2*len; ++len) {
                if (word(p-16-2*len) == (0xfffeffu | (U32(len)<<24))) {
                    bodyRecord = true;
                    break;
                }
            }
        }
        if (bodyRecord)
            body = appearance;
        else if (!local) {
            face.appearance = appearance;
            local = true;
        }
        i = pos+47;
    }
    if (!local)
        face.appearance = body;
    if (face.appearance.texture == SwTexture::Thread)
        face.appearance.rgb = body.rgb >= 0 ? body.rgb : 0xc0c0c0; // SW uses pink as a texture placeholder
}

struct MeshBuilder {
    std::vector<gp_Pnt> points;
    std::vector<MeshUtils::Poly_Triangulation_NormalType> normals;
    std::vector<Poly_Triangle> triangles;
    std::vector<std::array<double,2>> texCoords;

    // Thread faces often carry only the axial coordinate. Use the normal
    // around the cylinder for the missing angle and the saved axial UV.
    static std::array<double,2> texturePoint(const Face& f, U32 index, const gp_Vec& normal,
                                             const std::array<double,3>& point, int axis, double origin, double span)
    {
        const int a = (axis+1)%3, b = (axis+2)%3;
        if (f.appearance.texture == SwTexture::Thread) {
            const double angle = std::atan2(normal.Coord(b+1), normal.Coord(a+1));
            const double height = f.uv && span > 1e-12 ? number(f.uv + 8*index + 4) : point[axis];
            const double v = span > 1e-12 ? (height-origin)*f.threadRepeats/span : height/4;
            return {angle / 6.283185307179586 + 0.5, v};
        }
        return {point[a]/16, point[b]/16};
    }


    void append(const Face& face, const Instance& part)
    {
        // Share strip seams within each face, retaining sharp boundaries between faces.
        std::map<std::array<double, 3>, int> indices;
        const bool textured = face.appearance.texture != SwTexture::None;
        int axis = 0;
        if (textured) {
            double weight[3] = {};
            for (U32 v = 0; v < face.vertices; ++v)
                for (int k = 0; k < 3; ++k)
                    weight[k] += std::abs(number(face.normals+12*v+4*k));
            axis = int((face.appearance.texture == SwTexture::Thread
                        ? std::min_element(weight,weight+3) : std::max_element(weight,weight+3)) - weight);
        }
        double origin = 0, span = 0;
        if (face.appearance.texture == SwTexture::Thread && face.uv) {
            origin = number(face.uv+4);
            double top = origin;
            for (U32 v = 1; v < face.vertices; ++v) {
                const double axial = number(face.uv+8*v+4);
                origin = std::min(origin, axial);
                top = std::max(top, axial);
            }
            span = top-origin;
        }
        U32 vertex = 0;
        for (U32 i = 0; i < face.strips; ++i) {
            const U32 count = word(face.lengths+4*i);
            int last[3] = {};
            for (U32 j = 0; j < count; ++j, ++vertex) {
                const auto p = face.points + vertex*12;
                const std::array<double, 3> key{mm(p), mm(p+4), mm(p+8)};
                const auto n = face.normals + vertex*12;
                gp_Vec normal(number(n), number(n+4), number(n+8));
                const auto localNormal = normal;
                normal.Transform(part.transform);
                if (std::abs(normal.SquareMagnitude()-1) > 0.01)
                    throw std::runtime_error("Invalid SLDPRT normal");
                const auto entry = indices.emplace(key, int(points.size()));
                if (entry.second) {
                    points.emplace_back(key[0], key[1], key[2]);
                    if (textured)
                        texCoords.push_back(texturePoint(face, vertex, localNormal, key, axis, origin, span));
                    points.back().Transform(part.transform);
                    normals.emplace_back(float(normal.X()), float(normal.Y()), float(normal.Z()));
                }
                last[j%3] = entry.first->second;
                if (j < 2)
                    continue;
                const int c = last[j%3];
                int a = last[(j-2)%3], b = last[(j-1)%3];
                if (j%2)
                    std::swap(a,b);
                const gp_Vec cross = gp_Vec(points[a],points[b]).Crossed(gp_Vec(points[a],points[c]));
                if (cross.SquareMagnitude() == 0)
                    continue;
                if (cross.Dot(normal) < 0)
                    std::swap(a,b);
                triangles.emplace_back(a+1,b+1,c+1);
            }
        }
    }

    Handle(Poly_Triangulation) finish()
    {
        if (triangles.empty())
            return {};
        const int nodes = int(points.size());
        auto mesh = makeOccHandle<Poly_Triangulation>(nodes, int(triangles.size()), !texCoords.empty());
        MeshUtils::allocateNormals(mesh);
        for (int i = 0; i < nodes; ++i) {
            MeshUtils::setNode(mesh, i+1, points[i]);
            MeshUtils::setNormal(mesh, i+1, normals[i]);
            if (!texCoords.empty())
                MeshUtils::setUvNode(mesh, i+1, texCoords[i][0], texCoords[i][1]);
        }
        for (int i = 0; i < int(triangles.size()); ++i)
            MeshUtils::setTriangle(mesh, i+1, triangles[i]);
        return mesh;
    }
};

template<typename Output>
void triangulate(const Bytes& data, TaskProgress* progress,
                                      std::vector<Instance> parts, Output& output)
{
    if (parts.empty())
        throw std::runtime_error("No supported SLDASM component poses");
    size_t current = 0;
    int nodes = 0;
    for (size_t pos = parts.front().offset; pos+16 <= data.size();) {
        if ((pos & 65535) == 0 && TaskProgress::isAbortRequested(progress))
            return;
        const size_t start = pos;
        Face face{};
        if (data[pos] != 4 || !readFace(data, pos, face)) {
            ++pos;
            continue;
        }
        nodes += int(face.vertices);
        if (nodes > 3000000)
            throw std::runtime_error("SLDPRT exceeds 3 million display vertices");
        while (current+1 < parts.size() && parts[current+1].offset < pos)
            ++current;
        face.end = pos;
        // A body tag and face count precede the first face tag in the short layout.
        face.firstInBody = start >= 14 && data[start-13] == 0x80 &&
                data[start-9] == 0x80 && (word(data.data()+start-12)&0xffff) != 0;
        if (data.size()-pos >= 148+size_t(face.vertices)*8) {
            const auto uv = data.data()+pos+132;
            if (word(uv)==8 && word(uv+4)==100 && word(uv+8)==2 && word(uv+12)==face.vertices)
                face.uv = uv+16;
        }
        parts[current].faces.push_back(face);
    }
    if (!nodes)
        throw std::runtime_error("Unsupported or empty SLDPRT tessellation");

    for (size_t i = 0; i < parts.size(); ++i) {
        auto& faces = parts[i].faces;
        size_t end = i+1 < parts.size() ? parts[i+1].offset : data.size();
        SwAppearance body;
        for (auto it = faces.rbegin(); it != faces.rend(); ++it) {
            readVisuals(data, *it, end, body);
            if (it->firstInBody)
                body = {};
            end = it->end;
        }
    }
    std::map<std::u16string, const Instance*> prototypes;
    int expanded = 0;
    for (const Instance& part : parts) {
        if (!part.faces.empty())
            prototypes[part.part] = &part;
        const auto found = prototypes.find(part.part);
        if (found == prototypes.end())
            continue; // subassembly or organizational folder
        std::map<SwAppearance, MeshBuilder> groups;
        for (const Face& face : found->second->faces) {
            expanded += int(face.vertices);
            if (expanded > 6000000)
                throw std::runtime_error("SLDASM exceeds expanded vertex budget");
            if (TaskProgress::isAbortRequested(progress))
                return;
            auto color = face.appearance;
            if (part.appearance.rgb >= 0) {
                color.rgb = part.appearance.rgb;
                color.transparency = part.appearance.transparency;
            }
            if (groups.size() >= 512 && !groups.count(color))
                throw std::runtime_error("Excessive display colors");
            groups[color].append(face, part);
        }
        typename Output::value_type item;
        item.path = part.path;
        item.hidden = part.hidden;
        for (auto& group : groups) {
            auto mesh = group.second.finish();
            if (!mesh.IsNull())
                item.meshes.emplace(group.first, mesh);
        }
        if (!item.meshes.empty())
            output.push_back(std::move(item));
    }
    if (output.empty())
        throw std::runtime_error("Empty SOLIDWORKS display mesh");
}
#if OCC_VERSION_HEX >= 0x070500
OccHandle<Image_Texture> localTexture(SwTexture texture)
{
#ifdef _WIN32
    const auto base = _wgetenv(L"ProgramFiles");
    if (base && texture != SwTexture::None) {
        const auto dir = FilePath(base) / "SOLIDWORKS Corp/SOLIDWORKS/data/Images/shaders";
        const auto file = dir / (texture == SwTexture::Thread ? "diffuse/thread.png" : "surfacefinish/cast.dds");
        std::error_code ec;
        if (std_filesystem::is_regular_file(file, ec))
            return new Image_Texture(file.u8string().c_str());
    }
#else
    (void)texture;
#endif
    return {};
}
#endif

// Some partitions retain other configurations as independent solids.
// Never combine them or guess from body order.
template<class Parts>
TopoDS_Shape visibleSolid(const TopoDS_Shape& candidates, const Parts& parts)
{
    Bnd_Box display;
    double volume=0;
    for (const auto& part : parts) {
        for (const auto& group : part.meshes) {
            const auto& mesh=group.second;
            for (int i=1; i<=mesh->NbTriangles(); ++i) {
                int a,b,c;
                mesh->Triangle(i).Get(a,b,c);
                const auto p=mesh->Node(a), q=mesh->Node(b), r=mesh->Node(c);
                display.Add(p);
                display.Add(q);
                display.Add(r);
                volume+=p.XYZ().Dot(q.XYZ().Crossed(r.XYZ()))/6;
            }
        }
    }
    volume=std::abs(volume);
    if (display.IsVoid() || !(volume>1e-9))
        return {};
    TopoDS_Shape match;
    for (TopExp_Explorer it(candidates,TopAbs_SOLID); it.More(); it.Next()) {
        Bnd_Box box;
        BRepBndLib::AddOptimal(it.Current(),box,false,false);
        if (box.IsVoid() || box.CornerMin().Distance(display.CornerMin())>0.1 ||
            box.CornerMax().Distance(display.CornerMax())>0.1)
            continue;
        GProp_GProps props;
        BRepGProp::VolumeProperties(it.Current(),props,1e-7);
        if (!std::isfinite(props.Mass()) || std::abs(props.Mass()-volume)>volume*0.005)
            continue;
        if (!match.IsNull())
            return {};
        match=it.Current();
    }
    return match;
}

} // namespace

bool SldprtReader::readFile(const FilePath& filepath, TaskProgress* progress)
{
    m_parts.clear();
    m_solid.Nullify();
    try {
        Bytes file = loadFile(filepath);
        m_name = filepath.stem();
        if (!m_assembly) {
            try {
                const auto header = readStream(file, progress, "Header2");
                if (!header.empty() && header == readStream(file, progress, "Contents/Config-0-ModelHeader"))
                    m_solid = Sw::readRevolution(readStream(file, progress, "Contents/Config-0-Partition"));
                if (!m_solid.IsNull() && m_solid.ShapeType()==TopAbs_COMPOUND) {
                    std::vector<Part> displayed;
                    triangulate(readStream(file,progress),progress,std::vector<Instance>(1),displayed);
                    m_solid=visibleSolid(m_solid,displayed);
                }
            }
            catch (const Standard_Failure&) { m_solid.Nullify(); }
            catch (const std::runtime_error&) { m_solid.Nullify(); }
            if (!m_solid.IsNull()) {
                // Retain the saved body appearance without replacing analytic faces.
                m_bodyStyle = {};
                try {
                    const auto display = readStream(file, progress);
                    Face face{};
                    face.end = 16;
                    readVisuals(display, face, display.size(), m_bodyStyle);
                }
                catch (const std::runtime_error&) {
                    // A valid native solid can have no display cache.
                }
                return !TaskProgress::isAbortRequested(progress);
            }
        }
        Bytes data = readStream(file, progress);
        if (data.empty())
            return false;
        auto parts = m_assembly ? instances(data) : std::vector<Instance>(1);
#ifdef VEXO_SW_XML
        if (m_assembly && parts.empty())
            parts = referencedParts(filepath, data, progress);
        else if (m_assembly) {
            try {
                readAppearance(readStream(file, progress, "swXmlContents/COMPINSTANCETREE"), parts);
            }
            catch (const std::runtime_error& error) {
                this->messenger()->emitWarning(error.what());
            }
        }
#endif
        Bytes().swap(file);
        triangulate(data, progress, std::move(parts), m_parts);
        return !m_parts.empty() && !TaskProgress::isAbortRequested(progress);
    }
    catch (const std::exception& error) {
        this->messenger()->emitError(error.what());
        return false;
    }
}

TDF_LabelSequence SldprtReader::transfer(DocumentPtr doc, TaskProgress* progress)
{
    if ((m_solid.IsNull() && m_parts.empty()) || TaskProgress::isAbortRequested(progress))
        return {};
    auto shapes = doc->xcaf().shapeTool();
    auto colors = doc->xcaf().colorTool();
#if OCC_VERSION_HEX >= 0x070500
    std::map<SwAppearance, TDF_Label> materials;
#endif
    const TDF_Label root = doc->newEntityShapeLabel();
    const auto applyColor = [&](const TDF_Label& label, const SwAppearance& appearance) {
        const int rgb = appearance.rgb;
        if (rgb < 0 || label.IsNull())
            return;
        const Quantity_Color color((rgb & 255)/255., ((rgb>>8)&255)/255.,
                                   ((rgb>>16)&255)/255., TKernelUtils::preferredRgbColorType());
#if OCC_VERSION_HEX >= 0x070500
        const Quantity_ColorRGBA rgba(color, 1.f-appearance.transparency);
        colors->SetColor(label, rgba, XCAFDoc_ColorSurf);
        auto& matLabel = materials[appearance];
        if (matLabel.IsNull()) {
            auto mat = makeOccHandle<XCAFDoc_VisMaterial>();
            XCAFDoc_VisMaterialCommon common;
            common.DiffuseColor = color;
            common.AmbientColor = color;
            common.Transparency = appearance.transparency;
            common.Shininess = appearance.shininess;
            const float spec = appearance.specular * 0.35f;
            common.SpecularColor = Quantity_Color(spec, spec, spec, Quantity_TOC_RGB);
            XCAFDoc_VisMaterialPBR pbr;
            pbr.BaseColor = rgba;
            pbr.Metallic = appearance.metal ? 0.65f : 0.f;
            pbr.Roughness = std::max(0.1f, 1.f-appearance.shininess);
            if (appearance.texture == SwTexture::Thread) {
                common.DiffuseTexture = localTexture(appearance.texture);
                pbr.BaseColorTexture = common.DiffuseTexture;
            }
            else if (appearance.texture == SwTexture::Cast) {
                pbr.NormalTexture = localTexture(appearance.texture);
            }
            mat->SetCommonMaterial(common);
            mat->SetPbrMaterial(pbr);
            if (appearance.transparency > 0)
                mat->SetAlphaMode(Graphic3d_AlphaMode_Blend);
            matLabel = doc->xcaf().visMaterialTool()->AddMaterial(mat, "SW");
        }
        doc->xcaf().visMaterialTool()->SetShapeMaterial(label, matLabel);
#else
        colors->SetColor(label, color, XCAFDoc_ColorSurf);
#endif
    };
    if (!m_solid.IsNull()) {
        shapes->SetShape(root, m_solid);
        applyColor(root, m_bodyStyle);
        TDataStd_Name::Set(root, filepathTo<TCollection_ExtendedString>(m_name));
        return CafUtils::makeLabelSequence({ root });
    }
    std::map<std::u16string, TDF_Label> assemblies;
    if (m_assembly) {
        shapes->SetShape(root, BRepUtils::makeEmptyCompound());
    }
    for (const Part& part : m_parts) {
        const TDF_Label product = m_assembly ? shapes->NewShape() : root;
        if (part.meshes.size() == 1) {
            const auto& group = *part.meshes.begin();
            shapes->SetShape(product, BRepUtils::makeFace(group.second));
            applyColor(product, group.first);
        }
        else {
            BRep_Builder builder;
            auto compound = BRepUtils::makeEmptyCompound();
            std::vector<std::pair<SwAppearance, TopoDS_Shape>> faces;
            for (const auto& group : part.meshes) {
                faces.emplace_back(group.first, BRepUtils::makeFace(group.second));
                builder.Add(compound, faces.back().second);
            }
            shapes->SetShape(product, compound);
            for (const auto& face : faces)
                applyColor(shapes->AddSubShape(product, face.second), face.first);
        }
        if (!m_assembly)
            continue;

        TDF_Label parent = root;
        size_t start = 0;
        while (start < part.path.size()) {
            const size_t slash = part.path.find(u'/', start);
            const bool leaf = slash == part.path.npos;
            const auto key = part.path.substr(0, slash);
            auto found = assemblies.find(key);
            if (!leaf && found != assemblies.end()) {
                parent = found->second;
            }
            else {
                const auto segment = part.path.substr(start, slash-start);
                const auto name = segment.substr(0, segment.find(u'@'));
                const TCollection_ExtendedString text(reinterpret_cast<const Standard_ExtCharacter*>(name.c_str()));
                const TDF_Label child = leaf ? product : shapes->NewShape();
                if (!leaf) {
                    shapes->SetShape(child, BRepUtils::makeEmptyCompound());
                    assemblies.emplace(key, child);
                }
                const TDF_Label ref = shapes->AddComponent(parent, child, TopLoc_Location());
                TDataStd_Name::Set(child, text);
                TDataStd_Name::Set(ref, text);
                if (leaf && part.hidden)
                    colors->SetVisibility(ref, false);
                parent = child;
            }
            if (leaf)
                break;
            start = slash+1;
        }
    }
    if (m_assembly)
        shapes->UpdateAssemblies();
    TDataStd_Name::Set(root, filepathTo<TCollection_ExtendedString>(m_name));
    return CafUtils::makeLabelSequence({ root });
}

} // namespace Vexo::IO
