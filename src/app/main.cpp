/****************************************************************************
** Copyright (c) 2016, Fougue SAS <https://www.fougue.pro>
** SPDX-License-Identifier: BSD-2-Clause
****************************************************************************/

#include "../base/application.h"
#include "../base/io_system.h"
#include "../base/settings.h"
#include "../io_assimp/io_assimp.h"
#include "../io_dxf/io_dxf.h"
#include "../io_gmio/io_gmio.h"
#include "../io_image/io_image.h"
#include "../io_occ/io_occ.h"
#include "../io_off/io_off_reader.h"
#include "../io_sldprt/io_sldprt_reader.h"
#include "../io_off/io_off_writer.h"
#include "../io_ply/io_ply_reader.h"
#include "../io_ply/io_ply_writer.h"
#include "../graphics/graphics_mesh_object_driver.h"
#include "../graphics/graphics_point_cloud_object_driver.h"
#include "../graphics/graphics_shape_object_driver.h"
#include "../gui/gui_application.h"
#include "../qtbackend/qt_app_translator.h"
#include "../qtbackend/qt_signal_thread_helper.h"
#include "../qtbackend/qsettings_storage.h"
#include "../qtcommon/filepath_conv.h"
#include "../qtcommon/log_message_handler.h"
#include "app_module.h"
#include "commands_help.h"
#include "document_tree_node_properties_providers.h"
#include "mainwindow.h"
#include "qtgui_utils.h"
#include "qtopengl_utils.h"
#include "recent_thumbnail_refresher.h"
#include "theme.h"
#include "widget_model_tree.h"
#include "widget_model_tree_builder_mesh.h"
#include "widget_model_tree_builder_xde.h"
#include "widget_occ_view.h"
#include <common/vexo_version.h>

#include <QtCore/QtDebug>
#include <QtCore/QCommandLineParser>
#include <QtCore/QDir>
#include <QtCore/QSettings>
#include <QtCore/QStandardPaths>
#include <QtCore/QTimer>
#include <QtCore/QTranslator>
#include <QtCore/QVersionNumber>
#include <QtGui/QOffscreenSurface>
#include <QtGui/QOpenGLContext>
#include <QtGui/QOpenGLFunctions>
#ifdef VEXO_USE_EGL
#  include <EGL/egl.h>
#endif
#include <QtGui/QPixmap>
#include <QtWidgets/QApplication>
#include "smooth_scroll.h"
#ifdef Q_OS_MACOS
#include <QFileOpenEvent>
#include <QPointer>
#endif
#include <QIcon>
#include <QPointer>
#include <V3d_View.hxx>
#include <QtWidgets/QDialog>
#include <QtCore/QEvent>
#ifdef Q_OS_WIN
#include <qt_windows.h>
extern "C" __declspec(dllimport) HRESULT WINAPI DwmSetWindowAttribute(HWND,DWORD,LPCVOID,DWORD);
#pragma comment(lib, "dwmapi.lib")
#endif

#include <fmt/format.h>
#include <gsl/util>
#include <cstdlib>
#include <memory>

