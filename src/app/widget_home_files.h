/****************************************************************************
** Copyright (c) 2016, Fougue SAS <https://www.fougue.pro>
** SPDX-License-Identifier: BSD-2-Clause
****************************************************************************/

#pragma once

#include <QSet>
#include "grid_helper.h"
#include "list_helper.h"
class QFileInfo;

namespace Vexo {

class WidgetHomeFiles : public QWidget {
    Q_OBJECT
public:
    explicit WidgetHomeFiles(QWidget* parent = nullptr);

signals:
    void newDocumentRequested();
    void openDocumentsRequested();
    void recentFileOpenRequested(const QFileInfo& fp);

protected:
    bool eventFilter(QObject*, QEvent*) override;
    void showEvent(QShowEvent* event) override;

private:
    void reflow();
    void repairNext();
    bool m_repairRunning = false;
    QSet<QString> m_attempted;
    int m_zoom = 0;
    int m_wheel = 0;
    GridHelper::View* m_gridView;
    GridHelper::ProxyModel m_gridModel;
    ListHelper::ItemDelegate* m_gridDelegate;
};

} // namespace Vexo
