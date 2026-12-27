/****************************************************************************
** Copyright (c) 2016, Fougue SAS <https://www.fougue.pro>
** Modifications Copyright (c) 2026, Cranyozen
** SPDX-License-Identifier: BSD-2-Clause
****************************************************************************/

#include "widget_gui_document.h"

#include "../graphics/graphics_utils.h"
#include "../gui/gui_application.h"
#include "../gui/gui_document.h"
#include "../gui/v3d_view_camera_animation.h"
#include "../qtbackend/qt_animation_backend.h"
#include "button_flat.h"
#include "app_module.h"
#include "theme.h"
#include "bar_icons.h"
#include "widget_clip_planes.h"
#include "widget_explode_assembly.h"
#include "widget_grid.h"
#include "widget_measure.h"
#include "widget_occ_view.h"
#include "widget_occ_view_controller.h"
#include "qtwidgets_utils.h"

#include <QtCore/QVariantAnimation>
#include <QtGui/QPainter>
#include <QtGui/QHoverEvent>
#include <QtGui/QRegion>
#include <QtGui/QGuiApplication>
#include <QtWidgets/QBoxLayout>
#include <QtWidgets/QMenu>
#include <QtWidgets/QToolButton>
#include <QScrollArea>
#include <QScrollBar>
#include <V3d_View.hxx>
#include <gp_Ax1.hxx>
#include <gp_Trsf.hxx>
#include <algorithm>
#include <cmath>
#include <QtWidgets/QProxyStyle>
#include <QtWidgets/QWidgetAction>
#include <Standard_Version.hxx>

namespace Vexo {

class CubeButton final : public QToolButton {
public:
    explicit CubeButton(QWidget* parent) : QToolButton(parent)
    {
        hide();
        m_fade.setDuration(160);
        m_fade.setStartValue(0.);
        m_fade.setEndValue(1.);
        m_fade.setEasingCurve(QEasingCurve::InOutSine);
        connect(&m_fade, &QVariantAnimation::valueChanged, this, [this] { update(); });
        connect(&m_fade, &QVariantAnimation::finished, this, [this] {
            if (!m_targetVisible)
                hide();
        });
    }

    void fadeTo(bool visible)
    {
        if (visible == m_targetVisible)
            return;
        m_targetVisible = visible;
        setAttribute(Qt::WA_TransparentForMouseEvents, !visible);
        if (visible)
            show();
        m_fade.setDirection(visible ? QAbstractAnimation::Forward : QAbstractAnimation::Backward);
        if (m_fade.state() != QAbstractAnimation::Running)
            m_fade.start();
    }

    bool requiresAlignment = false;
    bool followsFace = false;
    double angle = 0.;
    QString quarterTurnLabel;
    QString oppositeEdgeLabel;

    void setArrowAngle(double radians, const QPoint& outward)
    {
        angle = radians;
        // Expand across and away from the arrow, leaving its cube-facing edge fixed.
        QTransform transform;
        transform.translate(width() / 2., height() / 2.);
        transform.rotateRadians(angle + std::atan2(double(outward.x()), double(-outward.y())));
        setMask(transform.map(QRegion(-12, -12, 24, 17)));
        update();
    }

private:
    QVariantAnimation m_fade;
    bool m_targetVisible = false;

    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        painter.setOpacity(m_fade.currentValue().toReal());
        drawIcon(painter, underMouse() ? QIcon::Active : QIcon::Normal);
    }

    void drawIcon(QPainter& painter, QIcon::Mode mode) const
    {
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        painter.translate(width() / 2., height() / 2.);
        painter.rotate(angle * 180. / M_PI);
        painter.translate(-width() / 2., -height() / 2.);
        icon().paint(&painter, rect(), Qt::AlignCenter, mode);
    }
};

namespace {

// In an edge view the missing coordinate is the axis along the visible edge.
bool pointsAlongEdge(const gp_Dir& forward, const gp_Dir& arrow)
{
    constexpr double tolerance = 1.e-5;
    const auto largest = [](const gp_Dir& v) {
        return std::max({std::abs(v.X()), std::abs(v.Y()), std::abs(v.Z())});
    };
    const double component = largest(forward);
    return std::abs(component * component - 0.5) < tolerance && largest(arrow) > 1. - tolerance;
}

// A quarter turn about a cube axis permutes the direction components, keeping
// corners on corners and edges on edges. Resolve ties in camera coordinates
// so the opposite arrow uses the same axis after the turn.
gp_Dir cubeTurnAxis(const gp_Dir& screenAxis, const gp_Dir& forward)
{
    gp_Dir best = gp::DX();
    double score = -1.;
    for (gp_Dir axis : {gp::DX(), gp::DY(), gp::DZ()}) {
        if (axis.Dot(screenAxis) < 0.)
            axis.Reverse();
        const double alignment = axis.Dot(screenAxis);
        if (alignment > score + 1.e-8
                || (std::abs(alignment - score) <= 1.e-8 && axis.Dot(forward) > best.Dot(forward))) {
            best = axis;
            score = alignment;
        }
    }
    return best;
}

// Provides an overlay widget to be used within 3D view
class PanelView3d : public QWidget {
public:
    explicit PanelView3d(WidgetGuiDocument* owner) : QWidget(owner), m_owner(owner) {}

