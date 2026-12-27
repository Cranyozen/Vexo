/****************************************************************************
** Copyright (c) 2016, Fougue SAS <https://www.fougue.pro>
** Modifications Copyright (c) 2026, Cranyozen
** SPDX-License-Identifier: BSD-2-Clause
****************************************************************************/

#include "dialog_task_manager.h"

#include "../base/task_manager.h"
#include "../base/math_utils.h"
#include "../qtcommon/qstring_conv.h"
#include "ui_dialog_task_manager.h"
#include "app_module.h"
#include "qtgui_utils.h"
#include "qstring_utils.h"
#include "theme.h"
#include "widget_occ_view.h"
#include "widget_occ_view_controller.h"
#include "../graphics/graphics_scene.h"
#include <Graphic3d_ArrayOfSegments.hxx>
#include <Graphic3d_AspectLine3d.hxx>
#include <Graphic3d_Group.hxx>
#include <Prs3d_Presentation.hxx>
#include <algorithm>

#include <QtCore/QTimer>
#include <QtCore/QElapsedTimer>
#include <QtCore/QtDebug>
#include <QtWidgets/QLabel>
#include <QtWidgets/QProgressBar>
#include <QtWidgets/QToolButton>

namespace Vexo {

namespace {
class PreviewLines : public AIS_InteractiveObject {
public:
    explicit PreviewLines(const std::vector<QVector3D>& points)
        : m_segments(new Graphic3d_ArrayOfSegments(int(points.size())))
    {
        for (const auto& p : points) m_segments->AddVertex(p.x(), p.y(), p.z());
    }
private:
    void Compute(const Handle(PrsMgr_PresentationManager)&, const Handle(Prs3d_Presentation)& prs,
                 Standard_Integer) override
    {
        auto group = prs->NewGroup();
        const Quantity_Color lineColor = vexoTheme()
                ? QtGuiUtils::toPreferredColorSpace(
                      vexoTheme()->color(Theme::Color::Viewport_HoverHighlight))
                : Quantity_Color(0.30, 0.62, 0.85, Quantity_TOC_RGB);
        group->SetGroupPrimitivesAspect(new Graphic3d_AspectLine3d(
            lineColor, Aspect_TOL_SOLID, 1.2));
        group->AddPrimitiveArray(m_segments);
    }
    void ComputeSelection(const Handle(SelectMgr_Selection)&, Standard_Integer) override {}
    Handle(Graphic3d_ArrayOfSegments) m_segments;
};
}

// --
// -- DialogTaskManager::TaskWidget
// --

class DialogTaskManager::TaskWidget : public QWidget {
public:
    explicit TaskWidget(QWidget* parent = nullptr);

    QLabel* m_label = nullptr;
    QProgressBar* m_progress = nullptr;
    QToolButton* m_interruptBtn = nullptr;

    void createUnboundedProgressTimer();
    void stopUnboundedProgressTimer();
    bool hasUnboundedProgressTimer() const;

    // Elapsed time shows the task is alive even when native code reports no progress
    void setBaseText(const QString& text)
    {
        m_baseText = text;
        refreshLabel();
    }

    static const char TaskIdProp[];

private:
    void refreshLabel()
    {
        const qint64 secs = m_clock.elapsed() / 1000;
        QString text = m_baseText;
        if (secs >= 3)
            text += QString(" (%1:%2)").arg(secs / 60).arg(secs % 60, 2, 10, QLatin1Char('0'));
        m_label->setText(text);
    }

    QString m_baseText;
    QElapsedTimer m_clock;
    QTimer* m_clockTimer = nullptr;
    void onUnboundedProgressTimeout();

