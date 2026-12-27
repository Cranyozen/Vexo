/****************************************************************************
** Copyright (c) 2016, Fougue SAS <https://www.fougue.pro>
** Modifications Copyright (c) 2026, Cranyozen
** SPDX-License-Identifier: BSD-2-Clause
****************************************************************************/

#pragma once

#include "io_occ_base_mesh.h"
#include <VrmlAPI_CafReader.hxx>

namespace Vexo::IO {

// OpenCascade-based reader for VRML file format
// Requires OpenCascade >= v7.7.0
class OccVrmlReader : public OccBaseMeshReader {
public:
    OccVrmlReader();

    static std::unique_ptr<PropertyGroup> createProperties(PropertyGroup* parentGroup);

    OccBaseMeshReader::Parameters& parameters() override { return m_params; }
    const OccBaseMeshReader::Parameters& constParameters() const override { return m_params; }

private:
#if OCC_VERSION_HEX >= OCC_VERSION_CHECK(7, 9, 0)
    void retryFailedRead(const FilePath& filepath, TaskProgress* progress) override;
#endif
    VrmlAPI_CafReader m_reader;
    OccBaseMeshReader::Parameters m_params;
};

} // namespace Vexo::IO
