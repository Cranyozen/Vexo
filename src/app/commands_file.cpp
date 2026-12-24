/****************************************************************************
** Copyright (c) 2016, Fougue SAS <https://www.fougue.pro>
** SPDX-License-Identifier: BSD-2-Clause
****************************************************************************/

#include "commands_file.h"
#include "step_cache.h"
#include "step_wire_preview.h"
#include "dialog_task_manager.h"
#include <future>
#include <QTimer>
#ifdef VEXO_BENCHMARK
#include <thread>
#include <chrono>
#include "../gui/v3d_view_controller.h"
#include <QTimer>
#include <QFile>
#include <Aspect_Window.hxx>
#include <Graphic3d_CView.hxx>
#endif
#include <QApplication>
#include "../base/application.h"
#include "../base/io_system.h"
#include "../base/task_manager.h"
#include "../gui/gui_application.h"
#include "../qtcommon/filepath_conv.h"
#include "../qtcommon/qstring_conv.h"
#include "app_module.h"
#include "recent_files.h"
#include "widget_gui_document.h"
#include "widget_occ_view.h"
#include <QImage>
#include <gsl/util>
#include <Graphic3d_CView.hxx>
#include <Graphic3d_LightSet.hxx>
#include <V3d_AmbientLight.hxx>
#include <V3d_DirectionalLight.hxx>
#include <V3d_ImageDumpOptions.hxx>
#include <Image_PixMap.hxx>
#include "theme.h"

#include <algorithm>
#include <cassert>
#include <fmt/format.h>
#include <QtCore/QtDebug>
#include <QtCore/QElapsedTimer>
#include <QtCore/QMimeData>
#include <QtGui/QDragEnterEvent>
#include <QtGui/QDropEvent>
#include <QtWidgets/QApplication>
#include <QtWidgets/QFileDialog>
#include <QtWidgets/QMenu>

