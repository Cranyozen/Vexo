// SPDX-License-Identifier: BSD-2-Clause
#pragma once

#include "preview_format.h"
#include <QBuffer>
#include <QCryptographicHash>
#include <QDataStream>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QImage>
#include <QImageReader>
#include <QSaveFile>
#include <QUrl>
#include <cerrno>
#include <sys/stat.h>
#include <zlib.h>

namespace Vexo {

// Qt compresses long text values into zTXt. GIO's fast thumbnail validator
// only reads plain tEXt, so emit the URI explicitly, right after the IHDR.
inline QByteArray desktopThumbnailPng(const QImage& image, const QByteArray& uri)
{
    QByteArray png;
    QBuffer buffer(&png);
    if (!buffer.open(QIODevice::WriteOnly) || !image.save(&buffer, "PNG"))
        return {};
    buffer.close();
    const QByteArray data = QByteArrayLiteral("tEXtThumb::URI\0") + uri;
    QByteArray chunk;
    QDataStream out(&chunk, QIODevice::WriteOnly);
    out << quint32(data.size() - 4); // Exclude the four-byte chunk type.
    out.writeRawData(data.constData(), data.size());
    out << quint32(crc32(0, reinterpret_cast<const Bytef*>(data.constData()), data.size()));
    constexpr int afterHeader = 8 + 12 + 13; // Signature, chunk overhead, IHDR data
    png.insert(afterHeader, chunk);
    return png;
}

// https://specifications.freedesktop.org/thumbnail/latest/
inline bool publishDesktopThumbnails(const QString& cacheHome, const QFileInfo& source,
                                     const QByteArray& png)
{
    const QString root = cacheHome + QStringLiteral("/thumbnails");
    if (cacheHome.isEmpty() || !source.isFile() || !source.isReadable()
            || source.absoluteFilePath().startsWith(root + '/') || !source.lastModified().isValid())
        return false;

    const auto uri = QUrl::fromLocalFile(source.absoluteFilePath()).toEncoded();
    const auto name = QCryptographicHash::hash(uri, QCryptographicHash::Md5).toHex() + ".png";
    const auto modified = QString::number(source.lastModified().toSecsSinceEpoch());
    const auto size = QString::number(source.size());
    auto ensureDirectory = [](const QString& path) {
        return ::mkdir(QFile::encodeName(path).constData(), 0700) == 0
                || (errno == EEXIST && QFileInfo(path).isDir() && !QFileInfo(path).isSymLink());
    };
    if (!QDir().mkpath(cacheHome) || !ensureDirectory(root))
        return false;

    static constexpr struct { const char* folder; int edge; } sizes[] = {
        {"normal", 128}, {"large", 256}, {"x-large", 512}, {"xx-large", 1024}
    };
    QImage original;
    for (const auto& entry : sizes) {
        const auto dir = root + '/' + QLatin1String(entry.folder);
        if (!ensureDirectory(dir))
            return false;
        const auto path = dir + '/' + QString::fromLatin1(name);
        if (QFileInfo(path).isSymLink())
            return false;
        if (QFileInfo::exists(path)) {
            // QImageReader::text splits keys at the first colon. Read the
            // bounded image to retain the standard "Thumb::" keys verbatim.
            QImageReader reader(path, "PNG");
            const QSize bounds = reader.size();
            const auto existing = bounds.isValid() && bounds.width() <= entry.edge
                    && bounds.height() <= entry.edge ? reader.read() : QImage();
            if (existing.text("Thumb::URI") == QString::fromLatin1(uri)
                    && existing.text("Thumb::MTime") == modified
                    && (existing.text("Thumb::Size").isEmpty() || existing.text("Thumb::Size") == size)
                    && (existing.text("Software") != "Vexo"
                        || existing.text("VexoPreview") == QLatin1String(PreviewFormat::version)))
                continue;
        }
        if (original.isNull()) {
            original = QImage::fromData(png, "PNG");
            if (original.size() != QSize(PreviewFormat::width, PreviewFormat::height))
                return false;
        }
        QImage image = entry.edge < original.width()
                ? original.scaledToWidth(entry.edge, Qt::SmoothTransformation) : original;
        image.setText("Thumb::MTime", modified);
        image.setText("Thumb::Size", size);
        image.setText("Software", "Vexo");
        image.setText("VexoPreview", QLatin1String(PreviewFormat::version));
        const auto bytes = desktopThumbnailPng(image, uri);
        QSaveFile output(path);
        if (bytes.isEmpty() || !output.open(QIODevice::WriteOnly)
                || !output.setPermissions(QFile::ReadOwner | QFile::WriteOwner)
                || output.write(bytes) != bytes.size() || !output.commit())
            return false;
    }
    return true;
}

} // namespace Vexo