namespace Vexo {

// Declared in graphics/graphics_create_driver.cpp
void setFunctionCreateGraphicsDriver(std::function<OccHandle<Graphic3d_GraphicDriver>()> fn);

// Provides an i18n context for the current file(main.cpp)
class Main {
    VEXO_DECLARE_TEXT_ID_FUNCTIONS(Vexo::Main)
    Q_DECLARE_TR_FUNCTIONS(Vexo::Main)
};

namespace {

// Stores arguments(options) passed at command line
struct CommandLineArguments {
    QString themeName;
    FilePath filepathSettings;
    FilePath filepathLog;
    bool includeDebugLogs = true;
    std::vector<FilePath> listFilepathToOpen;
    bool showSystemInformation = false;
};

QString systemThemeKey()
{
#ifdef Q_OS_WIN
    // AppsUseLightTheme is 0 for dark and 1 for light.
    const QSettings personalization(
        QStringLiteral("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize"),
        QSettings::NativeFormat
    );
    return personalization.value("AppsUseLightTheme", 1).toInt() != 0 ? "light" : "dark";
#else
    static const QPalette palette = QApplication::palette();
    return palette.window().color().lightness() < palette.windowText().color().lightness()
            ? "dark" : "light";
#endif
}

} // namespace

// Parses command line and process Qt builtin options(basically --version and --help)
static CommandLineArguments processCommandLine()
{
    CommandLineArguments args;

    // Configure command-line parser
    QCommandLineParser cmdParser;
    cmdParser.setApplicationDescription(
        Main::tr("Vexo the opensource 3D CAD viewer and converter")
    );
    cmdParser.addHelpOption();
    cmdParser.addVersionOption();

    const QCommandLineOption cmdOptionTheme(
        QStringList{ "t", "theme" },
        Main::tr("Theme for the UI (dark|light|classic|followSystem)"),
        Main::tr("name")
    );
    cmdParser.addOption(cmdOptionTheme);

    const QCommandLineOption cmdFileSettings(
        QStringList{ "s", "settings" },
        Main::tr("Settings file(INI format) to load at startup"),
        Main::tr("filepath")
    );
    cmdParser.addOption(cmdFileSettings);

    const QCommandLineOption cmdFileLog(
        QStringList{ "log-file" },
        Main::tr("Writes log messages into output file"),
        Main::tr("filepath")
    );
    cmdParser.addOption(cmdFileLog);

    const QCommandLineOption cmdDebugLogs(
        QStringList{ "debug-logs" },
        Main::tr("Don't filter out debug log messages in release build")
    );
    cmdParser.addOption(cmdDebugLogs);

    const QCommandLineOption cmdSysInfo(
        QStringList{ "system-info" },
        Main::tr("Show detailed system information and quit")
    );
    cmdParser.addOption(cmdSysInfo);
    const QCommandLineOption fastStep("fast-step", Main::tr("Open STEP without colors or layers for faster inspection"));
    cmdParser.addOption(fastStep);
    const QCommandLineOption noStepLayers("step-no-layers",
        Main::tr("Skip STEP layers and their visibility rules, keeping part and face colors"));
    cmdParser.addOption(noStepLayers);

    cmdParser.addPositionalArgument(
        Main::tr("files"),
        Main::tr("Files to open at startup, optionally"),
        Main::tr("[files...]")
    );

    cmdParser.process(QCoreApplication::arguments());
    if (cmdParser.isSet(fastStep))
        qputenv("VEXO_FAST_STEP", "1");
    if (cmdParser.isSet(noStepLayers))
        qputenv("VEXO_STEP_NO_LAYERS", "1");

    // Retrieve arguments
    if (cmdParser.isSet(cmdOptionTheme))
        args.themeName = cmdParser.value(cmdOptionTheme);

    if (cmdParser.isSet(cmdFileSettings))
        args.filepathSettings = filepathFrom(cmdParser.value(cmdFileSettings));

    if (cmdParser.isSet(cmdFileLog))
        args.filepathLog = filepathFrom(cmdParser.value(cmdFileLog));

    for (const QString& posArg : cmdParser.positionalArguments())
        args.listFilepathToOpen.push_back(filepathFrom(QFileInfo(posArg).absoluteFilePath()));

#ifdef NDEBUG
    // By default this will exclude debug logs in release build
    args.includeDebugLogs = cmdParser.isSet(cmdDebugLogs);
#endif
    args.showSystemInformation = cmdParser.isSet(cmdSysInfo);

    return args;
}

static std::unique_ptr<Theme> globalTheme;

// Declared in theme.h
Theme* vexoTheme()
{
    return globalTheme.get();
}

// Set OpenCascade environment variables defined in a settings file(INI format)
static void initOpenCascadeEnvironment()
{
    const QString embedded = QStringLiteral(":/opencascade.conf");
    const QString strSettingsFilepath = QFileInfo::exists(embedded)
            ? embedded : QCoreApplication::applicationDirPath() + "/opencascade.conf";
    if (!QFileInfo::exists(strSettingsFilepath)) {
        qDebug().noquote() << Main::tr("OpenCascade settings file doesn't exist or is not readable [path=%1]")
                              .arg(strSettingsFilepath);
        return;
    }

    const QSettings occSettings(strSettingsFilepath, QSettings::IniFormat);
    if (occSettings.status() != QSettings::NoError) {
        qDebug().noquote() << Main::tr("OpenCascade settings file could not be loaded with QSettings [path=%1]")
                              .arg(strSettingsFilepath);
        return;
    }

    // Process options
    for (const char* varName : Application::envOpenCascadeOptions()) {
        const QLatin1String qVarName(varName);
        if (occSettings.contains(qVarName)) {
            const QString strValue = occSettings.value(qVarName).toString();
            qputenv(varName, strValue.toUtf8());
            qDebug().noquote() << QString("%1 = %2").arg(qVarName).arg(strValue);
        }
    }

    // Process paths
    for (const char* varName : Application::envOpenCascadePaths()) {
        const QLatin1String qVarName(varName);
        if (occSettings.contains(qVarName)) {
            QString strPath = occSettings.value(qVarName).toString();
            if (QFileInfo(strPath).isRelative())
                strPath = QCoreApplication::applicationDirPath() + QDir::separator() + strPath;

            strPath = QDir::toNativeSeparators(strPath);
            qputenv(varName, strPath.toUtf8());
            qDebug().noquote() << QString("%1 = %2").arg(qVarName).arg(strPath);
        }
    }
}

// Helper to query the OpenGL version string
static std::string queryGlVersionString()
{
    QOpenGLContext glContext;
    if (!glContext.create())
        return {};

    QOffscreenSurface surface;
    surface.setFormat(glContext.format());
    surface.create();
    if (!glContext.makeCurrent(&surface))
        return {};
#ifdef VEXO_USE_EGL
    if (eglGetCurrentContext() == EGL_NO_CONTEXT)
        return {};
#endif

    auto glVersion = glContext.functions()->glGetString(GL_VERSION);
    if (!glVersion)
        return {};

    return reinterpret_cast<const char*>(glVersion);
}

static bool initOccView()
{
    // Use QOpenGLWidget if possible
    const auto& propForceOpenGlFallbackWidget = AppModule::get()->properties()->forceOpenGlFallbackWidget;
    AppModule::get()->settings()->loadProperty(&propForceOpenGlFallbackWidget);
    bool hasQGuiApplication = qobject_cast<QGuiApplication*>(QCoreApplication::instance());
#ifdef VEXO_BENCHMARK
    if (qEnvironmentVariableIsSet("VEXO_BENCH_LOG"))
        hasQGuiApplication = false;
#endif
    if (!propForceOpenGlFallbackWidget && hasQGuiApplication) { // QOpenGL requires QGuiApplication
        const QString strGlVersion = QString::fromStdString(queryGlVersionString());
        const QVersionNumber glVersion = QVersionNumber::fromString(strGlVersion);
        if (!glVersion.isNull() && glVersion.majorVersion() >= 2) { // Requires at least OpenGL version >= 2.0
            setFunctionCreateGraphicsDriver(&QOpenGLWidgetOccView::createCompatibleGraphicsDriver);
            IWidgetOccView::setCreator(&QOpenGLWidgetOccView::create);
            return true;
        }
        else {
            qWarning() << "No compatible Qt OpenGL context, using the fallback viewport";
        }
    }
    return false;
}

static void initGui(GuiApplication* guiApp)
{
    // Register Graphics entity drivers
    guiApp->addGraphicsObjectDriver(makeOccHandle<GraphicsShapeObjectDriver>());
    guiApp->addGraphicsObjectDriver(makeOccHandle<GraphicsMeshObjectDriver>());
    guiApp->addGraphicsObjectDriver(makeOccHandle<GraphicsPointCloudObjectDriver>());
}

// Initializes and runs Vexo application
static int runApp(QCoreApplication* qtApp)
{
#ifdef Q_OS_MACOS
    // Finder may deliver documents before the main window is ready.
    struct FinderEvents : QObject {
        QPointer<MainWindow> window;
        std::vector<FilePath> pending;
        bool eventFilter(QObject*, QEvent* event) override {
            if (event->type() != QEvent::FileOpen)
                return false;
            const auto path = static_cast<QFileOpenEvent*>(event)->file();
            if (path.isEmpty())
                return false;
            pending.push_back(filepathFrom(path));
            if (window)
                flush();
            return true;
        }
        void flush() {
            if (!pending.empty()) {
                std::vector<FilePath> files;
                files.swap(pending);
                window->openDocumentsFromList(files);
            }
        }
    } finder;
    qtApp->installEventFilter(&finder);
#endif
    const CommandLineArguments args = processCommandLine();

    // Helper function: print critical message and exit application with code failure
    auto fnCriticalExit = [](const QString& msg) {
        qCritical().noquote() << msg;
        std::exit(EXIT_FAILURE);
    };

    // Helper function: load application settings from INI file(if provided) otherwise use the
    // application regular storage(eg registry on Windows)
    auto fnLoadAppSettings = [&](Settings* appSettings) {
        if (args.filepathSettings.empty()) {
            appSettings->load();
        }
        else {
            const QString strFilepathSettings = filepathTo<QString>(args.filepathSettings);
            if (!filepathIsRegularFile(args.filepathSettings))
                fnCriticalExit(Main::tr("Failed to load application settings file [path=%1]").arg(strFilepathSettings));

            QSettingsStorage fileSettings(strFilepathSettings, QSettings::IniFormat);
            appSettings->loadFrom(fileSettings, &AppModule::excludeSettingPredicate);
        }
    };

    // Signals
    setGlobalSignalThreadHelper(std::make_unique<QtSignalThreadHelper>());

    // Message logging
    LogMessageHandler::instance().enableDebugLogs(args.includeDebugLogs);
    LogMessageHandler::instance().setOutputFilePath(args.filepathLog);

    // Initialize AppModule
    auto appModule = AppModule::get();
    appModule->settings()->setStorage(std::make_unique<QSettingsStorage>());
    appModule->addLibraryInfo(
        IO::AssimpLib::strName(), IO::AssimpLib::strVersion(), IO::AssimpLib::strVersionDetails()
    );
    appModule->addLibraryInfo(
        IO::GmioLib::strName(), IO::GmioLib::strVersion(), IO::GmioLib::strVersionDetails()
    );

    {
        // Load translation files
        auto fnLoadQmFile = [=](const QString& qmFilePath) {
            auto translator = new QTranslator(qtApp);
            if (translator->load(qmFilePath))
                qtApp->installTranslator(translator);
            else
                qWarning() << Main::tr("Failed to load translation file [path=%1]").arg(qmFilePath);
        };
        const QString appLangCode = appModule->languageCode();
        fnLoadQmFile(QString(":/i18n/vexo_%1.qm").arg(appLangCode));
        fnLoadQmFile(QString(":/i18n/qtbase_%1.qm").arg(appLangCode));
    }

    // Initialize Base application
    auto app = appModule->application();
    TextId::addTranslatorFunction(&qtAppTranslate); // Set Qt i18n backend
#ifdef VEXO_OS_WINDOWS
    initOpenCascadeEnvironment();
#endif

    // Initialize Gui application
    auto guiApp = std::make_unique<GuiApplication>(app);
    const bool usesOpenGLWidget = initOccView();
    initGui(guiApp.get());

    // Register providers to query document tree node properties
    appModule->addPropertiesProvider(std::make_unique<XCaf_DocumentTreeNodePropertiesProvider>());
    appModule->addPropertiesProvider(std::make_unique<Mesh_DocumentTreeNodePropertiesProvider>());
    appModule->addPropertiesProvider(std::make_unique<PointCloud_DocumentTreeNodePropertiesProvider>());

    // Register I/O objects
    IO::System* ioSystem = appModule->ioSystem();
    ioSystem->addFactoryReader(std::make_unique<IO::DxfFactoryReader>());
    ioSystem->addFactoryReader(std::make_unique<IO::OccFactoryReader>());
    ioSystem->addFactoryReader(std::make_unique<IO::OffFactoryReader>());
    ioSystem->addFactoryReader(std::make_unique<IO::SldprtFactoryReader>());
    ioSystem->addFactoryReader(std::make_unique<IO::SldasmFactoryReader>());
    ioSystem->addFactoryReader(std::make_unique<IO::PlyFactoryReader>());
    ioSystem->addFactoryReader(IO::AssimpFactoryReader::create());
    ioSystem->addFactoryWriter(std::make_unique<IO::OccFactoryWriter>());
    ioSystem->addFactoryWriter(std::make_unique<IO::OffFactoryWriter>());
    ioSystem->addFactoryWriter(std::make_unique<IO::PlyFactoryWriter>());
    ioSystem->addFactoryWriter(IO::GmioFactoryWriter::create());
    ioSystem->addFactoryWriter(std::make_unique<IO::ImageFactoryWriter>(guiApp.get()));
    IO::addPredefinedFormatProbes(ioSystem);
    appModule->properties()->IO_bindParameters(ioSystem);
    appModule->properties()->retranslate();

    // Process CLI
    if (args.showSystemInformation) {
        CommandSystemInformation cmdSysInfo(nullptr);
        cmdSysInfo.execute();
        return qtApp->exec();
    }

    // Register WidgetModelTreeBuilter prototypes
    WidgetModelTree::addPrototypeBuilder(std::make_unique<WidgetModelTreeBuilder_Mesh>());
    WidgetModelTree::addPrototypeBuilder(std::make_unique<WidgetModelTreeBuilder_Xde>());

    // The command line overrides the persisted setting without changing it.
    QString themeName = args.themeName;
    if (themeName.isEmpty()) {
        auto settings = appModule->settings();
        auto& theme = appModule->properties()->theme;
        if (args.filepathSettings.empty()) {
            settings->loadProperty(&theme);
        }
        else {
            QSettingsStorage file(filepathTo<QString>(args.filepathSettings), QSettings::IniFormat);
            settings->loadPropertyFrom(file, settings->findProperty(&theme));
        }
        const auto name = theme.valueName();
        themeName = QString::fromUtf8(name.data(), int(name.size()));
    }
#ifndef Q_OS_WIN
    systemThemeKey(); // Capture the native palette before installing a custom one.
#endif
    if (themeName == "followSystem" || themeName == "system")
        themeName = systemThemeKey();

#ifdef Q_OS_WIN
    // Each Qt dialog has its own native title bar, including import errors.
    class CaptionFilter final : public QObject {
    public:
        explicit CaptionFilter(bool dark) : m_dark(dark) {}

        void setDark(bool dark)
        {
            m_dark = dark;
            for (auto window : QApplication::topLevelWidgets()) {
                if (window->isVisible())
                    updateCaption(window);
            }
        }

        bool eventFilter(QObject* object, QEvent* event) override
        {
            if (event->type() == QEvent::Show)
                updateCaption(qobject_cast<QWidget*>(object));
            return false;
        }

    private:
        void updateCaption(QWidget* window)
        {
            if (!window || !window->isWindow() ||
                (window->windowType() != Qt::Window && !qobject_cast<QDialog*>(window)))
                return;
            const BOOL dark = m_dark ? TRUE : FALSE;
            constexpr DWORD immersiveDarkMode = 20;
            DwmSetWindowAttribute(reinterpret_cast<HWND>(window->winId()),
                                  immersiveDarkMode, &dark, sizeof(dark));
        }

        bool m_dark = false;
    };
    const bool isStudioTheme = themeName == "dark" || themeName == "light";
    CaptionFilter captionFilter(themeName == "dark");
    if (isStudioTheme)
        qtApp->installEventFilter(&captionFilter);
#endif
    globalTheme.reset(createTheme(themeName));
    if (!globalTheme)
        fnCriticalExit(Main::tr("Failed to load theme '%1'").arg(themeName));

    vexoTheme()->setup();
    const auto updateBackground = [&] {
        const QColor bkgGradientStart = vexoTheme()->color(Theme::Color::View3d_BackgroundGradientStart);
        const QColor bkgGradientEnd = vexoTheme()->color(Theme::Color::View3d_BackgroundGradientEnd);
        GuiDocument::setDefaultGradientBackground({
            QtGuiUtils::toPreferredColorSpace(bkgGradientStart),
            QtGuiUtils::toPreferredColorSpace(bkgGradientEnd),
            Aspect_GFM_VER
        });

        const auto& bg = GuiDocument::defaultGradientBackground();
        // Let the next Qt paint redraw visible views once. Hidden documents
        // pick up the new background when their tab becomes visible.
        for (auto doc : guiApp->guiDocuments())
            doc->v3dView()->SetBgGradientColors(bg.color1, bg.color2, bg.fillStyle, false);
    };
    updateBackground();

    // Create MainWindow
    MainWindow mainWindow(guiApp.get());
    // Qt 6.4+ can recreate a visible native window when its first QOpenGLWidget
    // is added. Select the OpenGL surface before restoring or showing the window.
    if (usesOpenGLWidget && QT_VERSION >= QT_VERSION_CHECK(6, 4, 0)) {
        auto surfaceHint = new QOpenGLWidget(&mainWindow);
        surfaceHint->hide();
    }
    mainWindow.setWindowTitle(QCoreApplication::applicationName());
    appModule->signalMessage.connectSlot(&MainWindow::showMessage, &mainWindow);

    appModule->settings()->loadProperty(&appModule->properties()->appUiState);
    mainWindow.restoreUiState(appModule->properties()->appUiState);
    mainWindow.addOnCloseCallback([&]{
        AppUiState state = appModule->properties()->appUiState;
        mainWindow.saveUiState(state);
        appModule->properties()->appUiState.setValue(state);
    });

#ifdef VEXO_BENCHMARK
    if (qEnvironmentVariableIsSet("VEXO_BENCH_LOG")) mainWindow.resize(1280,800);
#endif
    mainWindow.show();
#ifdef Q_OS_MACOS
    finder.window = &mainWindow;
    finder.flush();
#endif
    appModule->settings()->resetAll();
    fnLoadAppSettings(appModule->settings());
    // Defer style changes until the settings editor has finished handling input.
    std::unique_ptr<Theme> inactiveTheme;
    QTimer themeTimer;
    themeTimer.setSingleShot(true);
    QObject::connect(&themeTimer, &QTimer::timeout, &mainWindow, [&] {
        const auto name = appModule->properties()->theme.valueName();
        QString key = QString::fromUtf8(name.data(), int(name.size()));
        if (key == "followSystem")
            key = systemThemeKey();
        if (key == themeName)
            return;

        // Settings expose only two resolved Studio themes.
        if (!inactiveTheme)
            inactiveTheme.reset(createTheme(key));
        if (!inactiveTheme)
            return;
        themeName = key;
        globalTheme.swap(inactiveTheme);
        globalTheme->setup();
        globalTheme->refreshIconsFrom(*inactiveTheme);
        mainWindow.refreshSelectionStyles();
        updateBackground();
#ifdef Q_OS_WIN
        captionFilter.setDark(key == "dark");
#endif
        for (auto window : QApplication::topLevelWidgets()) {
            if (window->isVisible())
                window->update();
        }
    });
    if (args.themeName.isEmpty()) {
        appModule->settings()->signalPropertyChanged.connectSlot(
            [timer = QPointer<QTimer>(&themeTimer), theme = &appModule->properties()->theme](const Property* prop) {
                if (timer && prop == theme)
                    timer->start(0);
            });
    }

    RecentThumbnailRefresher recentThumbnailRefresher;
    QTimer::singleShot(0, &recentThumbnailRefresher, [&] {
        if (!args.listFilepathToOpen.empty())
            mainWindow.openDocumentsFromList(args.listFilepathToOpen);
        recentThumbnailRefresher.start();
        // Rasterize the other appearance once, outside the switch itself.
        if (args.themeName.isEmpty() && !inactiveTheme) {
            inactiveTheme.reset(createTheme(globalTheme->isDark() ? "light" : "dark"));
            inactiveTheme->prepareIcons();
            inactiveTheme->prepareInterfaceIconsFrom(*globalTheme);
        }
    });
    try {
        const int code = qtApp->exec();
        appModule->settings()->save();
        return code;
    }
    catch (const std::exception& err) {
        fnCriticalExit(err.what());
    }
    catch (const Standard_Failure& err) {
        fnCriticalExit(Main::tr("[%1] %2").arg(err.DynamicType()->Name(), err.GetMessageString()));
    }
    catch (...) {
        fnCriticalExit(Main::tr("Unknown exception"));
    }

    return EXIT_FAILURE;
}

} // namespace Vexo

