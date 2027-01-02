/****************************************************************************
** Copyright (c) 2016, Fougue SAS <https://www.fougue.pro>
** Modifications Copyright (c) 2026, Cranyozen
** SPDX-License-Identifier: BSD-2-Clause
****************************************************************************/

#pragma once

#include <QtCore/QObject>
#include <QtTest/QtTest>

#include <functional>

namespace Vexo {

class TestApp : public QObject {
    Q_OBJECT
private slots:
    void DocumentFilesWatcher_test();

    void CharArrayConversion_test();
    void FilePathConv_test();

    void QStringUtils_append_test();
    void QStringUtils_append_test_data();
    void QStringUtils_text_test();
    void QStringUtils_text_test_data();

    void RecentFiles_test();
    void thumbnailCache();
#if defined(VEXO_EXPLORER) || defined(Q_OS_LINUX)
    void fileManagerPreviews();
#endif
    void invalidPreview_data();
    void invalidPreview();
    void RecentFiles_QPixmap_test();

    void AppUiState_test();

    void StringConv_test();

    void QtGuiUtils_test();

private:
    void runWithinEventLoop(const std::function<void()>& fn, int delayMSec = 100);
};

} // namespace Vexo
