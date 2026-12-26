#include "zpac.h"
#include "zip_headers.h"
#include <QBuffer>
#include <QFile>
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <algorithm>
#include <QStringList>
#include <QTemporaryDir>
#include <QTextStream>
#include <QtEndian>
#include <cmath>
#include <stdexcept>
#include <string_view>

namespace Vexo::IO {
namespace {
constexpr int MaxBytes = 256 * 1024 * 1024;

// Non-owning PAC fields. Only descend into the maps needed for the saved simulation.
struct Field {
    std::string_view data;

    Field take(size_t length)
    {
        if (length > data.size())
            throw std::runtime_error("Truncated ZPAC field");
        Field result{data.substr(0, length)};
        data.remove_prefix(length);
        return result;
    }

    unsigned byte() { return static_cast<unsigned char>(take(1).data.front()); }
    quint32 integer() { return qFromLittleEndian<quint32>(take(4).data.data()); }
    float number()
    {
        const float value = qFromLittleEndian<float>(take(4).data.data());
        if (!std::isfinite(value))
            throw std::runtime_error("Invalid ZPAC floating point value");
        return value;
    }

    Field get(std::string_view key) const
    {
        if (data.empty())
            return {};
        Field body = *this;
        const unsigned count = body.byte();
        auto names = body.take(count);
        body.take(count); // type tags
        auto lengths = body.take(4 * count);
        for (unsigned i = 0; i < count; ++i) {
            const auto name = body.take(names.byte());
            const auto value = body.take(lengths.integer());
            if (name.data == key)
                return value;
        }
        return {};
    }

    template<class Visitor>
    void maps(Visitor visit) const
    {
        if (data.empty())
            return;
        Field body = *this;
        const auto count = body.integer();
        if (!count)
            return;
        if (count > 100000 || body.byte() != 22)
            throw std::runtime_error("Unsupported ZPAC list");
        auto lengths = body.take(4 * count);
        for (unsigned i = 0; i < count; ++i) {
            if (!visit(body.take(lengths.integer()), i))
                break;
        }
    }

