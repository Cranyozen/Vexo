/****************************************************************************
** Copyright (c) 2016, Fougue SAS <https://www.fougue.pro>
** SPDX-License-Identifier: BSD-2-Clause
****************************************************************************/

#include "widget_home_files.h"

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
#include <QtGui/QPixmapCache>
#include <QtWidgets/QFileIconProvider>
#include <QtWidgets/QVBoxLayout>
#include <algorithm>
#include <QPainter>
#include <Standard_Version.hxx>
#include <QProcess>
#include <QTemporaryDir>
#include <QCoreApplication>
#include <QFile>
#include <QToolTip>
#include <QHelpEvent>
#include <QWheelEvent>
#include <QTextLayout>
#include <QSettings>
#include <QTimer>
#include <QScrollBar>
#include <QApplication>
#include <QElapsedTimer>
#include <cmath>

namespace Vexo {

namespace {

// Keep the scroll target across wheel ticks so frequent input never restarts
// an easing curve. Native trackpad events already include their own inertia.
class HomeGridView final : public GridHelper::View {
public:
    explicit HomeGridView(QWidget* parent) : GridHelper::View(parent)
    {
        m_frame.setTimerType(Qt::PreciseTimer);
        m_frame.setInterval(8);
        auto bar = verticalScrollBar();
        connect(bar, &QScrollBar::actionTriggered, this, [this] { stopScroll(); });
        connect(bar, &QScrollBar::sliderPressed, this, [this] { stopScroll(); });
        connect(bar, &QScrollBar::rangeChanged, this, [this] { stopScroll(); });
        connect(&m_frame, &QTimer::timeout, this, [this, bar] {
            const double elapsed = m_clock.restart();
            m_position += (m_target - m_position) * (1. - std::exp(-elapsed / 42.));
            if (std::abs(m_target - m_position) < 0.5) {
                m_frame.stop();
                m_position = m_target;
            }
            bar->setValue(qRound(m_position));
        });
    }

    void stopScroll() { m_frame.stop(); }

protected:
    void hideEvent(QHideEvent* event) override
    {
        stopScroll();
        GridHelper::View::hideEvent(event);
    }

    void wheelEvent(QWheelEvent* event) override
    {
        auto bar = verticalScrollBar();
        if (bar->maximum() == bar->minimum() || !event->pixelDelta().isNull()
                || !event->angleDelta().y() || event->modifiers() & Qt::ShiftModifier) {
            stopScroll();
            if (event->pixelDelta().y()) {
                QToolTip::hideText();
                bar->setValue(bar->value() - event->pixelDelta().y());
                event->accept();
                return;
            }
            return GridHelper::View::wheelEvent(event);
        }

        QToolTip::hideText();
        const double step = qMin(double(bar->pageStep()),
                                 1.5 * fontMetrics().lineSpacing() * QApplication::wheelScrollLines());
        const double delta = -event->angleDelta().y() * step / 120.;
        if (!m_frame.isActive())
            m_position = m_target = bar->value();
        if ((m_target - m_position) * delta < 0.)
            m_target = m_position;
        m_target = qBound(double(bar->minimum()), m_target + delta, double(bar->maximum()));
        if (!m_frame.isActive() && m_target != m_position) {
            m_clock.start();
            m_frame.start();
        }
        event->accept();
    }

private:
    QTimer m_frame;
    QElapsedTimer m_clock;
    double m_position = 0.;
    double m_target = 0.;
};
struct HomeFileItem : public ListHelper::ModelItem {
    enum class Type { None, New, Open, RecentFile };
    Type type = Type::None;
    FilePath filepath;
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
        bool cachePixmap = true;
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
            const RecentFile* recentFile = AppModule::get()->findRecentFile(filepathFrom(url));
            if (recentFile)
                pixmap = QtGuiUtils::toQPixmap(recentFile->thumbnail.imageData);

            if (pixmap.isNull()) {
                const QIcon icon = m_fileIconProvider.icon(QFileInfo(url));
                pixmap = fnPixmap(icon, 64, 64);
                cachePixmap = false;
            }
        }

        if (cachePixmap)
            QPixmapCache::insert(url, pixmap);

        return pixmap;
    }

