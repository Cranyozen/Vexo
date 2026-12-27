/****************************************************************************
** Copyright (c) 2016, Fougue SAS <https://www.fougue.pro>
** Modifications Copyright (c) 2026, Cranyozen
** SPDX-License-Identifier: BSD-2-Clause
****************************************************************************/

#include "widget_main_home.h"
#include "ui_widget_main_home.h"

#include "../qtcommon/filepath_conv.h"
#include "commands_file.h"
#include <QPushButton>
#include <QMenu>

namespace Vexo {

WidgetMainHome::WidgetMainHome(QWidget* parent)
    : IWidgetMainPage(parent),
      m_ui(new Ui::WidgetMainHome)
{
    m_ui->setupUi(this);
    m_ui->label_AppIcon->hide();
    auto layout = m_ui->verticalLayout_9;
    layout->setContentsMargins(38,26,38,24);
    auto row = new QHBoxLayout;
    row->setContentsMargins(8,0,8,0);
    auto title = new QLabel(QCoreApplication::translate("Vexo::Command","Recent files"));
    title->setObjectName("homeTitle");
    row->addWidget(title);
    row->addStretch();
    auto open = new QPushButton(QCoreApplication::translate("Vexo::WidgetHomeFiles","Open Document(s)") + "     Ctrl+O");
    open->setObjectName("openModel");
    open->setCursor(Qt::PointingHandCursor);
    connect(open,&QPushButton::clicked,m_ui->widget_HomeFiles,&WidgetHomeFiles::openDocumentsRequested);
    row->addWidget(open);
    layout->insertLayout(0,row);
}

void WidgetMainHome::resizeEvent(QResizeEvent* ev)
{
    QWidget::resizeEvent(ev);
    const int pad = qBound(4, width()/20 - 18, 44);
    m_ui->verticalLayout_9->setContentsMargins(pad, height() > 520 ? 24 : 10, pad, 10);
    m_ui->verticalSpacer->changeSize(0,6,QSizePolicy::Fixed,QSizePolicy::Fixed);
}

WidgetMainHome::~WidgetMainHome()
{
    delete m_ui;
}

void WidgetMainHome::initialize(const CommandContainer* cmdContainer)
{
    assert(cmdContainer != nullptr);
    IAppContext* appContext = cmdContainer->appContext();

    QObject::connect(
        m_ui->widget_HomeFiles, &WidgetHomeFiles::newDocumentRequested,
        cmdContainer->findCommand(CommandNewDocument::Name), &Command::execute
    );
    QObject::connect(
        m_ui->widget_HomeFiles, &WidgetHomeFiles::openDocumentsRequested,
        cmdContainer->findCommand(CommandOpenDocuments::Name), &Command::execute
    );
    QObject::connect(
        m_ui->widget_HomeFiles, &WidgetHomeFiles::recentFileOpenRequested,
        this, [=](const QFileInfo& fp) { FileCommandTools::openDocument(appContext, filepathFrom(fp)); }
    );
}

void WidgetMainHome::updatePageControlsActivation()
{
    // This page has no controls requiring dynamic activation updates
}

void WidgetMainHome::restoreUiState(const AppUiState&)
{
    // No persistent UI state for this page
}

void WidgetMainHome::saveUiState(AppUiState&)
{
    // No persistent UI state for this page
}

} // namespace Vexo
