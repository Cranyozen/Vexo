/****************************************************************************
** Copyright (c) 2016, Fougue SAS <https://www.fougue.pro>
** Modifications Copyright (c) 2026, Cranyozen
** SPDX-License-Identifier: BSD-2-Clause
****************************************************************************/

#pragma once

#include <QtCore/QFileInfo>
#include <QtWidgets/QWidget>
#include <QtWidgets/QFileIconProvider>
class QTreeWidget;
class QTreeWidgetItem;

namespace Vexo {

class WidgetFileSystem : public QWidget {
    Q_OBJECT
public:
    explicit WidgetFileSystem(QWidget* parent = nullptr);

    QFileInfo currentLocation() const;
    void setLocation(const QFileInfo& fiLoc);
    void setDocumentFile(const QFileInfo& file);

signals:
    void locationActivated(const QFileInfo& loc);

private:
    void showEvent(QShowEvent* event) override;
    void onTreeItemActivated(QTreeWidgetItem* item, int column);
    void setCurrentFolder(const QDir& dir);
    void selectFileInCurrentFolder(const QString& fileName);

    QTreeWidget* m_treeWidget = nullptr;
    QFileInfo m_location;
    QFileInfo m_pendingFile;
    bool m_hasPendingFile = false;
    QFileIconProvider m_fileIconProvider;
};

} // namespace Vexo