    void enableScrolling()
    {
        m_scroll = new QScrollArea(m_owner);
        m_scroll->setFrameShape(QFrame::NoFrame);
        m_scroll->setAutoFillBackground(false);
        m_scroll->viewport()->setAutoFillBackground(false);
        m_scroll->setWidget(this);
        setAutoFillBackground(false);
        layout()->setSizeConstraint(QLayout::SetFixedSize);
        m_scroll->show();
    }

    void place(const QPoint& pos)
    {
        m_scroll->move(pos);
        fitViewport();
    }

    void setPanelVisible(bool visible) { m_scroll->setVisible(visible); }

protected:
    void resizeEvent(QResizeEvent* event) override
    {
        QWidget::resizeEvent(event);
        if (m_scroll)
            fitViewport();
    }

    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        const QRect frame = this->frameGeometry();
        const QRect surface(0, 0, frame.width(), frame.height());
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(vexoTheme()->color(Theme::Color::Panel_Border));
        painter.setBrush(m_owner->panelBackgroundColor());
        painter.drawRoundedRect(surface.adjusted(0,0,-1,-1),9,9);
    }

private:
    void fitViewport()
    {
        const QSize available = (m_owner->size() - QSize(m_scroll->x()+8, m_scroll->y()+8))
                .expandedTo(QSize(1,1));
        QSize target = size();
        if (target.height() > available.height())
            target.rwidth() += m_scroll->verticalScrollBar()->sizeHint().width();
        if (target.width() > available.width())
            target.rheight() += m_scroll->horizontalScrollBar()->sizeHint().height();
        m_scroll->resize(target.boundedTo(available));
    }

    WidgetGuiDocument* m_owner;
    QScrollArea* m_scroll = nullptr;
};

// Provides style to redefine icon size of menu items
class MenuIconSizeStyle : public QProxyStyle {
public:
    void setMenuIconSize(int size) {
        m_menuIconSize = size;
    }

    int pixelMetric(QStyle::PixelMetric metric, const QStyleOption* option, const QWidget* widget) const override
    {
        if (metric == QStyle::PM_SmallIconSize && m_menuIconSize > 0)
            return m_menuIconSize;

        return QProxyStyle::pixelMetric(metric, option, widget);
    }

private:
    int m_menuIconSize = -1;
};

// Default margin to be used in widgets
const int Internal_widgetMargin = 8;

} // namespace

