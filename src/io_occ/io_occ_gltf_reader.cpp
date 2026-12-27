/****************************************************************************
** Copyright (c) 2016, Fougue SAS <https://www.fougue.pro>
** Modifications Copyright (c) 2026, Cranyozen
** SPDX-License-Identifier: BSD-2-Clause
****************************************************************************/

#include "io_occ_gltf_reader.h"
#include "../base/property_builtins.h"
#include "../base/occ_progress_indicator.h"
#include "../base/task_progress.h"
#include "../base/document.h"
#include "../base/messenger.h"
#include <TDataStd_Name.hxx>
#include <common/vexo_config.h>
#if OCC_VERSION_HEX >= OCC_VERSION_CHECK(7, 9, 0) && OCC_VERSION_HEX < OCC_VERSION_CHECK(8, 0, 0)
#include <RWGltf_TriangulationReader.hxx>
#endif
#include <fstream>
#include <sstream>
#if defined(VEXO_HAVE_ASSIMP) && defined(VEXO_SW_XML)
#include "../io_assimp/io_assimp_reader.h"
#include "gltf_meshopt.h"
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#endif

namespace Vexo::IO {

#if OCC_VERSION_HEX >= OCC_VERSION_CHECK(7, 9, 0) && OCC_VERSION_HEX < OCC_VERSION_CHECK(8, 0, 0)
namespace {
class QuantizedReader : public RWGltf_TriangulationReader {
public:
    explicit QuantizedReader(double scale) : m_scale(scale) {}

private:
    double m_scale;
    bool readBuffer(const OccHandle<RWGltf_GltfLatePrimitiveArray>& source,
                    const OccHandle<Poly_Triangulation>& mesh, std::istream& input,
                    const RWGltf_GltfAccessor& accessor, const RWGltf_GltfArrayType type) const override
    {
        if (type != RWGltf_GltfArrayType_Position || accessor.ComponentType != RWGltf_GltfAccessorCompType_UInt16
                || accessor.Type != RWGltf_GltfAccessorLayout_Vec3)
            return RWGltf_TriangulationReader::readBuffer(source, mesh, input, accessor, type);

        const int stride = accessor.ByteStride ? accessor.ByteStride : 6;
        if (stride < 6 || stride > 252 || accessor.Count <= 0 || accessor.Count > INT_MAX
                || !setNbPositionNodes(mesh, int(accessor.Count)))
            return false;

        // KHR_mesh_quantization stores unnormalized values in mesh coordinates.
        // Bake the decoding scale here, before OCCT drops non-rigid placements.
        unsigned char bytes[6];
        auto component = [&](int i) { return bytes[i] | (int(bytes[i + 1]) << 8); };
        for (int i = 0; i < accessor.Count; ++i) {
            if (i && stride > 6)
                input.ignore(stride - 6);
            if (!input.read(reinterpret_cast<char*>(bytes), sizeof(bytes)))
                return false;
            gp_Pnt p(component(0) * m_scale, component(2) * m_scale, component(4) * m_scale);
            myCoordSysConverter.TransformPosition(p.ChangeCoord());
            setNodePosition(mesh, i + 1, p);
        }
        return true;
    }
};
}

bool OccGltfReader::MeshReader::performMesh(std::istream& stream, const TCollection_AsciiString& file,
                                             const Message_ProgressRange& progress, bool probe)
{
    if (manifest.empty())
        return RWGltf_CafReader::performMesh(stream, file, progress, probe);

    std::istringstream input(manifest);
    return RWGltf_CafReader::performMesh(input, file, progress, probe);
}

OccHandle<RWMesh_TriangulationReader> OccGltfReader::MeshReader::createMeshReaderContext() const
{
    if (positionScale == 0.)
        return RWGltf_CafReader::createMeshReaderContext();

    auto reader = makeOccHandle<QuantizedReader>(positionScale);
    reader->SetDoublePrecision(myIsDoublePrecision);
    reader->SetCoordinateSystemConverter(myCoordSysConverter);
    reader->SetToSkipDegenerates(false);
    reader->SetToPrintDebugMessages(myToPrintDebugMessages);
    return reader;
}
#endif

class OccGltfReader::Properties : public OccBaseMeshReaderProperties {
    VEXO_DECLARE_TEXT_ID_FUNCTIONS(Vexo::IO::OccGltfReader::Properties)
public:
    explicit Properties(PropertyGroup* parentGroup)
        : OccBaseMeshReaderProperties(parentGroup)
    {
        this->skipEmptyNodes.setDescription(
            textIdTr("Ignore nodes without geometry(`Yes` by default)")
        );
        this->useMeshNameAsFallback.setDescription(
            textIdTr("Use mesh name in case if node name is empty(`Yes` by default)")
        );
    }

