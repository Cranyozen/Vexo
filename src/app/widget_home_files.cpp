/****************************************************************************
** Copyright (c) 2016, Fougue SAS <https://www.fougue.pro>
** SPDX-License-Identifier: BSD-2-Clause
****************************************************************************/

#include "widget_home_files.h"
#ifdef Q_OS_WIN
#include <qt_windows.h>
#include <shlobj.h>
#else
#include <QFileDialog>
#endif

#include "../base/settings.h"
#include "../qtcommon/filepath_conv.h"
#include "app_module.h"
#include "qstring_utils.h"
#include "qtgui_utils.h"
#include "theme.h"

#include <QtCore/QtDebug>
#include <QtCore/QDateTime>
#include <QtCore/QDir>
#include <QtCore/QFileInfo>
#include <QtWidgets/QFileIconProvider>
#include <QtWidgets/QVBoxLayout>
#include <algorithm>
#include <QPainter>
#include <Standard_Version.hxx>
#include <QProcess>
#include <QTemporaryDir>
#include <QCoreApplication>
#include <QFile>
#include <QLabel>
#include <QMouseEvent>
#include <QScreen>
#include <QWheelEvent>
#include <QTextLayout>
#include <QSettings>
#include <QTimer>
#include <QScrollBar>
#include <QClipboard>
#include <QDesktopServices>
#include <QGuiApplication>
#include <QUrl>
#include <QMenu>
#include <QMessageBox>

namespace Vexo {

namespace {

QString localized(const char* zh, const char* en, const char* fr)
{
    const auto lang = AppModule::get()->languageCode();
    return QString::fromUtf8(lang == "zh" ? zh : lang == "fr" ? fr : en);
}

void revealFile(QWidget* parent, const QFileInfo& info, const QString& title)
{
    const auto openFolder = [parent, title, dir = info.absolutePath()] {
        if (!QDesktopServices::openUrl(QUrl::fromLocalFile(dir)))
            QMessageBox::warning(parent, title, localized("无法打开文件目录", "Cannot open folder",
                                                        "Impossible d’ouvrir le dossier"));
    };
    if (!info.isFile()) {
        openFolder();
        return;
    }

    const QString path = info.absoluteFilePath();
#ifdef Q_OS_WIN
    const QString filename = QDir::toNativeSeparators(path);
    const HRESULT init = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    PIDLIST_ABSOLUTE itemId = nullptr;
    HRESULT result = SHParseDisplayName(reinterpret_cast<LPCWSTR>(filename.utf16()),
                                        nullptr, &itemId, 0, nullptr);
    if (SUCCEEDED(result)) {
        // With zero children, Explorer selects the item identified by the full PIDL.
        result = SHOpenFolderAndSelectItems(itemId, 0, nullptr, 0);
        CoTaskMemFree(itemId);
    }
    if (SUCCEEDED(init))
        CoUninitialize();
    if (FAILED(result))
        openFolder();
#elif defined(Q_OS_MACOS) || defined(Q_OS_LINUX)
    auto process = new QProcess(parent);
    QObject::connect(process, &QProcess::errorOccurred, process, [process, openFolder](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            process->deleteLater();
            openFolder();
        }
    });
    QObject::connect(process, qOverload<int, QProcess::ExitStatus>(&QProcess::finished), process,
                     [process, openFolder](int code, QProcess::ExitStatus status) {
        process->deleteLater();
        if (status != QProcess::NormalExit || code != 0)
            openFolder();
    });
#ifdef Q_OS_MACOS
    process->start("/usr/bin/open", QStringList{"-R", path});
#else
    // dbus-send uses commas to separate array elements, even within a URI.
    QString uri = QUrl::fromLocalFile(path).toString(QUrl::FullyEncoded);
    uri.replace(",", "%2C");
    process->start("dbus-send", QStringList{
        "--session", "--print-reply", "--reply-timeout=3000", "--dest=org.freedesktop.FileManager1",
        "/org/freedesktop/FileManager1", "org.freedesktop.FileManager1.ShowItems",
        "array:string:" + uri, "string:"
    });
#endif
#else
    openFolder();
#endif
}

struct HomeFileItem : public ListHelper::ModelItem {
    enum class Type { None, New, Open, RecentFile };
    Type type = Type::None;
    FilePath filepath;
    mutable QPixmap preview;
    mutable QSize previewSize;
};

class HomeFilesModel : public ListHelper::Model {
public:
    explicit HomeFilesModel(QObject* parent)
        : ListHelper::Model(parent)
    {
        auto storage = std::make_unique<ListHelper::DefaultModelStorage<HomeFileItem>>();
        m_storage = storage.get();

        this->reloadRecentFiles();
        this->setStorage(std::move(storage));
    }

