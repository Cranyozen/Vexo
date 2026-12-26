/****************************************************************************
** Copyright (c) 2016, Fougue SAS <https://www.fougue.pro>
** SPDX-License-Identifier: BSD-2-Clause
****************************************************************************/

#include "test_theme.h"
#include "../src/base/application.h"
#include "../src/base/document.h"
#include "../src/graphics/graphics_scene.h"
#include "../src/io_image/io_image.h"
#include <AIS_Shape.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <OpenGl_GraphicDriver.hxx>

#include "../src/app/app_module.h"
#include "../src/app/theme.h"
#ifdef VEXO_USE_EGL
#  include "../src/app/qtopengl_utils.h"
#  include "../src/app/widget_occ_view.h"
#  include "../src/app/widget_occ_view_controller.h"
#  include <EGL/egl.h>
#  include <QtWidgets/QStackedWidget>
#endif
#include "../src/app/recent_thumbnail_refresher.h"
#include "../src/qtcommon/filepath_conv.h"
#include <gsl/util>
#include "../src/qtbackend/qsettings_storage.h"

#include <QtCore/QTemporaryDir>
#include <QtCore/QProcess>
#include <QtGui/QImage>
#include <QtGui/QPainter>
#include <QtWidgets/QApplication>
#include <Aspect_GraphicDeviceDefinitionError.hxx>
#include <QAction>
#include <QElapsedTimer>
#include <QtWidgets/QComboBox>
#include <QtWidgets/QAbstractItemView>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QSpinBox>
#include <QtWidgets/QTabBar>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QStyle>

#include <memory>
#include <optional>
#include <vector>