    QTimer* m_unboundedProgressTimer = nullptr;
    int m_unboundedProgressValue = 0;
};

const char DialogTaskManager::TaskWidget::TaskIdProp[] = "Vexo::TaskId";

DialogTaskManager::TaskWidget::TaskWidget(QWidget* parent)
    : QWidget(parent),
      m_label(new QLabel(this)),
      m_progress(new QProgressBar(this)),
      m_interruptBtn(new QToolButton(this))
{
    QFont labelFont = m_label->font();
    labelFont.setBold(true);
    m_label->setFont(labelFont);
    m_progress->setRange(0, 100);
    m_progress->setValue(0);
    m_interruptBtn->setIcon(vexoTheme()->icon(Theme::Icon::Stop));
    m_interruptBtn->setAutoRaise(true);

    auto progressLayout = new QHBoxLayout;
    progressLayout->addWidget(m_progress);
    progressLayout->addWidget(m_interruptBtn);

    auto mainLayout = new QVBoxLayout;
    mainLayout->addWidget(m_label);
    mainLayout->addLayout(progressLayout);
    mainLayout->setSpacing(0);
    this->setLayout(mainLayout);
    m_clock.start();
    m_clockTimer = new QTimer(this);
    QObject::connect(m_clockTimer, &QTimer::timeout, this, [this] { refreshLabel(); });
    m_clockTimer->start(1000);
}

void DialogTaskManager::TaskWidget::createUnboundedProgressTimer()
{
    if (!this->hasUnboundedProgressTimer()) {
        m_unboundedProgressTimer = new QTimer(this);
        QObject::connect(
                    m_unboundedProgressTimer, &QTimer::timeout,
                    this, &TaskWidget::onUnboundedProgressTimeout);
    }
    if (!m_unboundedProgressTimer->isActive())
        m_unboundedProgressTimer->start(500);
}

void DialogTaskManager::TaskWidget::stopUnboundedProgressTimer()
{
    if (m_unboundedProgressTimer)
        m_unboundedProgressTimer->stop();
}

bool DialogTaskManager::TaskWidget::hasUnboundedProgressTimer() const
{
    return m_unboundedProgressTimer != nullptr;
}

void DialogTaskManager::TaskWidget::onUnboundedProgressTimeout()
{
    m_unboundedProgressValue += 5;
    m_progress->setValue(m_unboundedProgressValue % 100);
}

// --
// -- DialogTaskManager
// --

DialogTaskManager::DialogTaskManager(TaskManager* taskMgr, QWidget* parent)
    : QDialog(parent),
      m_ui(new Ui_DialogTaskManager),
      m_taskMgr(taskMgr)
{
    m_ui->setupUi(this);
    this->setWindowFlags(Qt::Dialog | Qt::CustomizeWindowHint | Qt::WindowTitleHint);
    this->setWindowModality(Qt::WindowModal);
    m_visibilityTimer.setSingleShot(true);
    connect(&m_visibilityTimer, &QTimer::timeout, this, [this] {
        if (m_taskIdToWidget.empty())
            this->accept();
        else
            this->show();
    });

    taskMgr->signalStarted.connectSlot(&DialogTaskManager::onTaskStarted, this);
    taskMgr->signalEnded.connectSlot(&DialogTaskManager::onTaskEnded, this);
    taskMgr->signalProgressChanged.connectSlot(&DialogTaskManager::onTaskProgress, this);
    taskMgr->signalProgressStep.connectSlot(&DialogTaskManager::onTaskProgressStep, this);
}

DialogTaskManager::~DialogTaskManager()
{
    delete m_ui;
}

void DialogTaskManager::showStepPreview(TaskId id, const std::vector<QVector3D>& lines)
{
    auto task = taskWidget(id);
    if (!task || !parentWidget() || !isVisible() || lines.empty()) return;
    try {
        auto scene = std::make_shared<GraphicsScene>();
        auto view = scene->createV3dView();
        if (vexoTheme()) {
            const Quantity_Color start = QtGuiUtils::toPreferredColorSpace(
                vexoTheme()->color(Theme::Color::View3d_BackgroundGradientStart));
            const Quantity_Color end = QtGuiUtils::toPreferredColorSpace(
                vexoTheme()->color(Theme::Color::View3d_BackgroundGradientEnd));
            view->SetBgGradientColors(start, end, Aspect_GFM_VER, false);
        }
        auto bridge = IWidgetOccView::create(view, task);
        auto widget = bridge->widget();
        auto controller = new WidgetOccViewController(bridge);
        controller->setNavigationStyle(View3dNavigationStyle::Vexo);
        auto layout = static_cast<QVBoxLayout*>(task->layout());
        const auto hint = AppModule::get()->qtLocale().language() == QLocale::Chinese
                ? QStringLiteral("近似线框预览  ·  左键旋转，右键平移，滚轮缩放  ·  完整模型加载中")
                : tr("Approximate wireframe preview | Drag to rotate | Scroll to zoom");
        layout->addWidget(new QLabel(hint, task));
        layout->addWidget(widget, 1);
        const auto previous = geometry();
        resize(parentWidget()->size().scaled(960, 660, Qt::KeepAspectRatio)
                   .boundedTo(parentWidget()->size() * 0.85).expandedTo(previous.size()));
        widget->setMinimumSize(360, std::max(220, height() - 140));
        move(parentWidget()->mapToGlobal(parentWidget()->rect().center()) - rect().center());
        connect(task, &QObject::destroyed, this, [this, previous] { setGeometry(previous); });
        // Retain the separate preview context only for the lifetime of its widget.
        connect(widget, &QObject::destroyed, this, [scene] {});
        scene->addObject(new PreviewLines(lines), GraphicsScene::AddObjectDisableSelectionMode);
        QTimer::singleShot(0, widget, [view, bridge] {
            if (view->Window().IsNull()) return;
            try {
                view->FitAll(0.06, false);
                bridge->redraw();
            }
            catch (const Standard_Failure&) { bridge->widget()->hide(); }
        });
    }
    catch (const Standard_Failure&) {} // An unavailable preview must not abort the import.
}

void DialogTaskManager::onTaskStarted(TaskId taskId)
{
    if (this->taskWidget(taskId))
        return;

    if (m_taskIdToWidget.empty()) {
        m_visibilityTimer.stop();
        if (!this->isVisible())
            m_visibilityTimer.start(250);
    }

    auto widget = new TaskWidget(m_ui->scrollAreaContents);
    widget->m_interruptBtn->setProperty(TaskWidget::TaskIdProp, quint64(taskId));
    QObject::connect(
        widget->m_interruptBtn, &QToolButton::clicked,
        this, &DialogTaskManager::interruptTask
    );
    m_ui->contentsLayout->insertWidget(0, widget);
    m_taskIdToWidget.insert({ taskId, widget });
    this->onTaskProgressStep(taskId, {});
}

void DialogTaskManager::onTaskEnded(TaskId taskId)
{
    TaskWidget* widget = this->taskWidget(taskId);
    if (!widget)
        return;

    m_ui->contentsLayout->removeWidget(widget);
    m_taskIdToWidget.erase(taskId);
    widget->hide();
    widget->deleteLater();

    if (m_taskIdToWidget.empty()) {
        m_visibilityTimer.stop();
        // Let the window manager finish mapping the dialog before closing it.
        if (this->isVisible())
            m_visibilityTimer.start(150);
    }
}

void DialogTaskManager::onTaskProgress(TaskId taskId, double percent)
{
    TaskWidget* widget = this->taskWidget(taskId);
    if (widget) {
        if (percent >= 0.) {
            widget->stopUnboundedProgressTimer();
            widget->m_progress->setTextVisible(true);
            widget->m_progress->setValue(MathUtils::intRound(percent));
        }
        else {
            widget->createUnboundedProgressTimer();
            widget->m_progress->setTextVisible(false);
        }
    }
}

void DialogTaskManager::onTaskProgressStep(TaskId taskId, std::string_view name)
{
    TaskWidget* widget = this->taskWidget(taskId);
    if (!widget)
        return;

    const QString taskTitle = to_QString(m_taskMgr->title(taskId));
    QString text = taskTitle;
    if (!name.empty()) {
        const QLocale& locale = AppModule::get()->qtLocale();
        if (!text.isEmpty())
            QStringUtils::append(&text, tr(" / "), locale);

        QStringUtils::append(&text, to_QString(name), locale);
    }

    widget->setBaseText(text);
}

void DialogTaskManager::interruptTask()
{
    auto interruptBtn = qobject_cast<QToolButton*>(this->sender());
    if (interruptBtn && interruptBtn->dynamicPropertyNames().contains(TaskWidget::TaskIdProp)) {
        const quint64 taskId = interruptBtn->property(TaskWidget::TaskIdProp).toULongLong();
        m_taskMgr->requestAbort(taskId);
        // Native readers can take a while to notice the request: don't keep the user waiting
        this->onTaskEnded(TaskId(taskId));
    }
}

DialogTaskManager::TaskWidget* DialogTaskManager::taskWidget(TaskId taskId)
{
    auto it = m_taskIdToWidget.find(taskId);
    return it != m_taskIdToWidget.end() ? it->second : nullptr;
}

} // namespace Vexo
