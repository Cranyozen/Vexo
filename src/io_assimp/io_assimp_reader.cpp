/****************************************************************************
** Copyright (c) 2016, Fougue SAS <https://www.fougue.pro>
** Modifications Copyright (c) 2026, Cranyozen
** SPDX-License-Identifier: BSD-2-Clause
****************************************************************************/

#include "io_assimp_reader.h"
#include <TDataStd_UAttribute.hxx>
#include "../base/garment_marker.h"
#include "../base/text_name.h"
#include "../base/brep_utils.h"
#include "../base/caf_utils.h"
#include "../base/cpp_utils.h"
#include "../base/document.h"
#include "../base/filepath_conv.h"
#include "../base/math_utils.h"
#include "../base/mesh_utils.h"
#include "../base/messenger.h"
#include "../base/occ_handle.h"
#include "../base/property.h"
#include "../base/string_conv.h"
#include "../base/task_progress.h"
#include "../base/tkernel_utils.h"
#include "../base/xcaf.h"

#include <assimp/scene.h>
#include <cmath>
#include "../bambu/bambu.h"
#include <assimp/Importer.hpp>
#include <assimp/ProgressHandler.hpp>
#include <assimp/postprocess.h>

#include <fmt/format.h>

#include <algorithm>
#include <cassert>
#include <iostream>
#include <fstream>
#include <cstring>
#include <unordered_map>

#include <gp_Quaternion.hxx>
#include <gp_Trsf.hxx>
#include <BRep_Builder.hxx>
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakeVertex.hxx>
#include <Image_Texture.hxx>
#include <Poly_Triangulation.hxx>
#include <TDataStd_Name.hxx>
#include <XCAFDoc_VisMaterial.hxx>
#include <XCAFDoc_VisMaterialCommon.hxx>
#include <XCAFDoc_VisMaterialPBR.hxx>

//#define VEXO_ASSIMP_READER_HANDLE_SCALING 1