    QPixmap findPixmap(const QString& url) const override
    {
        QPixmap pixmap;

        auto fnPixmap = [](const QIcon& icon, int iconSize, int pixmapSize) {
            return icon
                    .pixmap(iconSize, iconSize)
                    .scaled(pixmapSize, pixmapSize, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        };
        if (url == ImageId_NewDocument) {
            pixmap = fnPixmap(vexoTheme()->icon(Theme::Icon::AddFile), 128, 96);
        }
        else if (url == ImageId_OpenDocuments) {
            pixmap = fnPixmap(vexoTheme()->icon(Theme::Icon::OpenFiles), 128, 96);
        }
        else {
            // Reuse the snapshot instead of querying filesystem equivalence during paint.
            const auto path = filepathFrom(url);
            const auto it = std::find_if(m_cacheRecentFiles.begin(), m_cacheRecentFiles.end(),
                                         [&](const RecentFile& file) { return file.filepath == path; });
            if (it != m_cacheRecentFiles.end())
                pixmap = QtGuiUtils::toQPixmap(it->thumbnail.imageData);

            if (pixmap.isNull()) {
                const QIcon icon = m_fileIconProvider.icon(QFileInfo(url));
                pixmap = fnPixmap(icon, 64, 64);
            }
        }

        return pixmap;
    }

    void reload()
    {
        const auto& files = AppModule::get()->properties()->recentFiles.value();
        if (files.size() == m_cacheRecentFiles.size()
            && std::equal(files.begin(), files.end(), m_cacheRecentFiles.begin(),
                          [](const RecentFile& a, const RecentFile& b) { return a.filepath == b.filepath; })) {
            // Thumbnail repair must not reset the scroll position or discard other previews.
            for (size_t i = 0; i < files.size(); ++i) {
                if (files[i] == m_cacheRecentFiles[i])
                    continue;
                m_cacheRecentFiles[i] = files[i];
                const int row = int(i) + 1; // First card is Open.
                auto& item = m_storage->m_items[row];
                item.preview = {};
                item.previewSize = {};
                const auto changed = index(row, 0);
                emit dataChanged(changed, changed, { RoleItemImage });
            }
            return;
        }
        this->beginResetModel();
        this->reloadRecentFiles();
        this->endResetModel();
    }

private:
    void reloadRecentFiles()
    {
        auto appModule = AppModule::get();
        const RecentFiles& listRecentFile = appModule->properties()->recentFiles.value();
        m_storage->m_items.clear();
        auto fnToString = [=](const QDateTime& dateTime) {
            const QString strTime = dateTime.time().toString("HH:mm");
            const QDate date = dateTime.date();
            const QDate currentDate = QDate::currentDate();
            const int diffDays = date.daysTo(currentDate);
            if (diffDays == 0) {
                return WidgetHomeFiles::tr("today %1").arg(strTime);
            }
            else if (diffDays == 1) {
                return WidgetHomeFiles::tr("yesterday %1").arg(strTime);
            }
            else if (date.year() == currentDate.year() && date.weekNumber() == currentDate.weekNumber()) {
                const QString strDayName = date.toString("dddd");
                return WidgetHomeFiles::tr("%1 %2").arg(strDayName, strTime);
            }
            else if (diffDays < 5) {
                return WidgetHomeFiles::tr("%1 days ago %2").arg(diffDays).arg(strTime);
            }
            else {
                const QString strDate = appModule->qtLocale().toString(date, QLocale::ShortFormat);
                return WidgetHomeFiles::tr("%1 %2").arg(strDate, strTime);
            }
        };

        HomeFileItem open;
        open.type = HomeFileItem::Type::Open;
        open.name = localized("打开文件", "Open files", "Ouvrir des fichiers");
        open.description = localized("选择并打开一个或多个文件", "Select and open one or more files",
                                     "Sélectionner et ouvrir un ou plusieurs fichiers");
        m_storage->m_items.push_back(std::move(open));

        for (const RecentFile& recentFile : listRecentFile) {
            HomeFileItem item;
            const auto fi = filepathTo<QFileInfo>(recentFile.filepath);
            item.name = fi.fileName();
            item.type = HomeFileItem::Type::RecentFile;
            item.description =
                    WidgetHomeFiles::tr(
                        "%1\n\n"
                        "Size: %2\n\n"
                        "Created: %3\n"
                        "Modified: %4\n"
                        "Read: %5\n")
                    .arg(QDir::toNativeSeparators(fi.absolutePath()))
                    .arg(QStringUtils::bytesText(fi.size(), appModule->qtLocale()))
                    .arg(fnToString(fi.birthTime()))
                    .arg(fnToString(fi.lastModified()))
                    .arg(fnToString(fi.lastRead()))
                    ;
            item.textWrapMode = QTextOption::WrapAtWordBoundaryOrAnywhere;
            item.imageUrl = filepathTo<QString>(recentFile.filepath);
            item.filepath = recentFile.filepath;
            m_storage->m_items.push_back(std::move(item));
        }

        m_cacheRecentFiles = listRecentFile;
    }

    static constexpr const char ImageId_NewDocument[] = "NewDocument_beae5f60-78a5-4b4e-8875-2dcebdbb4c58";
    static constexpr const char ImageId_OpenDocuments[] = "OpenDocuments_945b1913-59fb-4150-9000-f66332f850fe";

    QFileIconProvider m_fileIconProvider;
    RecentFiles m_cacheRecentFiles;
    ListHelper::DefaultModelStorage<HomeFileItem>* m_storage = nullptr;
};

class HomeFilesDelegate : public ListHelper::ItemDelegate {
public:
    explicit HomeFilesDelegate(WidgetHomeFiles* widget)
        : ListHelper::ItemDelegate(widget),
          m_widget(widget)
    {}

protected:
    void paint(QPainter* painter, const QStyleOptionViewItem& opt, const QModelIndex& index) const override
    {
        auto item = static_cast<const HomeFileItem*>(ListHelper::Model::itemPtrAt(index));
        if (!item) return;
        painter->save();
        painter->setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
        const QRect card = opt.rect.adjusted(8,8,-8,-8);
        painter->setClipRect(card,Qt::IntersectClip);
        const bool hot = opt.state & QStyle::State_MouseOver;
        painter->setPen(QColor(hot ? "#63d4bf" : "#323b47"));
        painter->setBrush(QColor(hot ? "#283440" : "#20262f"));
        painter->drawRoundedRect(card,9,9);
        const QFontMetrics fm(opt.font);
        const int line = fm.lineSpacing();
        const QRect preview = card.adjusted(12,12,-12,-2*line-24);
        if (item->type == HomeFileItem::Type::Open) {
            const QPoint center = preview.center();
            painter->setPen(QPen(QColor(hot ? "#63d4bf" : "#a2b0bf"), 4, Qt::SolidLine, Qt::RoundCap));
            painter->drawLine(center - QPoint(22,0), center + QPoint(22,0));
            painter->drawLine(center - QPoint(0,22), center + QPoint(0,22));
            painter->setFont(opt.font);
            painter->drawText(card.adjusted(0,preview.bottom()-card.top()+10,0,-8),
                              Qt::AlignHCenter | Qt::AlignTop, item->name);
            painter->restore();
            return;
        }
        if (preview.isValid()) {
            const qreal dpr = painter->device()->devicePixelRatioF();
            const QSize size = preview.size() * dpr;
            if (item->previewSize != size || item->preview.devicePixelRatioF() != dpr) {
                const auto original = ListHelper::Model::itemPixmapAt(index);
                item->preview = original.scaled(size, Qt::KeepAspectRatio, Qt::SmoothTransformation);
                item->preview.setDevicePixelRatio(dpr);
                item->previewSize = size;
            }
            QRect dst(QPoint(), item->preview.size() / dpr);
            dst.moveCenter(preview.center());
            painter->drawPixmap(dst.topLeft(), item->preview);
        }
        painter->setFont(opt.font);
        painter->setPen(QColor("#e2e8ef"));
        const int width = qMax(1,preview.width());
        QTextLayout layout(item->name,opt.font);
        QTextOption text;
        text.setWrapMode(QTextOption::WrapAnywhere);
        layout.setTextOption(text);
        layout.beginLayout();
        auto first = layout.createLine();
        if (first.isValid()) {
            first.setLineWidth(width);
            const int n = first.textLength();
            const QPoint start(preview.left(),preview.bottom()+12+fm.ascent());
            painter->drawText(start,item->name.left(n));
            painter->drawText(start+QPoint(0,line),fm.elidedText(item->name.mid(n),Qt::ElideMiddle,width));
        }
        layout.endLayout();
        painter->restore();
    }

