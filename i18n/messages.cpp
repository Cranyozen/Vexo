namespace {
double dummy = 0;
}

#include "src/graphics/graphics_object_driver.h"
#include "src/io_gmio/io_gmio_amf_writer.cpp"
#include "src/io_image/io_image.cpp"
#include "src/io_occ/io_occ_common.h"
#include "src/io_occ/io_occ_stl.cpp"
#include "src/io_occ/io_occ_gltf_writer.cpp"
#include "src/io_ply/io_ply_writer.cpp"
#include "src/app/app_module.h"
#include "src/app/widget_model_tree_builder_xde.h"

static void messages() {
    // App
    Vexo::AppModuleProperties::textId("SI");
    Vexo::AppModuleProperties::textId("ImperialUK");

    Vexo::AppModuleProperties::textId("VeryCoarse");
    Vexo::AppModuleProperties::textId("Coarse");
    Vexo::AppModuleProperties::textId("Normal");
    Vexo::AppModuleProperties::textId("Precise");
    Vexo::AppModuleProperties::textId("VeryPrecise");
    Vexo::AppModuleProperties::textId("UserDefined");

    Vexo::AppModuleProperties::textId("None");
    Vexo::AppModuleProperties::textId("ReloadIfUserConfirm");
    Vexo::AppModuleProperties::textId("ReloadSilently");

    Vexo::WidgetModelTreeBuilder_Xde::textId("Instance");
    Vexo::WidgetModelTreeBuilder_Xde::textId("Product");
    Vexo::WidgetModelTreeBuilder_Xde::textId("Both");

    // Graphics
    Vexo::GraphicsObjectDriverI18N::textId("GraphicsShapeObjectDriver");
    Vexo::GraphicsObjectDriverI18N::textId("GraphicsMeshObjectDriver");
    Vexo::GraphicsObjectDriverI18N::textId("GraphicsPointCloudObjectDriver");

    // I/O
    Vexo::IO::GmioAmfWriter::Properties::textId("Decimal");
    Vexo::IO::GmioAmfWriter::Properties::textId("Scientific");
    Vexo::IO::GmioAmfWriter::Properties::textId("Shortest");

    Vexo::IO::OccCommon::textId("Undefined"); // RWMesh_CoordinateSystem_Undefined
    Vexo::IO::OccCommon::textId("posYfwd_posZup"); // RWMesh_CoordinateSystem_Zup
    Vexo::IO::OccCommon::textId("negZfwd_posYup"); // RWMesh_CoordinateSystem_Yup

    Vexo::IO::OccCommon::textId("Undefined");
    Vexo::IO::OccCommon::textId("Micrometer");
    Vexo::IO::OccCommon::textId("Millimeter");
    Vexo::IO::OccCommon::textId("Centimeter");
    Vexo::IO::OccCommon::textId("Meter");
    Vexo::IO::OccCommon::textId("Kilometer");
    Vexo::IO::OccCommon::textId("Inch");
    Vexo::IO::OccCommon::textId("Foot");
    Vexo::IO::OccCommon::textId("Mile");

    Vexo::IO::OccStlWriterI18N::textId("Ascii");
    Vexo::IO::OccStlWriterI18N::textId("Binary");

    Vexo::IO::OccGltfWriter::Properties::textId("Json");
    Vexo::IO::OccGltfWriter::Properties::textId("Binary");

    Vexo::IO::PlyWriterI18N::textId("Ascii");
    Vexo::IO::PlyWriterI18N::textId("Binary");

    Vexo::IO::ImageWriterI18N::textId("Perspective");
    Vexo::IO::ImageWriterI18N::textId("Orthographic");

    Vexo::IO::ImageWriterI18N::textId("None");
    Vexo::IO::ImageWriterI18N::textId("Horizontal");
    Vexo::IO::ImageWriterI18N::textId("Vertical");
    Vexo::IO::ImageWriterI18N::textId("DiagonalTopLeftBottomRight");
    Vexo::IO::ImageWriterI18N::textId("DiagonalTopRightBottomLeft");
    Vexo::IO::ImageWriterI18N::textId("Radial");
    Vexo::IO::ImageWriterI18N::textId("GraphicsShapeObjectDriver_displayMode");
    Vexo::IO::ImageWriterI18N::textId("GraphicsMeshObjectDriver_displayMode");
}
