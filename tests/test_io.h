/****************************************************************************
** Copyright (c) 2016, Fougue SAS <https://www.fougue.pro>
** Modifications Copyright (c) 2026, Cranyozen
** SPDX-License-Identifier: BSD-2-Clause
****************************************************************************/

#pragma once

#include <QtCore/QObject>
#include <QtTest/QtTest>

namespace Vexo {

namespace IO { class System; }

class TestIO : public QObject {
    Q_OBJECT
private slots:
    void textEncoding();
    void decodeTextName();
    void importModel_data();
    void importModel();
    void failedImportPreservesModel();
    void offDimension();
    void invalidOffFaces();
    void shortAxisEllipseArc();
    void IO_stepDensity_test();
    void IO_meshOnlyCadExport_test();
    void IO_stlRemesh_test();
    void IO_gltfTransform_test();
    void IO_Reload_bugGitHub332_test();

    void IO_probeFormat_test();
    void IO_probeFormat_test_data();
    void IO_probeFormatDirect_test();
    void IO_OccStaticVariablesRollback_test();
    void IO_OccStaticVariablesRollback_test_data();
    void IO_bugGitHub166_test();
    void IO_bugGitHub166_test_data();
    void IO_bugGitHub258_test();

    void IO_dxfReplaceTextControlCodes_test();
    void IO_dxfReplaceTextControlCodes_test_data();

    void IO_dxfGetPlainMText_test();
    void IO_dxfGetPlainMText_test_data();

    void IO_dxfLwPolylineClosedDuplicateLastVertex_test();

    void initTestCase();
    void cleanupTestCase();

private:
    IO::System* m_ioSystem = nullptr;
};

} // namespace Vexo