    void clickAction(const ListHelper::ModelItem* item) const override
    {
        auto fileItem = static_cast<const HomeFileItem*>(item);
        if (!fileItem)
            return;

        if (fileItem->type == HomeFileItem::Type::New)
            emit m_widget->newDocumentRequested();
        else if (fileItem->type == HomeFileItem::Type::Open)
            emit m_widget->openDocumentsRequested();
        else if (fileItem->type == HomeFileItem::Type::RecentFile)
            emit m_widget->recentFileOpenRequested(filepathTo<QFileInfo>(fileItem->filepath));
    }

private:
    WidgetHomeFiles* m_widget = nullptr;
};

} // namespace

WidgetHomeFiles::WidgetHomeFiles(QWidget* parent)
    : QWidget(parent)
{
    auto appModule = AppModule::get();

    auto layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);

    auto model = new HomeFilesModel(this);
    m_gridModel.setSourceModel(model);

    m_gridView = new GridHelper::View(this);
    m_gridView->setModel(&m_gridModel);
    m_gridView->setShowGrid(false);
    m_gridView->setObjectName("recentModels");
    m_gridView->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_gridView, &QWidget::customContextMenuRequested, this, &WidgetHomeFiles::editRecentFile);
    m_gridView->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_zoom = qBound(-2,QSettings().value("studio/gridZoom",0).toInt(),2);
    m_hoverTip = new QLabel(this, Qt::ToolTip | Qt::WindowTransparentForInput);
    m_hoverTip->setAttribute(Qt::WA_ShowWithoutActivating);
    m_hoverTip->setAttribute(Qt::WA_TransparentForMouseEvents);
    m_hoverTip->setTextFormat(Qt::RichText);
    m_hoverTip->setStyleSheet("QLabel { background:#101319; color:white; border:1px solid #404952; padding:6px; }");
    m_hoverTimer.setSingleShot(true);
    m_hoverTimer.setInterval(100);
    connect(&m_hoverTimer, &QTimer::timeout, this, &WidgetHomeFiles::showHover);
    connect(&m_gridModel, &QAbstractItemModel::modelAboutToBeReset, this, &WidgetHomeFiles::hideHover);
    connect(m_gridView->verticalScrollBar(), &QScrollBar::valueChanged, this, &WidgetHomeFiles::hideHover);
    m_gridView->viewport()->installEventFilter(this);
    layout->addWidget(m_gridView);

    m_gridDelegate = new HomeFilesDelegate(this);
    m_gridDelegate->setItemSize(m_gridView->itemSize());
    m_gridDelegate->setItemPixmapSize(Thumbnail::renderSize());
    m_gridView->setItemDelegate(m_gridDelegate);

    appModule->settings()->signalChanged.connectSlot([=](const Property* setting) {
        if (setting == &appModule->properties()->recentFiles) {
            model->reload();
            QTimer::singleShot(0, this, &WidgetHomeFiles::repairNext);
        }
    });
}

