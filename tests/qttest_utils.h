/****************************************************************************
** Copyright (c) 2016, Fougue SAS <https://www.fougue.pro>
** Modifications Copyright (c) 2026, Cranyozen
** SPDX-License-Identifier: BSD-2-Clause
****************************************************************************/

#pragma once

#include <QtTest/QtTest>

// VEXO_QVERIFY_THROWS_EXCEPTION() is a helper macro to facilitate Qt5/Qt6 portability as
// Qt5 QVERIFY_EXCEPTION_THROWN() was deprecated since Qt6.3.0
#if QT_VERSION < QT_VERSION_CHECK(6, 3, 0)
#  define VEXO_QVERIFY_THROWS_EXCEPTION(exceptionType, ...)  QVERIFY_EXCEPTION_THROWN(__VA_ARGS__, exceptionType)
#else
#  define VEXO_QVERIFY_THROWS_EXCEPTION(exceptionType, ...)  QVERIFY_THROWS_EXCEPTION(exceptionType, __VA_ARGS__)
#endif