    void reload()
    {
        const auto& files = AppModule::get()->properties()->recentFiles.value();
        if (files == m_cacheRecentFiles)
            return;
        // Background repairs replace a preview without changing the row order.
        if (files.size() == m_cacheRecentFiles.size()
                && std::equal(files.begin(), files.end(), m_cacheRecentFiles.begin(),
                              [](const RecentFile& a, const RecentFile& b) {
                                  return a.filepath == b.filepath;
                              })) {
            for (size_t i = 0; i < files.size(); ++i) {
                if (files[i] == m_cacheRecentFiles[i])
                    continue;
                QPixmapCache::remove(filepathTo<QString>(files[i].filepath));
                m_cacheRecentFiles[i] = files[i];
                m_storage->m_items[i] = makeItem(files[i]);
                const auto row = index(int(i), 0);
                emit dataChanged(row, row);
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
        if (m_cacheRecentFiles == listRecentFile)
            return;

        for (const auto& old : m_cacheRecentFiles) {
            if (std::find(listRecentFile.begin(), listRecentFile.end(), old) == listRecentFile.end())
                QPixmapCache::remove(filepathTo<QString>(old.filepath));
        }
        m_storage->m_items.clear();
        for (const auto& file : listRecentFile)
            m_storage->m_items.push_back(makeItem(file));
        m_cacheRecentFiles = listRecentFile;
    }

    static HomeFileItem makeItem(const RecentFile& recentFile)
    {
        auto appModule = AppModule::get();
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

        {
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
            return item;
        }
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
        auto item = ListHelper::Model::itemPtrAt(index);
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
        const auto pm = ListHelper::Model::itemPixmapAt(index);
        if (!pm.isNull() && preview.isValid()) {
            QRect dst(QPoint(),pm.size().scaled(preview.size(),Qt::KeepAspectRatio));
            dst.moveCenter(preview.center());
            painter->drawPixmap(dst,pm);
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

    bool helpEvent(QHelpEvent* ev,QAbstractItemView* view,const QStyleOptionViewItem&,
                   const QModelIndex& index) override
    {
        const auto* item = ListHelper::Model::itemPtrAt(index);
        if (!item) { QToolTip::hideText(); return false; }
        const auto wrap = [](QString str) {
            QString html;
            for (const auto& word : str.split(QChar(10))) {
                if (!html.isEmpty()) html += "<br>";
                for (int i=0; i<word.size(); i+=40) {
                    if (i) html += "<br>";
                    html += word.mid(i,40).toHtmlEscaped();
                }
            }
            return html;
        };
        QToolTip::showText(ev->globalPos(),"<b>"+wrap(item->name)+"</b><br><br>"+
            wrap(item->description.trimmed()),view->viewport(),view->visualRect(index));
        return true;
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

    m_gridView = new HomeGridView(this);
    m_gridView->setModel(&m_gridModel);
    m_gridView->setShowGrid(false);
    m_gridView->setObjectName("recentModels");
    m_gridView->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_zoom = qBound(-2,QSettings().value("studio/gridZoom",0).toInt(),2);
    m_gridView->viewport()->installEventFilter(this);
    layout->addWidget(m_gridView);

    m_gridDelegate = new HomeFilesDelegate(this);
    m_gridDelegate->setItemSize(m_gridView->itemSize());
    m_gridDelegate->setItemPixmapSize(Thumbnail::renderSize());
    m_gridView->setItemDelegate(m_gridDelegate);

    appModule->settings()->signalChanged.connectSlot([=](const Property* setting) {
        if (setting == &appModule->properties()->recentFiles)
            model->reload();
    });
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

bool WidgetHomeFiles::eventFilter(QObject* obj,QEvent* ev)
{
    if (obj == m_gridView->viewport()) {
        if (ev->type()==QEvent::Resize || ev->type()==QEvent::FontChange)
            QTimer::singleShot(0,this,[this]{ reflow(); });
        if (ev->type()==QEvent::Wheel) {
            auto wheel = static_cast<QWheelEvent*>(ev);
            if (wheel->modifiers() & Qt::ControlModifier) {
                static_cast<HomeGridView*>(m_gridView)->stopScroll();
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