void WidgetHomeFiles::editRecentFile(const QPoint& pos)
{
    const auto* item = static_cast<const HomeFileItem*>(
        ListHelper::Model::itemPtrAt(m_gridView->indexAt(pos)));
    if (!item || item->type != HomeFileItem::Type::RecentFile)
        return;

    // Thumbnail updates may reset the model while a menu or dialog is open.
    const FilePath path = item->filepath;
    QMenu menu(this);
    const auto info = filepathTo<QFileInfo>(path);
    const QString filename = QDir::toNativeSeparators(info.absoluteFilePath());
    auto open = menu.addAction(localized("打开文件", "Open file", "Ouvrir le fichier"));
    auto folder = menu.addAction(localized("打开文件目录", "Open containing folder", "Ouvrir le dossier"));
    auto other = menu.addAction(localized("用其他软件打开…", "Open with…", "Ouvrir avec…"));
    open->setEnabled(info.isFile());
    other->setEnabled(info.isFile());
    folder->setEnabled(info.absoluteDir().exists());
    auto copy = menu.addAction(localized("复制文件路径", "Copy file path", "Copier le chemin"));
    menu.addSeparator();
    auto remove = menu.addAction(localized("从最近文件中移除", "Remove from recent files",
                                           "Retirer des fichiers récents"));
    const auto action = menu.exec(m_gridView->viewport()->mapToGlobal(pos));
    if (!action)
        return;

    if (action == open) {
        emit recentFileOpenRequested(info);
    }
    else if (action == copy) {
        QGuiApplication::clipboard()->setText(filename);
    }
    else if (action == folder) {
        revealFile(this, info, folder->text());
    }
    else if (action == other) {
#ifdef Q_OS_WIN
        OPENASINFO request = {};
        request.pcszFile = reinterpret_cast<LPCWSTR>(filename.utf16());
        request.oaifInFlags = OAIF_EXEC;
        const HRESULT result = SHOpenWithDialog(reinterpret_cast<HWND>(winId()), &request);
        if (FAILED(result) && result != HRESULT_FROM_WIN32(ERROR_CANCELLED))
#elif defined(Q_OS_MACOS)
        const QString program = QFileDialog::getOpenFileName(this, other->text(), "/Applications", "*.app");
        if (!program.isEmpty() && !QProcess::startDetached("/usr/bin/open", QStringList{"-a", program, filename}))
#else
        const QString program = QFileDialog::getOpenFileName(this, other->text(), "/usr/bin");
        if (!program.isEmpty() && !QProcess::startDetached(program, QStringList{filename}))
#endif
            QMessageBox::warning(this, other->text(), localized("无法用其他软件打开文件",
                "Cannot open with another application", "Impossible d’ouvrir avec une autre application"));
    }
    else if (action == remove) {
        auto& property = AppModule::get()->properties()->recentFiles;
        RecentFiles files = property.value();
        const auto it = std::find_if(files.begin(), files.end(),
                                     [&](const RecentFile& file) { return file.filepath == path; });
        if (it != files.end()) {
            files.erase(it);
            property.setValue(files);
        }
    }
}