WidgetGuiDocument::WidgetGuiDocument(GuiDocument* guiDoc, QWidget* parent)
    : QWidget(parent),
      m_guiDoc(guiDoc),
      m_qtOccView(IWidgetOccView::create(guiDoc->v3dView(), this)),
      m_controller(new WidgetOccViewController(m_qtOccView))
{
    {
        auto layout = new QVBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->addWidget(m_qtOccView->widget());
    }

    auto widgetBtnsContents = new QWidget;
    auto layoutBtns = new QHBoxLayout(widgetBtnsContents);
    layoutBtns->setSpacing(2);
    layoutBtns->setContentsMargins(QMargins{6, 4, 6, 4});

    m_btnFitAll = this->createViewBtn(widgetBtnsContents, Theme::Icon::Expand, tr("Fit All"));

    m_btnGrid = this->createViewBtn(widgetBtnsContents, Theme::Icon::Grid, tr("Edit Grid"));
    m_btnGrid->setCheckable(true);

    m_btnEditClipping = this->createViewBtn(widgetBtnsContents, Theme::Icon::ClipPlane, tr("Edit clip planes"));
    m_btnEditClipping->setCheckable(true);

    m_btnExplode = this->createViewBtn(widgetBtnsContents, Theme::Icon::Multiple, tr("Explode assemblies"));
    m_btnExplode->setCheckable(true);

    m_btnMeasure = this->createViewBtn(widgetBtnsContents, Theme::Icon::Measure, tr("Measure shapes"));
    m_btnMeasure->setCheckable(true);

    layoutBtns->addWidget(m_btnFitAll);
    this->createMenuViewProjections(widgetBtnsContents);
    this->createMenuItemVisibility(widgetBtnsContents);
    layoutBtns->addWidget(m_btnGrid);
    layoutBtns->addWidget(m_btnEditClipping);
    layoutBtns->addWidget(m_btnExplode);
    layoutBtns->addWidget(m_btnMeasure);
    m_widgetBtns = this->createWidgetPanelContainer(widgetBtnsContents);
    setAttribute(Qt::WA_Hover);

    auto gfxScene = m_guiDoc->graphicsScene();
    gfxScene->signalRedrawRequested.connectSlot([=](const OccHandle<V3d_View>& view) {
        if (view == m_qtOccView->v3dView())
            m_qtOccView->redraw();
    });
    QObject::connect(m_btnFitAll, &ButtonFlat::clicked, this, [=]{
        m_guiDoc->runViewCameraAnimation([=](OccHandle<V3d_View> view) {
            auto bndBoxFlags = GuiDocument::OnlySelectedGraphics | GuiDocument::OnlyVisibleGraphics;
            GraphicsUtils::V3dView_fitAll(view, this->guiDocument()->graphicsBoundingBox(bndBoxFlags));
        });
    });
    QObject::connect(m_btnGrid, &ButtonFlat::checked, this, &WidgetGuiDocument::toggleWidgetGrid);
    QObject::connect(m_btnEditClipping, &ButtonFlat::checked, this, &WidgetGuiDocument::toggleWidgetClipPlanes);
    QObject::connect(m_btnExplode, &ButtonFlat::checked, this, &WidgetGuiDocument::toggleWidgetExplode);
    QObject::connect(m_btnMeasure, &ButtonFlat::checked, this, &WidgetGuiDocument::toggleWidgetMeasure);
    m_controller->signalDynamicActionStarted.connectSlot([this](V3dViewController::DynamicAction action) {
        m_guiDoc->stopViewCameraAnimation();
        this->updateCubeControls(action == V3dViewController::DynamicAction::Rotation);
    });
    m_controller->signalDynamicActionEnded.connectSlot([this] { this->updateCubeControls(); });
    m_controller->signalViewScaled.connectSlot([=]{ m_guiDoc->stopViewCameraAnimation(); });
    m_controller->signalMouseButtonClicked.connectSlot([=](Aspect_VKeyMouse btn) {
        if (btn == Aspect_VKeyMouse_LeftButton && !m_guiDoc->processAction(gfxScene->currentHighlightedOwner())) {
            // A third Shift-click starts a fresh pair, even while Shift stays down.
            const bool newPair = m_btnMeasure->isChecked() && m_widgetMeasure
                    && m_widgetMeasure->isAutoMeasure() && gfxScene->selectedCount() >= 2
                    && gfxScene->selectionMode() == GraphicsScene::SelectionMode::Multi
                    && (!gfxScene->currentHighlightedOwner() || !gfxScene->currentHighlightedOwner()->IsSelected());
            if (newPair)
                gfxScene->select(GraphicsScene::SelectionMode::Single);
            else
                gfxScene->select();
            m_qtOccView->redraw();
        }
    });
    m_controller->signalMultiSelectionToggled.connectSlot([=](bool on) {
        auto mode = on ? GraphicsScene::SelectionMode::Multi : GraphicsScene::SelectionMode::Single;
        gfxScene->setSelectionMode(mode);
    });

    m_guiDoc->viewCameraAnimation()->setBackend(std::make_unique<QtAnimationBackend>(QEasingCurve::OutExpo));
    m_guiDoc->viewCameraAnimation()->setRenderFunction([=](const OccHandle<V3d_View>& view){
        this->updateCubeControls();
        if (view == m_qtOccView->v3dView())
            m_qtOccView->redraw();
    });
    m_guiDoc->signalViewTrihedronCornerChanged.connectSlot([=](Aspect_TypeOfTriedronPosition) {
        this->layoutViewControls();
        this->layoutWidgetPanels();
        m_guiDoc->graphicsView().redraw();
    });
}

WidgetGuiDocument::~WidgetGuiDocument() = default;

Document::Identifier WidgetGuiDocument::documentIdentifier() const
{
    return m_guiDoc->document()->identifier();
}

QColor WidgetGuiDocument::panelBackgroundColor() const
{
    QColor color = vexoTheme()->color(Theme::Color::Palette_Window);
    if (m_qtOccView->supportsWidgetOpacity())
        color.setAlpha(235);

    return color;
}

bool WidgetGuiDocument::event(QEvent* ev)
{
    const bool handled = QWidget::event(ev);
    if (m_widgetBtns && (ev->type() == QEvent::HoverMove || ev->type() == QEvent::HoverEnter
                         || ev->type() == QEvent::HoverLeave || ev->type() == QEvent::Hide)) {
        if (ev->type() == QEvent::HoverLeave || ev->type() == QEvent::Hide)
            m_hoverPosition = QPoint(-1, -1);
        else {
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
            m_hoverPosition = static_cast<QHoverEvent*>(ev)->position().toPoint();
#else
            m_hoverPosition = static_cast<QHoverEvent*>(ev)->pos();
#endif
        }
        this->updateCubeControls(m_controller->currentDynamicAction() == V3dViewController::DynamicAction::Rotation);
    }
    const bool screenChanged = ev->type() == QEvent::ScreenChangeInternal
#if QT_VERSION >= QT_VERSION_CHECK(6, 6, 0)
            || ev->type() == QEvent::DevicePixelRatioChange
#endif
            ;
    if (screenChanged && m_guiDoc && m_widgetBtns) {
        m_guiDoc->setDevicePixelRatio(devicePixelRatioF());
        layoutViewControls();
        layoutWidgetPanels();
    }
    return handled;
}

void WidgetGuiDocument::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    this->layoutViewControls();
    this->layoutWidgetPanels();
}

QWidget* WidgetGuiDocument::createWidgetPanelContainer(QWidget* widgetContents)
{
    auto panel = new PanelView3d(this);
    QtWidgetsUtils::addContentsWidget(panel, widgetContents);
    if (m_widgetBtns) {
        panel->layout()->setContentsMargins(6, 6, 6, 6);
        panel->enableScrolling();
    }
    panel->show();
    panel->adjustSize();
    return panel;
}

