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
#include <QtCore/QHash>
#include <QtGui/QPainterPath>
#include <QtWidgets/QFileIconProvider>
#include <QtWidgets/QVBoxLayout>
#include <algorithm>
#include <QPainter>
#include <QProcess>
#include <QLabel>
#include <QMouseEvent>
#include <QScreen>
#include <QWheelEvent>
#include <QLineEdit>
#include <QFrame>
#include <QSortFilterProxyModel>
#include <QToolButton>
#include <QShortcut>
#include <QSettings>
#include <QTimer>
#include <QScrollBar>
#include <QHeaderView>
#include <QSignalBlocker>
#include <QClipboard>
#include <QDesktopServices>
#include <QGuiApplication>
#include <QUrl>
#include <QMenu>
#include <QMessageBox>

namespace Vexo {

namespace {

constexpr double MinZoom = -4;
constexpr double MaxZoom = 2;

double thumbnailWidth(double zoom)
{
    return 306 + zoom * (zoom < 0 ? 30 : 35);
}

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
    QString format;
    QString details;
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
                // The model image is transparent; the delegate paints the
                // card artwork behind it. Keep only a centered shell icon in
                // this fallback layer, rendered at thumbnail resolution.
                const QFileInfo info(url);
                const QString key = info.suffix().toLower()
                        + (info.isFile() ? QStringLiteral("|file") : QStringLiteral("|missing"));
                pixmap = m_fallbackPixmaps.value(key);
                if (pixmap.isNull()) {
                    pixmap = QPixmap(Thumbnail::renderSize());
                    pixmap.fill(Qt::transparent);
                    QPainter painter(&pixmap);
                    painter.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
                    const QPixmap icon = m_fileIconProvider.icon(info).pixmap(256, 256);
                    painter.drawPixmap((pixmap.width() - icon.width()) / 2,
                                       (pixmap.height() - icon.height()) / 2, icon);
                    painter.end();
                    m_fallbackPixmaps.insert(key, pixmap);
                }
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
            // Thumbnail updates must not reset the scroll position or discard other previews.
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
            item.format = fi.suffix().toUpper();
            item.details = localized("文件不可用", "File unavailable", "Fichier indisponible");
            if (fi.isFile()) {
                item.details = QStringUtils::bytesText(fi.size(), appModule->qtLocale());
                const auto folder = fi.dir().dirName();
                if (!folder.isEmpty())
                    item.details += "  ·  " + folder;
            }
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
    mutable QHash<QString, QPixmap> m_fallbackPixmaps;
    ListHelper::DefaultModelStorage<HomeFileItem>* m_storage = nullptr;
};

class RecentFilter : public QSortFilterProxyModel {
public:
    using QSortFilterProxyModel::QSortFilterProxyModel;

