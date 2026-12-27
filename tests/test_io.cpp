/****************************************************************************
** Copyright (c) 2016, Fougue SAS <https://www.fougue.pro>
** Modifications Copyright (c) 2026, Cranyozen
** SPDX-License-Identifier: BSD-2-Clause
****************************************************************************/

#include "test_io.h"
#include "../src/base/text_encoding.h"
#include "../src/base/text_name.h"
#include <sstream>

#include "../src/base/application.h"
#include "../src/base/caf_utils.h"
#include "../src/base/io_system.h"
#include "../src/base/occ_static_variables_rollback.h"
#include "../src/base/string_conv.h"
#include "../src/io_dxf/io_dxf.h"
#include "../src/io_occ/io_occ.h"
#include "../src/io_occ/io_occ_stl.h"
#if OCC_VERSION_HEX >= 0x070500
#include "../src/io_occ/io_occ_gltf_writer.h"
#endif
#include "../src/base/brep_utils.h"
#include <BRepPrimAPI_MakeSphere.hxx>
#include <BRepMesh_IncrementalMesh.hxx>
#include "../src/io_off/io_off_reader.h"
#include "../src/io_off/io_off_writer.h"
#include "../src/io_ply/io_ply_reader.h"
#include "../src/io_ply/io_ply_writer.h"
#include <common/vexo_config.h>

#ifdef VEXO_HAVE_ASSIMP
#include "../src/io_assimp/io_assimp.h"
#endif
#include <TopExp_Explorer.hxx>
#include <BRep_Tool.hxx>
#include <Interface_ParamType.hxx>
#include <Interface_Static.hxx>
#include <TopoDS.hxx>

// Needed for Q_FECTH()
Q_DECLARE_METATYPE(Vexo::IO::Format)