void WidgetGuiDocument::updageWidgetPanelControls(QWidget* panelWidget, ButtonFlat* btnPanel)
{
    this->exclusiveButtonCheck(btnPanel);
    if (panelWidget) {
        static_cast<PanelView3d*>(panelWidget->parentWidget())->setPanelVisible(btnPanel->isChecked());
        this->layoutWidgetPanel(panelWidget);
    }
}

void adjustWidgetSize(QWidget* widget)
{
    widget->updateGeometry();
    if (static_cast<const PanelView3d*>(widget->parentWidget()))
        widget->parentWidget()->adjustSize();
}

void WidgetGuiDocument::toggleWidgetGrid(bool on)
{
    if (!m_widgetGrid && on) {
        m_widgetGrid = new WidgetGrid(m_guiDoc->graphicsView());
        auto container = this->createWidgetPanelContainer(m_widgetGrid);
        QObject::connect(
            m_widgetGrid, &WidgetGrid::sizeAdjustmentRequested,
            container, [=]{ adjustWidgetSize(m_widgetGrid); },
            Qt::QueuedConnection
        );
    }

    this->updageWidgetPanelControls(m_widgetGrid, m_btnGrid);
}

void WidgetGuiDocument::toggleWidgetClipPlanes(bool on)
{
    if (!m_widgetClipPlanes && on) {
        m_widgetClipPlanes = new WidgetClipPlanes(m_guiDoc->graphicsView());
        this->createWidgetPanelContainer(m_widgetClipPlanes);
        m_guiDoc->signalGraphicsBoundingBoxChanged.connectSlot(&WidgetClipPlanes::setRanges, m_widgetClipPlanes);
        m_widgetClipPlanes->setRanges(m_guiDoc->graphicsBoundingBox());
    }

    this->updageWidgetPanelControls(m_widgetClipPlanes, m_btnEditClipping);
}

void WidgetGuiDocument::toggleWidgetExplode(bool on)
{
    if (!m_widgetExplodeAsm && on) {
        m_widgetExplodeAsm = new WidgetExplodeAssembly(m_guiDoc);
        this->createWidgetPanelContainer(m_widgetExplodeAsm);
    }

    this->updageWidgetPanelControls(m_widgetExplodeAsm, m_btnExplode);
}

void WidgetGuiDocument::prepareMeasurePick(int x, int y)
{
    if (m_widgetMeasure)
        m_widgetMeasure->preparePick(x, y);
}

void WidgetGuiDocument::toggleWidgetMeasure(bool on)
{
    if (!m_widgetMeasure && on) {
        m_widgetMeasure = new WidgetMeasure(m_guiDoc);
        this->createWidgetPanelContainer(m_widgetMeasure);
    }

    if (m_widgetMeasure)
        m_widgetMeasure->setMeasureOn(on);

    this->updageWidgetPanelControls(m_widgetMeasure, m_btnMeasure);
}

void WidgetGuiDocument::exclusiveButtonCheck(const ButtonFlat* btnCheck)
{
    if (!btnCheck || !btnCheck->isChecked())
        return;

    ButtonFlat* arrayToggleBtn[] = { m_btnGrid, m_btnEditClipping, m_btnExplode, m_btnMeasure };
    for (ButtonFlat* btn : arrayToggleBtn) {
        assert(btn->isCheckable());
        if (btn != btnCheck)
            btn->setChecked(false);
    }
}

void WidgetGuiDocument::layoutWidgetPanel(QWidget* panel)
{
    QWidget* widget = panel ? panel->parentWidget() : nullptr;
    if (widget) {
        const QRect ctrlRect = this->viewControlsRect();
        const int margin = Internal_widgetMargin;
        static_cast<PanelView3d*>(widget)->place(QPoint(ctrlRect.left(), ctrlRect.bottom() + margin));
    }
}

void WidgetGuiDocument::layoutWidgetPanels()
{
    QWidget* widgetPanels[] = {
        m_widgetGrid, m_widgetClipPlanes, m_widgetExplodeAsm, m_widgetMeasure
    };
    for (QWidget* panel : widgetPanels)
        this->layoutWidgetPanel(panel);
}

static QIcon toolbarIcon(Theme::Icon icon)
{
    QString resource;
    switch (icon) {
    case Theme::Icon::Expand: resource = "Expand"; break;
    case Theme::Icon::Grid: resource = "Grid"; break;
    case Theme::Icon::ClipPlane: resource = "ClipPlane"; break;
    case Theme::Icon::Multiple: resource = "Multiple"; break;
    case Theme::Icon::Measure: resource = "Measure"; break;
    case Theme::Icon::View3dIso: resource = "View3dIso"; break;
    case Theme::Icon::View3dFront: resource = "View3dFront"; break;
    case Theme::Icon::View3dBack: resource = "View3dBack"; break;
    case Theme::Icon::View3dLeft: resource = "View3dLeft"; break;
    case Theme::Icon::View3dRight: resource = "View3dRight"; break;
    case Theme::Icon::View3dTop: resource = "View3dTop"; break;
    case Theme::Icon::View3dBottom: resource = "View3dBottom"; break;
    case Theme::Icon::VisibilityMenu: resource = "VisibilityMenu"; break;
    case Theme::Icon::VisibilityShowAll: resource = "VisibilityShowAll"; break;
    case Theme::Icon::VisibilityShowSelection: resource = "VisibilityShowSelection"; break;
    case Theme::Icon::VisibilityHideSelection: resource = "VisibilityHideSelection"; break;
    case Theme::Icon::VisibilityShowSelectionOnly: resource = "VisibilityShowSelectionOnly"; break;
    default: return vexoTheme()->icon(icon);
    }
    return vexoTheme()->interfaceIcon(":/images/toolbar/" + resource + ".svg");
}