// Run the bundled renderer serially, outside the UI process. Never replace
// a good preview if import fails, the file changes, or the item was removed.
void WidgetHomeFiles::repairNext()
{
    if (m_repairRunning || !isVisible()) return;
    const QString exe = QCoreApplication::applicationFilePath();
    if (!QFileInfo::exists(exe)) return;
    auto& property = AppModule::get()->properties()->recentFiles;
    for (const auto& recent : property.value()) {
        const auto path = recent.filepath;
        const auto filename = filepathTo<QString>(path);
        if (filename.startsWith("//") || !QFileInfo(filename).isFile()) continue;
        const auto stamp = RecentFile::timestampLastModified(path);
        if (stamp == -1 || (!recent.thumbnail.imageData.isEmpty() && recent.thumbnailTimestamp == stamp)) continue;
        const QString key = filename + "|" + QString::number(qlonglong(stamp));
        if (m_attempted.contains(key)) continue;
        m_attempted.insert(key);
        auto dir = std::make_shared<QTemporaryDir>();
        if (!dir->isValid()) return;
        const QString target = dir->filePath("preview.png");
        QFile ini(dir->filePath("preview.ini"));
        if (!ini.open(QIODevice::WriteOnly)) return;
        const QSize size = Thumbnail::renderSize();
        // OCCT 7.5+ converts linear RGB to sRGB on output (#161c22).
#if OCC_VERSION_HEX >= 0x070500
        const QByteArray bg("#020304");
#else
        const QByteArray bg("#161c22");
#endif
        ini.write("[export]\nImage\\width=" + QByteArray::number(size.width())
                  + "\nImage\\height=" + QByteArray::number(size.height())
                  + "\nImage\\backgroundColorStart=" + bg + "\nImage\\backgroundColorEnd=" + bg
                  + "\nImage\\GraphicsShapeObjectDriver_displayMode=ShadedWithFaceBoundary"
                    "\nImage\\GraphicsMeshObjectDriver_displayMode=Shaded\n");
        ini.close();
        m_repairRunning = true;
        auto process = new QProcess(this);
        process->setWorkingDirectory(QCoreApplication::applicationDirPath());
        process->setStandardOutputFile(QProcess::nullDevice());
        process->setStandardErrorFile(QProcess::nullDevice());
        auto done = [this,process,dir,target,path,stamp](bool success) {
            process->deleteLater();
            if (success && RecentFile::timestampLastModified(path)==stamp) {
                Thumbnail candidate;
                if (candidate.loadRendered(target)) {
                    auto& prop = AppModule::get()->properties()->recentFiles;
                    RecentFiles files = prop.value();
                    for (auto& f : files) {
                        if (f.filepath != path) continue;
                        if (f.thumbnailTimestamp==stamp && !f.thumbnail.imageData.isEmpty()) break;
                        f.thumbnail = std::move(candidate);
                        f.thumbnailTimestamp = stamp;
                        prop.setValue(files);
                        break;
                    }
                }
            }
            m_repairRunning = false;
            QTimer::singleShot(50,this,&WidgetHomeFiles::repairNext);
        };
        connect(process,qOverload<int,QProcess::ExitStatus>(&QProcess::finished),this,
            [done](int code,QProcess::ExitStatus status){ done(code==0 && status==QProcess::NormalExit); });
        connect(process,&QProcess::errorOccurred,this,[done](QProcess::ProcessError e){
            if (e==QProcess::FailedToStart) done(false);
        });
        QTimer::singleShot(90000,process,&QProcess::kill);
        process->start(exe,QStringList{"--thumbnail",ini.fileName(),filename,target});
        return;
    }
}