namespace Vexo {

void TestIO::textEncoding()
{
    using IO::TextEncoding;
    auto detect = [](const std::string& bytes) {
        std::istringstream input(bytes);
        return IO::detectTextEncoding(input);
    };

    std::istringstream bom("\xef\xbb\xbfOFF");
    QVERIFY(IO::skipUtf8Bom(bom));
    QVERIFY(bom.peek() == 'O');
    std::istringstream partial("\xef\xbb");
    QVERIFY(!IO::skipUtf8Bom(partial));
    QVERIFY(partial.peek() == 0xef);
    QVERIFY(detect("") == TextEncoding::Utf8);
    QVERIFY(detect("ISO-10303-21;") == TextEncoding::Utf8);
    QVERIFY(detect("\xef\xbb\xbfHEADER;") == TextEncoding::Utf8);
    QVERIFY(detect("PRODUCT('\xe4\xb8\xad\xe6\x96\x87')") == TextEncoding::Utf8);
    QVERIFY(detect("PRODUCT('\xd6\xd0\xce\xc4')") == TextEncoding::Gb);
    QVERIFY(detect("caf\xe9'") == TextEncoding::Ansi);
    QVERIFY(detect("\xed\xa0\x80") != TextEncoding::Utf8);
    QVERIFY(detect("\xf4\x90\x80\x80") != TextEncoding::Utf8);
    QVERIFY(detect("\xc0\x80") != TextEncoding::Utf8);
    QVERIFY(detect("\xe4") == TextEncoding::Ansi);
    const std::string prefix(32767, ' ');
    QVERIFY(detect(prefix + "\xf0\x9f\x98\x80") == TextEncoding::Utf8);
    QVERIFY(detect(prefix + "\xd6\xd0") == TextEncoding::Gb);
}

void TestIO::decodeTextName()
{
    const std::string utf8 = "\xe4\xb8\xad\xe6\x96\x87";
    QVERIFY(IO::decodeTextName(utf8) == utf8);
#if OCC_VERSION_HEX >= OCC_VERSION_CHECK(7, 5, 0)
    QVERIFY(IO::decodeTextName("\xd6\xd0\xce\xc4") == utf8);
    QVERIFY(IO::decodeTextName("caf\xe9") == "caf\xc3\xa9");
#endif
}

void TestIO::importModel_data()
{
    QTest::addColumn<QString>("filename");
    QTest::newRow("empty solid") << QStringLiteral("empty_solid.stl");
    QTest::newRow("PLY point list") << QStringLiteral("point_list.ply");
    for (const char* name : { "cube.step", "cube.iges", "cube.brep", "cube.stla", "cube.stlb", "cube.obj", "blender-credit.ply" })
        QTest::newRow(name) << QString::fromLatin1(name);
#if OCC_VERSION_HEX >= 0x070900
    QTest::newRow("UTF-16 OBJ") << QStringLiteral("utf16be.obj");
    QTest::newRow("VRML Switch") << QStringLiteral("switch.wrl");
#ifdef OPENCASCADE_HAVE_RAPIDJSON
    QTest::newRow("glTF media type") << QStringLiteral("embedded.gltf");
#ifdef VEXO_HAVE_ASSIMP
    QTest::newRow("empty scene") << QStringLiteral("empty_scene.gltf");
    QTest::newRow("glTF strip") << QStringLiteral("strip.gltf");
#if OCC_VERSION_HEX < 0x080000
    QTest::newRow("meshopt") << QStringLiteral("compressed.gltf");
    QTest::newRow("glTF quantization") << QStringLiteral("quantized.gltf");
#endif
#endif
#endif
    QTest::newRow("VRML ambient intensity") << QStringLiteral("ambient_overflow.wrl");
#endif
#ifdef VEXO_HAVE_ASSIMP
    QTest::newRow("camera only") << QStringLiteral("camera_only.dae");
    QTest::newRow("OBJ lines") << QStringLiteral("edge_only.obj");
    QTest::newRow("OBJ points") << QStringLiteral("points_only.obj");
    QTest::newRow("3MF empty sibling") << QStringLiteral("empty_and_valid.3mf");
#endif
}

void TestIO::importModel()
{
    QFETCH(QString, filename);
    const FilePath path = FilePath("tests/inputs") / filename.toStdString();
    auto app = makeOccHandle<Application>();
    auto doc = app->newDocument();
    QVERIFY(m_ioSystem->importInDocument().targetDocument(doc).withFilepath(path).execute());
    QVERIFY(doc->entityCount() > 0);
    QVERIFY(!doc->firstEntityNodeLabel().IsNull());
    if (filename == "empty_scene.gltf" || filename == "empty_solid.stl" || filename == "camera_only.dae") {
        QVERIFY(!XCaf::isShape(doc->firstEntityNodeLabel()));
        return;
    }
    if (filename == "point_list.ply")
        return;
    const auto shape = doc->xcaf().shape(doc->firstEntityNodeLabel());
    if (filename == "edge_only.obj")
        QVERIFY(TopExp_Explorer(shape, TopAbs_EDGE).More());
    if (filename == "points_only.obj")
        QVERIFY(TopExp_Explorer(shape, TopAbs_VERTEX).More());
    if (filename == "quantized.gltf" || filename == "strip.gltf"
            || filename == "embedded.gltf" || filename == "compressed.gltf") {
        TopExp_Explorer faces(shape, TopAbs_FACE);
        QVERIFY(faces.More());
        TopLoc_Location loc;
        const auto mesh = BRep_Tool::Triangulation(TopoDS::Face(faces.Current()), loc);
        QVERIFY(!mesh.IsNull());
        QCOMPARE(mesh->NbTriangles(), filename == "strip.gltf" ? 2 : 1);
        if (filename == "quantized.gltf" || filename == "compressed.gltf") {
            const auto a = mesh->Node(1).Transformed(loc.Transformation());
            const auto b = mesh->Node(2).Transformed(loc.Transformation());
            const double expected = filename == "compressed.gltf" ? 2. : 1.;
            QVERIFY(std::abs(a.Distance(b) - expected) < 1.e-6);
        }
    }
}

void TestIO::offDimension()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    for (const char* header : { "nOFF\t3\t3 1 0", "nOFF\n3\n3 1 0", "nOFF 2 3 1 0" }) {
        QFile file(dir.filePath("dimension.off"));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(header);
        file.write("\n0 0 0\n1 0 0\n0 1 0\n3 0 1 2\n");
        file.close();
        auto app = makeOccHandle<Application>();
        auto doc = app->newDocument();
        const bool expected = !QByteArray(header).startsWith("nOFF 2");
        QCOMPARE(m_ioSystem->importInDocument().targetDocument(doc)
                     .withFilepath(file.fileName().toStdString()).execute(), expected);
        QCOMPARE(doc->entityCount(), expected ? 1 : 0);
    }
}

void TestIO::invalidOffFaces()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    for (const char* face : { "3 0 1", "3 0 1 3", "3 0 -1 2", "0", "" }) {
        QFile file(dir.filePath("broken.off"));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("OFF\n3 1 0\n0 0 0\n1 0 0\n0 1 0\n");
        file.write(face);
        file.close();
        auto app = makeOccHandle<Application>();
        auto doc = app->newDocument();
        QVERIFY(!m_ioSystem->importInDocument().targetDocument(doc)
                         .withFilepath(file.fileName().toStdString()).execute());
        QCOMPARE(doc->entityCount(), 0);
    }
}