namespace Vexo {

namespace {

// Reuse the displayed presentations. Building a second AIS scene here can
// block the event loop for minutes on large assemblies.
bool renderThumbnail(V3d_View& view, bool top, Thumbnail* preview)
{
    const auto camera = view.Camera();
    const auto lights = view.View()->Lights();
    const auto gradient = view.GradientBackground();
    const auto params = view.RenderingParams();
    const bool immediate = view.SetImmediateUpdate(false);
    auto restore = gsl::finally([&] {
        view.SetCamera(camera);
        view.View()->SetLights(lights);
        view.ChangeRenderingParams() = params;
        Quantity_Color a, b;
        gradient.Colors(a, b);
        view.SetBgGradientColors(a, b, gradient.BgGradientFillMethod(), false);
        view.SetImmediateUpdate(immediate);
    });

    const QSize size = Thumbnail::renderSize();
    auto copy = makeOccHandle<Graphic3d_Camera>(camera);
    copy->SetProjectionType(Graphic3d_Camera::Projection_Orthographic);
    copy->SetAspect(double(size.width()) / size.height());
    view.SetCamera(copy);
    view.SetProj(top ? 0 : 1, top ? 0 : -1, 1);
    view.FitAll(0.16, false);

    auto lighting = makeOccHandle<Graphic3d_LightSet>();
    auto fill = makeOccHandle<V3d_AmbientLight>();
    fill->SetIntensity(0.65f);
    lighting->Add(fill);
    auto key = makeOccHandle<V3d_DirectionalLight>(gp_Dir(-0.35, 0.65, -1.0));
    key->SetIntensity(0.9f);
    lighting->Add(key);
    view.View()->SetLights(lighting);
    view.SetShadingModel(Graphic3d_TOSM_FACET);
    view.ChangeRenderingParams().IsAntialiasingEnabled = true;
    const Quantity_Color bg(2./255, 3./255, 4./255, Quantity_TOC_RGB);
    view.SetBgGradientColors(bg, bg, Aspect_GFM_VER, false);
    V3d_ImageDumpOptions options;
    options.Width = size.width();
    options.Height = size.height();
    options.BufferType = Graphic3d_BT_RGBA;
#if OCC_VERSION_HEX >= 0x070900
    options.TargetZLayerId = Graphic3d_ZLayerId_Default;
#endif
    Image_PixMap pixels;
    pixels.SetTopDown(true);
    if (!view.ToPixMap(pixels, options))
        return false;
    return preview->setImage(QImage(pixels.Data(), size.width(), size.height(),
                                    int(pixels.SizeRowBytes()), QImage::Format_RGBA8888));
}

void updateRecentThumbnail(IAppContext* context, Document::Identifier id, qint64 stamp)
{
    const auto doc = context->guiApp()->application()->findDocumentByIdentifier(id);
    if (!doc || stamp == -1 || doc->allEntityNodeIds().empty())
        return;
    const auto recent = AppModule::get()->findRecentFile(doc->filePath());
    if (!recent || (recent->thumbnailTimestamp == stamp && !recent->thumbnail.imageData.isEmpty()))
        return;

    const auto guiDoc = context->guiApp()->findGuiDocument(doc);
    for (auto widget : context->widgetMain()->findChildren<WidgetGuiDocument*>()) {
        if (widget->guiDocument() != guiDoc)
            continue;
        widget->view()->onNextPaint([path = recent->filepath, stamp](V3d_View& view) {
            if (RecentFile::timestampLastModified(path) != stamp)
                return;
            Thumbnail preview;
            try {
                const bool top = filepathTo<QString>(path).endsWith(".dxf", Qt::CaseInsensitive);
                if (!renderThumbnail(view, top, &preview))
                    return;
            }
            catch (const Standard_Failure& error) {
                qWarning() << "Thumbnail render failed:" << error.GetMessageString();
                return;
            }
            auto& property = AppModule::get()->properties()->recentFiles;
            RecentFiles files = property.value();
            for (auto& file : files) {
                if (file.filepath == path) {
                    file.thumbnail = std::move(preview);
                    file.thumbnailTimestamp = stamp;
                    property.setValue(files);
                    break;
                }
            }
        });
        break;
    }
}

QString fileFilter(IO::Format format, QStringList* allPatterns = nullptr)
{
    if (format == IO::Format_Unknown)
        return {};

    QString filter;
    for (std::string_view suffix : IO::formatFileSuffixes(format)) {
        if (suffix.data() != IO::formatFileSuffixes(format).front().data())
            filter += " ";

        const QString qsuffix = to_QString(suffix);
        filter += "*." + qsuffix;
#ifdef Q_OS_UNIX
        filter += " *." + qsuffix.toUpper();
#endif
    }

    if (allPatterns)
        allPatterns->append(filter);

    //: %1 is the format identifier and %2 is the file filters string
    return Command::tr("%1 files(%2)")
            .arg(to_QString(IO::formatIdentifier(format)))
            .arg(filter);
}

// TODO: move in Options
struct ImportExportSettings {
    FilePath openDir;
    QString selectedFilter;

    static ImportExportSettings load()
    {
        auto dir = AppModule::get()->properties()->lastOpenDir.value();
        // Older versions stored the full filename, which may no longer exist.
        if (!dir.empty() && !QFileInfo(filepathTo<QString>(dir)).isDir())
            dir = dir.parent_path();

        return {
            dir,
            to_QString(AppModule::get()->properties()->lastSelectedFormatFilter.value())
        };
    }

    static void save(const ImportExportSettings& sets)
    {
        AppModule::get()->properties()->lastOpenDir.setValue(sets.openDir);
        AppModule::get()->properties()->lastSelectedFormatFilter.setValue(to_stdString(sets.selectedFilter));
    }
};

struct OpenFileNames {
    std::vector<FilePath> listFilepath;
    ImportExportSettings lastIoSettings;

    enum class GetOption { One, Many };