    void setQuery(const QString& text)
    {
        m_query = text.trimmed();
        invalidateFilter();
    }

protected:
    bool filterAcceptsRow(int row, const QModelIndex& parent) const override
    {
        if (m_query.isEmpty())
            return true;
        const auto item = ListHelper::Model::itemPtrAt(sourceModel()->index(row, 0, parent));
        return row > 0 && item && QDir::fromNativeSeparators(item->imageUrl)
                .contains(QDir::fromNativeSeparators(m_query), Qt::CaseInsensitive);
    }

private:
    QString m_query;
};

class HomeFilesDelegate : public ListHelper::ItemDelegate {
public:
    HomeFilesDelegate(WidgetHomeFiles* widget, const QVariantAnimation& zoom)
        : ListHelper::ItemDelegate(widget),
          m_widget(widget),
          m_zoom(zoom)
    {
        m_previewBackground = QPixmap(vexoTheme()->isDark()
                ? QStringLiteral(":/images/preview/background-dark.svg")
                : QStringLiteral(":/images/preview/background-light.svg"));
    }

protected:
    void paint(QPainter* painter, const QStyleOptionViewItem& opt, const QModelIndex& index) const override
    {
        auto item = static_cast<const HomeFileItem*>(ListHelper::Model::itemPtrAt(index));
        if (!item) return;
        painter->save();
        painter->setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
        const QRect card = opt.rect.adjusted(8,8,-8,-8);
        painter->setClipRect(card,Qt::IntersectClip);
        const bool hot = opt.state & (QStyle::State_MouseOver | QStyle::State_HasFocus);
        const bool open = item->type == HomeFileItem::Type::Open;
        const auto themeColor = [](Theme::Color role) { return vexoTheme()->color(role); };
        const QColor cardBorder = hot
                ? themeColor(open ? Theme::Color::HomeCard_OpenHoverBorder : Theme::Color::HomeCard_HoverBorder)
                : themeColor(open ? Theme::Color::HomeCard_OpenBorder : Theme::Color::HomeCard_Border);
        const QColor cardBackground = open
                ? themeColor(hot ? Theme::Color::HomeCard_OpenHoverBackground : Theme::Color::HomeCard_OpenBackground)
                : themeColor(hot ? Theme::Color::HomeCard_HoverBackground : Theme::Color::HomeCard_Background);
        painter->setPen(QPen(cardBorder,
                             hot ? 2 : 1, open && !hot ? Qt::DashLine : Qt::SolidLine));
        painter->setBrush(cardBackground);
        painter->drawRoundedRect(card.adjusted(1,1,-1,-1),10,10);
        const QFontMetrics fm(opt.font);
        const int line = fm.lineSpacing();
        const QRect preview = card.adjusted(12,12,-12,-2*line-24);
        QFont title = opt.font;
        title.setWeight(QFont::DemiBold);
        if (open) {
            const QPoint center = card.center() - QPoint(0,line+6);
            painter->setPen(Qt::NoPen);
            painter->setBrush(themeColor(Theme::Color::HomeCard_OpenIconBackground));
            painter->drawEllipse(center,24,24);
            painter->setPen(QPen(themeColor(Theme::Color::HomeCard_OpenIconForeground),
                                2, Qt::SolidLine, Qt::RoundCap));
            painter->drawLine(center - QPoint(10,0), center + QPoint(10,0));
            painter->drawLine(center - QPoint(0,10), center + QPoint(0,10));
            QRect caption(preview.left(),center.y()+32,preview.width(),line+2);
            painter->setFont(title);
            painter->drawText(caption, Qt::AlignCenter, item->name);
            painter->setFont(opt.font);
            painter->setPen(themeColor(Theme::Color::HomeCard_OpenHint));
            const auto hint = localized("或拖入模型文件", "or drop files here", "ou déposez vos fichiers");
            painter->drawText(caption.translated(0,line+5), Qt::AlignCenter,
                              fm.elidedText(hint, Qt::ElideRight, preview.width()));
            painter->restore();
            return;
        }
        if (preview.isValid()) {
            const qreal dpr = painter->device()->devicePixelRatioF();
            const QSize size = preview.size() * dpr;
            // Reuse the cached image while moving, then resample once at rest.
            if (item->preview.isNull() || (m_zoom.state() != QAbstractAnimation::Running
                    && (item->previewSize != size || item->preview.devicePixelRatioF() != dpr))) {
                const auto original = ListHelper::Model::itemPixmapAt(index);
                item->preview = original.scaled(size, Qt::KeepAspectRatio, Qt::SmoothTransformation);
                item->preview.setDevicePixelRatio(dpr);
                item->previewSize = size;
            }
            QRect dst(QPoint(), item->preview.size().scaled(preview.size(), Qt::KeepAspectRatio));
            dst.moveCenter(preview.center());
            QPainterPath previewPath;
            previewPath.addRoundedRect(dst, 8, 8);
            painter->save();
            painter->setClipPath(previewPath, Qt::IntersectClip);
            painter->drawPixmap(dst, m_previewBackground);
            painter->drawPixmap(dst, item->preview);
            painter->restore();
            painter->setPen(QPen(themeColor(Theme::Color::HomeCard_Border), 1));
            painter->setBrush(Qt::NoBrush);
            painter->drawPath(previewPath);
        }
        const int width = preview.width();
        const QPoint start(preview.left(),preview.bottom()+10+fm.ascent());
        painter->setFont(title);
        painter->setPen(themeColor(Theme::Color::HomeCard_Title));
        painter->drawText(start,QFontMetrics(title).elidedText(item->name,Qt::ElideMiddle,width));
        painter->setFont(opt.font);
        int offset = 0;
        if (!item->format.isEmpty()) {
            const auto tag = fm.elidedText(item->format,Qt::ElideRight,width/3);
            offset = fm.horizontalAdvance(tag)+12;
            painter->setPen(themeColor(Theme::Color::HomeCard_Accent));
            painter->drawText(start+QPoint(0,line+3),tag);
        }
        painter->setPen(themeColor(Theme::Color::HomeCard_Text));
        painter->drawText(start+QPoint(offset,line+3),
                          fm.elidedText(item->details,Qt::ElideRight,width-offset));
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
    const QVariantAnimation& m_zoom;
    QPixmap m_previewBackground;
};

} // namespace

WidgetHomeFiles::WidgetHomeFiles(QWidget* parent)
    : QWidget(parent)
{
    auto appModule = AppModule::get();

    auto layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);