void TestIO::shortAxisEllipseArc()
{
    auto app = makeOccHandle<Application>();
    auto doc = app->newDocument();
    QVERIFY(m_ioSystem->importInDocument().targetDocument(doc)
                    .withFilepath("tests/inputs/short_axis_arc.dxf").execute());
    QVERIFY(doc->entityCount() > 0);
    TopExp_Explorer edges(doc->xcaf().shape(doc->firstEntityNodeLabel()), TopAbs_EDGE);
    QVERIFY(edges.More());
    double first, last;
    const auto curve = BRep_Tool::Curve(TopoDS::Edge(edges.Current()), first, last);
    QVERIFY(!curve.IsNull());
    QVERIFY(curve->Value(first).Distance(gp_Pnt(3, 4, 0)) < 1.e-6);
    QVERIFY(curve->Value(last).Distance(gp_Pnt(-8, 6, 0)) < 1.e-6);
}

void TestIO::failedImportPreservesModel()
{
    auto app = makeOccHandle<Application>();
    auto doc = app->newDocument();
    const FilePath valid = "tests/inputs/cube.step";
    const FilePath missing = "tests/inputs/nonexistent-model.step";
    QVERIFY(m_ioSystem->importInDocument().targetDocument(doc).withFilepath(valid).execute());
    const auto count = doc->entityCount();
    QVERIFY(count > 0);
    const auto original = doc->firstEntityNodeLabel();
    QVERIFY(!m_ioSystem->importInDocument().targetDocument(doc).withFilepath(missing).execute());
    QCOMPARE(doc->entityCount(), count);
    QCOMPARE(doc->firstEntityNodeLabel(), original);
}

void TestIO::IO_gltfTransform_test()
{
#if OCC_VERSION_HEX >= 0x070500
    auto app = makeOccHandle<Application>();
    auto doc = app->newDocument();
    const auto sphere = BRepPrimAPI_MakeSphere(10.).Shape();
    BRepMesh_IncrementalMesh initial(sphere, 1.);
    const auto part = doc->newEntityShapeLabel();
    doc->xcaf().setShape(part, sphere);
    const auto assembly = doc->newEntityShapeLabel();
    doc->xcaf().setShape(assembly, BRepUtils::makeEmptyCompound());
    gp_Trsf placement;
    placement.SetTranslation(gp_Vec(100, 0, 0));
    doc->xcaf().shapeTool()->AddComponent(assembly, part, TopLoc_Location(placement));
    doc->xcaf().shapeTool()->UpdateAssemblies();
    doc->addEntityTreeNode(assembly);
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const ApplicationItem item(doc);
    for (bool matrix : { true, false }) {
        IO::OccGltfWriter writer;
        writer.parameters().format = IO::OccGltfWriter::Format::Json;
        writer.parameters().transformationFormat = matrix ? RWGltf_WriterTrsfFormat_Mat4 : RWGltf_WriterTrsfFormat_TRS;
        writer.parameters().forceExportUV = matrix;
        QVERIFY(writer.transfer({ &item, 1 }, nullptr));
        QFile file(dir.filePath("part.gltf"));
        QVERIFY(writer.writeFile(file.fileName().toStdString(), nullptr));
        QVERIFY(file.open(QIODevice::ReadOnly));
        const auto json = file.readAll();
        QCOMPARE(json.contains("\"matrix\""), matrix);
        QCOMPARE(json.contains("\"translation\""), !matrix);
        QCOMPARE(json.contains("\"TEXCOORD_0\""), matrix);
    }
#else
    QSKIP("glTF export requires OCCT 7.5");
#endif
}

void TestIO::IO_stlRemesh_test()
{
    auto app = makeOccHandle<Application>();
    auto doc = app->newDocument();
    const auto sphere = BRepPrimAPI_MakeSphere(10.).Shape();
    BRepMesh_IncrementalMesh initial(sphere, 1., false, 0.8);
    const auto face = TopoDS::Face(TopExp_Explorer(sphere, TopAbs_FACE).Current());
    TopLoc_Location loc;
    const auto original = BRep_Tool::Triangulation(face, loc);
    QVERIFY(!original.IsNull());
    const auto label = doc->newEntityShapeLabel();
    doc->xcaf().setShape(label, sphere);
    doc->addEntityTreeNode(label);
    auto props = IO::OccStlWriter::createProperties(nullptr);
    double angle = 0.8;
    IO::OccStlWriter::setMesher(props.get(), [&](const TopoDS_Shape& shape, TaskProgress*) {
        BRepMesh_IncrementalMesh remesh(shape, 1., false, angle);
    });
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const auto file = dir.filePath("sphere.stl");
    auto exportSphere = [&] {
        return m_ioSystem->exportApplicationItems().targetFile(file.toStdString())
                .targetFormat(IO::Format_STL).withItem(ApplicationItem{doc})
                .withParameters(props.get()).execute();
    };
    QVERIFY(exportSphere());
    const auto coarseSize = QFileInfo(file).size();
    angle = 0.1;
    QVERIFY(exportSphere());
    QVERIFY(QFileInfo(file).size() > coarseSize);
    QVERIFY(BRep_Tool::Triangulation(face, loc) == original);
}