namespace Vexo::IO {

namespace {

struct AssimpReaderI18N {
    VEXO_DECLARE_TEXT_ID_FUNCTIONS(Vexo::IO::AssimpReaderI18N)
};

// Retrieve the scaling component in assimp matrix 'trsf'
aiVector3D aiMatrixScaling(const aiMatrix4x4& trsf)
{
    aiVector3D scaling;
    aiQuaternion rotation;
    aiVector3D position;
    trsf.Decompose(scaling, rotation, position);
    return scaling;
}

bool hasScaleFactor(const aiVector3D& scaling)
{
    return (!MathUtils::fuzzyEqual(scaling.x, 1)
            || !MathUtils::fuzzyEqual(scaling.y, 1)
            || !MathUtils::fuzzyEqual(scaling.z, 1)
            || scaling.x < 0. || scaling.y < 0. || scaling.z < 0.
           );
}

// Visit each node in Assimp tree and call 'fnCallback'
void deep_aiNodeVisit(
        const aiNode* node,
        const std::function<void(const aiNode*)>& fnPreCallback,
        const std::function<void(const aiNode*)>& fnPostCallback = nullptr
    )
{
    if (fnPreCallback)
        fnPreCallback(node);

    for (unsigned ichild = 0; ichild < node->mNumChildren; ++ichild)
        deep_aiNodeVisit(node->mChildren[ichild], fnPreCallback, fnPostCallback);

    if (fnPostCallback)
        fnPostCallback(node);
}

// Check if Assimp tree from 'node' contains a transformation having scale
bool deep_aiNodeTransformationHasScaling(const aiNode* node)
{
    bool hasScaling = false;
    deep_aiNodeVisit(node, [&](const aiNode* node) {
        if (!hasScaling) {
            const aiVector3D scaling = aiMatrixScaling(node->mTransformation);
            hasScaling =
                !MathUtils::fuzzyEqual(scaling.x, 1)
                || !MathUtils::fuzzyEqual(scaling.y, 1)
                || !MathUtils::fuzzyEqual(scaling.z, 1)
                || scaling.x < 0. || scaling.y < 0. || scaling.z < 0.
            ;
        }
    });

    return hasScaling;
}

void deep_aiScenePrint(std::ostream& outs, const aiScene* scene)
{
    auto fnIndent = [](std::ostream& outs, int depth) -> std::ostream& {
        for (int i = 0; i < depth * 4; ++i)
            outs << ' ';
        return outs;
    };

    outs << "#animation: " << scene->mNumAnimations << std::endl;
    outs << "#camera: " << scene->mNumCameras<< std::endl;
    outs << "#light: " << scene->mNumLights<< std::endl;
    outs << "#mesh: " << scene->mNumMeshes<< std::endl;
    outs << "#material: " << scene->mNumMaterials<< std::endl;
    // TODO Skeleton data is available in assimp >= 5.2.5
    //      Add detection in CMakeLists.txt
    // outs << "#skeleton: " << scene->mNumSkeletons<< std::endl;
    outs << "#texture: " << scene->mNumTextures<< std::endl;
    outs << std::endl;

    for (unsigned ianim = 0; ianim < scene->mNumAnimations; ++ianim) {
        const aiAnimation* anim = scene->mAnimations[ianim];
        outs << "Animation" << ianim << std::endl;
        outs << "    name: '" << anim->mName.C_Str() << "'\n";
        outs << "    duration: " << anim->mDuration << "\n";
        outs << "    ticksPerSecond: " << anim->mTicksPerSecond << "\n";
        outs << "    #channel: " << anim->mNumChannels << "\n";
        outs << "    #meshChannel: " << anim->mNumMeshChannels << "\n";
        outs << "    #morphMeshChannel: " << anim->mNumMorphMeshChannels << "\n";
        for (unsigned ichannel = 0; ichannel < anim->mNumChannels; ++ichannel) {
            const aiNodeAnim* iNodeAnim = anim->mChannels[ichannel];
            outs << "    NodeAnim" << ichannel << "\n";
            outs << "        nodeName: '" << iNodeAnim->mNodeName.C_Str() << "'\n";
            outs << "        #posKey: " << iNodeAnim->mNumPositionKeys << "\n";
            outs << "        #rotKey: " << iNodeAnim->mNumRotationKeys << "\n";
            outs << "        #scaleKey: " << iNodeAnim->mNumScalingKeys << "\n";
#if 0
            outs << "        ScalingKeys" << "\n";
            for (unsigned iKey = 0; iKey < iNodeAnim->mNumScalingKeys; ++iKey) {
                const aiVector3D& vec = iNodeAnim->mScalingKeys[iKey].mValue;
                outs << "            " << vec.x << ", " << vec.y << ", " << vec.z << "\n";
            }
#endif
        }

        outs << std::endl;
    }

    for (unsigned imesh = 0; imesh < scene->mNumMeshes; ++imesh) {
        const aiMesh* mesh = scene->mMeshes[imesh];
        outs << "Mesh" << imesh << "\n"
             << "    name: '" << mesh->mName.C_Str() << "'\n"
             << "    materialid: " << mesh->mMaterialIndex << "\n"
             << "    #vert: " << mesh->mNumVertices << "\n"
             << "    #face: " << mesh->mNumFaces << "\n"
             << "    #bone: " << mesh->mNumBones << "\n";
        for (unsigned ibone = 0; ibone < mesh->mNumBones; ++ibone) {
            const aiBone* bone = mesh->mBones[ibone];
            outs << "    Bone" << ibone << "\n"
                 << "        name: '" << bone->mName.C_Str() << "'\n"
                 << "        #weight: " << bone->mNumWeights
                 << "\n";
        }
    }

    outs << "\nScene graph:\n" ;
    int nodeDepth = 0;
    deep_aiNodeVisit(
        scene->mRootNode,
        [&](const aiNode* node) {
            fnIndent(outs, nodeDepth);
            outs << node->mName.C_Str() << " {";
            if (node->mNumMeshes)
                outs << "#mesh:" << node->mNumMeshes << " ";

            if (node->mNumChildren)
                outs << "#child:" << node->mNumChildren;

            outs << "}\n";
            if (node->mMetaData) {
                fnIndent(outs, nodeDepth) << "  ";
                outs << "->metada " << " #prop:" << node->mMetaData->mNumProperties;
                for (unsigned ikey = 0; ikey < node->mMetaData->mNumProperties; ++ikey) {
                    outs << " key:'" << node->mMetaData->mKeys[ikey].C_Str() << "'";
                }

                outs << "\n";
            }

            for (unsigned imesh = 0; imesh < node->mNumMeshes; ++imesh) {
                const aiMesh* mesh = scene->mMeshes[node->mMeshes[imesh]];
                fnIndent(outs, nodeDepth) << "  ";
                outs << "->mesh" << imesh << " '" << mesh->mName.C_Str() << "'"
                     << " meshid:" << node->mMeshes[imesh]
                     << "\n";
            }

            ++nodeDepth;
        },
        [&](const aiNode*) { --nodeDepth; }
    );

    outs << std::endl;
}

// Returns the Quantity_Color object equivalent to assimp 'color'
Quantity_Color toOccColor(const aiColor4D& color, Quantity_TypeOfColor colorType = Quantity_TOC_RGB)
{
    return Quantity_Color(color.r, color.g, color.b, colorType);
}

// Create an OpenCascade Image_Texture object from assimp texture
OccHandle<Image_Texture> createOccTexture(const aiTexture* texture)
{
    const auto textureWidth = texture->mWidth;
    const auto textureHeight = texture->mHeight;
    const auto textureSize = textureHeight == 0 ? textureWidth : 4 * textureWidth * textureHeight;
    auto buff = makeOccHandle<NCollection_Buffer>(
        NCollection_BaseAllocator::CommonBaseAllocator(),
        textureSize
    );
    auto textureData = reinterpret_cast<const Standard_Byte*>(texture->pcData);
    std::copy(textureData, textureData + textureSize, buff->ChangeData());
    return new Image_Texture(buff, texture->mFilename.C_Str());
}

// Indexed 3MF meshes share vertices even across sharp corners. Keep a separate
// normal for each crease group, weighting by corner angle rather than face count.
OccHandle<Poly_Triangulation> creaseMesh(const aiMesh* mesh)
{
    struct Group { unsigned source; int next; gp_XYZ axis, sum; };
    std::vector<int> head(mesh->mNumVertices,-1);
    std::vector<Group> groups;
    groups.reserve(mesh->mNumVertices);
    std::vector<Poly_Triangle> faces;
    faces.reserve(mesh->mNumFaces);
    constexpr double cosLimit = 0.8660254037844386; // 30 degrees
    for (unsigned i=0; i<mesh->mNumFaces; ++i) {
        const auto& face = mesh->mFaces[i];
        if (face.mNumIndices!=3) continue;
        gp_XYZ p[3];
        for (int j=0;j<3;++j) {
            const auto& v=mesh->mVertices[face.mIndices[j]];
            p[j].SetCoord(v.x,v.y,v.z);
        }
        gp_XYZ n=(p[1]-p[0]).Crossed(p[2]-p[0]);
        const double length=n.Modulus();
        if (length>0.) n.Divide(length);
        else n.SetCoord(0.,0.,1.);
        int ids[3];
        for (int j=0;j<3;++j) {
            const unsigned src=face.mIndices[j];
            int g=head[src];
            while (g>=0 && groups[g].axis.Dot(n)<cosLimit) g=groups[g].next;
            if (g<0) {
                g=int(groups.size());
                groups.push_back({src,head[src],n,gp_XYZ(0.,0.,0.)});
                head[src]=g;
            }
            const auto u=p[(j+1)%3]-p[j], v=p[(j+2)%3]-p[j];
            groups[g].sum += n * std::atan2(length,u.Dot(v));
            ids[j]=g+1;
        }
        faces.emplace_back(ids[0],ids[1],ids[2]);
    }
    if (faces.empty())
        return {};

    const bool uv=mesh->HasTextureCoords(0) && mesh->mNumUVComponents[0]==2;
    auto tri=makeOccHandle<Poly_Triangulation>(int(groups.size()),int(faces.size()),uv);
    MeshUtils::allocateNormals(tri);
    for (int i=0;i<int(groups.size());++i) {
        const auto& g=groups[i];
        const auto& p=mesh->mVertices[g.source];
        MeshUtils::setNode(tri,i+1,{p.x,p.y,p.z});
        const auto n=g.sum.Modulus()>1.e-12 ? g.sum.Normalized() : g.axis;
        MeshUtils::setNormal(tri,i+1,MeshUtils::Poly_Triangulation_NormalType{
            float(n.X()),float(n.Y()),float(n.Z())});
        if (uv) {
            const auto& t=mesh->mTextureCoords[0][g.source];
            MeshUtils::setUvNode(tri,i+1,t.x,t.y);
        }
    }
    for (int i=0;i<int(faces.size());++i) MeshUtils::setTriangle(tri,i+1,faces[i]);
    return tri;
}

// Create an OpenCascade Poly_Triangulation object from assimp mesh
// The input 'mesh' is assumed to contain only triangles
OccHandle<Poly_Triangulation> createOccTriangulation(const aiMesh* mesh)
{
    assert(mesh != nullptr);
    assert(mesh->mPrimitiveTypes & aiPrimitiveType_TRIANGLE);

    const unsigned textureIndex = 0;
    const bool hasUvNodes = mesh->HasTextureCoords(textureIndex) && mesh->mNumUVComponents[textureIndex] == 2;
    auto triangulation = makeOccHandle<Poly_Triangulation>(mesh->mNumVertices, mesh->mNumFaces, hasUvNodes);

    for (unsigned i = 0; i < mesh->mNumVertices; ++i) {
        const aiVector3D& vertex = mesh->mVertices[i];
        MeshUtils::setNode(triangulation, i + 1, { vertex.x, vertex.y, vertex.z });
    }

    for (unsigned i = 0; i < mesh->mNumFaces; ++i) {
        const auto indices = mesh->mFaces[i].mIndices;
        assert(mesh->mFaces[i].mNumIndices == 3);
        MeshUtils::setTriangle(triangulation, i + 1, Poly_Triangle(indices[0] + 1, indices[1] + 1, indices[2] + 1));
    }

    if (mesh->HasNormals()) {
        MeshUtils::allocateNormals(triangulation);
        for (unsigned i = 0; i < mesh->mNumVertices; ++i) {
            using OccNormal = MeshUtils::Poly_Triangulation_NormalType;
            const aiVector3D& normal = mesh->mNormals[i];
            MeshUtils::setNormal(triangulation, i + 1, OccNormal{ normal.x, normal.y, normal.z });
        }
    }

    if (hasUvNodes) {
        for (unsigned i = 0; i < mesh->mNumVertices; i++) {
            const aiVector3D& t = mesh->mTextureCoords[textureIndex][i];
            MeshUtils::setUvNode(triangulation, i + 1, t.x, t.y);
        }
    }

    return triangulation;
}

// Provides assimp progress handler for TaskProgress
class AssimpProgressHandler : public Assimp::ProgressHandler {
public:
    explicit AssimpProgressHandler(TaskProgress* progress)
        : m_progress(progress)
    {}