int runThumbnailWorker(int argc, char* argv[]);

int main(int argc, char* argv[])
{
    if (argc > 1 && qstrcmp(argv[1], "--thumbnail") == 0)
        return runThumbnailWorker(argc, argv);

    qInstallMessageHandler(&Vexo::LogMessageHandler::qtHandler);

    Vexo::QtOpenGlUtils::platformSetup(argc, argv);

    QCoreApplication::setOrganizationName("Fougue");
    QCoreApplication::setOrganizationDomain("www.fougue.pro");
    QCoreApplication::setApplicationName("Vexo");
    QCoreApplication::setApplicationVersion(QString::fromUtf8(Vexo::strVersion));
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    QCoreApplication::setAttribute(Qt::AA_DisableWindowContextHelpButton);
#endif
    QApplication app(argc, argv);
#ifdef Q_OS_LINUX
    if (!QStandardPaths::locate(QStandardPaths::ApplicationsLocation, QStringLiteral("vexo.desktop")).isEmpty())
        app.setDesktopFileName(QStringLiteral("vexo"));
#endif
    Vexo::installSmoothScrolling(&app);
    QIcon icon;
    for (int size : {16, 24, 32, 64, 128, 256})
        icon.addFile(QStringLiteral(":/images/appicon_%1.png").arg(size));
    app.setWindowIcon(icon);

    QSettings settings;
    settings.setFallbacksEnabled(false);
    if (settings.allKeys().isEmpty()) {
        QSettings legacy(QCoreApplication::organizationName(), QStringLiteral("Mayo"));
        legacy.setFallbacksEnabled(false);
        for (const QString& key : legacy.allKeys())
            settings.setValue(key, legacy.value(key));
    }
    if (!settings.contains("application/language"))
        settings.setValue("application/language", QStringLiteral("zh"));
    settings.sync();

    // Run Vexo application GUI
    return Vexo::runApp(&app);
}
