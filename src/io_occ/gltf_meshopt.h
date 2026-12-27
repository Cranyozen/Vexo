#pragma once

#include "../3rdparty/meshoptimizer/meshoptimizer.h"
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonObject>
#include <QUrl>

namespace Vexo::IO::Private {

// Decode each compressed view into a separate embedded buffer. Preserve the
// original buffer indices for textures and uncompressed accessors.
inline bool expandMeshopt(QJsonObject& root, const QDir& dir)
{
    auto buffers = root.value("buffers").toArray();
    auto views = root.value("bufferViews").toArray();
    qint64 budget = 256LL * 1024 * 1024;
    for (int i = 0; i < views.size(); ++i) {
        auto view = views.at(i).toObject();
        auto extensions = view.value("extensions").toObject();
        const auto key = extensions.contains("KHR_meshopt_compression")
                ? QStringLiteral("KHR_meshopt_compression") : QStringLiteral("EXT_meshopt_compression");
        if (!extensions.contains(key))
            continue;

        const auto codec = extensions.take(key).toObject();
        const int index = codec.value("buffer").toInt(-1);
        const int count = codec.value("count").toInt();
        const int stride = codec.value("byteStride").toInt();
        const int offset = codec.value("byteOffset").toInt();
        const int size = codec.value("byteLength").toInt();
        const qint64 length = qint64(count) * stride;
        if (index < 0 || index >= buffers.size() || count <= 0 || stride <= 0 || stride > 256
                || length != view.value("byteLength").toInt() || offset < 0 || size <= 0
                || length + size > budget)
            return false;
        budget -= length + size;

        const auto uri = buffers.at(index).toObject().value("uri").toString();
        const auto path = QUrl::fromPercentEncoding(uri.toUtf8());
        if (path.isEmpty() || QDir::isAbsolutePath(path) || QDir::cleanPath(path).startsWith("..")
                || path.contains(':') || path.contains('\\'))
            return false;
        QFile file(dir.filePath(path));
        if (!file.open(QIODevice::ReadOnly) || !file.seek(offset))
            return false;
        const auto packed = file.read(size);
        if (packed.size() != size)
            return false;
        const auto* src = reinterpret_cast<const unsigned char*>(packed.constData());
        QByteArray decoded(int(length), Qt::Uninitialized);
        void* dst = decoded.data();
        const auto mode = codec.value("mode").toString();
        const auto filter = codec.value("filter").toString("NONE");
        if (mode == "ATTRIBUTES") {
            if (stride % 4 || meshopt_decodeVertexBuffer(dst, count, stride, src, size))
                return false;
            if (filter == "OCTAHEDRAL" && (stride == 4 || stride == 8))
                meshopt_decodeFilterOct(dst, count, stride);
            else if (filter == "QUATERNION" && stride == 8)
                meshopt_decodeFilterQuat(dst, count, stride);
            else if (filter == "EXPONENTIAL")
                meshopt_decodeFilterExp(dst, count, stride);
            else if (filter == "COLOR" && (stride == 4 || stride == 8))
                meshopt_decodeFilterColor(dst, count, stride);
            else if (filter != "NONE")
                return false;
        }
        else if ((stride == 2 || stride == 4) && filter == "NONE") {
            if (mode == "TRIANGLES" && count % 3 == 0) {
                if (meshopt_decodeIndexBuffer(dst, count, stride, src, size))
                    return false;
            }
            else if (mode == "INDICES") {
                if (meshopt_decodeIndexSequence(dst, count, stride, src, size))
                    return false;
            }
            else {
                return false;
            }
        }
        else {
            return false;
        }

        view.insert("buffer", int(buffers.size()));
        view.insert("byteOffset", 0);
        view.insert("extensions", extensions);
        views.replace(i, view);
        buffers.append(QJsonObject{
            {"byteLength", int(length)},
            {"uri", QStringLiteral("data:application/octet-stream;base64,") + QString::fromLatin1(decoded.toBase64())}
        });
    }
    root.insert("bufferViews", views);
    root.insert("buffers", buffers);
    for (const auto& field : { QStringLiteral("extensionsRequired"), QStringLiteral("extensionsUsed") }) {
        auto names = root.value(field).toArray();
        for (int i = int(names.size()) - 1; i >= 0; --i) {
            const auto name = names.at(i).toString();
            if (name == "KHR_meshopt_compression" || name == "EXT_meshopt_compression")
                names.removeAt(i);
        }
        root.insert(field, names);
    }
    return true;
}

} // namespace Vexo::IO::Private