    bool Update(float percent = -1.f) override
    {
        if (TaskProgress::isAbortRequested(m_progress))
            return false;

        if (percent > 0)
            m_progress->setValue(percent * 100);

        return true;
    }

private:
    TaskProgress* m_progress = nullptr;
};

} // namespace

// --
// Blender 2.62 stored unused CustomDataLayer slots alongside active ones.
// Some files have stale pointers in those slots. Assimp traverses the entire
// allocation. Only clear the unused tail of verified 64-bit mesh layer blocks.
static bool clearUnusedBlendLayers(const FilePath& path, std::vector<char>& bytes)
{
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    const auto size = file.tellg();
    if (size < 36 || size > 256 * 1024 * 1024)
        return false;
    bytes.resize(size_t(size));
    if (!file.seekg(0).read(bytes.data(), size) || std::memcmp(bytes.data(), "BLENDER-v262", 12))
        return false;

    auto number = [&](size_t offset, unsigned width = 4) {
        uint64_t value = 0;
        for (unsigned i = 0; i < width; ++i)
            value |= uint64_t(static_cast<unsigned char>(bytes[offset + i])) << (8 * i);
        return value;
    };
    struct Block { size_t start; uint64_t count; };
    std::unordered_map<uint64_t, Block> layers;
    std::vector<size_t> meshes;
    for (size_t pos = 12; pos + 24 <= bytes.size();) {
        const auto length = number(pos + 4);
        const auto count = number(pos + 20);
        if (length > bytes.size() - pos - 24)
            return false;
        if (!std::memcmp(&bytes[pos], "ME\0\0", 4) && length == 1216 && count == 1)
            meshes.push_back(pos + 24);
        if (!std::memcmp(&bytes[pos], "DATA", 4) && count && length == count * 104)
            layers.emplace(number(pos + 8, 8), Block{pos + 24, count});
        pos += 24 + size_t(length);
    }

    bool changed = false;
    for (size_t mesh : meshes) {
        // Mesh.vdata, edata and fdata in the little-endian 2.62 layout.
        for (const size_t offset : {288, 456, 624}) {
            const auto base = mesh + offset;
            const auto it = layers.find(number(base, 8));
            const auto used = number(base + 136);
            const auto capacity = number(base + 140);
            if (it == layers.end() || capacity != it->second.count || used >= capacity)
                continue;
            std::memset(&bytes[it->second.start + used * 104], 0, (capacity - used) * 104);
            changed = true;
        }
    }
    return changed;
}

// -- AssimpReader
// --

class AssimpReader::Properties : public PropertyGroup {
public:
    using PropertyGroup::PropertyGroup; // Inherit PropertyGroup constructors
};

bool AssimpReader::readFile(const FilePath& filepath, TaskProgress* progress)
{
    m_sceneOnly = false;
    m_vecTriangulation.clear();
    m_vecMaterial.clear();
    m_mapMaterialLabel.clear();
    m_mapNodeData.clear();
    m_mapEmbeddedTexture.clear();
    m_mapFileTexture.clear();

    auto extension = filepath.extension().u8string();
    for (char& c : extension)
        c = std::tolower(c, std::locale::classic());
    m_isGarment = extension == ".zpac";
    const unsigned flags =
            (m_isGarment ? aiProcess_GenSmoothNormals : 0) |
            aiProcess_Triangulate
            | aiProcess_JoinIdenticalVertices
            //| aiProcess_SortByPType /* Crashes with assimp-5.3.1 on Windows */
            //| aiProcess_OptimizeGraph
            //| aiProcess_TransformUVCoords
            //| aiProcess_FlipUVs
            //| aiProcess_FindInstances
            //| aiProcess_PreTransformVertices
            //| aiProcess_FixInfacingNormals
            //| aiProcess_GlobalScale -> AI_CONFIG_GLOBAL_SCALE_FACTOR_KEY
            //| aiProcess_GenNormals
            //| aiProcess_GenSmoothNormals
            //| aiProcess_GenUVCoords
            //| aiProcess_CalcTangentSpace
            //| aiProcess_ValidateDataStructure
            ;
    //const unsigned flags = aiProcess_Triangulate | aiProcess_FlipUVs | aiProcess_CalcTangentSpace;
    //m_importer.SetPropertyBool(AI_CONFIG_IMPORT_FBX_PRESERVE_PIVOTS, false);
    m_importer.SetPropertyBool(AI_CONFIG_PP_PTV_KEEP_HIERARCHY, true);
    m_importer.SetProgressHandler(new AssimpProgressHandler(progress));
    const auto ext = filepath.extension().u8string();
    const bool meshFile = ext == ".3mf" || ext == ".3MF" || ext == ".obj" || ext == ".OBJ"
            || ext == ".zpac" || ext == ".ZPAC";

    const auto read = [&](const std::string& path) {
        m_scene = m_importer.ReadFile(path, flags);
    };
#ifdef VEXO_BAMBU_ARCHIVE
    std::string archiveError;
    if (!withModelArchive(filepath.u8string(), read, archiveError)) {
        this->messenger()->emitError(archiveError);
        return false;
    }
#else
    read(filepath.u8string());
#endif
    if (!m_scene && extension == ".blend"
            && std::string_view(m_importer.GetErrorString()).find("Failure resolving pointer") != std::string_view::npos) {
        std::vector<char> copy;
        if (clearUnusedBlendLayers(filepath, copy)) {
            m_scene = m_importer.ReadFileFromMemory(copy.data(), copy.size(), flags, "blend");
            if (m_scene)
                this->messenger()->emitWarning("Ignored unused Blender mesh layer slots");
        }
    }
    if (m_scene && m_scene->mRootNode && (m_scene->mFlags & AI_SCENE_FLAGS_INCOMPLETE)
            && ((extension == ".dae" && (m_scene->HasCameras() || m_scene->HasLights()))
                || (extension == ".gltf" && !m_scene->HasMeshes() && m_scene->HasAnimations()))) {
        // Assimp may supply a dummy mesh for scenes without renderable geometry.
        m_sceneOnly = true;
        return true;
    }
    if (!m_scene || (m_scene->mFlags & AI_SCENE_FLAGS_INCOMPLETE) || !m_scene->mRootNode) {
        // Some broken exporters replace NUL bytes even inside compressed arrays.
        // Replacing spaces globally would silently corrupt valid payload bytes.
        if (extension == ".fbx") {
            constexpr std::string_view damagedMagic = "Kaydara FBX Binary   \x1a ";
            char header[damagedMagic.size()];
            std::ifstream input(filepath, std::ios::binary);
            if (input.read(header, sizeof(header))
                    && std::string_view(header, sizeof(header)) == damagedMagic) {
                this->messenger()->emitError(AssimpReaderI18N::textIdTr(
                        "Invalid binary FBX header: spaces replace required NUL bytes. "
                        "Re-export the original scene as binary FBX."));
                return false;
            }
        }
        this->messenger()->emitError(m_importer.GetErrorString());
        return false;
    }

#ifndef VEXO_ASSIMP_READER_HANDLE_SCALING
    // Apply "aiProcess_PreTransformVertices" post-processing step
    // This avoids issues with any non-identity scaling matrix
    // WARNING Assimp bones and animations are destructed by this step
    if (deep_aiNodeTransformationHasScaling(m_scene->mRootNode)) {
        m_scene = m_importer.ApplyPostProcessing(aiProcess_PreTransformVertices);
        this->messenger()->emitTrace("aiProcess_PreTransformVertices ON");
    }
#endif

    if (!m_scene || !m_scene->mRootNode)
        return false;

    // Create OpenCascade elements from the assimp meshes
    m_vecTriangulation.resize(m_scene->mNumMeshes);
    m_wireShapes.assign(m_scene->mNumMeshes, TopoDS_Shape{});
    bool hasGeometry = false;
    for (unsigned i = 0; i < m_scene->mNumMeshes; ++i) {
        const aiMesh* mesh = m_scene->mMeshes[i];
        if (!mesh->HasPositions())
            continue;

        BRep_Builder builder;
        auto& wire = m_wireShapes[i];
        if (!mesh->HasFaces()) {
            // A vertex-only OBJ is a point cloud, not an empty mesh.
            if (extension == ".obj") {
                wire = BRepUtils::makeEmptyCompound();
                for (unsigned j = 0; j < mesh->mNumVertices; ++j) {
                    const auto& v = mesh->mVertices[j];
                    builder.Add(wire, BRepBuilderAPI_MakeVertex(gp_Pnt(v.x, v.y, v.z)).Vertex());
                }
                hasGeometry = true;
            }
            continue;
        }
        bool onlyTriangles = true;
        auto point = [&](unsigned index) {
            const auto& p = mesh->mVertices[index];
            return gp_Pnt(p.x, p.y, p.z);
        };
        for (unsigned j = 0; j < mesh->mNumFaces; ++j) {
            const auto& face = mesh->mFaces[j];
            for (unsigned k = 0; k < face.mNumIndices; ++k) {
                if (face.mIndices[k] >= mesh->mNumVertices) {
                    this->messenger()->emitError("Invalid mesh vertex index");
                    return false;
                }
            }
            if (face.mNumIndices == 3)
                continue;
            onlyTriangles = false;
            TopoDS_Shape primitive;
            if (face.mNumIndices == 1) {
                primitive = BRepBuilderAPI_MakeVertex(point(face.mIndices[0])).Vertex();
            }
            else if (face.mNumIndices == 2) {
                BRepBuilderAPI_MakeEdge edge(point(face.mIndices[0]), point(face.mIndices[1]));
                if (edge.IsDone())
                    primitive = edge.Edge();
            }
            if (!primitive.IsNull()) {
                if (wire.IsNull())
                    wire = BRepUtils::makeEmptyCompound();
                builder.Add(wire, primitive);
            }
        }
        if (mesh->mPrimitiveTypes & aiPrimitiveType_TRIANGLE) {
            m_vecTriangulation[i] = !onlyTriangles || (meshFile && !mesh->HasNormals())
                    ? creaseMesh(mesh) : createOccTriangulation(mesh);
        }
        hasGeometry |= !wire.IsNull() || !m_vecTriangulation[i].IsNull();
    }
    if (!hasGeometry) {
        this->messenger()->emitError(AssimpReaderI18N::textIdTr("No supported geometry found"));
        return false;
    }

    for (unsigned i = 0; i < m_scene->mNumTextures; ++i) {
        const aiTexture* texture = m_scene->mTextures[i];
        m_mapEmbeddedTexture.insert({ texture, createOccTexture(texture) });
    }

    m_vecMaterial.resize(m_scene->mNumMaterials);
    std::fill(m_vecMaterial.begin(), m_vecMaterial.end(), nullptr);
    for (unsigned i = 0; i < m_scene->mNumMaterials; ++i) {
        const aiMaterial* material = m_scene->mMaterials[i];
        m_vecMaterial.at(i) = this->createOccVisMaterial(material, filepath);
    }

#ifdef VEXO_ASSIMP_READER_HANDLE_SCALING
    deep_aiScenePrint(std::cout, m_scene);
#endif
    return true;
}

TDF_LabelSequence AssimpReader::transfer(DocumentPtr doc, TaskProgress* progress)
{
    if (!m_scene)
        return {};

    m_mapNodeData.clear();

    if (m_sceneOnly) {
        TDF_LabelSequence labels;
        auto add = [&](const std::string& name) {
            const auto label = doc->newEntityLabel();
            TDataStd_Name::Set(label, to_OccExtString(name));
            labels.Append(label);
        };
        for (unsigned i = 0; i < m_scene->mNumCameras; ++i)
            add("Camera " + decodeTextName(m_scene->mCameras[i]->mName.C_Str()));
        for (unsigned i = 0; i < m_scene->mNumLights; ++i)
            add("Light " + decodeTextName(m_scene->mLights[i]->mName.C_Str()));
        for (unsigned i = 0; i < m_scene->mNumAnimations; ++i) {
            const auto* anim = m_scene->mAnimations[i];
            add(fmt::format("Animation {} ({} channels)", decodeTextName(anim->mName.C_Str()), anim->mNumChannels));
        }
        this->messenger()->emitWarning("Scene contains metadata only, no renderable mesh");
        return labels;
    }

    // Compute data for each aiNode object in the scene
    deep_aiNodeVisit(m_scene->mRootNode, [=](const aiNode* node) {
        aiNodeData nodeData;
        auto itParentData = m_mapNodeData.find(node->mParent);
        if (itParentData != m_mapNodeData.cend()) {
            const aiNodeData& parentData = itParentData->second;
            nodeData.aiAbsoluteTrsf = parentData.aiAbsoluteTrsf * node->mTransformation;
        }
        else {
            nodeData.aiAbsoluteTrsf = node->mTransformation;
        }

        m_mapNodeData.insert_or_assign(node, std::move(nodeData));
    });

    // Compute count of meshes in the scene
    int meshCount = 0;
    deep_aiNodeVisit(m_scene->mRootNode, [&](const aiNode* node) {
        for (unsigned imesh = 0; imesh < node->mNumMeshes; ++imesh)
            ++meshCount;
    });

    // Add materials in target document
    auto materialTool = doc->xcaf().visMaterialTool();
    for (const OccHandle<XCAFDoc_VisMaterial>& material : m_vecMaterial) {
        const TDF_Label label = materialTool->AddMaterial(material, material->RawName()->String());
        m_mapMaterialLabel.insert({ material, label });
    }

    // Create entities in target document
    int imesh = 0;
    const TopoDS_Shape shapeEntity = BRepUtils::makeEmptyCompound();
    const TDF_Label labelEntity = doc->xcaf().shapeTool()->AddShape(shapeEntity, true/*makeAssembly*/);
    TDataStd_Name::Set(labelEntity, to_OccExtString(decodeTextName(m_scene->mRootNode->mName.C_Str())));
    this->transferSceneNode(m_scene->mRootNode, doc, labelEntity, [&](const aiMesh*) {
        progress->setValue(MathUtils::toPercent(++imesh, 0, meshCount));
    });
    //doc->xcaf().shapeTool()->ComputeShapes(labelEntity);
    doc->xcaf().shapeTool()->UpdateAssemblies();
    return CafUtils::makeLabelSequence({ labelEntity });
}

std::unique_ptr<PropertyGroup> AssimpReader::createProperties(PropertyGroup* /*parentGroup*/)
{
    return {};
}

void AssimpReader::applyProperties(const PropertyGroup* group)
{
    auto ptr = dynamic_cast<const Properties*>(group);
    if (ptr) {
    }
}

OccHandle<Image_Texture> AssimpReader::findOccTexture(
        const std::string& strFilepath, const FilePath& modelFilepath
    )
{
    // Texture might be embedded
    {
        // Note: aiScene::GetEmbeddedTextureAndIndex() isn't available for version < 5.1
        const aiTexture* texture = m_scene->GetEmbeddedTexture(strFilepath.c_str());
        OccHandle<Image_Texture> occTexture = Cpp::findValue(texture, m_mapEmbeddedTexture);
        if (occTexture)
	    return occTexture;
    }

    // Texture might have already been loaded from file
    {
        OccHandle<Image_Texture> texture = CppUtils::findValue(strFilepath, m_mapFileTexture);
        if (texture)
            return texture;
    }

    // Fallback: load texture from filepath

    // Define texture "candidate" filepaths that will be tried
    const FilePath textureFilepath = filepathFrom(strFilepath);
    const FilePath textureFilepathCandidates[] = {
        textureFilepath,
        modelFilepath.parent_path() / textureFilepath,
        modelFilepath.parent_path() / textureFilepath.filename()
    };

    const FilePath* ptrTextureFilepath = nullptr;
    for (const FilePath& fp : textureFilepathCandidates) {
        if (filepathExists(fp)) {
            ptrTextureFilepath = &fp;
            break;
        }
    }

    // Could find an existing filepath for the texture
    if (ptrTextureFilepath) {
        auto texture = makeOccHandle<Image_Texture>(filepathTo<TCollection_AsciiString>(*ptrTextureFilepath));
        // Cache texture
        m_mapFileTexture.insert({ strFilepath, texture });
        return texture;
    }

    // Report warning "texture not found"
    MessageStream msgWarning = this->messenger()->warning();
    msgWarning << fmt::format(AssimpReaderI18N::textIdTr("Texture not found: {}\nTried:"), strFilepath);
    for (const FilePath& fp : textureFilepathCandidates)
        msgWarning << "\n    " << filepathCanonical(fp).make_preferred().u8string();

    return {};
}

OccHandle<XCAFDoc_VisMaterial> AssimpReader::createOccVisMaterial(
        const aiMaterial* material, const FilePath& modelFilepath
    )
{
    auto mat = makeOccHandle<XCAFDoc_VisMaterial>();

    //mat->SetAlphaMode(Graphic3d_AlphaMode_Opaque);

    ai_real shininessMax = 1.;
    std::string suffix = modelFilepath.extension().u8string();
    std::transform(suffix.cbegin(), suffix.cend(), suffix.begin(), [](char c) {
        return std::tolower(c, std::locale::classic());
    });
    if (suffix == ".fbx")
        shininessMax = 128.f;
    else if (suffix == ".obj")
        shininessMax = 1000.f;

    // Set name
    {
        aiString matName;
        material->Get(AI_MATKEY_NAME, matName);
        const auto vMatName = decodeTextName(matName.C_Str());
        mat->SetRawName(string_conv<OccHandle<TCollection_HAsciiString>>(vMatName));
    }

    // Backface culling
    {
        int flag;
        if (material->Get(AI_MATKEY_TWOSIDED, flag) == aiReturn_SUCCESS) {
#if OCC_VERSION_HEX >= OCC_VERSION_CHECK(7, 6, 0)
            mat->SetFaceCulling(
                flag ?
                    Graphic3d_TypeOfBackfacingModel_DoubleSided
                     : Graphic3d_TypeOfBackfacingModel_BackCulled
            );
#else
            mat->SetDoubleSided(flag != 0);
#endif
        }
    }

    // Helper function to update some boolean flag if 'res' holds success status
    auto fnUpdateDefinedFlag = [](bool* ptrDefinedFlag, aiReturn res) {
        if (ptrDefinedFlag && res == aiReturn_SUCCESS)
            *ptrDefinedFlag = true;
        return res == aiReturn_SUCCESS;
    };

    // Helper function to get the color value of some property
    auto fnGetColor4D = [=](const char* key, unsigned type, unsigned index, aiColor4D* ptrColor, bool* ptrDefinedFlag = nullptr) {
        const aiReturn res = material->Get(key, type, index, *ptrColor);
        // Some models have wrong color components outside [0, 1] range, and Quantity_Color rejects
        // them(exception in constructor)
        ptrColor->r = std::clamp(ptrColor->r, 0.f, 1.f);
        ptrColor->g = std::clamp(ptrColor->g, 0.f, 1.f);
        ptrColor->b = std::clamp(ptrColor->b, 0.f, 1.f);
        ptrColor->a = std::clamp(ptrColor->a, 0.f, 1.f);
        return fnUpdateDefinedFlag(ptrDefinedFlag, res);
    };

    // Helper function to get the value(real) of some property
    auto fnGetReal = [=](const char* key, unsigned type, unsigned index, ai_real* ptrValue, bool* ptrDefinedFlag = nullptr) {
        const aiReturn res = material->Get(key, type, index, *ptrValue);
        return fnUpdateDefinedFlag(ptrDefinedFlag, res);
    };

    // Helper function to get the texture path value of some property
    auto fnGetTexture = [=](aiTextureType type, aiString* ptrTexture, bool* ptrDefinedFlag = nullptr) {
        const aiReturn res = material->GetTexture(type, 0, ptrTexture);
        return fnUpdateDefinedFlag(ptrDefinedFlag, res);
    };

    // Helper function around AssimpReader::findOccTexture()
    auto fnFindOccTexture = [=](const aiString& strTexture) {
        return this->findOccTexture(strTexture.C_Str(), modelFilepath);
    };

    // Common
    XCAFDoc_VisMaterialCommon matCommon;
    matCommon.IsDefined = false;

    {
        aiColor4D color;
        if (fnGetColor4D(AI_MATKEY_COLOR_AMBIENT, &color, &matCommon.IsDefined))
            matCommon.AmbientColor = toOccColor(color);

        if (fnGetColor4D(AI_MATKEY_COLOR_DIFFUSE, &color, &matCommon.IsDefined))
            matCommon.DiffuseColor = toOccColor(color);

        if (fnGetColor4D(AI_MATKEY_COLOR_SPECULAR, &color, &matCommon.IsDefined))
            matCommon.SpecularColor = toOccColor(color);

#if 0
        ai_real factor;
        if (fnGetReal(AI_MATKEY_SPECULAR_FACTOR, &factor, &matCommon.IsDefined))
            this->messenger()->trace() << "AI_MATKEY_SPECULAR_FACTOR: " << factor;
#endif

#if 0 // Emmissive color disabled as it's making models in Vexo to be rendered nearly with white color
        if (fnGetColor4D(AI_MATKEY_COLOR_EMISSIVE, &color, &matCommon.IsDefined))
            matCommon.EmissiveColor = toOccColor(color);
#endif
    }

    {
        ai_real value;
        if (fnGetReal(AI_MATKEY_OPACITY, &value, &matCommon.IsDefined))
            matCommon.Transparency = std::clamp(1.f - value, 0.f, 1.f);

        if (fnGetReal(AI_MATKEY_SHININESS, &value, &matCommon.IsDefined)) {
            matCommon.Shininess = std::clamp(value / shininessMax, 0.f, 1.f);
            //this->messenger()->trace() << "Shininess: " << value << " max: " << shininessMax;
        }
    }

    {
        aiString texDiffuse;
        if (fnGetTexture(aiTextureType_DIFFUSE, &texDiffuse, &matCommon.IsDefined))
            matCommon.DiffuseTexture = fnFindOccTexture(texDiffuse);
    }

    // PBR
    XCAFDoc_VisMaterialPBR matPbr;

    {
        aiString strTexture;
        if (fnGetTexture(aiTextureType_BASE_COLOR, &strTexture))
            matPbr.BaseColorTexture = fnFindOccTexture(strTexture);

        if (fnGetTexture(aiTextureType_METALNESS, &strTexture))
            matPbr.MetallicRoughnessTexture = fnFindOccTexture(strTexture);

        if (fnGetTexture(aiTextureType_EMISSION_COLOR, &strTexture))
            matPbr.EmissiveTexture = fnFindOccTexture(strTexture);

        if (fnGetTexture(aiTextureType_AMBIENT_OCCLUSION, &strTexture))
            matPbr.OcclusionTexture = fnFindOccTexture(strTexture);

        if (fnGetTexture(aiTextureType_NORMALS, &strTexture))
            matPbr.NormalTexture = fnFindOccTexture(strTexture);
    }

#ifdef AI_MATKEY_BASE_COLOR
    {
        aiColor4D color;
        if (fnGetColor4D(AI_MATKEY_BASE_COLOR, &color))
            matPbr.BaseColor = Quantity_ColorRGBA(toOccColor(color), color.a);
    }
#endif

    {
        // TODO Handle EmissiveFactor
    }

    bool hasPbrMetallicFactor = false;
    bool hasPbrRoughnessFactor = false;
    {
        ai_real value;
#ifdef AI_MATKEY_METALLIC_FACTOR
        if (fnGetReal(AI_MATKEY_METALLIC_FACTOR, &value, &hasPbrMetallicFactor))
            matPbr.Metallic = std::clamp(value, 0.f, 1.f);
#endif

#ifdef AI_MATKEY_ROUGHNESS_FACTOR
        if (fnGetReal(AI_MATKEY_ROUGHNESS_FACTOR, &value, &hasPbrRoughnessFactor))
            matPbr.Roughness = std::clamp(value, 0.f, 1.f);
#endif

        if (fnGetReal(AI_MATKEY_REFRACTI, &value)) {
            // Refraction index must be in range [1.0, 3.0]
            // If < 1 then an exception is thrown by Graphic3d_MaterialAspect::SetRefractionIndex()
            matPbr.RefractionIndex = std::clamp(value, 1.f, 3.f);
        }
    }

    matPbr.IsDefined =
        !matPbr.BaseColorTexture.IsNull()
        || !matPbr.MetallicRoughnessTexture.IsNull()
        || !matPbr.EmissiveTexture.IsNull()
        || !matPbr.OcclusionTexture.IsNull()
        || (hasPbrMetallicFactor && hasPbrRoughnessFactor)
    ;

    if (matCommon.IsDefined)
        mat->SetCommonMaterial(matCommon);

    if (matPbr.IsDefined)
        mat->SetPbrMaterial(matPbr);

    return mat;
}

void AssimpReader::transferSceneNode(
        const aiNode* node,
        DocumentPtr targetDoc,
        const TDF_Label& labelEntity,
        const std::function<void(const aiMesh*)>& fnCallbackMesh
    )
{
    if (!node)
        return;

    if (m_isGarment && !node->mParent)
        TDataStd_UAttribute::Set(labelEntity, garmentMarker());
    const std::string nodeName = decodeTextName(node->mName.C_Str());

    const aiNodeData nodeData = Cpp::findValue(node, m_mapNodeData);
    aiVector3D nodeScale;
    aiQuaternion nodeRot;
    aiVector3D nodePos;
    nodeData.aiAbsoluteTrsf.Decompose(nodeScale, nodeRot, nodePos);

    gp_Trsf nodeAbsoluteTrsf;
    nodeAbsoluteTrsf.SetRotationPart(gp_Quaternion{nodeRot.x, nodeRot.y, nodeRot.z, nodeRot.w});
    nodeAbsoluteTrsf.SetTranslationPart(gp_Vec{nodePos.x, nodePos.y, nodePos.z});

    // Produce shape corresponding to the node
    for (unsigned imesh = 0; imesh < node->mNumMeshes; ++imesh) {
        auto sceneMeshIndex = node->mMeshes[imesh];
        const aiMesh* mesh = m_scene->mMeshes[sceneMeshIndex];
        fnCallbackMesh(mesh);
        const auto& wire = m_wireShapes.at(sceneMeshIndex);
        if (!wire.IsNull()) {
            const auto component = targetDoc->xcaf().shapeTool()->AddComponent(
                    labelEntity, wire.Located(nodeAbsoluteTrsf));
            TDataStd_Name::Set(XCaf::shapeReferred(component), to_OccExtString(nodeName));
        }
        auto triangulation = m_vecTriangulation.at(sceneMeshIndex);
        if (!triangulation)
            continue; // Skip

#ifdef VEXO_ASSIMP_READER_HANDLE_SCALING
        if (hasScaleFactor(nodeScale)) {
            triangulation = triangulation->Copy();
            for (int i = 1; i <= triangulation->NbNodes(); ++i) {
                const gp_Pnt pnt = triangulation->Node(i);
                MeshUtils::setNode(
                    triangulation, i, gp_Pnt{ pnt.X() * nodeScale.x, pnt.Y() * nodeScale.y, pnt.Z() * nodeScale.z }
                );
            }
        }
#endif

        TopoDS_Face face = BRepUtils::makeFace(triangulation);
        face.Location(nodeAbsoluteTrsf);
        const TDF_Label labelComponent = targetDoc->xcaf().shapeTool()->AddComponent(labelEntity, face);
        const TDF_Label labelFace = XCaf::shapeReferred(labelComponent);

        if (m_isGarment)
            TDataStd_UAttribute::Set(labelFace, garmentMarker());
        if (mesh->mMaterialIndex < m_vecMaterial.size()) {
            const OccHandle<XCAFDoc_VisMaterial>& material = m_vecMaterial.at(mesh->mMaterialIndex);
            const TDF_Label materialLabel = Cpp::findValue(material, m_mapMaterialLabel);
            if (!materialLabel.IsNull())
                targetDoc->xcaf().visMaterialTool()->SetShapeMaterial(labelFace, materialLabel);
            else
                this->messenger()->trace() << "Material not found(umap), index: " << mesh->mMaterialIndex;
        }

        std::string shapeName = nodeName;
        if (node->mNumMeshes > 1) {
            shapeName += "_";
            if (mesh->mName.length > 0)
                shapeName += decodeTextName(mesh->mName.C_Str());
            else
                shapeName += "mesh" + std::to_string(imesh);
        }

        TDataStd_Name::Set(labelFace, to_OccExtString(shapeName));
    }

    // Process child nodes
    for (unsigned ichild = 0; ichild < node->mNumChildren; ++ichild)
        this->transferSceneNode(node->mChildren[ichild], targetDoc, labelEntity, fnCallbackMesh);
}

} // namespace Vexo::IO