    Field first() const
    {
        Field result;
        maps([&](Field item, unsigned) { result = item; return false; });
        return result;
    }
};

QByteArray payload(const QString& source)
{
    QFile file(source);
    if (!file.open(QIODevice::ReadOnly) || file.size() > MaxBytes)
        return {};
    auto bytes = file.readAll();
    int offset = -1;
    if (bytes.startsWith(" ZPAC       CLO ") && bytes.size() >= 40)
        offset = qFromLittleEndian<quint32>(bytes.constData() + 32);
    if (offset < 0 || offset > bytes.size() - 4 || bytes.mid(offset, 4) != "PK\003\004")
        offset = bytes.indexOf("PK\003\004");
    if (offset < 0)
        return {};
    bytes.remove(0, offset);
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::ReadOnly);
    QZipReader zip(&buffer);
    for (const auto& entry : zip.fileInfoList()) {
        if (entry.isFile && entry.size > 0 && entry.size <= MaxBytes
                && entry.filePath.endsWith(".pac", Qt::CaseInsensitive))
            return zip.fileData(entry.filePath);
    }
    return {};
}

// Keep names on one OBJ line and disambiguate repeated pattern/fabric names.
QString objectName(Field field, const QString& fallback, unsigned index)
{
    const auto raw = field.data.substr(0, 128);
    QString name = QString::fromUtf8(raw.data(), int(raw.size()));
    for (int i = 0; i < name.size(); ++i) {
        if (!name.at(i).isLetterOrNumber())
            name[i] = '_';
    }
    return (name.isEmpty() ? fallback : name) + "_" + QString::number(index);
}

void convert(Field root, QTextStream& obj, QTextStream& mtl, const QString& texture, const QJsonObject& regions)
{
    obj.setRealNumberPrecision(9);
    obj << "mtllib garment.mtl\n";
    QStringList fabrics;
    root.get("listFabric").maps([&](Field fabric, unsigned index) {
        auto material = fabric.get("mapColorwayInfo").get("listColorwayInfo").first()
                              .get("listFaceMaterial").first();
        auto diffuse = material.get("v4Diffuse");
        auto color = material.get("v3BaseColor");
        if (color.data.empty())
            color = diffuse;
        fabrics.append(objectName(fabric.get("qsFabricName"), "Fabric", index));
        mtl << "newmtl " << fabrics.last() << "\nKd";
        const bool hasColor = color.data.size() >= 12 && texture.isEmpty();
        for (int i = 0; i < 3; ++i)
            mtl << ' ' << (hasColor ? color.number() : (texture.isEmpty() ? 0.8f : 1.f));
        if (!texture.isEmpty())
            mtl << "\nmap_Kd " << texture;
        if (diffuse.data.size() == 16) {
            diffuse.take(12);
            mtl << "\nd " << diffuse.number();
        }
        mtl << "\n\n";
        return true;
    });
    mtl << "newmtl DefaultCloth\nKd 0.8 0.8 0.8\n";

    unsigned base = 1, uvBase = 1;
    auto editor = root.get("mapPatternEditor");
    auto lower = editor.get("v2UVGuideBoxMin");
    auto upper = editor.get("v2UVGuideBoxMax");
    double left = 0, bottom = 0, width = 1000, height = 1000;
    if (lower.data.size() == 8 && upper.data.size() == 8) {
        const double x = lower.number(), y = lower.number();
        const double w = upper.number() - x, h = upper.number() - y;
        if (w > 0 && h > 0) {
            left = x;
            bottom = y;
            width = w;
            height = h;
        }
    }
    auto patterns = editor.get("mapPatternList").get("listPattern");
    patterns.maps([&](Field pattern, unsigned index) {
        auto shape = pattern.get("mapFabricShape2D");
        auto mesh = shape.get("mapMesh2D");
        auto pos = pattern.get("baPosition3D");
        if (mesh.data.empty() || pos.data.empty())
            return true;
        auto quads = mesh.get("uiQuadCount");
        if (!quads.data.empty() && quads.integer())
            throw std::runtime_error("ZPAC quad faces are unsupported");
        const auto vertices = mesh.get("uiVertexCount2D").integer();
        const auto faces = mesh.get("uiTriangleCount").integer();
        auto triangles = mesh.get("baTri");
        if (pos.data.size() != vertices * 12ULL || triangles.data.size() != faces * 12ULL)
            throw std::runtime_error("Invalid ZPAC mesh buffer length");
        if (!faces)
            return true;
        const auto name = pattern.get("mapElement").get("qsName");
        obj << "o " << objectName(name, "Pattern", index) << "\nusemtl ";
        auto id = shape.get("iFabricIndex");
        const unsigned fabric = id.data.empty() ? unsigned(fabrics.size()) : id.integer();
        if (fabric < unsigned(fabrics.size()))
            obj << fabrics.at(int(fabric));
        else
            obj << "DefaultCloth";
        obj << '\n';
        for (unsigned i = 0; i < vertices; ++i) {
            const float x = pos.number(), y = pos.number(), z = pos.number();
            obj << "v " << x << ' ' << -z << ' ' << y << '\n';
        }
        auto tex = mesh.get("baTex");
        auto matrix = shape.get("m3LtoUV");
        const bool mapped = tex.data.size() == vertices * 8ULL && matrix.data.size() == 36;
        if (mapped) {
            double a[9];
            for (double& value : a)
                value = matrix.number();
            // Optional external atlas regions use normalized bottom-left coordinates.
            auto rect = regions.value(QString::number(fabric)).toArray();
            if (rect.size() == 4) {
                auto scan = tex;
                double xmin = scan.number(), ymin = scan.number(), xmax = xmin, ymax = ymin;
                while (!scan.data.empty()) {
                    const double x = scan.number(), y = scan.number();
                    xmin = std::min(xmin, x);
                    xmax = std::max(xmax, x);
                    ymin = std::min(ymin, y);
                    ymax = std::max(ymax, y);
                }
                if (xmax > xmin && ymax > ymin) {
                    a[0] = width * rect[2].toDouble() / (xmax - xmin);
                    a[4] = height * rect[3].toDouble() / (ymax - ymin);
                    a[1] = a[3] = 0;
                    a[6] = left + width * rect[0].toDouble() - xmin * a[0];
                    a[7] = bottom + height * rect[1].toDouble() - ymin * a[4];
                }
            }
            for (unsigned i = 0; i < vertices; ++i) {
                const double x = tex.number(), y = tex.number();
                obj << "vt " << (x*a[0] + y*a[3] + a[6] - left) / width
                    << ' ' << (x*a[1] + y*a[4] + a[7] - bottom) / height << '\n';
            }
        }
        for (unsigned i = 0; i < faces; ++i) {
            obj << 'f';
            for (int j = 0; j < 3; ++j) {
                const auto vertex = triangles.integer();
                if (vertex >= vertices)
                    throw std::runtime_error("Invalid ZPAC triangle index");
                obj << ' ' << base + vertex;
                if (mapped)
                    obj << '/' << uvBase + vertex;
            }
            obj << '\n';
        }
        base += vertices;
        if (mapped)
            uvBase += vertices;
        return true;
    });
    if (base == 1)
        throw std::runtime_error("No simulated triangle mesh in ZPAC");
}
}

bool withZpac(const QString& source, const std::function<void(const std::string&)>& read,
              std::string& error)
{
    const auto pac = payload(source);
    error = "Missing, invalid or oversized ZPAC archive";
    if (pac.isEmpty())
        return false;
    QTemporaryDir dir;
    QFile model(dir.filePath("garment.obj")), material(dir.filePath("garment.mtl"));
    error = "Cannot write temporary ZPAC geometry";
    if (!dir.isValid() || !model.open(QIODevice::WriteOnly) || !material.open(QIODevice::WriteOnly))
        return false;
    try {
        QTextStream obj(&model), mtl(&material);
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
        obj.setCodec("UTF-8");
        mtl.setCodec("UTF-8");
#endif
        const QFileInfo input(source);
        const auto folder = input.absoluteDir();
        const auto stem = input.completeBaseName();
        const auto candidates = folder.entryList({"*_BaseColor.png", "*_BaseColor.jpg"}, QDir::Files);
        QString texture;
        for (const auto& file : candidates) {
            if (candidates.size() == 1 || file.startsWith(stem + "_", Qt::CaseInsensitive)) {
                if (!file.contains('\n') && !file.contains('\r'))
                    texture = file;
                break;
            }
        }
        QFile config(folder.filePath(stem + ".uv.json"));
        QJsonObject regions;
        if (!texture.isEmpty() && config.open(QIODevice::ReadOnly))
            regions = QJsonDocument::fromJson(config.read(65536)).object();
        convert({std::string_view(pac.constData(), pac.size())}, obj, mtl, texture, regions);
        obj.flush();
        mtl.flush();
        if (obj.status() != QTextStream::Ok || mtl.status() != QTextStream::Ok)
            return false;
    }
    catch (const std::runtime_error& ex) {
        error = ex.what();
        return false;
    }
    model.close();
    material.close();
    read(model.fileName().toUtf8().toStdString());
    return true;
}
}