    auto model = new HomeFilesModel(this);
    m_recentFiles = model;
    auto filter = new RecentFilter(this);
    filter->setSourceModel(model);
    m_gridModel.setSourceModel(filter);

    auto tools = new QHBoxLayout;
    tools->setContentsMargins(8,0,8,4);
    auto search = new QLineEdit(this);
    search->setObjectName("recentSearch");
    search->setClearButtonEnabled(true);
    search->setPlaceholderText(localized("搜索文件名或路径", "Search files or paths",
                                         "Rechercher un fichier ou chemin") + "    Ctrl+F");
    search->setAccessibleName(search->placeholderText());
    search->setMaximumWidth(420);
    tools->addWidget(search,1);
    auto find = new QShortcut(QKeySequence::Find, this);
    connect(find, &QShortcut::activated, search, [search] {
        search->setFocus();
        search->selectAll();
    });
    auto count = new QLabel(this);
    count->setObjectName("recentCount");
    tools->addWidget(count);
    tools->addStretch();
    auto zoomGroup = new QFrame(this);
    zoomGroup->setObjectName("zoomGroup");
    auto zoomLayout = new QHBoxLayout(zoomGroup);
    zoomLayout->setContentsMargins(2,2,2,2);
    zoomLayout->setSpacing(1);
    tools->addWidget(zoomGroup);
    const auto zoomButton = [&](const QString& text, const QString& tip) {
        auto button = new QToolButton(zoomGroup);
        button->setText(text);
        button->setToolTip(tip);
        button->setAccessibleName(tip);
        button->setCursor(Qt::PointingHandCursor);
        zoomLayout->addWidget(button);
        return button;
    };
    auto smaller = zoomButton("−", localized("缩小缩略图", "Smaller thumbnails", "Réduire les vignettes"));
    auto reset = zoomButton("100%", localized("恢复默认大小", "Reset size", "Taille par défaut"));
    auto larger = zoomButton("+", localized("放大缩略图", "Larger thumbnails", "Agrandir les vignettes"));
    connect(smaller, &QToolButton::clicked, this, [this]{ setZoom(m_targetZoom-1); });
    connect(reset, &QToolButton::clicked, this, [this]{ setZoom(0); });
    connect(larger, &QToolButton::clicked, this, [this]{ setZoom(m_targetZoom+1); });
    layout->addLayout(tools);