    static OpenFileNames get(
            QWidget* parentWidget,
            OpenFileNames::GetOption option = OpenFileNames::GetOption::Many
        )
    {
        OpenFileNames result;
        result.lastIoSettings = ImportExportSettings::load();
        QStringList listFormatFilter;
        QStringList allPatterns;
        for (IO::Format format : AppModule::get()->ioSystem()->readerFormats())
            listFormatFilter += fileFilter(format, &allPatterns);

        allPatterns.removeDuplicates();
        const QString modelsFilter = Command::tr("%1 files(%2)")
                .arg(QStringLiteral("Vexo"), allPatterns.join(QLatin1Char(' ')));
        listFormatFilter.prepend(modelsFilter);
        const QString allFilesFilter = Command::tr("All files(*.*)");
        listFormatFilter.append(allFilesFilter);
        if (!listFormatFilter.contains(result.lastIoSettings.selectedFilter))
            result.lastIoSettings.selectedFilter = modelsFilter;

        const QString dlgTitle = Command::tr("Select Part File");
        const QString dlgOpenDir = filepathTo<QString>(result.lastIoSettings.openDir);
        const QString dlgFilter = listFormatFilter.join(QLatin1String(";;"));
        QString* dlgPtrSelFilter = &result.lastIoSettings.selectedFilter;
        if (option == OpenFileNames::GetOption::One) {
            const QString strFilepath =
                QFileDialog::getOpenFileName(
                    parentWidget, dlgTitle, dlgOpenDir, dlgFilter, dlgPtrSelFilter
                );
            result.listFilepath.clear();
            if (!strFilepath.isEmpty())
                result.listFilepath.push_back(filepathFrom(strFilepath));
        }
        else {
            const QStringList listStrFilePath =
                QFileDialog::getOpenFileNames(
                    parentWidget, dlgTitle, dlgOpenDir, dlgFilter, dlgPtrSelFilter
                );
            result.listFilepath.clear();
            for (const QString& strFilePath : listStrFilePath)
                result.listFilepath.push_back(filepathFrom(strFilePath));
        }

        if (!result.listFilepath.empty()) {
            result.lastIoSettings.openDir = result.listFilepath.front().parent_path();
            ImportExportSettings::save(result.lastIoSettings);
        }

        return result;
    }
};

void selectAndOpenDocuments(IAppContext* context)
{
    const auto selection = OpenFileNames::get(context->widgetMain());
    if (!selection.listFilepath.empty())
        FileCommandTools::openDocumentsFromList(context, selection.listFilepath);
}

QString strFilepathQuoted(const QString& filepath)
{
    for (QChar c : filepath) {
        if (c.isSpace())
            return "\"" + filepath + "\"";
    }

    return filepath;
}

std::vector<FilePath> getLocalFilePaths(const QList<QUrl>& listUrl)
{
    std::vector<FilePath> filePaths;
    for (const QUrl& url : listUrl) {
        if (url.isLocalFile())
            filePaths.push_back(filepathFrom(url.toLocalFile()));
    }

    return filePaths;
}

} // namespace


void FileCommandTools::closeDocument(IAppContext* context, Document::Identifier docId)
{
    auto app = context->guiApp()->application();
    DocumentPtr doc = app->findDocumentByIdentifier(docId);
    app->closeDocument(doc);
}

void FileCommandTools::closeAllDocuments(IAppContext* context)
{
    while (!context->guiApp()->guiDocuments().empty())
        FileCommandTools::closeDocument(context, context->currentDocument());
}

void FileCommandTools::openDocumentsFromList(IAppContext* context, gsl::span<const FilePath> listFilePath)
{
    assert(context != nullptr);
    auto app = context->guiApp()->application();
    auto appModule = AppModule::get();
    for (const FilePath& fp : listFilePath) {
        DocumentPtr docPtr = app->findDocumentByLocation(fp);
        if (docPtr.IsNull()) {
            docPtr = app->newDocument();
            docPtr->setName(fp.filename().u8string());
            docPtr->setFilePath(fp);
            // WARNING
            // Use the Document identifier instead of handle within the job function(capture)
            // Using the handle increases the ref count and the task will be released on next
            // task creation, so the document won't be destroyed
            const Document::Identifier newDocId = docPtr->identifier();
            const auto timestamp = RecentFile::timestampLastModified(fp);
            const bool singleFile = listFilePath.size() == 1;
            const TaskId taskId = context->taskMgr()->newTask([=](TaskProgress* progress) {
                QElapsedTimer chrono;
                chrono.start();
                const auto doc = app->findDocumentByIdentifier(newDocId);
#ifdef VEXO_BENCHMARK
                if (qEnvironmentVariableIsSet("VEXO_BENCH_ABORT_AFTER_MS")) {
                    const int delay = qEnvironmentVariableIntValue("VEXO_BENCH_ABORT_AFTER_MS");
                    std::thread([=] {
                        QElapsedTimer t;
                        t.start();
                        QFile log(qEnvironmentVariable("VEXO_BENCH_LOG"));
                        log.open(QIODevice::Append);
                        while (t.elapsed() < delay) {
                            std::this_thread::sleep_for(std::chrono::seconds(5));
                            log.write(fmt::format("t={} progress={:.1f}\n", t.elapsed(), context->taskMgr()->progress(progress->taskId())).c_str());
                            log.flush();
                        }
                        QElapsedTimer r;
                        r.start();
                        context->taskMgr()->requestAbort(progress->taskId());
                        while (!context->taskMgr()->waitForDone(progress->taskId(), 50)) {}
                        log.write(fmt::format("abort_response={}\n", r.elapsed()).c_str());
                        log.flush();
                        std::_Exit(0);
                    }).detach();
                }
#endif
                StepCache cache(fp, appModule, progress);
                const bool hit = !TaskProgress::isAbortRequested(progress) && cache.restore(doc, app);
                std::future<void> preview;
                if (!hit && !progress->isAbortRequested() && singleFile
                        && QFileInfo(filepathTo<QString>(fp)).size() >= (512LL << 20)
                        && appModule->ioSystem()->probeFormat(fp) == IO::Format_STEP) {
                    try {
                        // The future joins before this task releases its progress object.
                        preview = std::async(std::launch::async, [=] {
                            auto lines = StepWirePreview().read(filepathTo<QString>(fp), progress);
                            if (lines.empty() || progress->isAbortRequested()) return;
                            QTimer::singleShot(0, context, [context, id = progress->taskId(),
                                                           lines = std::move(lines)] {
                                auto dialog = context->widgetMain()->findChild<DialogTaskManager*>();
                                if (dialog) dialog->showStepPreview(id, lines);
                            });
                        });
                    }
                    catch (const std::system_error&) {} // Optional preview worker unavailable.
                }
                bool standalone = false;
                const bool okImport = hit || (!TaskProgress::isAbortRequested(progress) &&
                    appModule->ioSystem()->importInDocument()
                        .afterSingleTransfer([&](const IO::Reader& reader) {
                            const auto step = dynamic_cast<const IO::OccStepReader*>(&reader);
                            standalone = step && !step->hasExternalFiles();
#ifdef VEXO_BENCHMARK
                            if (qEnvironmentVariableIsSet("VEXO_BENCH_LOG")) {
                                QFile f(qEnvironmentVariable("VEXO_BENCH_LOG"));
                                if (f.open(QIODevice::Append))
                                    f.write(fmt::format("transfer={} standalone={}\n", chrono.elapsed(), standalone).c_str());
                            }
#endif
                        })
                        .targetDocument(doc)
                        .withFilepath(fp)
                        .withParametersProvider(appModule)
                        .withEntityPostProcess([&](TDF_Label labelEntity, TaskProgress* progress) {
                            appModule->computeBRepMesh(labelEntity, progress);
                        })
                        .beforePublishingEntities([&] {
                            if (standalone && !TaskProgress::isAbortRequested(progress))
                                cache.save(doc);
                        })
                        .withEntityPostProcessRequiredIf(&IO::formatProvidesBRep)
                        .withEntityPostProcessInfoProgress(20, Command::textIdTr("Mesh BRep shapes"))
                        .withMessenger(appModule)
                        .withTaskProgress(progress)
                    .execute());
                if (TaskProgress::isAbortRequested(progress)) {
                    // Discard the partially loaded document from the GUI thread
                    QTimer::singleShot(0, qApp, [=] {
                        if (!app->findDocumentByIdentifier(newDocId).IsNull())
                            FileCommandTools::closeDocument(context, newDocId);
                    });
                    return;
                }
#ifdef VEXO_BENCHMARK
                if (qEnvironmentVariableIsSet("VEXO_BENCH_LOG")) {
                    const auto ms = chrono.elapsed();
                    QTimer::singleShot(0, qApp, [=] {
                        QFile log(qEnvironmentVariable("VEXO_BENCH_LOG"));
                        log.open(QIODevice::Append);
                        log.write(hit ? "hit\n" : "miss\n");
                        if (!okImport) std::_Exit(3);
                        auto view = context->guiApp()->findGuiDocument(app->findDocumentByIdentifier(newDocId))->v3dView();
                        int w,h;
                        view->Window()->Size(w,h);
                        view->FitAll();
                        view->Redraw();
                        log.write(fmt::format("import={} ready={} width={} height={} msaa={} objects={}\n",
                            ms, chrono.elapsed(), w,h,view->RenderingParams().NbMsaaSamples,
                            view->View()->NumberOfDisplayedStructures()).c_str());
                        log.flush();
                        struct Controller : V3dViewController {
                            std::unique_ptr<IRubberBand> createRubberBand() override { return {}; }
                            using V3dViewController::V3dViewController;
                            using V3dViewController::rotation;
                            using V3dViewController::stopDynamicAction;
                        } ctl(view);
                        ctl.rotation({w/2,h/2});
                        for (int i=1;i<=33;++i) {
                            QElapsedTimer timer;
                            timer.start();
                            ctl.rotation({w/2+i*5,h/2+i*2});
                            log.write(fmt::format("{}\n",timer.nsecsElapsed()/1e6).c_str());
                            log.flush();
                        }
                        ctl.stopDynamicAction();
                        log.write(fmt::format("restored={}\n", view->RenderingParams().NbMsaaSamples).c_str());
                        log.flush();
                        std::_Exit(0);
                    });
                }
#endif
                if (okImport) {
                    appModule->emitInfo(fmt::format(Command::textIdTr("Import time: {}ms"), chrono.elapsed()));
                    QTimer::singleShot(0, context, [context, newDocId, timestamp] {
                        updateRecentThumbnail(context, newDocId, timestamp);
                    });
                }
            });
            context->taskMgr()->setTitle(taskId, fp.stem().u8string());
            context->taskMgr()->run(taskId);
            appModule->prependRecentFile(fp);
        }
        else {
            if (listFilePath.size() == 1)
                context->setCurrentDocument(docPtr->identifier());
        }
    } // endfor()
}

void FileCommandTools::openDocument(IAppContext* context, const FilePath& filePath)
{
    FileCommandTools::openDocumentsFromList(context, gsl::span<const FilePath>(&filePath, 1));
}

void FileCommandTools::importInDocument(
        IAppContext* context, const DocumentPtr& targetDoc, gsl::span<const FilePath> listFilePaths
    )
{
    // WARNING
    // Use the Document identifier instead of handle within the job function(capture)
    // Using the handle increases the ref count and the task will be released on next task creation,
    // so the document won't be destroyed
    const Document::Identifier targetDocId = targetDoc->identifier();

    // WARNING
    // Can't safely use `listFilePaths` in the lambda passed to TaskManager::newTask()
    // As the lambda will be executed in another thread the memory pointed to by `listFilePaths` may
    // have been destroyed
    // The solution is to copy the span into a local array that can be captured and safely used by
    // the lambda
    std::vector<FilePath> arrayFilePaths;
    arrayFilePaths.resize(listFilePaths.size());
    std::copy(listFilePaths.begin(), listFilePaths.end(), arrayFilePaths.begin());

    const TaskId taskId = context->taskMgr()->newTask([=](TaskProgress* progress) {
        QElapsedTimer chrono;
        chrono.start();

        auto appModule = AppModule::get();
        auto doc = appModule->application()->findDocumentByIdentifier(targetDocId);
        const bool okImport =
            appModule->ioSystem()->importInDocument()
                .targetDocument(doc)
                .withFilepaths(arrayFilePaths)
                .withParametersProvider(appModule)
                .withEntityPostProcess([appModule](TDF_Label labelEntity, TaskProgress* progress) {
                    appModule->computeBRepMesh(labelEntity, progress);
                })
                .withEntityPostProcessRequiredIf(&IO::formatProvidesBRep)
                .withEntityPostProcessInfoProgress(20, Command::textIdTr("Mesh BRep shapes"))
                .withMessenger(appModule)
                .withTaskProgress(progress)
            .execute();
        if (okImport)
            appModule->emitInfo(fmt::format(Command::textIdTr("Import time: {}ms"), chrono.elapsed()));
    });
    const QString taskTitle =
        listFilePaths.size() > 1 ?
            Command::tr("Import") :
            filepathTo<QString>(listFilePaths.front().stem())
        ;
    context->taskMgr()->setTitle(taskId, to_stdString(taskTitle));
    context->taskMgr()->run(taskId);
}

void FileCommandTools::importInDocument(
        IAppContext* context, const DocumentPtr& targetDoc, const FilePath& filePath
    )
{
    FileCommandTools::importInDocument(context, targetDoc, gsl::span<const FilePath>(&filePath, 1));
}

CommandNewDocument::CommandNewDocument(IAppContext* context)
    : Command(context)
{
    auto action = this->createAction();
    action->setText(Command::tr("New"));
    action->setToolTip(Command::tr("New Document"));
    action->setShortcut(QKeySequence::StandardKey::New);
}

void CommandNewDocument::execute()
{
    static unsigned docSequenceId = 0;
    auto docPtr = this->app()->newDocument(Document::Format::Binary);
    docPtr->setName(to_stdString(Command::tr("Anonymous%1").arg(++docSequenceId)));
}

CommandOpenDocuments::CommandOpenDocuments(IAppContext* context)
    : Command(context)
{
    auto action = this->createAction();
    action->setText(Command::tr("Open"));
    action->setToolTip(Command::tr("Open Documents"));
    action->setShortcut(QKeySequence::StandardKey::Open);

    context->widgetMain()->setAcceptDrops(true);
    context->widgetMain()->installEventFilter(this);
}

void CommandOpenDocuments::execute()
{
    selectAndOpenDocuments(this->context());
}

bool CommandOpenDocuments::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == this->widgetMain()) {
        if (event->type() == QEvent::DragEnter) {
            auto dragEnterEvent = static_cast<QDragEnterEvent*>(event);
            if (dragEnterEvent->mimeData()->hasUrls())
                dragEnterEvent->acceptProposedAction();

            return true;
        }
        else if (event->type() == QEvent::Drop) {
            auto dropEvent = static_cast<QDropEvent*>(event);
            const QList<QUrl> listUrl = dropEvent->mimeData()->urls();
            dropEvent->acceptProposedAction();
            FileCommandTools::openDocumentsFromList(this->context(), getLocalFilePaths(listUrl));
            return true;
        }
        else {
            return false;
        }
    }

    return Command::eventFilter(watched, event);
}

