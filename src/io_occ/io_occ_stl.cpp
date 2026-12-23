/****************************************************************************
** Copyright (c) 2016, Fougue SAS <https://www.fougue.pro>
** SPDX-License-Identifier: BSD-2-Clause
****************************************************************************/

#include "io_occ_stl.h"

#include "../base/application_item.h"
#include "../base/brep_utils.h"
#include "../base/caf_utils.h"
#include "../base/triangulation_annex_data.h"
#include "../base/document.h"
#include "../base/filepath_conv.h"
#include "../base/io_system.h"
#include "../base/messenger.h"
#include "../base/occ_progress_indicator.h"
#include "../base/property_enumeration.h"
#include "../base/task_progress.h"
#include "../base/tkernel_utils.h"

#include <BRep_Builder.hxx>
#include <BRepBuilderAPI_Copy.hxx>
#include <Standard_Failure.hxx>
#include <BRepTools.hxx>
#include <RWStl.hxx>
#include <StlAPI_Writer.hxx>
#include <TDataStd_Name.hxx>
#include <TopoDS_Compound.hxx>

namespace Vexo::IO {

namespace {

// Prefer the 30 degree merge angle where OCCT supports it.
template<typename Progress>
auto readStl(const char* path, const Progress& progress, int)
    -> decltype(RWStl::ReadFile(path, 0.5235987755982988, progress))
{
    return RWStl::ReadFile(path, 0.5235987755982988, progress);
}

template<typename Progress>
auto readStl(const char* path, const Progress& progress, long)
{
    return RWStl::ReadFile(path, progress);
}

TopoDS_Shape asShape(const DocumentPtr& doc)
{
    TopoDS_Shape shape;

    if (doc->entityCount() == 1) {
        shape = XCaf::shape(doc->firstEntityNodeLabel());
    }
    else if (doc->entityCount() > 1) {
        TopoDS_Compound cmpd = BRepUtils::makeEmptyCompound();
        for (TreeNodeId nodeId : doc->allEntityNodeIds())
            BRepUtils::addShape(&cmpd, XCaf::shape(doc->modelTreeNodeLabel(nodeId)));

        shape = cmpd;
    }

    return shape;
}

} // namespace

struct OccStlWriterI18N {
    VEXO_DECLARE_TEXT_ID_FUNCTIONS(Vexo::IO::OccStlWriterI18N)
};

class OccStlWriter::Properties : public PropertyGroup {
public:
    explicit Properties(PropertyGroup* parentGroup)
        : PropertyGroup(parentGroup)
    {
        this->targetFormat.mutableEnumeration().changeTrContext(OccStlWriterI18N::textIdContext());
    }

    void restoreDefaults() override {
        this->targetFormat.setValue(Format::Binary);
    }

    PropertyEnum<OccStlWriter::Format> targetFormat{ this, OccStlWriterI18N::textId("targetFormat") };
    Mesher mesher;
};

bool OccStlReader::readFile(const FilePath& filepath, TaskProgress* progress)
{
    auto indicator = makeOccHandle<OccProgressIndicator>(progress);
    m_baseFilename = filepath.stem();
    m_mesh = readStl(filepath.u8string().c_str(), TKernelUtils::start(indicator), 0);
    return !m_mesh.IsNull();
}

TDF_LabelSequence OccStlReader::transfer(DocumentPtr doc, TaskProgress* /*progress*/)
{
    if (m_mesh.IsNull())
        return {};

    const TDF_Label entityLabel = doc->newEntityShapeLabel();
    doc->xcaf().setShape(entityLabel, BRepUtils::makeFace(m_mesh));
    TriangulationAnnexData::Set(entityLabel); // IMPORTANT: pure mesh part marker!
    TDataStd_Name::Set(entityLabel, filepathTo<TCollection_ExtendedString>(m_baseFilename));
    return CafUtils::makeLabelSequence({ entityLabel });
}

bool OccStlWriter::transfer(gsl::span<const ApplicationItem> appItems, TaskProgress* progress)
{
    m_shape = BRepUtils::makeEmptyCompound();
    System::visitUniqueItems(appItems, [=](const ApplicationItem& appItem) {
        if (appItem.isDocument()) {
            BRepUtils::addShape(&m_shape, asShape(appItem.document()));
        }
        else if (appItem.isDocumentTreeNode()) {
            const TDF_Label label = appItem.documentTreeNode().label();
            if (XCaf::isShape(label))
                BRepUtils::addShape(&m_shape, XCaf::shape(label));
        }
    });

    if (!TopExp_Explorer(m_shape, TopAbs_FACE).More())
        return false;

    // Rebuild only the export copy. The live viewer still uses the original mesh.
    if (m_mesher) {
        bool hasGeometry = false;
        BRepUtils::forEachSubFace(m_shape, [&](const TopoDS_Face& face) {
            hasGeometry |= BRepUtils::isGeometric(face);
        });
        if (hasGeometry) {
            try {
                // Copy meshes too so mixed assemblies retain triangulation-only parts.
                BRepBuilderAPI_Copy copy(m_shape, true, true);
                m_shape = copy.Shape();
                BRepTools::Clean(m_shape);
                m_mesher(m_shape, progress);
            }
            catch (const Standard_Failure& error) {
                this->messenger()->emitError(error.GetMessageString());
                return false;
            }
        }
    }
    return true;
}

bool OccStlWriter::writeFile(const FilePath& filepath, [[maybe_unused]]TaskProgress* progress)
{
    if (!m_shape.IsNull()) {
        bool facesMeshed = true;
        BRepUtils::forEachSubFace(m_shape, [&](const TopoDS_Face& face) {
            TopLoc_Location loc;
            const auto& mesh = BRep_Tool::Triangulation(face, loc);
            if (mesh.IsNull())
                facesMeshed = false;
        });
        if (!facesMeshed) {
#if OCC_VERSION_HEX <= OCC_VERSION_CHECK(7, 3, 0)
            this->messenger()->emitError(OccStlWriterI18N::textIdTr("Not all BRep faces are meshed"));
            return false; // Continuing would crash
#else
            this->messenger()->emitWarning(OccStlWriterI18N::textIdTr("Not all BRep faces are meshed"));
#endif
        }

        StlAPI_Writer writer;
        writer.ASCIIMode() = m_params.format == Format::Ascii;
        const std::string strFilepath = filepath.u8string();
#if OCC_VERSION_HEX >= OCC_VERSION_CHECK(7, 5, 0)
        auto indicator = makeOccHandle<OccProgressIndicator>(progress);
        return writer.Write(m_shape, strFilepath.c_str(), TKernelUtils::start(indicator));
#else
        return writer.Write(m_shape, strFilepath.c_str());
#endif
    }

    return false;
}

std::unique_ptr<PropertyGroup> OccStlWriter::createProperties(PropertyGroup* parentGroup)
{
    return std::make_unique<Properties>(parentGroup);
}

void OccStlWriter::setMesher(PropertyGroup* properties, Mesher mesher)
{
    if (auto ptr = dynamic_cast<Properties*>(properties))
        ptr->mesher = std::move(mesher);
}

void OccStlWriter::applyProperties(const PropertyGroup* params)
{
    auto ptr = dynamic_cast<const Properties*>(params);
    if (ptr) {
        m_params.format = ptr->targetFormat;
        m_mesher = ptr->mesher;
    }
}

} // namespace Vexo::IO
