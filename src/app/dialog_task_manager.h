/****************************************************************************
** Copyright (c) 2016, Fougue SAS <https://www.fougue.pro>
** Modifications Copyright (c) 2026, Cranyozen
** SPDX-License-Identifier: BSD-2-Clause
****************************************************************************/

#pragma once

#include "../base/task_common.h"

#include <QtCore/QTimer>
#include <QtWidgets/QDialog>
#include <unordered_map>
#include <vector>
#include <QVector3D>

namespace Vexo {

class TaskManager;

class DialogTaskManager : public QDialog {
    Q_OBJECT
public:
    DialogTaskManager(TaskManager* taskMgr, QWidget* parent = nullptr);
    ~DialogTaskManager();
    void showStepPreview(TaskId id, const std::vector<QVector3D>& lines);

private:
    class TaskWidget;
    TaskWidget* taskWidget(TaskId taskId);

    void onTaskStarted(TaskId taskId);
    void onTaskEnded(TaskId taskId);
    void onTaskProgress(TaskId taskId, double percent);
    void onTaskProgressStep(TaskId taskId, std::string_view name);
    void interruptTask();

    class Ui_DialogTaskManager* m_ui = nullptr;
    TaskManager* m_taskMgr = nullptr;
    std::unordered_map<TaskId, TaskWidget*> m_taskIdToWidget;
    QTimer m_visibilityTimer;
};

} // namespace Vexo
