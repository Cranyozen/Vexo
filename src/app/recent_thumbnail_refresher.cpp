/****************************************************************************
** Copyright (c) 2016, Fougue SAS <https://www.fougue.pro>
** Modifications Copyright (c) 2026, Cranyozen
** SPDX-License-Identifier: BSD-2-Clause
****************************************************************************/

#include "recent_thumbnail_refresher.h"

#include "app_module.h"
#include "recent_files.h"
#include "../base/application.h"

#include "../qtcommon/filepath_conv.h"
#include "../qtcommon/qstring_conv.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QProcess>
#include <QtCore/QTimer>
#include <QtCore/QtDebug>

#include <algorithm>
#include <utility>

namespace Vexo {

RecentThumbnailRefresher::RecentThumbnailRefresher(QObject* parent, int timeoutMs)
    : QObject(parent), m_timeoutMs(timeoutMs)
{
    if (m_tempDir.isValid())
        m_settingsPath = m_tempDir.filePath(QStringLiteral("preview.ini"));
}

RecentThumbnailRefresher::~RecentThumbnailRefresher()
{
    m_stopping = true;
    m_pathChanged.disconnect();
    m_pending.clear();
    stopProcess();
}

void RecentThumbnailRefresher::start()
{
    if (m_started)
        return;
    m_started = true;
    if (!m_tempDir.isValid() || !this->writeRenderSettings())
        return;

    // Hand off to the document's paint callback if it opens during a refresh.
    m_pathChanged = AppModule::get()->application()->signalDocumentFilePathChanged.connectSlot(
            [this](const DocumentPtr&, const FilePath& path) {
        if (m_process && filepathEquivalent(path, m_current.filepath)) {
            this->stopProcess();
            QTimer::singleShot(0, this, &RecentThumbnailRefresher::startNext);
        }
    });
    const RecentFiles files = AppModule::get()->properties()->recentFiles.value();
    // Automatic background redraw is intended for quick, low-impact previews.
    // Huge assemblies keep the light file-type fallback until the model is
    // opened, where the already-loaded scene can be rendered efficiently.
    for (const RecentFile& file : files) {
        const qint64 timestamp = RecentFile::timestampLastModified(file.filepath);
        if (timestamp == file.thumbnailTimestamp && file.thumbnail.isCurrent())
            continue;
        const QFileInfo info(filepathTo<QString>(file.filepath));
        if (timestamp == -1 || !info.isFile() || !canRenderInBackground(info.size()))
            continue;
        m_pending.push_back({ file.filepath, timestamp, info.size() });
    }
    // Small previews become visible first instead of waiting behind a large
    // assembly that happened to be the most recent entry.
    std::stable_sort(m_pending.begin(), m_pending.end(), [](const Request& lhs, const Request& rhs) {
        return lhs.sourceSize < rhs.sourceSize;
    });
    this->startNext();
}

bool RecentThumbnailRefresher::writeRenderSettings()
{
    const QString content = QStringLiteral(
        "[export]\n"
        "Image\\width=912\n"
        "Image\\height=576\n"
        "Image\\transparentBackground=true\n"
        "Image\\GraphicsShapeObjectDriver_displayMode=ShadedWithFaceBoundary\n"
        "Image\\GraphicsMeshObjectDriver_displayMode=Shaded\n"
    );
    const QByteArray bytes = content.toUtf8();

    QFile file(m_settingsPath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)
        || file.write(bytes) != bytes.size()) {
        qWarning() << "Failed to create recent-thumbnail render settings";
        return false;
    }
    return true;
}