CommandRecentFiles::CommandRecentFiles(IAppContext* context)
    : Command(context)
{
    auto action = this->createAction();
    action->setText(Command::tr("Recent files"));
}

CommandRecentFiles::CommandRecentFiles(IAppContext* context, const QMenu* containerMenu)
    : CommandRecentFiles(context)
{
    QObject::connect(containerMenu, &QMenu::aboutToShow, this, &CommandRecentFiles::recreateEntries);
}

void CommandRecentFiles::execute()
{
    // Intentionally left empty because this command is UI-driven
    // execute() is unused but required by the Command interface
}

void CommandRecentFiles::recreateEntries()
{
    QMenu* menu = this->action()->menu();
    if (!menu)
        menu = new QMenu(this->widgetMain());

    menu->clear();
    int idFile = 0;
    auto appModule = AppModule::get();
    const RecentFiles& recentFiles = appModule->properties()->recentFiles;
    menu->addAction("+ " + Command::tr("Open Documents"), this, [this] {
        selectAndOpenDocuments(this->context());
    });
    if (!recentFiles.empty())
        menu->addSeparator();

    for (const RecentFile& recentFile : recentFiles) {
        const QString strFilePath = filepathTo<QString>(recentFile.filepath);
        const QString strEntryRecentFile = Command::tr("%1 | %2").arg(++idFile).arg(strFilePath);
        menu->addAction(QIcon(":/images/menu/document.svg"), strEntryRecentFile, this, [=]{
            FileCommandTools::openDocument(this->context(), recentFile.filepath);
        });
    }

    if (!recentFiles.empty()) {
        menu->addSeparator();
        menu->addAction(QIcon(":/images/menu/clear.svg"), Command::tr("Clear menu"), this, [=]{
            menu->clear();
            appModule->properties()->recentFiles.setValue({});
        });
    }

    this->action()->setMenu(menu);
}