namespace Vexo {

namespace {

std::unique_ptr<Theme> g_activeTheme;

QString toQString(std::string_view text)
{
    return QString::fromUtf8(text.data(), int(text.size()));
}

} // namespace

Theme* vexoTheme()
{
    return g_activeTheme.get();
}

void TestTheme::initTestCase()
{
    int argc = 0;
#ifdef VEXO_USE_EGL
    QtOpenGlUtils::platformSetup(argc, nullptr);
#endif
    m_app = new QApplication(argc, nullptr);
}

void TestTheme::cleanupTestCase()
{
    g_activeTheme.reset();
    delete m_app;
    m_app = nullptr;
}

void TestTheme::AppearanceSettings_test()
{
    auto* settings = AppModule::get()->settings();
    auto& theme = AppModule::get()->properties()->theme;
    QVERIFY(settings != nullptr);
    QVERIFY(theme.enumeration().contains("dark"));
    QVERIFY(theme.enumeration().contains("light"));
    QVERIFY(theme.enumeration().contains("followSystem"));
    QCOMPARE(toQString(theme.valueName()), QString("dark"));

    // Saving and loading go through the regular settings path so the option
    // also works from exported INI files, not only from the Options dialog.
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QSettingsStorage storage(dir.filePath("theme.ini"), QSettings::IniFormat);
    QVERIFY(theme.setValueByName("light"));
    QCOMPARE(toQString(theme.valueName()), QString("light"));
    settings->saveAs(&storage);
    storage.sync();
    QCOMPARE(storage.get().value("application/theme").toString(), QString("light"));

    QVERIFY(theme.setValueByName("dark"));
    settings->loadPropertyFrom(storage, settings->findProperty(&theme));
    QCOMPARE(toQString(theme.valueName()), QString("light"));

    QVERIFY(theme.setValueByName("followSystem"));
    QCOMPARE(toQString(theme.valueName()), QString("followSystem"));
    QVERIFY(theme.setValueByName("dark"));
    QCOMPARE(toQString(theme.valueName()), QString("dark"));
}

void TestTheme::SwitchTheme_test()
{
    g_activeTheme.reset(createTheme("light"));
    g_activeTheme->setup();
    QPushButton button;
    QAction action(&button);
    button.addAction(&action);
    const QString path = QStringLiteral(":/images/menu/edit-options.svg");
    action.setIcon(g_activeTheme->interfaceIcon(path, true));
    button.setIcon(g_activeTheme->icon(Theme::Icon::Reload));
    QVERIFY(!action.icon().isNull());
    QVERIFY(!button.icon().isNull());
    const auto fileIcon = liveThemeIcon(Theme::Icon::File);
    QWidget panel;
    for (int i = 0; i < 80; ++i) {
        new QComboBox(&panel);
        new QSpinBox(&panel);
        new QLineEdit(&panel);
    }
    panel.ensurePolished();
    QElapsedTimer timer;
    for (const auto key : { "dark", "light", "dark", "light" }) {
        timer.start();
        auto previous = std::move(g_activeTheme);
        g_activeTheme.reset(createTheme(key));
        g_activeTheme->setup();
        const auto setupMs = timer.restart();
        g_activeTheme->refreshIconsFrom(*previous);
        qInfo() << key << "setup ms" << setupMs << "icons ms" << timer.elapsed();
        QCOMPARE(action.icon().cacheKey(), g_activeTheme->interfaceIcon(path, true).cacheKey());
        QCOMPARE(fileIcon.pixmap(16, 16).toImage(), g_activeTheme->icon(Theme::Icon::File).pixmap(16, 16).toImage());
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
        for (qreal dpr : { 1.25, 1.5, 2.0 }) {
            QCOMPARE(fileIcon.pixmap(QSize(16, 16), dpr).toImage(),
                     g_activeTheme->icon(Theme::Icon::File).pixmap(QSize(16, 16), dpr).toImage());
        }
#endif
        QCOMPARE(button.icon().cacheKey(), g_activeTheme->icon(Theme::Icon::Reload).cacheKey());
        QCOMPARE(qApp->palette().window().color().lightness() < 128, g_activeTheme->isDark());
        QCOMPARE(g_activeTheme->color(Theme::Color::Graphic3d_AspectFillArea),
                 QColor(g_activeTheme->isDark() ? "#89bffa" : "#9ed2ff"));
    }
}

void TestTheme::LightTheme_test()
{
    const auto layoutSizes = [] {
        QComboBox combo;
        combo.addItems({ "Dark", "Light", "Follow system" });
        QTabBar tabs;
        tabs.setObjectName("documentTabs");
        tabs.addTab("Model.step");
        QPushButton button("Open");
        button.setObjectName("openModel");
        QLineEdit search;
        search.setObjectName("recentSearch");
        QSpinBox number;
        return QList<QSize>{combo.sizeHint(), tabs.sizeHint(), button.sizeHint(),
                            search.sizeHint(), number.sizeHint()};
    };
    g_activeTheme.reset(createTheme("dark"));
    g_activeTheme->setup();
    const auto darkSizes = layoutSizes();
    std::unique_ptr<Theme> invalid(createTheme("not-a-theme"));
    QVERIFY(invalid == nullptr);
    g_activeTheme.reset(createTheme("light"));
    Theme* theme = g_activeTheme.get();
    QVERIFY(theme != nullptr);
    QVERIFY(!theme->isDark());
    QCOMPARE(theme->color(Theme::Color::HomeCard_Title), QColor("#172b3c"));
    QCOMPARE(theme->color(Theme::Color::HomeCard_Background), QColor("#ffffff"));
    QCOMPARE(theme->color(Theme::Color::Panel_Border), QColor("#d7e2eb"));
    QCOMPARE(theme->color(Theme::Color::Graphic3d_AspectFillArea), QColor("#9ed2ff"));
    theme->setup();
    QCOMPARE(layoutSizes(), darkSizes);

    QCOMPARE(qApp->palette().color(QPalette::Window), QColor("#f3f6fa"));
    QCOMPARE(qApp->palette().color(QPalette::Base), QColor("#ffffff"));
    QCOMPARE(qApp->palette().color(QPalette::Highlight), QColor("#2563eb"));
    QVERIFY(qApp->palette().color(QPalette::Window).lightness() > 220);
    QVERIFY(qApp->styleSheet().contains("Studio light"));
    QVERIFY(qApp->styleSheet().contains("#openModel"));
    QVERIFY(qApp->styleSheet().contains("#dbeafe"));
    QVERIFY(qApp->styleSheet().contains("themes/light/checked.svg"));

    QComboBox combo;
    combo.addItems({ "Dark", "Light", "Follow system" });
    combo.setCurrentIndex(1);
    combo.ensurePolished();
    QCOMPARE(combo.style()->styleHint(QStyle::SH_ComboBox_Popup, nullptr, &combo), 0);
    combo.resize(250, combo.sizeHint().height());
    combo.move(80, 80);
    combo.show();
    combo.showPopup();
    auto* list = combo.view();
    auto* popup = list->window();
    QTRY_VERIFY(popup->isVisible());
    QVERIFY(popup->mapToGlobal(QPoint()).y() >= combo.mapToGlobal(QPoint(0, combo.height() - 1)).y());
    const auto first = list->visualRect(combo.model()->index(0, 0));
    const auto selected = list->visualRect(combo.model()->index(1, 0));
    QCOMPARE(first.left(), selected.left());
    QCOMPARE(first.height(), selected.height());
    QVERIFY(list->viewport()->rect().contains(list->visualRect(combo.model()->index(2, 0))));
    if (qEnvironmentVariableIsSet("VEXO_TEST_POPUP_IMAGE"))
        popup->grab().save(qEnvironmentVariable("VEXO_TEST_POPUP_IMAGE"));
    combo.hidePopup();
    combo.hide();

    // Light surfaces need dark ink for the monochrome menu artwork.
    const QIcon menuIcon = theme->interfaceIcon(":/images/menu/open-docs.svg");
    QVERIFY(!menuIcon.isNull());
    const QPixmap menuPixmap = menuIcon.pixmap(24, 24);
    QVERIFY(!menuPixmap.isNull());
    const QImage menuImage = menuPixmap.toImage();
    bool hasDarkInk = false;
    for (int y = 0; y < menuImage.height() && !hasDarkInk; ++y) {
        for (int x = 0; x < menuImage.width(); ++x) {
            const QColor pixel = menuImage.pixelColor(x, y);
            if (pixel.alpha() > 128 && pixel.red() < 130 && pixel.green() < 150) {
                hasDarkInk = true;
                break;
            }
        }
    }
    QVERIFY(hasDarkInk);

    // Card artwork is drawn by the UI behind transparent thumbnails.
    QVERIFY(!QPixmap(":/images/preview/background-light.svg").isNull());
    QVERIFY(!QPixmap(":/images/preview/background-dark.svg").isNull());

}

void TestTheme::RefreshSelectionHighlight_test()
{
    // Selection owners belong to the AIS context and need no native window.
    std::optional<GraphicsScene> storage;
    try {
        storage.emplace();
    }
    catch (const Aspect_GraphicDeviceDefinitionError& error) {
        QSKIP(error.GetMessageString());
    }
    auto& scene = *storage;
    scene.refreshSelectionHighlight();
    QCOMPARE(scene.selectedCount(), 0);
    auto first = makeOccHandle<AIS_Shape>(BRepPrimAPI_MakeBox(1, 1, 1).Shape());
    auto second = makeOccHandle<AIS_Shape>(BRepPrimAPI_MakeBox(gp_Pnt(2, 0, 0), 1, 1, 1).Shape());
    for (const auto& box : { first, second }) {
        scene.addObject(box);
        QVERIFY(!box->GlobalSelOwner().IsNull());
        scene.setOwnerSelected(box->GlobalSelOwner(), true);
    }
    QCOMPARE(scene.selectedCount(), 2);
    int changes = 0;
    scene.signalSelectionChanged.connectSlot([&] { ++changes; });
    scene.refreshSelectionHighlight();
    scene.refreshSelectionHighlight();
    QCOMPARE(scene.selectedCount(), 2);
    QVERIFY(first->GlobalSelOwner()->IsSelected());
    QVERIFY(second->GlobalSelOwner()->IsSelected());
    QCOMPARE(changes, 0);
}

#ifdef VEXO_USE_EGL
void TestTheme::EglViewport_test()
{
    if (QGuiApplication::platformName() == "offscreen")
        QSKIP("QOpenGLWidget requires a windowing platform");

    std::vector<OccHandle<V3d_Viewer>> viewers; // V3d_View keeps a non-owning viewer pointer.
    QStackedWidget tabs;
    auto createTab = [&] {
        auto driver = QOpenGLWidgetOccView::createCompatibleGraphicsDriver();
        auto viewer = makeOccHandle<V3d_Viewer>(driver);
        viewers.push_back(viewer);
        auto widget = new QOpenGLWidgetOccView(viewer->CreateView());
        tabs.addWidget(widget);
        return widget;
    };
    auto first = createTab();
    tabs.resize(320, 180);
    tabs.show();
    QTRY_VERIFY(first->isValid());
    auto second = createTab();
    for (auto widget : { first, second, first }) {
        tabs.setCurrentWidget(widget);
        QTRY_VERIFY(widget->isValid());
        const auto& view = widget->v3dView();
        QVERIFY(view->Viewer()->Driver()->GetDisplayConnection().IsNull());
        QVERIFY(view->Window());
        widget->makeCurrent();
        QVERIFY(eglGetCurrentDisplay() != EGL_NO_DISPLAY);
        QVERIFY(eglGetCurrentContext() != EGL_NO_CONTEXT);
        const auto context = QtOpenGlUtils::glContext(view);
        QCOMPARE(context->RenderingContext(), eglGetCurrentContext());
        const bool blue = widget == first;
        view->SetBackgroundColor(blue ? Quantity_NOC_BLUE1 : Quantity_NOC_RED);
        for (const QSize size : { QSize(320, 180), QSize(210, 300) }) {
            tabs.resize(size);
            const auto image = widget->grabFramebuffer();
            QCOMPARE(image.size(), widget->size() * widget->devicePixelRatioF());
            QCOMPARE(image.pixelColor(image.rect().center()), QColor(blue ? Qt::blue : Qt::red));
            QCOMPARE(view->Window()->DevicePixelRatio(), widget->devicePixelRatioF());
            QVERIFY(QtOpenGlUtils::glContext(view) == context);
        }
    }
    // Moving a viewport to another top-level window changes its native surface.
    QStackedWidget detached;
    detached.addWidget(first);
    detached.resize(260, 190);
    detached.show();
    QTRY_VERIFY(first->isValid());
    const auto image = first->grabFramebuffer();
    QCOMPARE(image.pixelColor(image.rect().center()), QColor(Qt::blue));
    QCOMPARE(first->v3dView()->Window()->NativeHandle(), Aspect_Drawable(first->effectiveWinId()));
    first->v3dView()->Remove();
    second->v3dView()->Remove();
}

void TestTheme::OffscreenViewport_test()
{
    GraphicsScene scene;
    auto view = scene.createV3dView();
    QVERIFY(view->Viewer()->Driver()->GetDisplayConnection().IsNull());
    std::unique_ptr<IWidgetOccView> viewport(IWidgetOccView::create(view));
    auto widget = viewport->widget();
    view->SetBackgroundColor(Quantity_NOC_BLUE1);
    auto box = makeOccHandle<AIS_Shape>(BRepPrimAPI_MakeBox(1, 1, 1).Shape());
    box->SetDisplayMode(AIS_Shaded);
    scene.addObject(box);
    for (const QSize size : { QSize(320, 200), QSize(180, 260) }) {
        widget->resize(size);
        viewport->onNextPaint([](V3d_View& v) { v.FitAll(0.2, false); });
        const auto image = widget->grab().toImage();
        QVERIFY(view->Window());
        QVERIFY(view->Window()->IsVirtual());
        QVERIFY(!view->Window()->NativeHandle());
        int width, height;
        view->Window()->Size(width, height);
        QCOMPARE(QSize(width, height), size * widget->devicePixelRatioF());
        QCOMPARE(view->Window()->DevicePixelRatio(), widget->devicePixelRatioF());
        QCOMPARE(image.pixelColor(0, 0), QColor(Qt::blue));
        QVERIFY(image.pixelColor(image.rect().center()) != QColor(Qt::blue));
    }
    // Wayland has no reliable global pointer position. Only the event's
    // fractional widget coordinates should affect picking.
    WidgetOccViewController controller(viewport.get());
    QPoint picked;
    controller.signalMouseMoved.connectSlot([&](int x, int y) { picked = QPoint(x, y); });
    const QPointF local(23.4, 30.7);
    QMouseEvent move(QEvent::MouseMove, local, QPointF(500, 500), Qt::NoButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(widget, &move);
    QCOMPARE(picked, (local * widget->devicePixelRatioF()).toPoint());
    view->Remove();
}
#endif

void TestTheme::ThumbnailFraming_test()
{
    std::optional<GraphicsScene> scene;
    IO::ImageWriter::Parameters params;
    params.width = 300;
    params.height = 600;
    OccHandle<V3d_View> view;
    try {
        view = IO::ImageWriter::createV3dView(&scene.emplace(), params);
    }
    catch (const Aspect_GraphicDeviceDefinitionError& error) {
        QSKIP(error.GetMessageString());
    }
    QVERIFY(view);
    const gp_Pnt corner(1200, -800, 350);
    const gp_Pnt opposite(1210, -790, 360);
    auto box = makeOccHandle<AIS_Shape>(BRepPrimAPI_MakeBox(corner, opposite).Shape());
    box->SetDisplayMode(AIS_Shaded);
    scene->addObject(box);
    // A second presentation at the origin must not influence the framing.
    scene->addObject(makeOccHandle<AIS_Shape>(BRepPrimAPI_MakeBox(1, 1, 1).Shape()));
    Bnd_Box bounds;
    bounds.Add(corner);
    bounds.Add(opposite);
    const auto driver = OccHandle<OpenGl_GraphicDriver>::DownCast(view->Viewer()->Driver());
    const auto opaque = driver->Options().buffersOpaqueAlpha;
    const auto camera = view->Camera();
    const auto scale = camera->Scale();
    const auto size = Thumbnail::renderSize();
    const auto pixels = IO::ImageWriter::renderThumbnail(
            *view, bounds, IO::Format_STEP, size.width(), size.height());
    QVERIFY(pixels);
    QVERIFY(view->Camera() == camera);
    QCOMPARE(camera->Scale(), scale);
    QCOMPARE(driver->Options().buffersOpaqueAlpha, opaque);
    Thumbnail thumb;
    QVERIFY(thumb.setRendered(*pixels));
    QVERIFY(thumb.isCurrent());
    const auto image = QImage::fromData(thumb.imageData, "PNG");
    QCOMPARE(image.pixelColor(0, 0).alpha(), 0);
    QRect visible;
    for (int y = 0; y < size.height(); ++y) {
        for (int x = 0; x < size.width(); ++x) {
            if (image.pixelColor(x, y).alpha() > 128)
                visible |= QRect(x, y, 1, 1);
        }
    }
    QVERIFY((visible.center() - image.rect().center()).manhattanLength() < 5);
    QVERIFY(visible.height() > size.height() * 0.75);
    QVERIFY(visible.height() < size.height() * 0.95);
}

void TestTheme::RecentThumbnailRefresh_test()
{
    constexpr qint64 limit = 128LL * 1024 * 1024;
    QVERIFY(RecentThumbnailRefresher::canRenderInBackground(limit - 1));
    QVERIFY(!RecentThumbnailRefresher::canRenderInBackground(limit));
    QVERIFY(!RecentThumbnailRefresher::canRenderInBackground(1254821405LL));
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    auto& property = AppModule::get()->properties()->recentFiles;
    const RecentFiles original = property.value();
    auto restore = gsl::finally([&] { property.setValue(original); });

    // A stale, unopened large assembly must not launch a rendering process.
    {
        QFile large(dir.filePath("large.step"));
        QVERIFY(large.open(QIODevice::WriteOnly));
        QVERIFY(large.resize(limit));
        large.close();
        RecentFile entry;
        entry.filepath = filepathFrom(large.fileName());
        property.setValue(RecentFiles{ entry });
        RecentThumbnailRefresher background;
        background.start();
        QVERIFY(!background.findChild<QProcess*>());
    }

    QImage image(Thumbnail::renderSize(), QImage::Format_ARGB32);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.fillRect(20, 20, 100, 100, Qt::red);
    painter.end();
    Thumbnail foreground;
    QVERIFY(foreground.setImage(image));
    image.fill(Qt::transparent);
    painter.begin(&image);
    painter.fillRect(20, 20, 100, 100, Qt::blue);
    painter.end();

    // Equal sizes preserve insertion order in the worker queue.
    RecentFiles files;
    for (const auto name : { "race.png", "stall.png", "open.png", "changed.png" }) {
        const auto path = dir.filePath(name);
        QVERIFY(image.save(path));
        RecentFile file;
        file.filepath = filepathFrom(path);
        file.thumbnail = foreground;
        file.thumbnailTimestamp = RecentFile::timestampLastModified(file.filepath) - 1;
        files.push_back(file);
    }
    // A loaded document owns its thumbnail even when its cache is stale.
    auto app = AppModule::get()->application();
    auto doc = app->newDocument();
    auto close = gsl::finally([&] { app->closeDocument(doc); });
    doc->setFilePath(files[2].filepath);
    property.setValue(files);
    RecentThumbnailRefresher refresher(nullptr, 2000);
    refresher.start();
    // The GUI updates the first entry before the worker's finished event.
    files[0].thumbnailTimestamp = RecentFile::timestampLastModified(files[0].filepath);
    property.setValue(files);
    const auto stamp = RecentFile::timestampLastModified(files.back().filepath);
    QTRY_VERIFY_WITH_TIMEOUT(property.value().back().thumbnailTimestamp == stamp, 8000);
    QCOMPARE(property.value()[0].thumbnail.imageData, foreground.imageData);
    QCOMPARE(property.value()[1].thumbnailTimestamp, files[1].thumbnailTimestamp);
    QCOMPARE(property.value()[2].thumbnailTimestamp, files[2].thumbnailTimestamp);
    QVERIFY(property.value().back().thumbnail.isCurrent());
    QCOMPARE(QImage::fromData(property.value().back().thumbnail.imageData).pixelColor(30, 30),
             QColor(Qt::blue));
}

} // namespace Vexo