void WidgetGuiDocument::changeEvent(QEvent* event)
{
    QWidget::changeEvent(event);
    if (event->type() != QEvent::StyleChange)
        return;
    for (auto button : findChildren<ButtonFlat*>()) {
        const auto role = button->property("viewIcon");
        if (!role.isValid())
            continue;
        button->setIcon(toolbarIcon(Theme::Icon(role.toInt())));
        button->setHoverBrush(vexoTheme()->color(Theme::Color::ButtonView3d_Hover));
        button->setCheckedBrush(vexoTheme()->color(Theme::Color::ButtonView3d_Checked));
        if (!m_qtOccView->supportsWidgetOpacity())
            button->setBackgroundBrush(vexoTheme()->color(Theme::Color::ButtonView3d_Background));
        button->update();
    }
}

ButtonFlat* WidgetGuiDocument::createViewBtn(QWidget* parent, Theme::Icon icon, const QString& tooltip) const
{
    const QColor bkgndColor =
        m_qtOccView->supportsWidgetOpacity() ?
            Qt::transparent :
            vexoTheme()->color(Theme::Color::ButtonView3d_Background)
    ;

    auto btn = new ButtonFlat(parent);

    btn->setBackgroundBrush(bkgndColor);
    btn->setCheckedBrush(vexoTheme()->color(Theme::Color::ButtonView3d_Checked));
    btn->setHoverBrush(vexoTheme()->color(Theme::Color::ButtonView3d_Hover));
    btn->setProperty("viewIcon", int(icon));
    btn->setIcon(toolbarIcon(icon));
    btn->setIconSize(BarIcons::size);
    btn->setFixedSize(QSize{40, 40});
    btn->setToolTip(tooltip);
    btn->setAccessibleName(tooltip);
    btn->setCursor(Qt::PointingHandCursor);
    return btn;
}

QMenu* WidgetGuiDocument::createViewMenu(QWidget* parent) const
{
    static MenuIconSizeStyle* menuStyle = nullptr;
    if (!menuStyle) {
        menuStyle = new MenuIconSizeStyle;
        menuStyle->setMenuIconSize(m_btnFitAll->iconSize().width());
    }

    auto menu = new QMenu(parent);
    menu->setStyle(menuStyle);
    menu->setStyleSheet(QStringLiteral("QMenu { border: 0px }"));
    menu->setWindowFlags(menu->windowFlags() | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint);
    if (m_qtOccView->supportsWidgetOpacity())
        menu->setAttribute(Qt::WA_TranslucentBackground);

    return menu;
}

void WidgetGuiDocument::popupViewMenu(QMenu* menu, const ButtonFlat* menuBtn, const QWidget* container)
{
    menu->popup(menuBtn->mapToGlobal(QPoint{0, container->height()}));
}