void TestIO::IO_meshOnlyCadExport_test()
{
    auto app = makeOccHandle<Application>();
    auto doc = app->newDocument();
    QVERIFY(m_ioSystem->importInDocument().targetDocument(doc)
            .withFilepath("tests/inputs/face_trsf_scale_almost_1.stl").execute());
    QVERIFY(doc->entityCount() > 0);
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    for (auto format : { IO::Format_STEP, IO::Format_IGES }) {
        const auto file = dir.filePath(format == IO::Format_STEP ? "part.step" : "part.iges");
        QVERIFY(!m_ioSystem->exportApplicationItems().targetFile(file.toStdString())
                .targetFormat(format).withItem(ApplicationItem{doc}).execute());
        QVERIFY(!QFile::exists(file));
    }
}

void TestIO::IO_stepDensity_test()
{
    QFile cube("tests/inputs/cube.step");
    QVERIFY(cube.open(QIODevice::ReadOnly));
    const QByteArray source = cube.readAll();
    struct DensityCase { const char* prefix; const char* value; double expected; };
    const DensityCase cases[] = {
        { "$", "7850000.", 7850. },
        { ".KILO.", "7850.", 7850. },
        { ".KILO.", "\n  2.7E+3\n", 2700. }
    };
    for (const auto& sample : cases) {
        QByteArray data = source;
        QByteArray material = R"(#400 = PROPERTY_DEFINITION('material','',#5);
#401 = PROPERTY_DEFINITION_REPRESENTATION(#400,#402);
#402 = REPRESENTATION('material',(#403,#404),#345);
#403 = DESCRIPTIVE_REPRESENTATION_ITEM('Steel','Steel');
/* #404 = MEASURE_REPRESENTATION_ITEM('density',NUMERIC_MEASURE(1.),#405); */
#404 = MEASURE_REPRESENTATION_ITEM('density',NUMERIC_MEASURE(VALUE),#405);
#405 = DERIVED_UNIT((#406,#407));
#406 = DERIVED_UNIT_ELEMENT(#408,1.);
#407 = DERIVED_UNIT_ELEMENT(#409,-3.);
#408 = ( MASS_UNIT() NAMED_UNIT(*) SI_UNIT(PREFIX,.GRAM.) );
#409 = ( LENGTH_UNIT() NAMED_UNIT(*) SI_UNIT($,.METRE.) );
)";
        material.replace("PREFIX", sample.prefix);
        material.replace("VALUE", sample.value);
        data.insert(data.lastIndexOf("ENDSEC;"), material);
        QTemporaryFile file("tests/outputs/density-XXXXXX.step");
        QVERIFY(file.open());
        QCOMPARE(file.write(data), qint64(data.size()));
        file.close();
        auto app = makeOccHandle<Application>();
        auto doc = app->newDocument();
        const FilePath path = file.fileName().toStdString();
        QVERIFY(m_ioSystem->importInDocument().targetDocument(doc).withFilepath(path).execute());
        QCOMPARE(XCaf::shapeMaterialDensity(doc->firstEntityNodeLabel()).value(), sample.expected);
    }
}

