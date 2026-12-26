/****************************************************************************
** Copyright (c) 2016, Fougue SAS <https://www.fougue.pro>
** SPDX-License-Identifier: BSD-2-Clause
****************************************************************************/

#pragma once

#include <QtCore/QObject>
#include <QtTest/QtTest>

class QApplication;

namespace Vexo {

class TestTheme : public QObject {
    Q_OBJECT
private slots:
    void AppearanceSettings_test();
    void LightTheme_test();
    void SwitchTheme_test();
    void RefreshSelectionHighlight_test();
    void RecentThumbnailRefresh_test();
    void ThumbnailFraming_test();
    void initTestCase();
    void cleanupTestCase();

private:
    QApplication* m_app = nullptr;
};

} // namespace Vexo