void WidgetGuiDocument::createMenuViewProjections(QWidget* container)
{
    struct ButtonCreationData {
        V3d_TypeOfOrientation proj;
        Theme::Icon icon;
        QString text;
    };
    const ButtonCreationData btnCreationData[] = {
        { V3d_XposYnegZpos, Theme::Icon::View3dIso, tr("Isometric") },
        { V3d_Ypos, Theme::Icon::View3dBack,   tr("Back")},
        { V3d_Yneg, Theme::Icon::View3dFront,  tr("Front") },
        { V3d_Xneg, Theme::Icon::View3dLeft,   tr("Left") },
        { V3d_Xpos, Theme::Icon::View3dRight,  tr("Right") },
        { V3d_Zpos, Theme::Icon::View3dTop,    tr("Top") },
        { V3d_Zneg, Theme::Icon::View3dBottom, tr("Bottom") }
    };

    const QString strTemplateTooltip =
        tr("<b>Left-click</b>: popup menu of pre-defined views\n"
           "<b>CTRL+Left-click</b>: apply '%1' view");
    auto menuBtn = this->createViewBtn(container, Theme::Icon::View3dIso, QString{});
    container->layout()->addWidget(menuBtn);
    menuBtn->setToolTip(strTemplateTooltip.arg(btnCreationData[0].text));
    const auto lang = AppModule::get()->languageCode();
    const auto label = [lang](const char* zh, const char* fr, const QString& fallback) {
        return lang == "zh" ? QString::fromUtf8(zh) : lang == "fr" ? QString::fromUtf8(fr) : fallback;
    };
    const auto viewsLabel = label("标准视图", "Vues standard", tr("Views"));
    menuBtn->setAccessibleName(viewsLabel);
    menuBtn->setData(static_cast<int>(btnCreationData[0].proj));
    auto menu = this->createViewMenu(menuBtn);

    for (const ButtonCreationData& btnData : btnCreationData) {
        auto action = menu->addAction(toolbarIcon(btnData.icon), btnData.text);
        QObject::connect(action, &QAction::triggered, this, [=]{
            m_guiDoc->setViewCameraOrientation(btnData.proj, GuiDocument::ViewOrientationFlag_FitAll);
            menuBtn->setProperty("viewIcon", int(btnData.icon));
            menuBtn->setIcon(action->icon());
            menuBtn->setToolTip(strTemplateTooltip.arg(btnData.text));
            menuBtn->setData(int(btnData.proj));
            menuBtn->update();
        });
    }

    // Separate buttons leave the cube faces and the surrounding canvas pickable.
    auto addButton = [this](int x, int y, const char* name, const QString& label, int size = 24) {
        auto button = new CubeButton(this);
        button->setFixedSize(size, size);
        button->setFocusPolicy(Qt::NoFocus);
        button->setToolTip(label);
        button->setAccessibleName(label);
        button->setAutoRaise(true);
        const QIcon svg(QStringLiteral(":/images/cube/%1.svg").arg(QString::fromLatin1(name)));
        auto hover = svg.pixmap(size * 2, size * 2);
        QIcon icon(hover);
        QPainter painter(&hover);
        painter.setCompositionMode(QPainter::CompositionMode_SourceIn);
        painter.fillRect(hover.rect(), vexoTheme()->color(Theme::Color::Viewport_HoverHighlight));
        painter.end();
        icon.addPixmap(hover, QIcon::Active);
        button->setIcon(icon);
        button->setIconSize(button->size());
        m_cubeControls.append(CubeControl{button, QPoint(x, y)});
        return button;
    };
    auto home = addButton(-68, -68, "home", tr("Isometric"), 28);
    connect(home, &QToolButton::clicked, this, [this] {
        m_guiDoc->setViewCameraOrientation(V3d_XposYnegZpos, GuiDocument::ViewOrientationFlag_FitAll);
    });

    enum class Axis { Right, Up, Forward };
    const auto oppositeEdgeLabel = label("翻转到对棱 180°", "Atteindre l’arête opposée (180°)",
                                         tr("Flip to opposite edge (180°)"));
    auto addRotation = [&](int x, int y, const char* name, const QString& label, Axis axis, int sign) {
        auto button = addButton(x, y, name, label, axis == Axis::Forward ? 36 : 24);
        button->requiresAlignment = true;
        button->followsFace = axis != Axis::Forward;
        if (axis == Axis::Forward)
            button->angle = M_PI;
        else {
            button->setArrowAngle(0., QPoint(x, y));
            button->quarterTurnLabel = label;
            button->oppositeEdgeLabel = oppositeEdgeLabel;
        }
        connect(button, &QToolButton::clicked, this, [this, axis, sign] {
            const auto animation = m_guiDoc->viewCameraAnimation();
            const bool continuing = animation->isRunning();
            m_guiDoc->runViewCameraAnimation([axis, sign, animation, continuing](OccHandle<V3d_View> view) {
                const auto camera = view->Camera();
                // Keep the displayed frame as the animation start, but compose
                // rapid clicks from the previous target, never an interpolated pose.
                if (continuing)
                    camera->Copy(animation->cameraEnd());

                const auto forward = camera->Direction();
                // Level face views to the nearest quarter turn, preserving roll steps.
                if (std::max({std::abs(forward.X()), std::abs(forward.Y()), std::abs(forward.Z())}) > 1. - 1.e-9)
                    camera->SetUp(cubeTurnAxis(camera->Up(), forward));

                const auto up = camera->Up();
                auto direction = axis == Axis::Right ? forward.Crossed(up)
                                     : axis == Axis::Up ? up : forward;
                const bool opposite = axis != Axis::Forward
                        && pointsAlongEdge(forward, axis == Axis::Up ? forward.Crossed(up) : up);
                if (axis != Axis::Forward && !opposite)
                    direction = cubeTurnAxis(direction, forward);
                gp_Trsf turn;
                turn.SetRotation(gp_Ax1(camera->Center(), direction), sign * (opposite ? M_PI : M_PI_2));
                camera->Transform(turn);
            });
        });
    };
    addRotation(0, -49, "up", label("向上旋转 90°", "Tourner de 90° vers le haut", tr("Rotate up 90°")), Axis::Right, -1);
    addRotation(0, 49, "down", label("向下旋转 90°", "Tourner de 90° vers le bas", tr("Rotate down 90°")), Axis::Right, 1);
    addRotation(-49, 0, "left", label("向左旋转 90°", "Tourner de 90° à gauche", tr("Rotate left 90°")), Axis::Up, -1);
    addRotation(49, 0, "right", label("向右旋转 90°", "Tourner de 90° à droite", tr("Rotate right 90°")), Axis::Up, 1);
    addRotation(-46, 72, "ccw", label("逆时针旋转 90°", "Tourner de 90° en sens antihoraire", tr("Rotate counterclockwise 90°")), Axis::Forward, 1);
    addRotation(-72, 46, "cw", label("顺时针旋转 90°", "Tourner de 90° en sens horaire", tr("Rotate clockwise 90°")), Axis::Forward, -1);
    auto views = addButton(68, 68, "menu", viewsLabel);
    connect(views, &QToolButton::clicked, this, [views, menu] {
        menu->popup(views->mapToGlobal(views->rect().bottomLeft()));
    });

    QObject::connect(menuBtn, &ButtonFlat::clicked, this, [=]{
        if (!QGuiApplication::queryKeyboardModifiers().testFlag(Qt::ControlModifier)) {
            WidgetGuiDocument::popupViewMenu(menu, menuBtn, container);
        }
        else {
            auto orientation = V3d_TypeOfOrientation(menuBtn->data().toInt());
            m_guiDoc->setViewCameraOrientation(orientation, GuiDocument::ViewOrientationFlag_FitAll);
        }
    });
}

