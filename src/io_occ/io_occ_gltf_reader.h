/****************************************************************************
** Copyright (c) 2016, Fougue SAS <https://www.fougue.pro>
** Modifications Copyright (c) 2026, Cranyozen
** SPDX-License-Identifier: BSD-2-Clause
****************************************************************************/

#pragma once

#include "io_occ_base_mesh.h"
#include <RWGltf_CafReader.hxx>

namespace Vexo::IO {

// OpenCascade-based reader for glTF format
// Requires OpenCascade >= v7.4.0
class OccGltfReader : public OccBaseMeshReader {
public:
    OccGltfReader();
    bool readFile(const FilePath& filepath, TaskProgress* progress) override;
    TDF_LabelSequence transfer(DocumentPtr doc, TaskProgress* progress) override;

    static std::unique_ptr<PropertyGroup> createProperties(PropertyGroup* parentGroup);
    void applyProperties(const PropertyGroup* params) override;

    // Parameters

    struct Parameters : public OccBaseMeshReader::Parameters {
        bool skipEmptyNodes = true;
        bool useMeshNameAsFallback = true;
    };
    OccGltfReader::Parameters& parameters() override { return m_params; }
    const OccGltfReader::Parameters& constParameters() const override { return m_params; }

protected:
    void applyParameters() override;
    void retryFailedRead(const FilePath& filepath, TaskProgress* progress) override;

private:
    class Properties;
    std::unique_ptr<Reader> m_alternate;
    bool m_emptyScene = false;
    Parameters m_params;
#if OCC_VERSION_HEX >= OCC_VERSION_CHECK(7, 9, 0) && OCC_VERSION_HEX < OCC_VERSION_CHECK(8, 0, 0)
    class MeshReader : public RWGltf_CafReader {
    public:
        double positionScale = 0.;
        std::string manifest;
        bool performMesh(std::istream& stream, const TCollection_AsciiString& file,
                         const Message_ProgressRange& progress, bool probe) override;
        OccHandle<RWMesh_TriangulationReader> createMeshReaderContext() const override;
    };
    MeshReader m_reader;
#else
    RWGltf_CafReader m_reader;
#endif
};

} // namespace Vexo::IO
