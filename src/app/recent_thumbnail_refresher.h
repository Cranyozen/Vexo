/****************************************************************************
** Copyright (c) 2016, Fougue SAS <https://www.fougue.pro>
** Modifications Copyright (c) 2026, Cranyozen
** SPDX-License-Identifier: BSD-2-Clause
****************************************************************************/

#pragma once

#include "../base/filepath.h"
#include "../base/signal.h"

#include <QtCore/QObject>
#include <QtCore/QTemporaryDir>

#include <deque>

class QProcess;

namespace Vexo {

// Re-renders missing, obsolete or stale recent-file previews.
// Rendering runs sequentially in the embedded worker process, leaving
// the UI responsive and avoiding a second OCCT scene in the main process.
class RecentThumbnailRefresher final : public QObject {
public:
    explicit RecentThumbnailRefresher(QObject* parent = nullptr, int timeoutMs = 60000);
    ~RecentThumbnailRefresher() override;

    void start();

    // Large models get their preview exclusively from the opened document.
    static constexpr bool canRenderInBackground(qint64 bytes)
    {
        return bytes > 0 && bytes < 128LL * 1024 * 1024;
    }

private:
    struct Request {
        FilePath filepath;
        qint64 timestamp = -1;
        qint64 sourceSize = 0;
    };

    bool writeRenderSettings();
    void startNext();
    void finishProcess(bool ok);
    void applyPreview();
    void stopProcess();

    std::deque<Request> m_pending;
    SignalConnectionHandle m_pathChanged;
    QTemporaryDir m_tempDir;
    QString m_settingsPath;
    QProcess* m_process = nullptr;
    const int m_timeoutMs;
    Request m_current;
    int m_sequence = 0;
    bool m_started = false;
    bool m_stopping = false;
};

} // namespace Vexo
