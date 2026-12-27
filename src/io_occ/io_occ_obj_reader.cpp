/****************************************************************************
** Copyright (c) 2016, Fougue SAS <https://www.fougue.pro>
** Modifications Copyright (c) 2026, Cranyozen
** SPDX-License-Identifier: BSD-2-Clause
****************************************************************************/

#include "io_occ_obj_reader.h"
#include "../base/property_builtins.h"
#include "../base/occ_progress_indicator.h"
#include <sstream>
#ifdef VEXO_SW_XML
#include <QFile>
#include <QTextStream>
#endif

namespace Vexo::IO {

class OccObjReader::Properties : public OccBaseMeshReaderProperties {
    VEXO_DECLARE_TEXT_ID_FUNCTIONS(Vexo::IO::OccObjReader::Properties)
public:
    explicit Properties(PropertyGroup* parentGroup)
        : OccBaseMeshReaderProperties(parentGroup)
    {
        this->singlePrecisionVertexCoords.setDescription(
            textId("Single precision flag for reading vertex data(coordinates)").tr()
        );
    }

    void restoreDefaults() override
    {
        OccBaseMeshReaderProperties::restoreDefaults();
        this->singlePrecisionVertexCoords.setValue(false);
    }

    PropertyBool singlePrecisionVertexCoords{ this, textId("singlePrecisionVertexCoords") };
};

OccObjReader::OccObjReader()
    : OccBaseMeshReader(m_reader, true /*recoverNames*/)
{
}

std::unique_ptr<PropertyGroup> OccObjReader::createProperties(PropertyGroup* parentGroup)
{
    return std::make_unique<Properties>(parentGroup);
}

void OccObjReader::applyProperties(const PropertyGroup* params)
{
    OccBaseMeshReader::applyProperties(params);
    auto ptr = dynamic_cast<const Properties*>(params);
    if (ptr) {
        m_params.singlePrecisionVertexCoords = ptr->singlePrecisionVertexCoords;
    }
}

void OccObjReader::applyParameters()
{
    OccBaseMeshReader::applyParameters();
    m_reader.SetSinglePrecision(m_params.singlePrecisionVertexCoords);
}

#if OCC_VERSION_HEX >= OCC_VERSION_CHECK(7, 9, 0)
void OccObjReader::retryFailedRead(const FilePath& filepath, TaskProgress* progress)
{
#ifdef VEXO_SW_XML
    QFile file(QString::fromUtf8(filepath.u8string().c_str()));
    if (!file.open(QIODevice::ReadOnly))
        return;
    const auto bom = file.peek(2);
    if (bom != "\xFE\xFF" && bom != "\xFF\xFE")
        return;

    QTextStream text(&file);
    std::istringstream utf8(text.readAll().toUtf8().toStdString());
    auto indicator = makeOccHandle<OccProgressIndicator>(progress);
    m_reader.Perform(utf8, TKernelUtils::start(indicator), filepath.u8string().c_str());
#else
    (void)filepath;
    (void)progress;
#endif
}
#endif

} // namespace Vexo::IO