void TestIO::IO_Reload_bugGitHub332_test()
{
    auto app = makeOccHandle<Application>();
    DocumentPtr doc = app->newDocument();

    // Import file in document
    const FilePath docFilePath = "tests/inputs/#332_file.stp";
    {
        const bool okImport = m_ioSystem->importInDocument().targetDocument(doc).withFilepath(docFilePath).execute();
        QVERIFY(okImport);
        QCOMPARE(doc->entityCount(), 1);
        const TDF_Label entityLabel = doc->firstEntityNodeLabel();
        QCOMPARE(to_stdString(CafUtils::labelAttrStdName(entityLabel)), std::string{"Root"});
        QVERIFY(XCaf::isShapeAssembly(entityLabel));
        QCOMPARE(XCaf::shapeComponents(entityLabel).Size(), 3);
        for (const TDF_Label& componentLabel : XCaf::shapeComponents(entityLabel)) {
            QVERIFY(XCaf::isShapeComponent(componentLabel));
            QVERIFY(XCaf::isShapeReference(componentLabel));
        }

        QCOMPARE(doc->xcaf().topLevelFreeShapes().Size(), 1);
        QCOMPARE(doc->xcaf().topLevelFreeShapes().First(), entityLabel);
    }

    // Clear document: destroy all entities
    while (doc->entityCount() > 0)
        doc->destroyEntity(doc->firstEntityNodeId());

    QCOMPARE(doc->entityCount(), 0);
    QCOMPARE(doc->xcaf().topLevelFreeShapes().Size(), 0);

    // Import file again in document
    {
        const bool okImport = m_ioSystem->importInDocument().targetDocument(doc).withFilepath(docFilePath).execute();
        QVERIFY(okImport);
        QCOMPARE(doc->entityCount(), 1);
        const TDF_Label entityLabel = doc->firstEntityNodeLabel();
        QVERIFY(XCaf::isShapeAssembly(entityLabel));
        QCOMPARE(XCaf::shapeComponents(entityLabel).Size(), 3);
        QCOMPARE(doc->xcaf().topLevelFreeShapes().Size(), 1);
        QCOMPARE(doc->xcaf().topLevelFreeShapes().First(), entityLabel);
    }
}

void TestIO::IO_probeFormat_test()
{
    QFETCH(QString, strFilePath);
    QFETCH(IO::Format, expectedPartFormat);

    QCOMPARE(m_ioSystem->probeFormat(strFilePath.toStdString()), expectedPartFormat);
}

void TestIO::IO_probeFormat_test_data()
{
    QTest::addColumn<QString>("strFilePath");
    QTest::addColumn<IO::Format>("expectedPartFormat");

    QTest::newRow("cube.step") << "tests/inputs/cube.step" << IO::Format_STEP;
    QTest::newRow("cube.iges") << "tests/inputs/cube.iges" << IO::Format_IGES;
    QTest::newRow("cube.brep") << "tests/inputs/cube.brep" << IO::Format_OCCBREP;
    QTest::newRow("bezier_curve.brep") << "tests/inputs/vexo_bezier_curve.brep" << IO::Format_OCCBREP;
    QTest::newRow("cube.stla") << "tests/inputs/cube.stla" << IO::Format_STL;
    QTest::newRow("cube.stlb") << "tests/inputs/cube.stlb" << IO::Format_STL;
    QTest::newRow("cube.obj") << "tests/inputs/cube.obj" << IO::Format_OBJ;
    QTest::newRow("cube.ply") << "tests/inputs/cube.ply" << IO::Format_PLY;
    QTest::newRow("cube.off") << "tests/inputs/cube.off" << IO::Format_OFF;
    QTest::newRow("cube.wrl") << "tests/inputs/cube.wrl" << IO::Format_VRML;
}

void TestIO::IO_probeFormatDirect_test()
{
    char fileSample[1024];
    IO::System::FormatProbeInput input;

    auto fnSetProbeInput = [&](const FilePath& fp) {
        std::memset(fileSample, 0, std::size(fileSample));
        std::ifstream ifstr;
        ifstr.open(fp, std::ios::in | std::ios::binary);
        ifstr.read(fileSample, std::size(fileSample));

        input.filepath = fp;
        input.contentsBegin = std::string_view(fileSample, ifstr.gcount());
        input.hintFullSize = filepathFileSize(fp);
    };

    fnSetProbeInput("tests/inputs/cube.step");
    QCOMPARE(IO::probeFormat_STEP(input), IO::Format_STEP);

    fnSetProbeInput("tests/inputs/cube.iges");
    QCOMPARE(IO::probeFormat_IGES(input), IO::Format_IGES);

    fnSetProbeInput("tests/inputs/cube.brep");
    QCOMPARE(IO::probeFormat_OCCBREP(input), IO::Format_OCCBREP);

    fnSetProbeInput("tests/inputs/cube.stla");
    QCOMPARE(IO::probeFormat_STL(input), IO::Format_STL);

    fnSetProbeInput("tests/inputs/cube.stlb");
    QCOMPARE(IO::probeFormat_STL(input), IO::Format_STL);

    fnSetProbeInput("tests/inputs/cube.obj");
    QCOMPARE(IO::probeFormat_OBJ(input), IO::Format_OBJ);

    fnSetProbeInput("tests/inputs/cube.ply");
    QCOMPARE(IO::probeFormat_PLY(input), IO::Format_PLY);

    fnSetProbeInput("tests/inputs/cube.off");
    QCOMPARE(IO::probeFormat_OFF(input), IO::Format_OFF);
}