    void restoreDefaults() override
    {
        OccBaseMeshReaderProperties::restoreDefaults();
        this->skipEmptyNodes.setValue(true);
        this->useMeshNameAsFallback.setValue(true);
    }

    PropertyBool skipEmptyNodes{ this, textId("skipEmptyNodes") };
    PropertyBool useMeshNameAsFallback{ this, textId("useMeshNameAsFallback") };
};

OccGltfReader::OccGltfReader()
    : OccBaseMeshReader(m_reader)
{
}

std::unique_ptr<PropertyGroup> OccGltfReader::createProperties(PropertyGroup* parentGroup)
{
    return std::make_unique<Properties>(parentGroup);
}

void OccGltfReader::applyProperties(const PropertyGroup* params)
{
    OccBaseMeshReader::applyProperties(params);
    auto ptr = dynamic_cast<const Properties*>(params);
    if (ptr) {
        m_params.useMeshNameAsFallback = ptr->useMeshNameAsFallback;
        m_params.skipEmptyNodes = ptr->skipEmptyNodes;
    }
}

bool OccGltfReader::readFile(const FilePath& filepath, TaskProgress* progress)
{
    m_alternate.reset();
    m_emptyScene = false;
#if OCC_VERSION_HEX >= OCC_VERSION_CHECK(7, 9, 0) && OCC_VERSION_HEX < OCC_VERSION_CHECK(8, 0, 0)
    m_reader.positionScale = 0.;
    m_reader.manifest.clear();
#endif
#if defined(VEXO_HAVE_ASSIMP) && defined(VEXO_SW_XML)
    // OCCT can silently omit points, line loops and strips. Inspect only
    // textual glTF manifests, leaving ordinary triangle scenes on OCCT.
    QFile file(QString::fromUtf8(filepath.u8string().c_str()));
    if (file.fileName().endsWith(".gltf", Qt::CaseInsensitive)
            && file.open(QIODevice::ReadOnly) && file.size() <= 16 * 1024 * 1024) {
        const auto data = file.readAll();
        if (!data.contains("\"meshes\"") || data.contains("\"mode\"")
                || data.contains("KHR_mesh_quantization") || data.contains("meshopt_compression")) {
            auto root = QJsonDocument::fromJson(data).object();
            const auto accessors = root.value("accessors").toArray();
            const auto scenes = root.value("scenes").toArray();
            const int scene = root.value("scene").toInt(0);
            const bool noMesh = !root.contains("meshes") && scene >= 0 && scene < scenes.size()
                    && scenes.at(scene).isObject() && root.value("asset").toObject().value("version") == "2.0";
            if (noMesh && !root.contains("nodes") && scenes.at(scene).toObject().isEmpty()
                    && !root.contains("extensions") && !root.contains("animations")) {
                m_emptyScene = true;
                return true;
            }
            bool alternate = noMesh && !root.value("animations").toArray().isEmpty();
#if OCC_VERSION_HEX >= OCC_VERSION_CHECK(7, 9, 0) && OCC_VERSION_HEX < OCC_VERSION_CHECK(8, 0, 0)
            if (data.contains("meshopt_compression")) {
                if (!Private::expandMeshopt(root, QFileInfo(file).dir())) {
                    if (!root.value("extensionsRequired").toArray().contains("KHR_meshopt_compression")
                            && !root.value("extensionsRequired").toArray().contains("EXT_meshopt_compression"))
                        return OccBaseMeshReader::readFile(filepath, progress);
                    this->messenger()->emitError("Unable to decode required meshopt buffers");
                    return false;
                }
                m_reader.manifest = QJsonDocument(root).toJson(QJsonDocument::Compact).toStdString();
            }
            const auto required = root.value("extensionsRequired").toArray();
            bool quantized = required.contains("KHR_mesh_quantization")
                    && !required.contains("EXT_meshopt_compression")
                    && !required.contains("KHR_meshopt_compression");
#endif
            for (const auto mesh : root.value("meshes").toArray()) {
                for (const auto item : mesh.toObject().value("primitives").toArray()) {
                    const auto p = item.toObject();
                    const int mode = p.value("mode").toInt(4);
                    const int pos = p.value("attributes").toObject().value("POSITION").toInt(-1);
#if OCC_VERSION_HEX >= OCC_VERSION_CHECK(7, 9, 0) && OCC_VERSION_HEX < OCC_VERSION_CHECK(8, 0, 0)
                    if (pos < 0 || pos >= accessors.size() || accessors.at(pos).toObject().value("normalized").toBool()
                            || accessors.at(pos).toObject().value("componentType").toInt() != 5123)
                        quantized = false;
#endif
                    const int index = p.value("indices").toInt(pos);
                    if (index < 0 || index >= accessors.size())
                        continue;
                    const int count = accessors.at(index).toObject().value("count").toInt();
                    if (mode != 4 && mode >= 0 && mode <= 6 && count >= (mode == 0 ? 1 : mode < 4 ? 2 : 3))
                        alternate = true;
                }
            }
#if OCC_VERSION_HEX >= OCC_VERSION_CHECK(7, 9, 0) && OCC_VERSION_HEX < OCC_VERSION_CHECK(8, 0, 0)
            if (quantized && !alternate) {
                // A single decoding scale can be applied only to mesh leaves
                // that agree on that scale. Keep parent placement intact.
                auto nodes = root.value("nodes").toArray();
                double scale = 0.;
                for (int i = 0; i < nodes.size(); ++i) {
                    auto node = nodes.at(i).toObject();
                    if (!node.contains("mesh"))
                        continue;
                    const auto xyz = node.value("scale").toArray();
                    const double x = xyz.size() == 3 ? xyz.at(0).toDouble() : 0.;
                    if (xyz.size() != 3 || x <= 0. || xyz.at(1).toDouble() != x || xyz.at(2).toDouble() != x
                            || (scale != 0. && scale != x) || node.contains("children") || node.contains("matrix")) {
                        scale = 0.;
                        break;
                    }
                    scale = x;
                    node.remove("scale");
                    nodes.replace(i, node);
                }
                if (scale > 0.) {
                    root.insert("nodes", nodes);
                    m_reader.positionScale = scale;
                    m_reader.manifest = QJsonDocument(root).toJson(QJsonDocument::Compact).toStdString();
                }
            }
#endif
            if (alternate) {
                auto reader = std::make_unique<AssimpReader>();
                reader->setMessenger(this->messenger());
                if (reader->readFile(filepath, progress)) {
                    m_alternate = std::move(reader);
                    return true;
                }
            }
        }
    }
#endif
    return OccBaseMeshReader::readFile(filepath, progress);
}

TDF_LabelSequence OccGltfReader::transfer(DocumentPtr doc, TaskProgress* progress)
{
    if (m_emptyScene) {
        const auto label = doc->newEntityLabel();
        TDataStd_Name::Set(label, "Empty glTF scene");
        this->messenger()->emitWarning("The glTF scene contains no nodes");
        TDF_LabelSequence labels;
        labels.Append(label);
        return labels;
    }
    if (m_alternate)
        return m_alternate->transfer(doc, progress);
    return OccBaseMeshReader::transfer(doc, progress);
}

void OccGltfReader::retryFailedRead(const FilePath& filepath, TaskProgress* progress)
{
#if OCC_VERSION_HEX >= OCC_VERSION_CHECK(7, 9, 0)
    // OCCT accepts application/octet-stream but rejects the equivalent
    // glTF buffer media type. Only rewrite the data URI prefix in memory.
    std::ifstream file(filepath, std::ios::binary);
    if (!file || file.peek() == 'g')
        return;
    std::stringstream normalized;
    std::string line;
    constexpr std::string_view prefix = "data:application/gltf-buffer;base64,";
    bool changed = false;
    while (std::getline(file, line)) {
        if (TaskProgress::isAbortRequested(progress))
            return;
        for (auto pos = line.find(prefix); pos != std::string::npos; pos = line.find(prefix, pos + 1)) {
            line.replace(pos, prefix.size(), "data:application/octet-stream;base64,");
            changed = true;
        }
        normalized << line << '\n';
    }
    if (changed && file.eof() && !file.bad() && normalized.good()) {
        auto indicator = makeOccHandle<OccProgressIndicator>(progress);
        m_reader.Perform(normalized, TKernelUtils::start(indicator), filepath.u8string().c_str());
    }
#else
    (void)filepath;
    (void)progress;
#endif
}

void OccGltfReader::applyParameters()
{
    OccBaseMeshReader::applyParameters();
    m_reader.SetSkipEmptyNodes(m_params.skipEmptyNodes);
    m_reader.SetMeshNameAsFallback(m_params.useMeshNameAsFallback);
}

} // namespace Vexo::IO