void WidgetHomeFiles::reflow()
{
    const int w = m_gridView->width() - m_gridView->verticalScrollBar()->sizeHint().width();
    if (w < 32) return;
    // Keep every zoom step monotone, including near column breakpoints.
    const int normal = qBound(290,w / qMax(1,w / 306)-16,330);
    const int target = m_zoom > 0 ? normal + (360-normal)*m_zoom/2
                                  : normal + (normal-260)*m_zoom/2;
    const int columns = qMax(1,w / (target+16));
    const int cell = qMin(w, target+16);
    const int height = qRound((cell-40)*0.62)+2*m_gridView->fontMetrics().lineSpacing()+52;
    m_gridModel.setColumnCount(columns);
    const QSize size(cell,height);
    if (m_gridView->itemSize()!=size) {
        m_gridView->setItemSize(size);
        m_gridDelegate->setItemSize(size);
    }
}

void WidgetHomeFiles::hideHover()
{
    m_hoverTimer.stop();
    m_hoverIndex = {};
    m_hoverTip->hide();
}

void WidgetHomeFiles::updateHover(const QPoint& pos)
{
    const auto index = m_gridView->indexAt(pos);
    if (!index.isValid() || !m_gridView->visualRect(index).adjusted(8,8,-8,-8).contains(pos)
        || !ListHelper::Model::itemPtrAt(index)) {
        hideHover();
        return;
    }
    m_hoverPos = m_gridView->viewport()->mapToGlobal(pos);
    if (index != m_hoverIndex) {
        m_hoverIndex = index;
        m_hoverTip->clear();
        if (!m_hoverTip->isVisible())
            m_hoverTimer.start();
    }
    if (m_hoverTip->isVisible())
        showHover();
}