void TestIO::IO_OccStaticVariablesRollback_test()
{
    QFETCH(QString, varName);
    QFETCH(QVariant, varInitValue);
    QFETCH(QVariant, varChangeValue);

    auto fnStaticVariableType = [](QVariant value) {
        switch (value.type()) {
        case QVariant::Int: return Interface_ParamInteger;
        case QVariant::Double: return Interface_ParamReal;
        case QVariant::String: return Interface_ParamText;
        default: return Interface_ParamMisc;
        }
    };
    auto fnStaticVariableValue = [](const char* varName, QVariant::Type valueType) -> QVariant {
        switch (valueType) {
        case QVariant::Int: return Interface_Static::IVal(varName);
        case QVariant::Double: return Interface_Static::RVal(varName);
        case QVariant::String: return Interface_Static::CVal(varName);
        default: return {};
        }
    };

    QCOMPARE(varInitValue.type(), varChangeValue.type());
    const QByteArray bytesVarName = varName.toLatin1();
    const char* cVarName = bytesVarName.constData();
    const QByteArray bytesVarInitValue = varInitValue.toString().toLatin1();
    Interface_Static::Init("VEXO", cVarName, fnStaticVariableType(varInitValue), bytesVarInitValue.constData());
    QVERIFY(Interface_Static::IsPresent(cVarName));
    QCOMPARE(fnStaticVariableValue(cVarName, varInitValue.type()), varInitValue);

    {
        IO::OccStaticVariablesRollback rollback;
        if (varChangeValue.type() == QVariant::Int)
            rollback.change(cVarName, varChangeValue.toInt());
        else if (varChangeValue.type() == QVariant::Double)
            rollback.change(cVarName, varChangeValue.toDouble());
        else if (varChangeValue.type() == QVariant::String)
            rollback.change(cVarName, varChangeValue.toString().toStdString());

        QCOMPARE(fnStaticVariableValue(cVarName, varChangeValue.type()), varChangeValue);
    }

    QCOMPARE(fnStaticVariableValue(cVarName, varInitValue.type()), varInitValue);
}

void TestIO::IO_OccStaticVariablesRollback_test_data()
{
    QTest::addColumn<QString>("varName");
    QTest::addColumn<QVariant>("varInitValue");
    QTest::addColumn<QVariant>("varChangeValue");

    QTest::newRow("var_int1") << "vexo.test.variable_int1" << QVariant(25) << QVariant(40);
    QTest::newRow("var_int2") << "vexo.test.variable_int2" << QVariant(0) << QVariant(5);
    QTest::newRow("var_double1") << "vexo.test.variable_double1" << QVariant(1.5) << QVariant(4.5);
    QTest::newRow("var_double2") << "vexo.test.variable_double2" << QVariant(50.7) << QVariant(25.8);
    QTest::newRow("var_str1") << "vexo.test.variable_str1" << QVariant("") << QVariant("value");
    QTest::newRow("var_str2") << "vexo.test.variable_str2" << QVariant("foo") << QVariant("blah");
}

void TestIO::IO_bugGitHub166_test()
{
    QFETCH(QString, strInputFilePath);
    QFETCH(QString, strOutputFilePath);
    QFETCH(IO::Format, outputFormat);

    auto app = makeOccHandle<Application>();
    DocumentPtr doc = app->newDocument();
    const bool okImport = m_ioSystem->importInDocument()
            .targetDocument(doc)
            .withFilepath(strInputFilePath.toStdString())
            .execute()
        ;
    QVERIFY(okImport);
    QVERIFY(doc->entityCount() > 0);

    const bool okExport = m_ioSystem->exportApplicationItems()
            .targetFile(strOutputFilePath.toStdString())
            .targetFormat(outputFormat)
            .withItem(ApplicationItem{doc})
            .execute()
        ;
    QVERIFY(okExport);
    app->closeDocument(doc);

    doc = app->newDocument();
    const bool okImportOutput = m_ioSystem->importInDocument()
            .targetDocument(doc)
            .withFilepath(strOutputFilePath.toStdString())
            .execute()
        ;
    QVERIFY(okImportOutput);
    QVERIFY(doc->entityCount() > 0);
}