CommandImportInCurrentDocument::CommandImportInCurrentDocument(IAppContext* context)
    : Command(context)
{
    auto action = this->createAction();
    action->setText(Command::tr("Import"));
    action->setToolTip(Command::tr("Import in current document"));

}

void CommandImportInCurrentDocument::execute()
{
    const GuiDocument* guiDoc = this->currentGuiDocument();
    if (!guiDoc)
        return;

    const auto resFileNames = OpenFileNames::get(this->widgetMain());
    if (resFileNames.listFilepath.empty())
        return;

    FileCommandTools::importInDocument(this->context(), guiDoc->document(), resFileNames.listFilepath);
}

bool CommandImportInCurrentDocument::getEnabledStatus() const
{
    return this->app()->documentCount() != 0
           && this->context()->currentPage() == IAppContext::Page::Documents;
}

CommandExportSelectedApplicationItems::CommandExportSelectedApplicationItems(IAppContext* context)
    : Command(context)
{
    auto action = this->createAction();
    action->setText(Command::tr("Export selected items"));
    action->setToolTip(Command::tr("Export selected items"));

}

void CommandExportSelectedApplicationItems::execute()
{
    auto appModule = AppModule::get();
    const auto selection = this->guiApp()->selectionModel()->selectedItems();
    if (selection.empty()) {
        appModule->emitError(Command::textIdTr("No item selected for export"));
        return;
    }

    // The selection model belongs to the UI thread and can change during export.
    const std::vector<ApplicationItem> items(selection.begin(), selection.end());
    QStringList listWriterFileFilter;
    for (IO::Format format : appModule->ioSystem()->writerFormats())
        listWriterFileFilter.append(fileFilter(format));

    auto lastSettings = ImportExportSettings::load();
    const QString strFilepath =
        QFileDialog::getSaveFileName(
            this->widgetMain(),
            Command::tr("Select Output File"),
            filepathTo<QString>(lastSettings.openDir),
            listWriterFileFilter.join(QLatin1String(";;")),
            &lastSettings.selectedFilter
        );
    if (strFilepath.isEmpty())
        return;

    lastSettings.openDir = filepathFrom(strFilepath).parent_path();
    // IMPORTANT
    //     Don't try to deduce format from the selected file filter. The native UI may change the
    //     input filters for some reason(add spaces, locale, ...)
    //     See issue https://github.com/fougue/mayo/issues/357
    const IO::Format format = appModule->ioSystem()->probeFormat(filepathFrom(strFilepath));
    const TaskId taskId = this->taskMgr()->newTask([=](TaskProgress* progress) {
        QElapsedTimer chrono;
        chrono.start();
        const bool okExport =
            appModule->ioSystem()->exportApplicationItems()
                .targetFile(filepathFrom(strFilepath))
                .targetFormat(format)
                .withItems(items)
                .withParameters(appModule->findWriterParameters(format))
                .withMessenger(appModule)
                .withTaskProgress(progress)
            .execute();
        if (okExport)
            appModule->emitInfo(fmt::format(Command::textIdTr("Export time: {}ms"), chrono.elapsed()));
    });
    this->taskMgr()->setTitle(taskId, to_stdString(QFileInfo(strFilepath).fileName()));
    this->taskMgr()->run(taskId);
    ImportExportSettings::save(lastSettings);
}

