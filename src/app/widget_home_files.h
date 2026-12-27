/****************************************************************************
** Copyright (c) 2016, Fougue SAS <https://www.fougue.pro>
** Modifications Copyright (c) 2026, Cranyozen
** SPDX-License-Identifier: BSD-2-Clause
****************************************************************************/

#pragma once

#include <QTimer>
#include <QVariantAnimation>
#include "grid_helper.h"
#include "list_helper.h"
class QFileInfo;
class QLabel;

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
    void updateHover(const QPoint& pos);
    void hideHover();
    void showHover();
    QLabel* m_hoverTip;
    QTimer m_hoverTimer;
    QModelIndex m_hoverIndex;
    QPoint m_hoverPos;
    void editRecentFile(const QPoint& pos);
    void reflow();
    void setZoom(double zoom);
    QAbstractItemModel* m_recentFiles = nullptr;
    QVariantAnimation m_zoomAnimation;
    double m_zoom = 0;
    double m_targetZoom = 0;
    GridHelper::View* m_gridView;
    GridHelper::ProxyModel m_gridModel;
    ListHelper::ItemDelegate* m_gridDelegate;
};

} // namespace Vexo
