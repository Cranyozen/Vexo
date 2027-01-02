// SPDX-License-Identifier: BSD-2-Clause
#include "file_manager_previews.h"

#if defined(VEXO_EXPLORER) || defined(Q_OS_LINUX)
// Include the Shell API before OCCT's reduced Windows headers.
#ifdef VEXO_EXPLORER
#include <qt_windows.h>
#include "../shell/windows_cache.h"
#include "../shell/windows_registration.h"
#include <wrl/client.h>
#else
#include "../shell/freedesktop_thumbnails.h"
#include <QSettings>
#include <QStandardPaths>
#endif

#include "app_module.h"
#include "../qtcommon/filepath_conv.h"

#include <QCoreApplication>
#include <QDir>
#include <QSaveFile>
#include <QThreadPool>
#include <algorithm>

namespace Vexo::FileManagerPreviews {
namespace {
#ifdef VEXO_EXPLORER
std::wstring serverPath()
{
    return QDir::toNativeSeparators(QCoreApplication::applicationDirPath()).toStdWString()
            + L"\\" + Explorer::dllName;
}

bool publish(const RecentFile& file, const std::wstring& directory)
{
    const auto path = QDir::toNativeSeparators(filepathTo<QFileInfo>(file.filepath).absoluteFilePath())
            .toStdWString();
    Microsoft::WRL::ComPtr<IStream> stream;
    if (FAILED(SHCreateStreamOnFileEx(path.c_str(), STGM_READ | STGM_SHARE_DENY_NONE,
                                      FILE_ATTRIBUTE_NORMAL, FALSE, nullptr, &stream)))
        return false;
    const auto target = Explorer::cachePath(stream.Get(), directory, false);
    stream.Reset();
    if (target.empty() || file.thumbnailTimestamp != RecentFile::timestampLastModified(file.filepath))
        return false;

    const auto filename = QString::fromStdWString(target);
    const auto& bytes = file.thumbnail.imageData;
    QFile existing(filename);
    if (existing.open(QIODevice::ReadOnly) && existing.size() == bytes.size()
            && existing.read(bytes.size()) == bytes)
        return false;
    existing.close();
    QSaveFile output(filename);
    if (!output.open(QIODevice::WriteOnly) || output.write(bytes) != bytes.size() || !output.commit())
        return false;
    SHChangeNotify(SHCNE_UPDATEITEM, SHCNF_PATHW | SHCNF_FLUSHNOWAIT, path.c_str(), nullptr);
    return true;
}
#else
constexpr auto preference = "studio/fileManagerThumbnails";
#endif

class PublishJob final : public QRunnable {
public:
    explicit PublishJob(RecentFiles files) : m_files(std::move(files)) {}
    void run() override
    {
#ifdef VEXO_EXPLORER
        const auto directory = Explorer::cacheDirectory();
        if (directory.empty() || !QDir().mkpath(QString::fromStdWString(directory)))
            return;
        const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        bool changed = false;
#else
        const auto directory = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation);
#endif
        for (const auto& file : m_files) {
            if (file.thumbnailTimestamp == -1 || !filepathIsRegularFile(file.filepath)
                    || file.thumbnailTimestamp != RecentFile::timestampLastModified(file.filepath)
                    || !file.thumbnail.isCurrent())
                continue;
#ifdef VEXO_EXPLORER
            changed |= publish(file, directory);
#else
            publishDesktopThumbnails(directory, filepathTo<QFileInfo>(file.filepath), file.thumbnail.imageData);
#endif
        }
#ifdef VEXO_EXPLORER
        if (SUCCEEDED(com))
            CoUninitialize();
        if (changed) {
            // Keep thumbnails beyond the 15-entry recent list, with a fixed upper bound.
            const QDir dir(QString::fromStdWString(directory));
            const auto entries = dir.entryList({"*.png"}, QDir::Files | QDir::NoSymLinks, QDir::Time);
            for (int i = 256; i < entries.size(); ++i)
                QFile::remove(dir.filePath(entries.at(i)));
        }
#endif
    }
private:
    RecentFiles m_files;
};

void sync(const RecentFiles& files, const RecentFiles& previous = {})
{
    if (!enabled())
        return;
    RecentFiles pending;
    for (const auto& file : files) {
        if (!file.thumbnail.imageData.isEmpty() && std::find(previous.begin(), previous.end(), file) == previous.end())
            pending.push_back(file);
    }
    if (!pending.empty())
        QThreadPool::globalInstance()->start(new PublishJob(std::move(pending)));
}
} // namespace

bool enabled()
{
#ifdef VEXO_EXPLORER
    const auto dll = serverPath();
    return Explorer::owns(Explorer::thumbnail, dll) || Explorer::owns(Explorer::preview, dll);
#else
    return QSettings().value(preference, false).toBool();
#endif
}

Result setEnabled(bool enable, const QStringList& extensions)
{
    Result result;
#ifdef VEXO_EXPLORER
    if (enable) {
        std::vector<std::wstring> types;
        for (const auto& ext : extensions)
            types.push_back(ext.toStdWString());
        result.success = Explorer::registerHandlers(serverPath(), types, &result.thumbnails, &result.previews);
    }
    else {
        result.success = Explorer::unregisterHandlers(serverPath());
    }
#else
    Q_UNUSED(extensions)
    QSettings settings;
    settings.setValue(preference, enable);
    settings.sync();
    result.success = settings.status() == QSettings::NoError;
#endif
    if (enable && result.success)
        sync(AppModule::get()->properties()->recentFiles.value());
    return result;
}

void start()
{
    // Both first-paint rendering and the background refresher update this
    // property. Restoring settings and enabling midway also seed existing PNGs.
    const auto files = &AppModule::get()->properties()->recentFiles;
    sync(files->value());
    AppModule::get()->settings()->signalPropertyChanged.connectSlot(
            [files, previous = files->value()](const Property* prop) mutable {
        if (prop == files) {
            sync(files->value(), previous);
            previous = files->value();
        }
    });
}
} // namespace Vexo::FileManagerPreviews
#endif