void WidgetGuiDocument::createMenuItemVisibility(QWidget* container)
{
    auto menuBtn = this->createViewBtn(container, Theme::Icon::VisibilityMenu, QString{});
    container->layout()->addWidget(menuBtn);
    menuBtn->setToolTip(tr("Show/hide items"));
    menuBtn->setAccessibleName(menuBtn->toolTip());
    auto menu = this->createViewMenu(menuBtn);

    // Helper function to make addition of QMenu actions more straightforward
    auto fnAddAction = [=](Theme::Icon icon, const QString& text) {
        return menu->addAction(toolbarIcon(icon), text);
    };
    // Create menu actions
    auto actionShowAll = fnAddAction(Theme::Icon::VisibilityShowAll, tr("Show all"));
    auto actionShowSel = fnAddAction(Theme::Icon::VisibilityShowSelection, tr("Show selection"));
    auto actionHideSel = fnAddAction(Theme::Icon::VisibilityHideSelection, tr("Hide selection"));
    auto actionShowSelOnly = fnAddAction(Theme::Icon::VisibilityShowSelectionOnly, tr("Show only selection"));

    const DocumentPtr doc = m_guiDoc->document();
    // Helper function to get the selected tree nodes(ids) in the document
    auto fnGetDocSelectedNodeIds = [=]() -> std::vector<TreeNodeId> {
        std::vector<TreeNodeId> nodeIds;
        const GuiApplication* guiApp = m_guiDoc->guiApplication();
        for (const ApplicationItem& appItem : guiApp->selectionModel()->selectedItems()) {
            if (appItem.isDocumentTreeNode() && appItem.document() == m_guiDoc->document())
                nodeIds.push_back(appItem.documentTreeNode().id());
        }
        return nodeIds;
    };

    // "Show all" action
    QObject::connect(actionShowAll, &QAction::triggered, this, [=]{
        for (TreeNodeId nodeId : doc->allEntityNodeIds())
            m_guiDoc->setNodeVisible(nodeId, true);
        m_guiDoc->graphicsScene()->redraw();
    });

    // "Show selection" action
    QObject::connect(actionShowSel, &QAction::triggered, this, [=]{
        for (TreeNodeId nodeId : fnGetDocSelectedNodeIds())
            m_guiDoc->setNodeVisible(nodeId, true);
        m_guiDoc->graphicsScene()->redraw();
    });

    // "Hide selection" action
    QObject::connect(actionHideSel, &QAction::triggered, this, [=]{
        for (TreeNodeId nodeId : fnGetDocSelectedNodeIds())
            m_guiDoc->setNodeVisible(nodeId, false);
        m_guiDoc->graphicsScene()->redraw();
    });

    // "Show selection only" action
    QObject::connect(actionShowSelOnly, &QAction::triggered, this, [=]{
        // Hide all entities(root nodes)
        for (TreeNodeId nodeId : doc->allEntityNodeIds())
            m_guiDoc->setNodeVisible(nodeId, false);

        // Show selected document nodes
        for (TreeNodeId nodeId : fnGetDocSelectedNodeIds())
            m_guiDoc->setNodeVisible(nodeId, true);

        m_guiDoc->graphicsScene()->redraw();
    });

    // Popup menu
    QObject::connect(menuBtn, &ButtonFlat::clicked, this, [=]{
        const bool allEntityVisible = std::all_of(
            doc->allEntityNodeIds().begin(), doc->allEntityNodeIds().end(),
            [=](TreeNodeId nodeId) { return m_guiDoc->nodeVisibleState(nodeId) == CheckState::On; }
        );
        const auto vecSelectedNodeId = fnGetDocSelectedNodeIds();
        const bool allSelectedItemVisible = std::all_of(
            vecSelectedNodeId.cbegin(), vecSelectedNodeId.cend(),
            [=](TreeNodeId nodeId) { return m_guiDoc->nodeVisibleState(nodeId) == CheckState::On; }
        );
        const bool allSelectedItemHidden = std::all_of(
            vecSelectedNodeId.cbegin(), vecSelectedNodeId.cend(),
            [=](TreeNodeId nodeId) { return m_guiDoc->nodeVisibleState(nodeId) == CheckState::Off; }
        );

        actionShowAll->setEnabled(!allEntityVisible);
        actionShowSel->setEnabled(!allSelectedItemVisible);
        actionHideSel->setEnabled(!allSelectedItemHidden);
        actionShowSelOnly->setEnabled(!vecSelectedNodeId.empty());
        WidgetGuiDocument::popupViewMenu(menu, menuBtn, container);
    });
}