void RecentThumbnailRefresher::startNext()
{
    if (m_stopping || m_process || m_pending.empty())
        return;

    m_current = std::move(m_pending.front());
    m_pending.pop_front();
    const QFileInfo source(filepathTo<QString>(m_current.filepath));
    if (!source.isFile() || !canRenderInBackground(source.size())
            || AppModule::get()->application()->findDocumentByLocation(m_current.filepath)
            || RecentFile::timestampLastModified(m_current.filepath) != m_current.timestamp
            || source.size() != m_current.sourceSize) {
        QTimer::singleShot(0, this, &RecentThumbnailRefresher::startNext);
        return;
    }

    const QString outputPath = m_tempDir.filePath(
        QStringLiteral("preview-%1.png").arg(++m_sequence));
    QFile::remove(outputPath);
    m_process = new QProcess(this);
    m_process->setStandardOutputFile(QProcess::nullDevice());
    m_process->setStandardErrorFile(QProcess::nullDevice());
    connect(m_process, qOverload<int, QProcess::ExitStatus>(&QProcess::finished), this,
            [this](int exitCode, QProcess::ExitStatus status) {
        const bool ok = exitCode == 0 && status == QProcess::NormalExit;
        if (!ok) {
            qWarning() << "Recent thumbnail worker failed"
                       << m_sequence << exitCode << int(status);
        }
        this->finishProcess(ok);
    });
    connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            qWarning() << "Recent thumbnail worker failed to start";
            this->finishProcess(false);
        }
    });
    m_process->setProgram(QCoreApplication::applicationFilePath());
    m_process->setArguments({
        QStringLiteral("--thumbnail"),
        QDir::toNativeSeparators(m_settingsPath),
        QDir::toNativeSeparators(filepathTo<QString>(m_current.filepath)),
        QDir::toNativeSeparators(outputPath)
    });
    // Tie the deadline to this worker. Its finished signal advances the queue.
    QTimer::singleShot(m_timeoutMs, m_process, [process = m_process] {
        if (process->state() != QProcess::NotRunning) {
            qWarning() << "Recent thumbnail worker timed out";
            process->kill();
        }
    });
    m_process->start();
}

void RecentThumbnailRefresher::applyPreview()
{
    Thumbnail preview;
    const QString outputPath = m_tempDir.filePath(
        QStringLiteral("preview-%1.png").arg(m_sequence));
    if (!preview.loadRendered(outputPath)) {
        qWarning() << "Recent thumbnail worker produced no usable preview" << m_sequence;
        return;
    }

    auto& property = AppModule::get()->properties()->recentFiles;
    RecentFiles files = property.value();
    const auto it = std::find_if(files.begin(), files.end(), [this](const RecentFile& file) {
        return filepathEquivalent(file.filepath, m_current.filepath);
    });
    if (it == files.end())
        return;

    const qint64 timestamp = RecentFile::timestampLastModified(it->filepath);
    if (timestamp != m_current.timestamp) {
        const auto bytes = QFileInfo(filepathTo<QString>(it->filepath)).size();
        if (timestamp != -1 && canRenderInBackground(bytes))
            m_pending.push_front({ it->filepath, timestamp, bytes });
        return;
    }
    // Opening the document may have populated the cache while we rendered.
    if (it->thumbnailTimestamp == timestamp && it->thumbnail.isCurrent())
        return;
    it->thumbnail = std::move(preview);
    it->thumbnailTimestamp = timestamp;
    property.setValue(files);
}

void RecentThumbnailRefresher::finishProcess(bool ok)
{
    if (!m_process)
        return;
    QProcess* process = m_process;
    m_process = nullptr;
    process->disconnect(this);
    process->deleteLater();
    if (m_stopping)
        return;
    if (ok)
        this->applyPreview();
    QFile::remove(m_tempDir.filePath(QStringLiteral("preview-%1.png").arg(m_sequence)));
    QTimer::singleShot(0, this, &RecentThumbnailRefresher::startNext);
}

void RecentThumbnailRefresher::stopProcess()
{
    if (!m_process)
        return;
    QProcess* process = m_process;
    m_process = nullptr;
    process->disconnect(this);
    if (process->state() != QProcess::NotRunning) {
        process->kill();
        process->waitForFinished(2000);
    }
    delete process;
}

} // namespace Vexo