void TestIO::IO_bugGitHub166_test_data()
{
    QTest::addColumn<QString>("strInputFilePath");
    QTest::addColumn<QString>("strOutputFilePath");
    QTest::addColumn<IO::Format>("outputFormat");

    QTest::newRow("PLY->STL") << "tests/inputs/cube.ply" << "tests/outputs/cube.stl" << IO::Format_STL;
    QTest::newRow("STL->PLY") << "tests/inputs/cube.stla" << "tests/outputs/cube.ply" << IO::Format_PLY;

#if OCC_VERSION_HEX >= 0x070400
    QTest::newRow("OBJ->PLY") << "tests/inputs/cube.obj" << "tests/outputs/cube.ply" << IO::Format_PLY;
    QTest::newRow("OBJ->STL") << "tests/inputs/cube.obj" << "tests/outputs/cube.stl" << IO::Format_STL;
#  ifdef OPENCASCADE_HAVE_RAPIDJSON
    QTest::newRow("glTF->PLY") << "tests/inputs/cube.gltf" << "tests/outputs/cube.ply" << IO::Format_PLY;
    QTest::newRow("glTF->STL") << "tests/inputs/cube.gltf" << "tests/outputs/cube.stl" << IO::Format_STL;
#  endif
#endif

#if OCC_VERSION_HEX >= 0x070600
    QTest::newRow("PLY->OBJ") << "tests/inputs/cube.ply" << "tests/outputs/cube.obj" << IO::Format_OBJ;
    QTest::newRow("STL->OBJ") << "tests/inputs/cube.stla" << "tests/outputs/cube.obj" << IO::Format_OBJ;
#  ifdef OPENCASCADE_HAVE_RAPIDJSON
    QTest::newRow("glTF->OBJ") << "tests/inputs/cube.gltf" << "tests/outputs/cube.obj" << IO::Format_OBJ;
    QTest::newRow("OBJ->glTF") << "tests/inputs/cube.obj" << "tests/outputs/cube.glTF" << IO::Format_GLTF;
#  endif
#endif
}

void TestIO::IO_bugGitHub258_test()
{
    auto app = makeOccHandle<Application>();
    DocumentPtr doc = app->newDocument();
    const bool okImport = m_ioSystem->importInDocument()
            .targetDocument(doc)
            .withFilepath("tests/inputs/#258_cube.off")
            .execute()
        ;
    QVERIFY(okImport);
    QVERIFY(doc->entityCount() == 1);

    const TopoDS_Shape shape = doc->xcaf().shape(doc->firstEntityNodeLabel());
    const TopoDS_Face& face = TopoDS::Face(shape);
    TopLoc_Location locFace;
    auto triangulation = BRep_Tool::Triangulation(face, locFace);
    QVERIFY(!triangulation.IsNull());
    QCOMPARE(triangulation->NbNodes(), 24);
    QCOMPARE(triangulation->NbTriangles(), 12);
}

void TestIO::IO_dxfReplaceTextControlCodes_test()
{
    QFETCH(QString, strInput);
    QFETCH(QString, strOutput);

    std::string str = strInput.toStdString();
    IO::DxfReader::replaceTextControlCodes(&str);
    QCOMPARE(QString::fromStdString(str), strOutput);
}

void TestIO::IO_dxfReplaceTextControlCodes_test_data()
{
    QTest::addColumn<QString>("strInput");
    QTest::addColumn<QString>("strOutput");

    QTest::newRow("test1") << "Temperature: 37%%dC  Diameter: %%c45mm" << "Temperature: 37°C  Diameter: Ø45mm";
    QTest::newRow("test2") << "Percent %%%" << "Percent %";
    QTest::newRow("test3") << "%%d%%c%%p%%%%%o%%u%%k" << "°Ø±%";
    QTest::newRow("test4") << "char %%" << "char %%";
    QTest::newRow("test5") << "%%" << "%%";
    QTest::newRow("test6") << "Weird %%1 %%12 %%200 %%245 %%45589" << "Weird %%1 %%12 ? ? ?89";
    QTest::newRow("test7") << "%%oText%%o and %%uother%%u" << "Text and other";
    QTest::newRow("test8") << "%%D%%C%%P%%%%%O%%U%%K" << "°Ø±%";
    QTest::newRow("test9") << "Unsupported:\"%%a %%!\" OK:%%p" << "Unsupported:\"%%a %%!\" OK:±";
    QTest::newRow("test10") << "abc %% " << "abc %% ";
    QTest::newRow("test11") << "%%12Z%%12Z" << "%%12Z%%12Z";
    QTest::newRow("test12") << "%%d abc %%uDEF%%u GHI %%p" << "° abc DEF GHI ±";
    QTest::newRow("test13") << "%%c中文%%c" << "Ø中文Ø";
    QTest::newRow("test14") << "%%c%%uX" << "ØX";
    QTest::newRow("test15") << "%%cé%%c" << "ØéØ";
    QTest::newRow("test16") << "%%o%%c" << "Ø";
}