bool CommandExportSelectedApplicationItems::getEnabledStatus() const
{
    return this->app()->documentCount() != 0
            && this->context()->currentPage() == IAppContext::Page::Documents;
}

CommandCloseCurrentDocument::CommandCloseCurrentDocument(IAppContext* context)
    : Command(context)
{
    auto action = this->createAction();
    action->setText(Command::tr("Close \"%1\""));
    action->setToolTip(action->text());

    action->setShortcut(QKeySequence::StandardKey::Close);

    QObject::connect(
        context, &IAppContext::currentDocumentChanged,
        this, &CommandCloseCurrentDocument::updateActionText
    );
    this->app()->signalDocumentNameChanged.connectSlot([=](const DocumentPtr& doc) {
        if (this->currentDocument() == doc->identifier())
            this->updateActionText(this->currentDocument());
    });

    this->updateActionText(-1);
}

void CommandCloseCurrentDocument::execute()
{
    FileCommandTools::closeDocument(this->context(), this->currentDocument());
}

bool CommandCloseCurrentDocument::getEnabledStatus() const
{
    return this->app()->documentCount() != 0;
}

void CommandCloseCurrentDocument::updateActionText(Document::Identifier docId)
{
    DocumentPtr docPtr = this->app()->findDocumentByIdentifier(docId);
    const QString docName = to_QString(docPtr ? docPtr->name() : std::string{});
    const QString textActionClose =
        docPtr ?
            Command::tr("Close %1").arg(strFilepathQuoted(docName)) :
            Command::tr("Close")
        ;
    this->action()->setText(textActionClose);
    this->action()->setToolTip(textActionClose);
}

