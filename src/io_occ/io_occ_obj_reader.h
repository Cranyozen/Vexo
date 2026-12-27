/****************************************************************************
** Copyright (c) 2016, Fougue SAS <https://www.fougue.pro>
** Modifications Copyright (c) 2026, Cranyozen
** SPDX-License-Identifier: BSD-2-Clause
****************************************************************************/

#pragma once

#include "io_occ_base_mesh.h"
#include <RWObj_CafReader.hxx>

namespace Vexo::IO {

// OpenCascade-based reader for Wavefront OBJ format
// Requires OpenCascade >= v7.4.0
class OccObjReader : public OccBaseMeshReader {
public:
    OccObjReader();

    static std::unique_ptr<PropertyGroup> createProperties(PropertyGroup* parentGroup);
    void applyProperties(const PropertyGroup* params) override;

    // Parameters

    struct Parameters : public OccBaseMeshReader::Parameters {
        bool singlePrecisionVertexCoords = false;
    };
    OccObjReader::Parameters& parameters() override { return m_params; }
    const OccObjReader::Parameters& constParameters() const override { return m_params; }

protected:
    void applyParameters() override;
#if OCC_VERSION_HEX >= OCC_VERSION_CHECK(7, 9, 0)
    void retryFailedRead(const FilePath& filepath, TaskProgress* progress) override;
#endif

private:
    class Properties;
    Parameters m_params;
    RWObj_CafReader m_reader;
};

} // namespace Vexo::IO