void WidgetHomeFiles::showHover()
{
    if (!isVisible() || !m_hoverIndex.isValid())
        return;
    if (m_hoverTip->text().isEmpty()) {
        const auto* item = ListHelper::Model::itemPtrAt(m_hoverIndex);
        if (!item)
            return;
        const auto wrap = [](const QString& text) {
            QStringList lines;
            for (const auto& line : text.split('\n')) {
                if (line.isEmpty())
                    lines.append(QString());
                for (int i = 0; i < line.size(); i += 40)
                    lines.append(line.mid(i, 40).toHtmlEscaped());
            }
            return lines.join("<br>");
        };
        m_hoverTip->setText("<b>" + wrap(item->name) + "</b><br><br>" + wrap(item->description.trimmed()));
        m_hoverTip->adjustSize();
    }

    QPoint pos = m_hoverPos + QPoint(16, 20);
    if (auto* screen = QGuiApplication::screenAt(m_hoverPos)) {
        const QRect area = screen->availableGeometry();
        if (pos.x() + m_hoverTip->width() > area.right())
            pos.setX(qMax(area.left(), m_hoverPos.x() - m_hoverTip->width() - 12));
        if (pos.y() + m_hoverTip->height() > area.bottom())
            pos.setY(qMax(area.top(), m_hoverPos.y() - m_hoverTip->height() - 12));
    }
    m_hoverTip->move(pos);
    if (!m_hoverTip->isVisible())
        m_hoverTip->show();
}

bool WidgetHomeFiles::eventFilter(QObject* obj,QEvent* ev)
{
    if (obj == m_gridView->viewport()) {
        switch (ev->type()) {
        case QEvent::ToolTip:
            return true;
        case QEvent::MouseMove: {
            const auto* mouse = static_cast<QMouseEvent*>(ev);
            if (!mouse->buttons())
                updateHover(mouse->pos());
            break;
        }
        case QEvent::MouseButtonPress:
        case QEvent::ContextMenu:
        case QEvent::WindowDeactivate:
        case QEvent::Hide:
        case QEvent::Leave:
        case QEvent::Resize:
        case QEvent::Wheel:
            hideHover();
            break;
        default:
            break;
        }
        if (ev->type()==QEvent::Resize || ev->type()==QEvent::FontChange)
            QTimer::singleShot(0,this,[this]{ reflow(); });
        if (ev->type()==QEvent::Wheel) {
            auto wheel = static_cast<QWheelEvent*>(ev);
            if (wheel->modifiers() & Qt::ControlModifier) {
                m_wheel += wheel->angleDelta().y();
                const int steps = m_wheel / 120;
                m_wheel %= 120;
                if (steps) {
                    m_zoom = qBound(-2,m_zoom+steps,2);
                    QSettings().setValue("studio/gridZoom",m_zoom);
                    reflow();
                }
                wheel->accept();
                return true;
            }
        }
    }
    return QWidget::eventFilter(obj,ev);
}

void WidgetHomeFiles::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    auto homeFilesModel = static_cast<HomeFilesModel*>(m_gridModel.sourceModel());
    homeFilesModel->reload();
    m_attempted.clear();
    QTimer::singleShot(250,this,&WidgetHomeFiles::repairNext);
    reflow();
}

} // namespace Vexo
