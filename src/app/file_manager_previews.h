// SPDX-License-Identifier: BSD-2-Clause
#pragma once

#include <QStringList>

namespace Vexo::FileManagerPreviews {

// Independent of file associations and the default application.
bool enabled();
struct Result {
    bool success = false;
    int thumbnails = 0;
    int previews = 0;
};
Result setEnabled(bool enable, const QStringList& extensions);
void start();

} // namespace Vexo::FileManagerPreviews
