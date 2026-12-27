/****************************************************************************
** Copyright (c) 2016, Fougue SAS <https://www.fougue.pro>
** Modifications Copyright (c) 2026, Cranyozen
** SPDX-License-Identifier: BSD-2-Clause
****************************************************************************/

#include "recent_files.h"

#include <QImage>
#include <QBuffer>
#include <Image_PixMap.hxx>
#include <cstring>
#include <fmt/format.h>
#include <QtCore/QtDebug>

namespace Vexo {

// Bump this when changing the camera, lighting, display mode or alpha format.
// The background is drawn by the home page, so a transparent thumbnail works
// in every appearance without re-rendering.
static const auto transparentRenderVersion = QStringLiteral("vexo-10-transparent");
static const auto versionKey = QStringLiteral("VexoPreview");

static bool hasContent(const QImage& img)
{
    if (img.size() != Thumbnail::renderSize()) return false;
    // Earlier failed imports wrote a valid PNG containing only the background.
    const QRgb bg = img.pixel(0,0);
    int count = 0;
    for (int y=0; y<img.height(); ++y) {
        const QRgb* row = reinterpret_cast<const QRgb*>(img.constScanLine(y));
        for (int x=0; x<img.width(); ++x) {
            const auto c = row[x];
            if (qAlpha(c) && (qAlpha(bg)==0 || qAbs(qRed(c)-qRed(bg))>5 ||
                qAbs(qGreen(c)-qGreen(bg))>5 || qAbs(qBlue(c)-qBlue(bg))>5))
                if (++count >= 8) return true;
        }
    }
    return false;
}

bool Thumbnail::isCurrent() const
{
    if (imageData.isEmpty()) return false;
    const QImage img = QImage::fromData(imageData, "PNG");
    return img.text(versionKey) == renderVersion() && hasContent(img.convertToFormat(QImage::Format_ARGB32));
}

QString Thumbnail::renderVersion()
{
    return transparentRenderVersion;
}

bool Thumbnail::setRendered(const Image_PixMap& pixels)
{
    const QSize size = renderSize();
    if (pixels.Width() != size_t(size.width()) || pixels.Height() != size_t(size.height()))
        return false;

    // OCCT uses native channel order and can store scanlines bottom-up.
    QImage image(size, QImage::Format_RGBA8888);
    if (image.isNull())
        return false;
    if (pixels.Format() == Image_Format_RGBA || pixels.Format() == Image_Format_BGRA) {
        for (int y = 0; y < size.height(); ++y)
            std::memcpy(image.scanLine(y), pixels.Row(y), size.width() * 4);
        if (pixels.Format() == Image_Format_BGRA)
            image = image.rgbSwapped();
    }
    else {
        return false;
    }
    return this->setImage(image);
}

bool Thumbnail::loadRendered(const QString& filename)
{
    return setImage(QImage(filename, "PNG"));
}

bool Thumbnail::setImage(const QImage& image)
{
    QImage img = image.convertToFormat(QImage::Format_ARGB32);
    if (!hasContent(img)) return false;
    img.setText(versionKey, renderVersion());
    QBuffer buffer(&imageData);
    return buffer.open(QIODevice::WriteOnly | QIODevice::Truncate) && img.save(&buffer, "PNG");
}
int64_t RecentFile::timestampLastModified(const FilePath& fp)
{
    // Qt: QFileInfo(filepath).lastModified().toSecsSinceEpoch();
    try {
        const auto lastModifiedTime = filepathLastWriteTime(fp).time_since_epoch();
        return std::chrono::duration_cast<std::chrono::seconds>(lastModifiedTime).count();
    } catch (const std::exception& err) {
        qDebug() << fmt::format("Exception caught\n    Function {}\n    Filepath: {}\n    Error: {}",
                                Q_FUNC_INFO, fp.u8string(), err.what())
                    .c_str();
        return -1;
    }
}

bool operator==(const RecentFile& lhs, const RecentFile& rhs)
{
    if (lhs.filepath != rhs.filepath)
        return false;

    if (lhs.thumbnail.imageCacheKey >= 0 && rhs.thumbnail.imageCacheKey >= 0) {
        if (lhs.thumbnail.imageCacheKey != rhs.thumbnail.imageCacheKey)
            return false;
    }
    else if (lhs.thumbnail.imageData != rhs.thumbnail.imageData) {
        return false;
    }

    if (lhs.thumbnailTimestamp != rhs.thumbnailTimestamp)
        return false;

    return true;
}

template<> const char PropertyRecentFiles::TypeName[] = "Vexo::PropertyRecentFiles";

} // namespace Vexo