CommandCloseAllDocuments::CommandCloseAllDocuments(IAppContext* context)
    : Command(context)
{
    auto action = this->createAction();
    action->setText(Command::tr("Close all"));
    action->setToolTip(Command::tr("Close all documents"));
}

void CommandCloseAllDocuments::execute()
{
    FileCommandTools::closeAllDocuments(this->context());
}

bool CommandCloseAllDocuments::getEnabledStatus() const
{
    return this->app()->documentCount() != 0;
}

CommandCloseAllDocumentsExceptCurrent::CommandCloseAllDocumentsExceptCurrent(IAppContext* context)
    : Command(context)
{
    auto action = this->createAction();
    action->setText(Command::tr("Close all except current"));
    action->setToolTip(Command::tr("Close all except current document"));

    QObject::connect(
        context, &IAppContext::currentDocumentChanged,
        this, &CommandCloseAllDocumentsExceptCurrent::updateActionText
    );
    this->app()->signalDocumentNameChanged.connectSlot([=](const DocumentPtr& doc) {
        if (this->currentDocument() == doc->identifier())
            this->updateActionText(this->currentDocument());
    });

    this->updateActionText(-1);
}

void CommandCloseAllDocumentsExceptCurrent::execute()
{
    GuiDocument* currentGuiDoc = this->currentGuiDocument();
    std::vector<GuiDocument*> vecGuiDoc;
    for (GuiDocument* guiDoc : this->guiApp()->guiDocuments())
        vecGuiDoc.push_back(guiDoc);

    for (const GuiDocument* guiDoc : vecGuiDoc) {
        if (guiDoc != currentGuiDoc)
            FileCommandTools::closeDocument(this->context(), guiDoc->document()->identifier());
    }
}

bool CommandCloseAllDocumentsExceptCurrent::getEnabledStatus() const
{
    return this->app()->documentCount() != 0;
}

void CommandCloseAllDocumentsExceptCurrent::updateActionText(Document::Identifier docId)
{
    DocumentPtr docPtr = this->app()->findDocumentByIdentifier(docId);
    const QString docName = to_QString(docPtr ? docPtr->name() : std::string{});
    const QString textActionClose =
        docPtr ?
            Command::tr("Close all except %1").arg(strFilepathQuoted(docName)) :
            Command::tr("Close all except current")
        ;
    this->action()->setText(textActionClose);
}

CommandQuitApplication::CommandQuitApplication(IAppContext* context)
    : Command(context)
{
    auto action = this->createAction();
    action->setMenuRole(QAction::QuitRole);
    action->setText(Command::tr("Quit"));
    action->setShortcut(QKeySequence::StandardKey::Quit);
}

void CommandQuitApplication::execute()
{
    FileCommandTools::closeAllDocuments(this->context());
    QApplication::quit();
}

} // namespace Vexo