void TestIO::IO_dxfGetPlainMText_test()
{
    QFETCH(QString, strInput);
    QFETCH(QString, strOutput);

    const std::string strActual = IO::DxfReader::getPlainMText(strInput.toStdString());
    QCOMPARE(QString::fromStdString(strActual), strOutput);
}

void TestIO::IO_dxfGetPlainMText_test_data()
{
    QTest::addColumn<QString>("strInput");
    QTest::addColumn<QString>("strOutput");

    QTest::newRow("basic-braces-H-W-P")
        << "{ \\H1.5x;Big }\\P Normal \\W0.8;Small"
        << "Big\n Normal Small";

    QTest::newRow("underline-overscore")
        << "\\LUnder\\l line \\OOver\\o line"
        << "Under line Over line";

    //QTest::newRow("stacked-simple")
    //    << "\\S10^3; et \\S1/2; et \\SA ^ B ;"
    //    << "10/3 et 1/2 et A/B";

    QTest::newRow("colors-aci-rgb")
        << "\\C1;Red \\c16711680;RedRGB"
        << "Red RedRGB";

    QTest::newRow("font-switch")
        << "\\fNoto Sans|b1;Bold text \\fArial|b0;fine"
        << "Bold text fine";

    QTest::newRow("unicode-uplus")
        << "Deg: \\U+00B0 Dia: \\U+00D8 Breve: \\U+0103"
        << "Deg: ° Dia: Ø Breve: ă";

    QTest::newRow("text-control-codes")
        << "T=37%%dC  D=%%c45  Tol=%%p  Percent=%%%"
        << "T=37°C  D=Ø45  Tol=±  Percent=%";

    QTest::newRow("tab-stops")
        << "Before \\pt0.24,17;X and \\pxt0.24,17;Y After"
        << "Before X and Y After";

    //QTest::newRow("optional-semicolon")
    //    << "\\A2Align haut \\C7Blanc \\c255RGB \\H2xGrand"
    //    << "Align haut Blanc RGB Grand";

    QTest::newRow("unknown-seqs")
        << "Keep \\Zhere and { } keep \\\\X too"
        << "Keep \\Zhere and  keep \\\\X too";

    //QTest::newRow("unicode-surrogate")
    //    << "Bad \\U+D800 ok"
    //    << "Bad ? ok";

    QTest::newRow("caret-codes_0") << "A^IB^JC^MZ" << "A\tB\nCZ";
    QTest::newRow("caret-codes_1") << "X^IY^JZ^M." << "X\tY\nZ.";

    QTest::newRow("unicode-plus")
        << "A\\U+00B0B \\U+00D8 C \\U+0103"
        << "A°B Ø C ă";

    QTest::newRow("unicode-unchanged") << "X \\U+010 Y" << "X \\U+010 Y";
}

void TestIO::IO_dxfLwPolylineClosedDuplicateLastVertex_test()
{
    auto app = makeOccHandle<Application>();
    DocumentPtr doc = app->newDocument();

    const bool okImport = m_ioSystem->importInDocument()
        .targetDocument(doc)
        .withFilepath("tests/inputs/lwpolyline_closed_duplicate_last_vertex.dxf")
        .execute();
    QVERIFY(okImport);
    QCOMPARE(doc->entityCount(), 1);
}

void TestIO::initTestCase()
{
    m_ioSystem = new IO::System;

#ifdef VEXO_HAVE_ASSIMP
    m_ioSystem->addFactoryReader(IO::AssimpFactoryReader::create());
#endif
    m_ioSystem->addFactoryReader(std::make_unique<IO::DxfFactoryReader>());
    m_ioSystem->addFactoryReader(std::make_unique<IO::OccFactoryReader>());
    m_ioSystem->addFactoryReader(std::make_unique<IO::OffFactoryReader>());
    m_ioSystem->addFactoryReader(std::make_unique<IO::PlyFactoryReader>());

    m_ioSystem->addFactoryWriter(std::make_unique<IO::OccFactoryWriter>());
    m_ioSystem->addFactoryWriter(std::make_unique<IO::OffFactoryWriter>());
    m_ioSystem->addFactoryWriter(std::make_unique<IO::PlyFactoryWriter>());

    IO::addPredefinedFormatProbes(m_ioSystem);
}

void TestIO::cleanupTestCase()
{
    delete m_ioSystem;
    m_ioSystem = nullptr;
}

} // namespace Vexo
