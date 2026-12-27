/****************************************************************************
** Copyright (c) 2016, Fougue SAS <https://www.fougue.pro>
** Modifications Copyright (c) 2026, Cranyozen
** SPDX-License-Identifier: BSD-2-Clause
****************************************************************************/

#pragma once

#include <QtCore/QObject>
#include <QtTest/QtTest>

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
#ifdef VEXO_USE_EGL
    void EglViewport_test();
    void OffscreenViewport_test();
#endif
    void cleanupTestCase();
};

} // namespace Vexo
