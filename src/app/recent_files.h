/****************************************************************************
** Copyright (c) 2016, Fougue SAS <https://www.fougue.pro>
** Modifications Copyright (c) 2026, Cranyozen
** SPDX-License-Identifier: BSD-2-Clause
****************************************************************************/

#pragma once

#include "../base/filepath.h"
#include "../base/property_builtins.h"
#include "../shell/preview_format.h"

#include <QtCore/QByteArray>
#include <QtCore/QSize>

#include <vector>

class QImage;
class Image_PixMap;

namespace Vexo {

class GuiDocument;

struct Thumbnail {
    QByteArray imageData; // PNG
    int64_t imageCacheKey = -1;
    static QSize renderSize() { return { PreviewFormat::width, PreviewFormat::height }; }
    // Version tag for the transparent RGBA thumbnail format.
    static QString renderVersion();
    bool isCurrent() const;
    bool setRendered(const Image_PixMap& pixels);
    bool setImage(const QImage& image);
    bool loadRendered(const QString& filename);
};

// Provides information about a "recently" opened file
struct RecentFile {
    FilePath filepath;
    Thumbnail thumbnail;
    int64_t thumbnailTimestamp = 0;
    static int64_t timestampLastModified(const FilePath& fp);
};

// Alias for "array of RecentFile objects"
using RecentFiles = std::vector<RecentFile>;

// Alias for Property type owning an array of RecentFile objects
// This is useful to store recent files into application settings
using PropertyRecentFiles = GenericProperty<RecentFiles>;

bool operator==(const RecentFile& lhs, const RecentFile& rhs);

} // namespace Vexo