QRect WidgetGuiDocument::viewControlsRect() const
{
    return m_widgetBtns->frameGeometry();
}

void WidgetGuiDocument::layoutViewControls()
{
    const int margin = 2 * Internal_widgetMargin;
    auto fnGetViewControlsPos = [=]() -> QPoint {
        if (m_guiDoc->viewTrihedronMode() == GuiDocument::ViewTrihedronMode::AisViewCube) {
            const int viewCubeBndSize = m_guiDoc->aisViewCubeBoundingSize() / m_guiDoc->devicePixelRatio();
            if (m_guiDoc->viewTrihedronCorner() == Aspect_TOTP_LEFT_UPPER)
                return { margin, viewCubeBndSize + margin };
        }

        return { margin, margin };
    };

    m_widgetBtns->move(fnGetViewControlsPos());
    this->updateCubeControls();
}

void WidgetGuiDocument::updateCubeControls(bool dragging)
{
    const auto corner = m_guiDoc->viewTrihedronCorner();
    const bool right = corner == Aspect_TOTP_RIGHT_UPPER || corner == Aspect_TOTP_RIGHT_LOWER;
    const bool lower = corner == Aspect_TOTP_LEFT_LOWER || corner == Aspect_TOTP_RIGHT_LOWER;
    const int offset = GuiDocument::ViewCubeOffset;
    const QPoint center(right ? width() - offset : offset, lower ? height() - offset : offset);
    const QPoint delta = m_hoverPosition - center;
    const bool hovered = std::abs(delta.x()) < offset && std::abs(delta.y()) < offset;
    const auto camera = m_guiDoc->v3dView()->Camera();
    const gp_Dir dir = camera->Direction();
    const bool faceOn = std::abs(dir.X()) > 1. - 1e-9 || std::abs(dir.Y()) > 1. - 1e-9
                     || std::abs(dir.Z()) > 1. - 1e-9;
    // Edge and corner directions have two or three equal non-zero components.
    const double largest = std::max({std::abs(dir.X()), std::abs(dir.Y()), std::abs(dir.Z())});
    const auto aligned = [largest](double value) {
        return std::abs(value) < 1.e-5 || largest - std::abs(value) < 1.e-5;
    };
    const bool standardView = faceOn || (aligned(dir.X()) && aligned(dir.Y()) && aligned(dir.Z()));
    const bool isometric = standardView && std::abs(dir.X()) > 1.e-5
            && std::abs(dir.Y()) > 1.e-5 && std::abs(dir.Z()) > 1.e-5;
    const bool showCube = hovered
        && m_guiDoc->viewTrihedronMode() == GuiDocument::ViewTrihedronMode::AisViewCube
        && width() >= 2 * offset && height() >= 2 * offset;
    if (!showCube) {
        for (const auto& control : m_cubeControls)
            control.button->fadeTo(false);
        return;
    }

    // Project a face edge into screen coordinates. Quarter turns permute the four arrows.
    const gp_Dir edge = std::abs(dir.Z()) > .5 ? gp::DY() : gp::DZ();
    const gp_Dir up = camera->Up();
    const double angle = faceOn
            ? std::remainder(std::atan2(edge.Dot(dir.Crossed(up)), edge.Dot(up)), M_PI_2) : 0.;
    QTransform rotation;
    rotation.rotateRadians(angle);
    for (const auto& control : m_cubeControls) {
        auto button = control.button;
        if ((button->requiresAlignment && (!standardView || dragging))
                || (button->followsFace && isometric)) {
            button->fadeTo(false);
            continue;
        }
        if (button->followsFace && !qFuzzyIsNull(button->angle - angle))
            button->setArrowAngle(angle, control.offset);
        QPoint pos = control.offset;
        if (button->followsFace) {
            if (faceOn) {
                pos = rotation.map(pos);
            }
            else {
                // Project the cube's half-size including its bevel onto each screen axis.
                const gp_Dir axis = pos.x() ? dir.Crossed(up) : up;
                const double span = std::abs(axis.X()) + std::abs(axis.Y()) + std::abs(axis.Z());
                const int distance = int(std::ceil(42 * span)) + 7;
                pos = QPoint(qBound(-1, pos.x(), 1), qBound(-1, pos.y(), 1)) * distance;
            }
            const bool opposite = pointsAlongEdge(dir, control.offset.x() ? dir.Crossed(up) : up);
            const auto& tooltip = opposite ? button->oppositeEdgeLabel : button->quarterTurnLabel;
            if (button->toolTip() != tooltip) {
                button->setToolTip(tooltip);
                button->setAccessibleName(tooltip);
            }
        }
        button->move(center + pos - QPoint(button->width() / 2, button->height() / 2));
        button->fadeTo(!button->geometry().intersects(viewControlsRect()));
    }
}

} // namespace Vexo