    m_gridView = new GridHelper::View(this);
    m_gridView->setModel(&m_gridModel);
    m_gridView->setShowGrid(false);
    m_gridView->setObjectName("recentModels");
    m_gridView->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_gridView, &QWidget::customContextMenuRequested, this, &WidgetHomeFiles::editRecentFile);
    m_gridView->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_gridView->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_targetZoom = m_zoom = qBound(MinZoom, QSettings().value("studio/gridZoom", 0).toDouble(), MaxZoom);
    const auto refreshZoom = [this, smaller, larger, reset] {
        smaller->setEnabled(m_targetZoom > MinZoom);
        larger->setEnabled(m_targetZoom < MaxZoom);
        reset->setText(QString::number(qRound(100 * thumbnailWidth(m_targetZoom) / thumbnailWidth(0))) + "%");
    };
    refreshZoom();
    connect(&m_zoomAnimation, &QVariantAnimation::stateChanged, this, refreshZoom);
    m_zoomAnimation.setDuration(160);
    m_zoomAnimation.setEasingCurve(QEasingCurve::OutCubic);
    connect(&m_zoomAnimation, &QVariantAnimation::valueChanged, this, [this](const QVariant& value) {
        m_zoom = value.toDouble();
        reflow();
    });
    connect(&m_zoomAnimation, &QVariantAnimation::finished, this, [this] {
        m_gridView->viewport()->update();
        QSettings().setValue("studio/gridZoom", m_targetZoom);
    });
    m_hoverTip = new QLabel(this, Qt::ToolTip | Qt::WindowTransparentForInput);
    m_hoverTip->setAttribute(Qt::WA_ShowWithoutActivating);
    m_hoverTip->setAttribute(Qt::WA_TransparentForMouseEvents);
    m_hoverTip->setTextFormat(Qt::RichText);
    m_hoverTip->setStyleSheet(QString("QLabel { background:%1; color:%2; border:1px solid %3; padding:7px; }")
        .arg(vexoTheme()->color(Theme::Color::Tooltip_Background).name(),
             vexoTheme()->color(Theme::Color::Tooltip_Text).name(),
             vexoTheme()->color(Theme::Color::Tooltip_Border).name()));
    m_hoverTimer.setSingleShot(true);
    m_hoverTimer.setInterval(450);
    connect(&m_hoverTimer, &QTimer::timeout, this, &WidgetHomeFiles::showHover);
    connect(&m_gridModel, &QAbstractItemModel::modelAboutToBeReset, this, &WidgetHomeFiles::hideHover);
    connect(m_gridView->verticalScrollBar(), &QScrollBar::valueChanged, this, &WidgetHomeFiles::hideHover);
    m_gridView->viewport()->installEventFilter(this);
    layout->addWidget(m_gridView);
    auto empty = new QLabel(localized("没有匹配的文件，请更换关键词或清空搜索",
                                    "No matching files. Try another search or clear the field.",
                                    "Aucun résultat. Modifiez ou effacez la recherche."), this);
    empty->setObjectName("emptySearch");
    empty->setWordWrap(true);
    empty->setAlignment(Qt::AlignCenter);
    layout->addWidget(empty,1);
    const auto refresh = [=] {
        const int total = model->rowCount({}) - 1;
        const int rows = filter->rowCount();
        const QString number = search->text().trimmed().isEmpty() ? QString::number(total)
                                                                 : QString("%1 / %2").arg(rows).arg(total);
        count->setText(localized("%1 项", "%1 items", "%1 éléments").arg(number));
        empty->setVisible(rows == 0);
        m_gridView->setVisible(rows != 0);
    };
    connect(search, &QLineEdit::textChanged, this, [=](const QString& text) {
        filter->setQuery(text);
        m_gridView->scrollToTop();
        refresh();
    });
    connect(filter, &QAbstractItemModel::modelReset, this, refresh);
    connect(search, &QLineEdit::returnPressed, this, [this, filter, search] {
        if (!search->text().trimmed().isEmpty() && filter->rowCount() == 1) {
            const auto item = static_cast<const HomeFileItem*>(
                    ListHelper::Model::itemPtrAt(filter->index(0, 0)));
            if (item && item->type == HomeFileItem::Type::RecentFile)
                emit recentFileOpenRequested(filepathTo<QFileInfo>(item->filepath));
        }
    });
    refresh();

    m_gridDelegate = new HomeFilesDelegate(this, m_zoomAnimation);
    m_gridDelegate->setItemSize(m_gridView->itemSize());
    m_gridDelegate->setItemPixmapSize(Thumbnail::renderSize());
    m_gridView->setItemDelegate(m_gridDelegate);

    appModule->settings()->signalChanged.connectSlot([=](const Property* setting) {
        if (setting == &appModule->properties()->recentFiles) {
            model->reload();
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

void WidgetHomeFiles::setZoom(double zoom)
{
    const double target = qBound(MinZoom, zoom, MaxZoom);
    if (target == m_targetZoom)
        return;
    m_targetZoom = target;
    m_zoomAnimation.stop();
    {
        const QSignalBlocker blocker(&m_zoomAnimation);
        m_zoomAnimation.setStartValue(m_zoom);
        m_zoomAnimation.setEndValue(target);
        m_zoomAnimation.setCurrentTime(0);
    }
    m_zoomAnimation.start();
}

void WidgetHomeFiles::reflow()
{
    // Keep column breakpoints independent of scrollbar visibility. Stretch
    // distributes the actual viewport width, including any leftover pixels.
    const int width = m_gridView->maximumViewportSize().width();
    if (width < 40)
        return;

    const double target = thumbnailWidth(m_zoom);
    const int columns = qMax(1, qRound(width / target));
    // Animate preview height continuously even between column changes.
    const int height = qRound((qMin(double(width), target) - 40) * 0.62)
            + 2 * m_gridView->fontMetrics().lineSpacing() + 52;
    const QSize size(width / columns, height);
    const int oldColumns = m_gridModel.columnCount({});
    if (columns == oldColumns && size == m_gridView->itemSize())
        return;

    auto scroll = m_gridView->verticalScrollBar();
    const int oldHeight = m_gridView->itemSize().height();
    const int firstItem = scroll->value() / oldHeight * oldColumns;
    const double offset = double(scroll->value() % oldHeight) / oldHeight;
    m_gridModel.setColumnCount(columns);
    m_gridView->setItemSize(size);
    m_gridDelegate->setItemSize(size);
    if (firstItem || offset > 0) {
        m_gridView->doItemsLayout();
        scroll->setValue(qRound((firstItem / columns + offset) * height));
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
                const int delta = wheel->angleDelta().y() ? wheel->angleDelta().y() : wheel->pixelDelta().y();
                setZoom(m_targetZoom + delta / 120.0);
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
    auto homeFilesModel = static_cast<HomeFilesModel*>(m_recentFiles);
    homeFilesModel->reload();
    reflow();
}

} // namespace Vexo
