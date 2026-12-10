#include "CityRenderer.h"

#include "../wolf/stb_image.h"

#include <assimp/Importer.hpp>
#include <assimp/material.h>
#include <assimp/postprocess.h>
#include <assimp/pbrmaterial.h>
#include <assimp/scene.h>

#include <glm/gtc/matrix_inverse.hpp>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <limits>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>

namespace
{
struct CityVertex
{
    float position[3];
    float normal[3];
    float uv[2];
};

const std::size_t BUILDING_FALLBACK_GROUP = 15;
const glm::vec3 FACTORY_COLORS[] = {
    {0.49f, 0.53f, 0.55f}, {0.66f, 0.54f, 0.37f}, {0.47f, 0.57f, 0.50f},
    {0.55f, 0.57f, 0.62f}, {0.62f, 0.48f, 0.39f}
};

void appendBuildingVertex(std::vector<CityBuildingVertex>& vertices,
                          const glm::vec3& position, const glm::vec3& normal,
                          const glm::vec2& uv, const glm::vec3& color,
                          bool facade, float emissive = 0.0f);

struct ImportedHouseGeometry
{
    std::vector<CityBuildingVertex> vertices;
    std::vector<CityRenderer::BuildingDrawRange> drawRanges;
    std::vector<wolf::Texture*> textures;
    glm::vec3 boundsMin = glm::vec3(0.0f);
    glm::vec3 boundsMax = glm::vec3(0.0f);
    bool hasBounds = false;
};

wolf::Texture* loadHouseBaseColorTexture(
    const aiScene& scene, const aiMaterial& material,
    std::unordered_map<std::string, wolf::Texture*>& textureCache,
    std::vector<wolf::Texture*>& ownedTextures)
{
    aiString texturePath;
    aiReturn result = material.GetTexture(aiTextureType_BASE_COLOR, 0, &texturePath);
    if(result != AI_SUCCESS)
        result = material.GetTexture(
            AI_MATKEY_GLTF_PBRMETALLICROUGHNESS_BASE_COLOR_TEXTURE, &texturePath);
    if(result != AI_SUCCESS)
        return nullptr;

    const std::string key = texturePath.C_Str();
    const std::unordered_map<std::string, wolf::Texture*>::const_iterator cached =
        textureCache.find(key);
    if(cached != textureCache.end())
        return cached->second;

    const aiTexture* embedded = scene.GetEmbeddedTexture(texturePath.C_Str());
    if(!embedded)
        throw std::runtime_error("City: house material references a non-embedded base-color "
                                 "texture '" + key + "'");
    if(embedded->mHeight != 0 ||
       embedded->mWidth > static_cast<unsigned int>(std::numeric_limits<int>::max()))
        throw std::runtime_error("City: unsupported embedded house texture format: " + key);

    int width = 0;
    int height = 0;
    int sourceChannels = 0;
    stbi_uc* pixels = stbi_load_from_memory(
        reinterpret_cast<const stbi_uc*>(embedded->pcData),
        static_cast<int>(embedded->mWidth), &width, &height, &sourceChannels, 4);
    if(!pixels)
        throw std::runtime_error("City: unable to decode embedded house texture '" + key +
                                 "': " + stbi_failure_reason());

    wolf::Texture* texture = wolf::TextureManager::CreateTexture(
        pixels, static_cast<unsigned int>(width), static_cast<unsigned int>(height),
        wolf::Texture::FMT_8888);
    stbi_image_free(pixels);
    texture->SetWrapMode(wolf::Texture::WM_Repeat);
    texture->SetFilterMode(wolf::Texture::FM_TrilinearMipmap, wolf::Texture::FM_Linear);
    textureCache.insert(std::make_pair(key, texture));
    ownedTextures.push_back(texture);
    std::printf("City: loaded house base-color texture %s (%dx%d)\n",
                key.c_str(), width, height);
    return texture;
}

bool shouldSkipHouseNode(const aiNode& node)
{
    std::string name = node.mName.C_Str();
    std::transform(name.begin(), name.end(), name.begin(),
                   [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
    return name.compare(0, 5, "ctrl_") == 0 ||
           name.find("shadow") != std::string::npos ||
           name.find("catcher") != std::string::npos ||
           name == "cube" || name == "roof_bool";
}

void appendImportedHouseNode(const aiScene& scene, const aiNode& node,
                             const aiMatrix4x4& parentTransform,
                             ImportedHouseGeometry& geometry,
                             std::unordered_map<std::string, wolf::Texture*>& textureCache)
{
    if(shouldSkipHouseNode(node))
        return;

    const aiMatrix4x4 transform = parentTransform * node.mTransformation;
    aiMatrix3x3 normalTransform(transform);
    normalTransform.Inverse().Transpose();

    for(unsigned int meshIndex = 0; meshIndex < node.mNumMeshes; ++meshIndex)
    {
        const aiMesh& mesh = *scene.mMeshes[node.mMeshes[meshIndex]];
        if(mesh.mName.length > 0)
        {
            std::string meshName = mesh.mName.C_Str();
            std::transform(meshName.begin(), meshName.end(), meshName.begin(),
                           [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
            if(meshName.compare(0, 5, "ctrl_") == 0 ||
               meshName.find("shadow") != std::string::npos ||
               meshName.find("catcher") != std::string::npos ||
               meshName == "cube" || meshName == "roof_bool")
                continue;
        }

        aiColor3D diffuse(1.0f, 1.0f, 1.0f);
        wolf::Texture* texture = nullptr;
        if(mesh.mMaterialIndex < scene.mNumMaterials)
        {
            const aiMaterial& material = *scene.mMaterials[mesh.mMaterialIndex];
            if(material.Get(AI_MATKEY_COLOR_DIFFUSE, diffuse) != AI_SUCCESS)
                diffuse = aiColor3D(0.7f, 0.7f, 0.7f);
            texture = loadHouseBaseColorTexture(
                scene, material, textureCache, geometry.textures);
            if(texture && material.Get(AI_MATKEY_COLOR_DIFFUSE, diffuse) != AI_SUCCESS)
                diffuse = aiColor3D(1.0f, 1.0f, 1.0f);
        }
        const glm::vec3 color(diffuse.r, diffuse.g, diffuse.b);
        const std::size_t firstVertex = geometry.vertices.size();

        for(unsigned int faceIndex = 0; faceIndex < mesh.mNumFaces; ++faceIndex)
        {
            const aiFace& face = mesh.mFaces[faceIndex];
            if(face.mNumIndices != 3)
                continue;

            for(unsigned int corner = 0; corner < 3; ++corner)
            {
                const unsigned int vertexIndex = face.mIndices[corner];
                const aiVector3D transformedPosition =
                    transform * mesh.mVertices[vertexIndex];
                glm::vec3 position(transformedPosition.x,
                                   transformedPosition.y,
                                   transformedPosition.z);

                glm::vec3 normal(0.0f, 1.0f, 0.0f);
                if(mesh.HasNormals())
                {
                    const aiVector3D transformedNormal =
                        normalTransform * mesh.mNormals[vertexIndex];
                    normal = glm::vec3(transformedNormal.x,
                                      transformedNormal.y,
                                      transformedNormal.z);
                    const float normalLengthSquared = glm::dot(normal, normal);
                    if(normalLengthSquared > 1.0e-12f)
                        normal *= 1.0f / std::sqrt(normalLengthSquared);
                }

                glm::vec2 uv(0.0f);
                if(mesh.HasTextureCoords(0))
                    uv = glm::vec2(mesh.mTextureCoords[0][vertexIndex].x,
                                   mesh.mTextureCoords[0][vertexIndex].y);
                appendBuildingVertex(geometry.vertices, position, normal, uv, color, false);

                if(!geometry.hasBounds)
                {
                    geometry.boundsMin = position;
                    geometry.boundsMax = position;
                    geometry.hasBounds = true;
                }
                else
                {
                    geometry.boundsMin = glm::min(geometry.boundsMin, position);
                    geometry.boundsMax = glm::max(geometry.boundsMax, position);
                }
            }
        }

        const std::size_t vertexCount = geometry.vertices.size() - firstVertex;
        if(vertexCount > 0)
        {
            CityRenderer::BuildingDrawRange range;
            range.firstVertex = static_cast<int>(firstVertex);
            range.vertexCount = static_cast<int>(vertexCount);
            range.texture = texture;
            geometry.drawRanges.push_back(range);
        }
    }

    for(unsigned int childIndex = 0; childIndex < node.mNumChildren; ++childIndex)
        appendImportedHouseNode(scene, *node.mChildren[childIndex], transform, geometry,
                                textureCache);
}

void appendBuildingVertex(std::vector<CityBuildingVertex>& vertices,
                          const glm::vec3& position, const glm::vec3& normal,
                          const glm::vec2& uv, const glm::vec3& color,
                          bool facade, float emissive)
{
    CityBuildingVertex vertex = {
        {position.x, position.y, position.z},
        {normal.x, normal.y, normal.z},
        {uv.x, uv.y},
        {color.x, color.y, color.z, facade ? 1.0f : 0.0f},
        emissive
    };
    vertices.push_back(vertex);
}

void appendBuildingQuad(std::vector<CityBuildingVertex>& vertices,
                        const glm::vec3& a, const glm::vec3& b,
                        const glm::vec3& c, const glm::vec3& d,
                        const glm::vec3& normal, const glm::vec3& color,
                        bool facade, float emissive)
{
    appendBuildingVertex(vertices, a, normal, {0.0f, 0.0f}, color, facade, emissive);
    appendBuildingVertex(vertices, b, normal, {1.0f, 0.0f}, color, facade, emissive);
    appendBuildingVertex(vertices, c, normal, {1.0f, 1.0f}, color, facade, emissive);
    appendBuildingVertex(vertices, a, normal, {0.0f, 0.0f}, color, facade, emissive);
    appendBuildingVertex(vertices, c, normal, {1.0f, 1.0f}, color, facade, emissive);
    appendBuildingVertex(vertices, d, normal, {0.0f, 1.0f}, color, facade, emissive);
}

void appendBuildingTriangle(std::vector<CityBuildingVertex>& vertices,
                            const glm::vec3& a, const glm::vec3& b, const glm::vec3& c,
                            const glm::vec3& normal, const glm::vec3& color)
{
    appendBuildingVertex(vertices, a, normal, {0.0f, 0.0f}, color, false);
    appendBuildingVertex(vertices, b, normal, {1.0f, 0.0f}, color, false);
    appendBuildingVertex(vertices, c, normal, {0.5f, 1.0f}, color, false);
}

void appendBuildingCube(std::vector<CityBuildingVertex>& vertices,
                        const glm::vec3& center, const glm::vec3& size,
                        const glm::vec3& color, bool facade = false,
                        float emissive = 0.0f)
{
    const glm::vec3 h = size * 0.5f;
    const glm::vec3 a = center - h;
    const glm::vec3 b = center + h;
    appendBuildingQuad(vertices, {a.x,a.y,b.z}, {b.x,a.y,b.z}, {b.x,b.y,b.z},
                       {a.x,b.y,b.z}, {0,0,1}, color, facade, emissive);
    appendBuildingQuad(vertices, {b.x,a.y,a.z}, {a.x,a.y,a.z}, {a.x,b.y,a.z},
                       {b.x,b.y,a.z}, {0,0,-1}, color, facade, emissive);
    appendBuildingQuad(vertices, {b.x,a.y,b.z}, {b.x,a.y,a.z}, {b.x,b.y,a.z},
                       {b.x,b.y,b.z}, {1,0,0}, color, facade, emissive);
    appendBuildingQuad(vertices, {a.x,a.y,a.z}, {a.x,a.y,b.z}, {a.x,b.y,b.z},
                       {a.x,b.y,a.z}, {-1,0,0}, color, facade, emissive);
    appendBuildingQuad(vertices, {a.x,b.y,b.z}, {b.x,b.y,b.z}, {b.x,b.y,a.z},
                       {a.x,b.y,a.z}, {0,1,0}, color, facade, emissive);
    appendBuildingQuad(vertices, {a.x,a.y,a.z}, {b.x,a.y,a.z}, {b.x,a.y,b.z},
                       {a.x,a.y,b.z}, {0,-1,0}, color, facade, emissive);
}

void appendBuildingRoof(std::vector<CityBuildingVertex>& vertices,
                        const glm::vec3& center, const glm::vec3& size,
                        const glm::vec3& color)
{
    const float x = size.x * 0.5f;
    const float z = size.z * 0.5f;
    const float y = size.y * 0.5f;
    const glm::vec3 leftFront(center.x - x, center.y - y, center.z - z);
    const glm::vec3 rightFront(center.x + x, center.y - y, center.z - z);
    const glm::vec3 leftBack(center.x - x, center.y - y, center.z + z);
    const glm::vec3 rightBack(center.x + x, center.y - y, center.z + z);
    const glm::vec3 ridgeFront(center.x, center.y + y, center.z - z);
    const glm::vec3 ridgeBack(center.x, center.y + y, center.z + z);
    appendBuildingQuad(vertices, leftFront, leftBack, ridgeBack, ridgeFront,
                       {-0.7071f, 0.7071f, 0.0f}, color, false, 0.0f);
    appendBuildingQuad(vertices, ridgeFront, ridgeBack, rightBack, rightFront,
                       {0.7071f, 0.7071f, 0.0f}, color, false, 0.0f);
    appendBuildingTriangle(vertices, leftFront, ridgeFront, rightFront,
                           {0.0f, 0.0f, -1.0f}, color);
    appendBuildingTriangle(vertices, leftBack, rightBack, ridgeBack,
                           {0.0f, 0.0f, 1.0f}, color);
}

void appendBuildingGeometry(const CityBuilding& building,
                            std::vector<std::vector<CityBuildingVertex> >& groups)
{
    const glm::vec3 base = building.position;
    const float width = building.size.x;
    const float height = building.size.y;
    const float depth = building.size.z;
    const int variant = building.variant % 5;
    std::vector<CityBuildingVertex>& detail = groups[BUILDING_FALLBACK_GROUP];

    if(building.type == CityBuildingType::Skyscraper)
    {
        const float lowerHeight = height * 0.20f;
        const float roofHeight = std::max(0.7f, height * 0.045f);
        const std::size_t bottomGroup = static_cast<std::size_t>(building.bottomTextureVariant % 5);
        const std::size_t middleGroup = 5 + static_cast<std::size_t>(building.middleTextureVariant % 5);
        const std::size_t roofGroup = 10 + static_cast<std::size_t>(building.roofTextureVariant % 5);
        appendBuildingCube(groups[bottomGroup],
            base + glm::vec3(0.0f, lowerHeight * 0.5f, 0.0f),
            glm::vec3(width, lowerHeight, depth), glm::vec3(1.0f));
        const float middleHeight = height - lowerHeight - roofHeight;
        appendBuildingCube(groups[middleGroup],
            base + glm::vec3(0.0f, lowerHeight + middleHeight * 0.5f, 0.0f),
            glm::vec3(width, middleHeight, depth), glm::vec3(1.0f));
        appendBuildingCube(groups[roofGroup],
            base + glm::vec3(0.0f, height - roofHeight * 0.5f, 0.0f),
            glm::vec3(width * 1.04f, roofHeight, depth * 1.04f), glm::vec3(1.0f));
        appendBuildingCube(detail,
            base + glm::vec3(width * 0.28f, height + 0.65f, 0.0f),
            glm::vec3(0.14f, 1.3f, 0.14f), {0.36f,0.38f,0.42f});
        return;
    }

    if(building.type == CityBuildingType::House)
        return;

    const glm::vec3 color = FACTORY_COLORS[variant];
    appendBuildingCube(detail,
        base + glm::vec3(0.0f, height * 0.38f, 0.0f),
        glm::vec3(width, height * 0.76f, depth), color);
    if(variant == 0)
    {
        for(int i = 0; i < 3; ++i)
            appendBuildingCube(detail,
                base + glm::vec3((i - 1) * width * 0.27f, height * 0.85f, 0.0f),
                glm::vec3(width * 0.12f, height * 0.20f, depth * 0.92f),
                {0.42f,0.45f,0.45f});
    }
    else if(variant == 1)
        appendBuildingRoof(detail,
            base + glm::vec3(0.0f, height * 0.78f, 0.0f),
            glm::vec3(width * 1.08f, height * 0.44f, depth * 1.08f),
            {0.36f,0.31f,0.26f});
    else if(variant == 2)
    {
        for(int i = 0; i < 3; ++i)
            appendBuildingCube(detail,
                base + glm::vec3((i - 1) * width * 0.30f, height * 0.96f, 0.0f),
                glm::vec3(width * 0.15f, height * 0.70f, width * 0.15f),
                {0.34f,0.36f,0.34f});
    }
    else if(variant == 3)
    {
        for(int i = 0; i < 3; ++i)
            appendBuildingCube(detail,
                base + glm::vec3((i - 1) * width * 0.31f, height * 0.50f, 0.0f),
                glm::vec3(width * 0.31f, height, depth * 0.62f),
                {0.62f,0.64f,0.61f});
    }
    else
    {
        for(int i = 0; i < 3; ++i)
            appendBuildingRoof(detail,
                base + glm::vec3((i - 1) * width * 0.31f, height * 0.79f, 0.0f),
                glm::vec3(width * 0.38f, height * 0.40f, depth * 1.05f),
                {0.39f,0.41f,0.40f});
    }
}

CityRenderer::Mesh createMesh(const std::vector<CityVertex>& vertices)
{
    CityRenderer::Mesh mesh;
    mesh.vertexCount = static_cast<int>(vertices.size());
    mesh.vertexBuffer = wolf::BufferManager::CreateVertexBuffer(
        vertices.data(), static_cast<unsigned int>(vertices.size() * sizeof(CityVertex)));
    mesh.declaration = new wolf::VertexDeclaration();
    mesh.declaration->Begin();
    mesh.declaration->SetVertexBuffer(mesh.vertexBuffer);
    mesh.declaration->AppendAttribute(wolf::AT_Position, 3, wolf::CT_Float);
    mesh.declaration->AppendAttribute(wolf::AT_Normal, 3, wolf::CT_Float);
    mesh.declaration->AppendAttribute(wolf::AT_TexCoord1, 2, wolf::CT_Float);
    mesh.declaration->End(sizeof(CityVertex));
    return mesh;
}

CityRenderer::Mesh createBuildingMesh(const std::vector<CityBuildingVertex>& vertices)
{
    CityRenderer::Mesh mesh;
    if(vertices.empty())
        return mesh;

    mesh.vertexCount = static_cast<int>(vertices.size());
    mesh.vertexBuffer = wolf::BufferManager::CreateVertexBuffer(
        vertices.data(), static_cast<unsigned int>(vertices.size() * sizeof(CityBuildingVertex)));
    mesh.declaration = new wolf::VertexDeclaration();
    mesh.declaration->Begin();
    mesh.declaration->SetVertexBuffer(mesh.vertexBuffer);
    mesh.declaration->AppendAttribute(wolf::AT_Position, 3, wolf::CT_Float);
    mesh.declaration->AppendAttribute(wolf::AT_Normal, 3, wolf::CT_Float);
    mesh.declaration->AppendAttribute(wolf::AT_TexCoord1, 2, wolf::CT_Float);
    mesh.declaration->AppendAttribute(wolf::AT_Color, 4, wolf::CT_Float);
    mesh.declaration->AppendAttribute(wolf::AT_TexCoord2, 1, wolf::CT_Float);
    mesh.declaration->End(sizeof(CityBuildingVertex));
    return mesh;
}

void appendVertex(std::vector<CityVertex>& vertices, const glm::vec3& position,
                  const glm::vec3& normal, const glm::vec2& uv)
{
    CityVertex vertex = {
        {position.x, position.y, position.z},
        {normal.x, normal.y, normal.z},
        {uv.x, uv.y}
    };
    vertices.push_back(vertex);
}

void appendTriangle(std::vector<CityVertex>& vertices, const glm::vec3& a,
                    const glm::vec3& b, const glm::vec3& c,
                    const glm::vec2& uvA, const glm::vec2& uvB, const glm::vec2& uvC)
{
    glm::vec3 normal = glm::normalize(glm::cross(b - a, c - a));
    appendVertex(vertices, a, normal, uvA);
    appendVertex(vertices, b, normal, uvB);
    appendVertex(vertices, c, normal, uvC);
}

void appendQuad(std::vector<CityVertex>& vertices, const glm::vec3& a,
                const glm::vec3& b, const glm::vec3& c, const glm::vec3& d,
                const glm::vec3& normal)
{
    appendVertex(vertices, a, normal, glm::vec2(0.0f, 0.0f));
    appendVertex(vertices, b, normal, glm::vec2(1.0f, 0.0f));
    appendVertex(vertices, c, normal, glm::vec2(1.0f, 1.0f));
    appendVertex(vertices, a, normal, glm::vec2(0.0f, 0.0f));
    appendVertex(vertices, c, normal, glm::vec2(1.0f, 1.0f));
    appendVertex(vertices, d, normal, glm::vec2(0.0f, 1.0f));
}

std::vector<CityVertex> makeCube()
{
    std::vector<CityVertex> vertices;
    vertices.reserve(36);
    const float h = 0.5f;
    appendQuad(vertices, {-h,-h,h}, {h,-h,h}, {h,h,h}, {-h,h,h}, {0,0,1});
    appendQuad(vertices, {h,-h,-h}, {-h,-h,-h}, {-h,h,-h}, {h,h,-h}, {0,0,-1});
    appendQuad(vertices, {h,-h,h}, {h,-h,-h}, {h,h,-h}, {h,h,h}, {1,0,0});
    appendQuad(vertices, {-h,-h,-h}, {-h,-h,h}, {-h,h,h}, {-h,h,-h}, {-1,0,0});
    appendQuad(vertices, {-h,h,h}, {h,h,h}, {h,h,-h}, {-h,h,-h}, {0,1,0});
    appendQuad(vertices, {-h,-h,-h}, {h,-h,-h}, {h,-h,h}, {-h,-h,h}, {0,-1,0});
    return vertices;
}

std::vector<CityVertex> makeCylinder()
{
    std::vector<CityVertex> vertices;
    const int segments = 24;
    const float pi = 3.14159265358979323846f;
    for(int i = 0; i < segments; ++i)
    {
        const float a0 = 2.0f * pi * i / segments;
        const float a1 = 2.0f * pi * (i + 1) / segments;
        const glm::vec3 p0(0.5f * std::cos(a0), -0.5f, 0.5f * std::sin(a0));
        const glm::vec3 p1(0.5f * std::cos(a1), -0.5f, 0.5f * std::sin(a1));
        const glm::vec3 p2(p1.x, 0.5f, p1.z);
        const glm::vec3 p3(p0.x, 0.5f, p0.z);
        const glm::vec3 n0(std::cos(a0), 0.0f, std::sin(a0));
        const glm::vec3 n1(std::cos(a1), 0.0f, std::sin(a1));
        appendVertex(vertices, p0, n0, {static_cast<float>(i) / segments, 0.0f});
        appendVertex(vertices, p1, n1, {static_cast<float>(i + 1) / segments, 0.0f});
        appendVertex(vertices, p2, n1, {static_cast<float>(i + 1) / segments, 1.0f});
        appendVertex(vertices, p0, n0, {static_cast<float>(i) / segments, 0.0f});
        appendVertex(vertices, p2, n1, {static_cast<float>(i + 1) / segments, 1.0f});
        appendVertex(vertices, p3, n0, {static_cast<float>(i) / segments, 1.0f});
        appendTriangle(vertices, {0.0f,0.5f,0.0f}, p3, p2, {0.5f,0.5f},
                       {0.5f + p3.x,0.5f + p3.z}, {0.5f + p2.x,0.5f + p2.z});
        appendTriangle(vertices, {0.0f,-0.5f,0.0f}, p1, p0, {0.5f,0.5f},
                       {0.5f + p1.x,0.5f + p1.z}, {0.5f + p0.x,0.5f + p0.z});
    }
    return vertices;
}

std::vector<CityVertex> makeCone()
{
    std::vector<CityVertex> vertices;
    const int segments = 20;
    const float pi = 3.14159265358979323846f;
    const glm::vec3 tip(0.0f, 0.5f, 0.0f);
    for(int i = 0; i < segments; ++i)
    {
        const float a0 = 2.0f * pi * i / segments;
        const float a1 = 2.0f * pi * (i + 1) / segments;
        const glm::vec3 p0(0.5f * std::cos(a0), -0.5f, 0.5f * std::sin(a0));
        const glm::vec3 p1(0.5f * std::cos(a1), -0.5f, 0.5f * std::sin(a1));
        appendTriangle(vertices, p0, p1, tip, {0,0}, {1,0}, {0.5f,1});
        appendTriangle(vertices, {0,-0.5f,0}, p1, p0, {0.5f,0.5f},
                       {0.5f + p1.x,0.5f + p1.z}, {0.5f + p0.x,0.5f + p0.z});
    }
    return vertices;
}

std::vector<CityVertex> makeRoof()
{
    std::vector<CityVertex> vertices;
    const float halfWidth = 0.5f;
    const float halfDepth = 0.5f;
    const float ridgeHeight = 0.5f;
    const glm::vec3 frontLeft(-halfWidth,-0.5f,-halfDepth);
    const glm::vec3 frontRight(halfWidth,-0.5f,-halfDepth);
    const glm::vec3 backLeft(-halfWidth,-0.5f,halfDepth);
    const glm::vec3 backRight(halfWidth,-0.5f,halfDepth);
    const glm::vec3 ridgeFront(0.0f,ridgeHeight,-halfDepth);
    const glm::vec3 ridgeBack(0.0f,ridgeHeight,halfDepth);

    appendTriangle(vertices, frontLeft, ridgeFront, frontRight, {0,0}, {0.5f,1}, {1,0});
    appendTriangle(vertices, backRight, ridgeBack, backLeft, {0,0}, {0.5f,1}, {1,0});
    appendQuad(vertices, frontLeft, backLeft, ridgeBack, ridgeFront, {-0.7071f,0.7071f,0});
    appendQuad(vertices, ridgeFront, ridgeBack, backRight, frontRight, {0.7071f,0.7071f,0});
    appendQuad(vertices, frontLeft, frontRight, backRight, backLeft, {0,-1,0});
    return vertices;
}

std::vector<CityVertex> makeSphere()
{
    std::vector<CityVertex> vertices;
    const int stacks = 12;
    const int slices = 24;
    const float pi = 3.14159265358979323846f;

    for(int stack = 0; stack < stacks; ++stack)
    {
        const float phi0 = pi * static_cast<float>(stack) / stacks;
        const float phi1 = pi * static_cast<float>(stack + 1) / stacks;
        for(int slice = 0; slice < slices; ++slice)
        {
            const float theta0 = 2.0f * pi * static_cast<float>(slice) / slices;
            const float theta1 = 2.0f * pi * static_cast<float>(slice + 1) / slices;
            const glm::vec3 p00(0.5f * std::sin(phi0) * std::cos(theta0),
                                0.5f * std::cos(phi0),
                                0.5f * std::sin(phi0) * std::sin(theta0));
            const glm::vec3 p01(0.5f * std::sin(phi0) * std::cos(theta1),
                                0.5f * std::cos(phi0),
                                0.5f * std::sin(phi0) * std::sin(theta1));
            const glm::vec3 p10(0.5f * std::sin(phi1) * std::cos(theta0),
                                0.5f * std::cos(phi1),
                                0.5f * std::sin(phi1) * std::sin(theta0));
            const glm::vec3 p11(0.5f * std::sin(phi1) * std::cos(theta1),
                                0.5f * std::cos(phi1),
                                0.5f * std::sin(phi1) * std::sin(theta1));
            const glm::vec2 uv00(static_cast<float>(slice) / slices,
                                 static_cast<float>(stack) / stacks);
            const glm::vec2 uv01(static_cast<float>(slice + 1) / slices, uv00.y);
            const glm::vec2 uv10(uv00.x, static_cast<float>(stack + 1) / stacks);
            const glm::vec2 uv11(uv01.x, uv10.y);

            appendTriangle(vertices, p00, p11, p10, uv00, uv11, uv10);
            appendTriangle(vertices, p00, p01, p11, uv00, uv01, uv11);
        }
    }
    return vertices;
}

void releaseMesh(CityRenderer::Mesh& mesh)
{
    delete mesh.declaration;
    wolf::BufferManager::DestroyBuffer(mesh.vertexBuffer);
    mesh = CityRenderer::Mesh();
}

wolf::Texture* loadJpegTexture(const std::string& path, bool flipVertically = false)
{
    int width = 0;
    int height = 0;
    int channels = 0;
    unsigned char* pixels = stbi_load(path.c_str(), &width, &height, &channels, 4);
    if(!pixels || width <= 0 || height <= 0)
    {
        std::fprintf(stderr, "City: unable to load apartment texture '%s': %s\n",
                     path.c_str(), stbi_failure_reason());
        if(pixels)
            stbi_image_free(pixels);
        return nullptr;
    }

    if(flipVertically)
    {
        const std::size_t rowSize = static_cast<std::size_t>(width) * 4;
        for(int y = 0; y < height / 2; ++y)
        {
            unsigned char* topRow = pixels + static_cast<std::size_t>(y) * rowSize;
            unsigned char* bottomRow =
                pixels + static_cast<std::size_t>(height - 1 - y) * rowSize;
            std::swap_ranges(topRow, topRow + rowSize, bottomRow);
        }
    }

    wolf::Texture* texture = wolf::TextureManager::CreateTexture(
        pixels, static_cast<unsigned int>(width), static_cast<unsigned int>(height),
        wolf::Texture::FMT_8888);
    stbi_image_free(pixels);
    texture->SetWrapMode(wolf::Texture::WM_Clamp);
    texture->SetFilterMode(wolf::Texture::FM_Linear);
    return texture;
}

void appendTransformedPropMesh(std::vector<CityBuildingVertex>& destination,
                               const std::vector<CityVertex>& source,
                               const glm::vec3& position, const glm::vec3& size,
                               const glm::vec3& color, float emissive = 0.0f)
{
    const glm::mat4 model = glm::translate(glm::mat4(1.0f), position) *
                            glm::scale(glm::mat4(1.0f), size);
    const glm::mat3 normalMatrix = glm::transpose(glm::inverse(glm::mat3(model)));
    for(std::size_t i = 0; i < source.size(); ++i)
    {
        const CityVertex& vertex = source[i];
        const glm::vec4 transformedPosition =
            model * glm::vec4(vertex.position[0], vertex.position[1], vertex.position[2], 1.0f);
        glm::vec3 normal = normalMatrix *
            glm::vec3(vertex.normal[0], vertex.normal[1], vertex.normal[2]);
        const float normalLengthSquared = glm::dot(normal, normal);
        if(normalLengthSquared > 1.0e-12f)
            normal *= 1.0f / std::sqrt(normalLengthSquared);
        appendBuildingVertex(destination,
            glm::vec3(transformedPosition), normal,
            glm::vec2(vertex.uv[0], vertex.uv[1]), color, false, emissive);
    }
}

}

CityRenderer::CityRenderer()
{
    loadHouseModels();
    createMeshes();
    loadApartmentTextures();
    m_material = wolf::MaterialManager::CreateMaterial("city_material");
    m_material->SetProgram("src/city.vsh", "src/city.fsh");
    m_material->SetDepthTest(true);
    m_material->SetDepthWrite(true);
}

CityRenderer::~CityRenderer()
{
    wolf::MaterialManager::DestroyMaterial(m_material);
    for(std::size_t i = 0; i < m_bottomTextures.size(); ++i)
        wolf::TextureManager::DestroyTexture(m_bottomTextures[i]);
    for(std::size_t i = 0; i < m_middleTextures.size(); ++i)
        wolf::TextureManager::DestroyTexture(m_middleTextures[i]);
    for(std::size_t i = 0; i < m_roofTextures.size(); ++i)
        wolf::TextureManager::DestroyTexture(m_roofTextures[i]);
    for(std::size_t i = 0; i < m_houseModels.size(); ++i)
    {
        for(std::size_t textureIndex = 0;
            textureIndex < m_houseModels[i].textures.size(); ++textureIndex)
            wolf::TextureManager::DestroyTexture(m_houseModels[i].textures[textureIndex]);
        releaseMesh(m_houseModels[i].mesh);
        wolf::BufferManager::DestroyBuffer(m_houseModels[i].instanceBuffer);
    }
    releaseMesh(m_cube);
    releaseMesh(m_cylinder);
    releaseMesh(m_cone);
    releaseMesh(m_roof);
    releaseMesh(m_sphere);
    releaseMesh(m_stablePropsMesh);
    releaseMesh(m_buildingMesh);
}

void CityRenderer::loadHouseModels()
{
    std::vector<ImportedHouseGeometry> importedModels;
    importedModels.reserve(5);
    std::vector<std::string> paths;
    paths.reserve(5);

    for(int modelIndex = 1; modelIndex <= 5; ++modelIndex)
    {
        const std::string path = "data/3dHouseModels/house_" +
                                 std::to_string(modelIndex) + ".glb";
        Assimp::Importer importer;
        const aiScene* scene = importer.ReadFile(
            path, aiProcess_Triangulate | aiProcess_GenSmoothNormals);
        if(!scene || !scene->mRootNode)
            throw std::runtime_error("City: unable to import Blender house '" +
                                     path + "': " + importer.GetErrorString());

        ImportedHouseGeometry geometry;
        std::unordered_map<std::string, wolf::Texture*> textureCache;
        appendImportedHouseNode(*scene, *scene->mRootNode, aiMatrix4x4(), geometry,
                                textureCache);
        const glm::vec3 extent = geometry.boundsMax - geometry.boundsMin;
        if(geometry.vertices.empty() || !geometry.hasBounds ||
           extent.x <= 1.0e-5f || extent.y <= 1.0e-5f || extent.z <= 1.0e-5f)
            throw std::runtime_error("City: Blender house contains no usable 3D geometry: " +
                                     path);

        importedModels.push_back(std::move(geometry));
        paths.push_back(path);
    }

    m_houseModels.reserve(5);
    for(std::size_t i = 0; i < importedModels.size(); ++i)
    {
        ImportedHouseGeometry& geometry = importedModels[i];
        HouseModel model;
        model.boundsMin = geometry.boundsMin;
        model.boundsMax = geometry.boundsMax;
        model.mesh = createBuildingMesh(geometry.vertices);
        model.drawRanges = std::move(geometry.drawRanges);
        model.textures = std::move(geometry.textures);
        const int vertexCount = model.mesh.vertexCount;
        m_houseModels.push_back(std::move(model));
        std::printf("City: loaded house model %d (%d vertices) from %s\n",
                    static_cast<int>(i + 1), vertexCount, paths[i].c_str());
    }
}

void CityRenderer::createMeshes()
{
    m_cube = createMesh(makeCube());
    m_cylinder = createMesh(makeCylinder());
    m_cone = createMesh(makeCone());
    m_roof = createMesh(makeRoof());
    m_sphere = createMesh(makeSphere());
}

void CityRenderer::loadApartmentTextures()
{
    for(int i = 1; i <= 5; ++i)
    {
        char path[128];
        std::snprintf(path, sizeof(path), "data/ApartmentTextures/apt_bottom_%d.jpeg", i);
        m_bottomTextures.push_back(loadJpegTexture(path, true));
        std::snprintf(path, sizeof(path), "data/ApartmentTextures/apt_middle_%d.jpeg", i);
        m_middleTextures.push_back(loadJpegTexture(path, true));
        std::snprintf(path, sizeof(path), "data/ApartmentTextures/apt_roof_%d.jpeg", i);
        m_roofTextures.push_back(loadJpegTexture(path));
    }
}

void CityRenderer::drawMesh(const Mesh& mesh, const glm::vec3& position, const glm::vec3& size,
                           const glm::vec3& color, float emissive,
                           wolf::Texture* texture, bool facade, float roadAxis)
{
    const glm::mat4 model = glm::translate(glm::mat4(1.0f), position) *
                            glm::scale(glm::mat4(1.0f), size);
    m_material->SetUniform("u_model", model);
    m_material->SetUniform("u_normalMatrix",
        glm::transpose(glm::inverse(glm::mat3(model))));
    m_material->SetUniform("u_useInstance", 0.0f);
    m_material->SetUniform("u_color", color);
    m_material->SetUniform("u_emissive", emissive);
    m_material->SetUniform("u_useTexture", texture ? 1.0f : 0.0f);
    m_material->SetUniform("u_facade", facade ? 1.0f : 0.0f);
    m_material->SetUniform("u_roadAxis", roadAxis);
    m_material->SetUniform("u_useVertexColor", 0.0f);
    if(texture)
        m_material->SetTexture("u_diffuseTex", texture);
    m_material->Apply();
    mesh.declaration->Bind();
    glDrawArrays(GL_TRIANGLES, 0, mesh.vertexCount);
}

void CityRenderer::drawCube(const glm::vec3& position, const glm::vec3& size,
                            const glm::vec3& color, float emissive,
                            wolf::Texture* texture, bool facade, float roadAxis)
{
    drawMesh(m_cube, position, size, color, emissive, texture, facade, roadAxis);
}

void CityRenderer::drawCylinder(const glm::vec3& position, const glm::vec3& size,
                                const glm::vec3& color, float emissive)
{
    drawMesh(m_cylinder, position, size, color, emissive);
}

void CityRenderer::drawCone(const glm::vec3& position, const glm::vec3& size,
                            const glm::vec3& color)
{
    drawMesh(m_cone, position, size, color);
}

void CityRenderer::drawSphere(const glm::vec3& position, const glm::vec3& size,
                              const glm::vec3& color, float emissive)
{
    drawMesh(m_sphere, position, size, color, emissive);
}

void CityRenderer::drawRoof(const glm::vec3& position, const glm::vec3& size,
                            const glm::vec3& color)
{
    drawMesh(m_roof, position, size, color);
}

void CityRenderer::rebuildStableProps(const CityLayout& layout)
{
    if(m_stablePropsReady)
        return;

    std::vector<std::vector<CityBuildingVertex> > groups(3);
    const std::vector<CityVertex> cube = makeCube();
    const std::vector<CityVertex> cylinder = makeCylinder();
    const std::vector<CityVertex> cone = makeCone();
    std::size_t previousDrawCalls = 0;

    for(std::size_t i = 0; i < layout.getStableProps().size(); ++i)
    {
        const CityProp& prop = layout.getStableProps()[i];
        std::size_t group = 0;
        if(prop.type == CityPropType::Road)
            group = prop.size.x < prop.size.z ? 1 : 2;

        std::vector<CityBuildingVertex>& destination = groups[group];
        switch(prop.type)
        {
        case CityPropType::Ground:
            ++previousDrawCalls;
            appendTransformedPropMesh(destination, cube, prop.position, prop.size,
                                      {0.35f, 0.40f, 0.35f});
            break;
        case CityPropType::Road:
            ++previousDrawCalls;
            appendTransformedPropMesh(destination, cube, prop.position, prop.size,
                                      {0.20f, 0.22f, 0.24f});
            break;
        case CityPropType::Pavement:
            ++previousDrawCalls;
            appendTransformedPropMesh(destination, cube, prop.position, prop.size,
                                      {0.48f, 0.49f, 0.46f});
            break;
        case CityPropType::Park:
            ++previousDrawCalls;
            appendTransformedPropMesh(destination, cube, prop.position, prop.size,
                                      {0.19f, 0.42f, 0.20f});
            break;
        case CityPropType::Pond:
            ++previousDrawCalls;
            appendTransformedPropMesh(destination, cylinder, prop.position, prop.size,
                                      {0.10f, 0.39f, 0.68f});
            break;
        case CityPropType::Tree:
        {
            previousDrawCalls += prop.variant == 2 ? 3 : 2;
            const float height = prop.size.y;
            const glm::vec3 green = prop.variant == 0 ? glm::vec3(0.10f,0.34f,0.15f) :
                                    prop.variant == 1 ? glm::vec3(0.15f,0.43f,0.18f) :
                                                        glm::vec3(0.20f,0.38f,0.12f);
            appendTransformedPropMesh(destination, cube,
                prop.position + glm::vec3(0.0f, height * 0.24f, 0.0f),
                glm::vec3(0.65f, height * 0.52f, 0.65f), {0.32f, 0.22f, 0.12f});
            appendTransformedPropMesh(destination, cone,
                prop.position + glm::vec3(0.0f, height * 0.62f, 0.0f),
                glm::vec3(2.8f, height * 0.68f, 2.8f), green);
            if(prop.variant == 2)
                appendTransformedPropMesh(destination, cone,
                    prop.position + glm::vec3(0.0f, height * 0.82f, 0.0f),
                    glm::vec3(2.0f, height * 0.48f, 2.0f), green * 1.15f);
            break;
        }
        case CityPropType::StreetLamp:
        {
            previousDrawCalls += 3;
            const float height = prop.size.y;
            const glm::vec3 base = prop.position;
            appendTransformedPropMesh(destination, cylinder,
                base + glm::vec3(0.0f, height * 0.48f, 0.0f),
                glm::vec3(0.12f, height * 0.96f, 0.12f), {0.25f,0.27f,0.28f});
            appendTransformedPropMesh(destination, cube,
                base + glm::vec3(0.0f, height * 0.94f, 0.0f),
                glm::vec3(0.85f, 0.12f, 0.20f), {0.30f,0.31f,0.29f});
            appendTransformedPropMesh(destination, cube,
                base + glm::vec3(0.0f, height * 0.84f, 0.0f),
                glm::vec3(0.40f, 0.16f, 0.34f), {1.0f,0.72f,0.30f}, 0.65f);
            break;
        }
        }
    }

    std::vector<CityBuildingVertex> vertices;
    for(std::size_t i = 0; i < groups.size(); ++i)
    {
        BuildingDrawRange range;
        range.firstVertex = static_cast<int>(vertices.size());
        range.vertexCount = static_cast<int>(groups[i].size());
        m_stablePropsDrawRanges.push_back(range);
        vertices.insert(vertices.end(), groups[i].begin(), groups[i].end());
    }

    m_stablePropsMesh = createBuildingMesh(vertices);
    m_stablePropsReady = true;
    std::size_t drawGroups = 0;
    for(std::size_t i = 0; i < groups.size(); ++i)
        if(!groups[i].empty())
            ++drawGroups;
    std::printf("City renderer batches %zu stable props into %zu draw calls (was %zu).\n",
                layout.getStableProps().size(), drawGroups, previousDrawCalls);
}

void CityRenderer::drawStableProps()
{
    if(!m_stablePropsMesh.declaration)
        return;

    const glm::mat4 identity(1.0f);
    const glm::mat3 normalIdentity(1.0f);
    for(std::size_t i = 0; i < m_stablePropsDrawRanges.size(); ++i)
    {
        const BuildingDrawRange& range = m_stablePropsDrawRanges[i];
        if(range.vertexCount == 0)
            continue;
        m_material->SetUniform("u_model", identity);
        m_material->SetUniform("u_normalMatrix", normalIdentity);
        m_material->SetUniform("u_useInstance", 0.0f);
        m_material->SetUniform("u_color", glm::vec3(1.0f));
        m_material->SetUniform("u_emissive", 0.0f);
        m_material->SetUniform("u_useTexture", 0.0f);
        m_material->SetUniform("u_facade", 0.0f);
        m_material->SetUniform("u_roadAxis", i == 1 ? 1.0f : (i == 2 ? 2.0f : 0.0f));
        m_material->SetUniform("u_useVertexColor", 1.0f);
        m_material->Apply();
        m_stablePropsMesh.declaration->Bind();
        glDrawArrays(GL_TRIANGLES, range.firstVertex, range.vertexCount);
    }
}

void CityRenderer::drawBuilding(const CityBuilding& building)
{
    const glm::vec3 base = building.position;
    const float width = building.size.x;
    const float height = building.size.y;
    const float depth = building.size.z;
    const int variant = building.variant % 5;

    if(building.type == CityBuildingType::House)
        return;

    if(building.type == CityBuildingType::Skyscraper)
    {
        const glm::vec3 center(base.x, base.y, base.z);
        const float lowerHeight = height * 0.20f;
        const float roofHeight = std::max(1.1f, height * 0.045f);
        drawCube(center + glm::vec3(0.0f, lowerHeight * 0.5f, 0.0f),
                 glm::vec3(width, lowerHeight, depth), {0.80f,0.80f,0.78f}, 0.0f,
                 m_bottomTextures[building.bottomTextureVariant % 5], true);
        const float middleHeight = height - lowerHeight - roofHeight;
        drawCube(center + glm::vec3(0.0f, lowerHeight + middleHeight * 0.5f, 0.0f),
                 glm::vec3(width, middleHeight, depth), {0.80f,0.82f,0.86f}, 0.0f,
                 m_middleTextures[building.middleTextureVariant % 5], true);
        drawCube(center + glm::vec3(0.0f, height - roofHeight * 0.5f, 0.0f),
                 glm::vec3(width * 1.04f, roofHeight, depth * 1.04f),
                 {0.65f,0.67f,0.70f}, 0.0f,
                 m_roofTextures[building.roofTextureVariant % 5], true);
        drawCube(center + glm::vec3(width * 0.24f, height + 0.75f, 0.0f),
                 glm::vec3(0.25f, 1.5f, 0.25f), {0.35f,0.38f,0.40f});
        return;
    }

    const glm::vec3 color = FACTORY_COLORS[variant];
    if(variant == 0)
    {
        drawCube(base + glm::vec3(0,height * 0.36f,0),
                 glm::vec3(width,height * 0.72f,depth), color);
        for(int i = 0; i < 3; ++i)
            drawCube(base + glm::vec3((i - 1) * width * 0.27f, height * 0.82f, 0.0f),
                     glm::vec3(width * 0.10f,height * 0.20f,depth * 0.90f),
                     {0.42f,0.45f,0.45f});
    }
    else if(variant == 1)
    {
        drawCube(base + glm::vec3(0,height * 0.34f,0),
                 glm::vec3(width,height * 0.68f,depth), color);
        drawRoof(base + glm::vec3(0,height * 0.77f,0),
                 glm::vec3(width * 1.08f,height * 0.44f,depth * 1.08f),
                 {0.36f,0.31f,0.26f});
    }
    else if(variant == 2)
    {
        drawCube(base + glm::vec3(0,height * 0.36f,0),
                 glm::vec3(width,height * 0.72f,depth), color);
        for(int i = 0; i < 3; ++i)
        {
            const float x = (i - 1) * width * 0.32f;
            drawCylinder(base + glm::vec3(x,height * 0.88f,0),
                         glm::vec3(width * 0.15f,height * 0.72f,width * 0.15f),
                         {0.34f,0.36f,0.34f});
            drawCube(base + glm::vec3(x,height * 1.27f,0),
                     glm::vec3(width * 0.23f,height * 0.08f,width * 0.23f),
                     {0.38f,0.30f,0.22f});
        }
    }
    else if(variant == 3)
    {
        for(int i = 0; i < 3; ++i)
        {
            const float x = (i - 1) * width * 0.31f;
            drawCylinder(base + glm::vec3(x,height * 0.47f,0),
                         glm::vec3(width * 0.31f,height * 0.94f,depth * 0.62f),
                         {0.62f,0.64f,0.61f});
            drawCylinder(base + glm::vec3(x,height * 0.96f,0),
                         glm::vec3(width * 0.32f,height * 0.07f,depth * 0.63f),
                         color);
        }
        drawCube(base + glm::vec3(0,height * 0.14f,depth * 0.42f),
                 glm::vec3(width * 0.96f,height * 0.10f,depth * 0.08f),
                 {0.38f,0.39f,0.37f});
    }
    else
    {
        drawCube(base + glm::vec3(0,height * 0.34f,0),
                 glm::vec3(width,height * 0.68f,depth), color);
        for(int i = 0; i < 3; ++i)
            drawRoof(base + glm::vec3((i - 1) * width * 0.31f,height * 0.77f,0),
                     glm::vec3(width * 0.40f,height * 0.40f,depth * 1.05f),
                     {0.39f,0.41f,0.40f});
    }
}

void CityRenderer::rebuildBuildingGeometry(const CityLayout& layout)
{
    if(m_buildingGeometryReady && m_buildingSeed == layout.getSeed())
        return;

    releaseMesh(m_buildingMesh);
    m_buildingDrawRanges.clear();
    for(std::size_t i = 0; i < m_houseModels.size(); ++i)
    {
        wolf::BufferManager::DestroyBuffer(m_houseModels[i].instanceBuffer);
        m_houseModels[i].instanceBuffer = nullptr;
        m_houseModels[i].instances.clear();
    }

    std::vector<std::vector<CityBuildingVertex> > groups(16);
    const std::vector<CityBuilding>& buildings = layout.getBuildings();
    for(std::size_t i = 0; i < buildings.size(); ++i)
        appendBuildingGeometry(buildings[i], groups);

    std::vector<CityBuildingVertex> vertices;
    std::size_t totalVertices = 0;
    for(std::size_t i = 0; i < groups.size(); ++i)
        totalVertices += groups[i].size();
    vertices.reserve(totalVertices);

    for(std::size_t i = 0; i < groups.size(); ++i)
    {
        BuildingDrawRange range;
        range.firstVertex = static_cast<int>(vertices.size());
        range.vertexCount = static_cast<int>(groups[i].size());
        if(i < 5)
            range.texture = m_bottomTextures[i];
        else if(i < 10)
            range.texture = m_middleTextures[i - 5];
        else if(i < 15)
            range.texture = m_roofTextures[i - 10];
        vertices.insert(vertices.end(), groups[i].begin(), groups[i].end());
        m_buildingDrawRanges.push_back(range);
    }
    m_buildingMesh = createBuildingMesh(vertices);

    for(std::size_t buildingIndex = 0; buildingIndex < buildings.size(); ++buildingIndex)
    {
        const CityBuilding& building = buildings[buildingIndex];
        if(building.type != CityBuildingType::House)
            continue;

        const HouseModel& house = m_houseModels[
            static_cast<std::size_t>(building.variant) % m_houseModels.size()];
        const glm::vec3 extent = house.boundsMax - house.boundsMin;
        const glm::vec3 sourceCenter(
            (house.boundsMin.x + house.boundsMax.x) * 0.5f,
            house.boundsMin.y,
            (house.boundsMin.z + house.boundsMax.z) * 0.5f);
        const glm::mat4 model =
            glm::translate(glm::mat4(1.0f), building.position) *
            glm::scale(glm::mat4(1.0f), building.size / extent) *
            glm::translate(glm::mat4(1.0f), -sourceCenter);
        HouseModel& instanceModel = m_houseModels[
            static_cast<std::size_t>(building.variant) % m_houseModels.size()];
        HouseModel::Instance instance;
        instance.transform = model;
        instance.center = building.position + glm::vec3(0.0f, building.size.y * 0.5f, 0.0f);
        instance.radius = glm::length(building.size) * 0.5f;
        instanceModel.instances.push_back(instance);
    }

    const bool instancingSupported = GLEW_VERSION_3_3 || GLEW_ARB_instanced_arrays;
    for(std::size_t modelIndex = 0; modelIndex < m_houseModels.size(); ++modelIndex)
    {
        HouseModel& house = m_houseModels[modelIndex];
        if(!instancingSupported || house.instances.empty())
            continue;

        std::vector<glm::mat4> transforms;
        transforms.reserve(house.instances.size());
        for(std::size_t instanceIndex = 0; instanceIndex < house.instances.size(); ++instanceIndex)
            transforms.push_back(house.instances[instanceIndex].transform);
        const unsigned int bufferSize = static_cast<unsigned int>(
            transforms.size() * sizeof(glm::mat4));
        house.instanceBuffer = wolf::BufferManager::CreateVertexBuffer(
            transforms.data(), bufferSize);
        house.mesh.declaration->Bind();
        house.instanceBuffer->Bind();
        for(unsigned int column = 0; column < 4; ++column)
        {
            const GLuint attribute = 4 + column;
            glEnableVertexAttribArray(attribute);
            glVertexAttribPointer(attribute, 4, GL_FLOAT, GL_FALSE, sizeof(glm::mat4),
                                  reinterpret_cast<const void*>(
                                      sizeof(glm::vec4) * column));
            glVertexAttribDivisor(attribute, 1);
        }
    }

    m_buildingSeed = layout.getSeed();
    m_buildingGeometryReady = true;
    std::size_t houseInstances = 0;
    std::size_t previousHouseDrawCalls = 0;
    std::size_t instancedHouseDrawCalls = 0;
    for(std::size_t i = 0; i < m_houseModels.size(); ++i)
    {
        houseInstances += m_houseModels[i].instances.size();
        previousHouseDrawCalls += m_houseModels[i].instances.size() *
                                  m_houseModels[i].drawRanges.size();
        if(!m_houseModels[i].instances.empty())
            instancedHouseDrawCalls += m_houseModels[i].drawRanges.size();
    }
    std::printf("City renderer uploaded %zu generated vertices; house draw calls %zu -> "
                "%zu instanced passes (%s), %zu instances.\n",
                vertices.size(), previousHouseDrawCalls, instancedHouseDrawCalls,
                instancingSupported ? "instancing enabled" : "fallback",
                houseInstances);
}

void CityRenderer::drawBatchedBuildings(const CityLayout& layout,
                                        const glm::mat4& viewProjection)
{
    rebuildBuildingGeometry(layout);
    const glm::mat4 identity(1.0f);
    const glm::mat3 normalIdentity(1.0f);
    if(m_buildingMesh.declaration)
    {
        for(std::size_t i = 0; i < m_buildingDrawRanges.size(); ++i)
        {
            const BuildingDrawRange& range = m_buildingDrawRanges[i];
            if(range.vertexCount == 0)
                continue;
            m_material->SetUniform("u_model", identity);
            m_material->SetUniform("u_normalMatrix", normalIdentity);
            m_material->SetUniform("u_useInstance", 0.0f);
            m_material->SetUniform("u_color", glm::vec3(1.0f));
            m_material->SetUniform("u_emissive", 0.0f);
            m_material->SetUniform("u_useTexture", range.texture ? 1.0f : 0.0f);
            m_material->SetUniform("u_facade", i < 15 && !range.texture ? 1.0f : 0.0f);
            m_material->SetUniform("u_roadAxis", 0.0f);
            m_material->SetUniform("u_useVertexColor", 1.0f);
            if(range.texture)
                m_material->SetTexture("u_diffuseTex", range.texture);
            m_material->Apply();
            m_buildingMesh.declaration->Bind();
            glDrawArrays(GL_TRIANGLES, range.firstVertex, range.vertexCount);
        }
    }
    drawHouseModels(viewProjection);
}

void CityRenderer::drawHouseModels(const glm::mat4& viewProjection)
{
    const glm::mat4 identity(1.0f);
    const glm::mat3 normalIdentity(1.0f);
    const bool instancingSupported = GLEW_VERSION_3_3 || GLEW_ARB_instanced_arrays;
    const glm::vec4 rows[4] = {
        glm::vec4(viewProjection[0][0], viewProjection[1][0],
                  viewProjection[2][0], viewProjection[3][0]),
        glm::vec4(viewProjection[0][1], viewProjection[1][1],
                  viewProjection[2][1], viewProjection[3][1]),
        glm::vec4(viewProjection[0][2], viewProjection[1][2],
                  viewProjection[2][2], viewProjection[3][2]),
        glm::vec4(viewProjection[0][3], viewProjection[1][3],
                  viewProjection[2][3], viewProjection[3][3])
    };
    glm::vec4 frustumPlanes[6] = {
        rows[3] + rows[0], rows[3] - rows[0],
        rows[3] + rows[1], rows[3] - rows[1],
        rows[3] + rows[2], rows[3] - rows[2]
    };
    for(std::size_t i = 0; i < 6; ++i)
    {
        const float planeLength = glm::length(glm::vec3(frustumPlanes[i]));
        if(planeLength > 1.0e-6f)
            frustumPlanes[i] /= planeLength;
    }

    for(std::size_t modelIndex = 0; modelIndex < m_houseModels.size(); ++modelIndex)
    {
        const HouseModel& house = m_houseModels[modelIndex];
        if(house.instances.empty())
            continue;

        std::vector<glm::mat4> visibleTransforms;
        visibleTransforms.reserve(house.instances.size());
        for(std::size_t instanceIndex = 0; instanceIndex < house.instances.size(); ++instanceIndex)
        {
            const HouseModel::Instance& instance = house.instances[instanceIndex];
            bool visible = true;
            for(std::size_t planeIndex = 0; planeIndex < 6; ++planeIndex)
            {
                const float distance = glm::dot(
                    glm::vec3(frustumPlanes[planeIndex]), instance.center) +
                    frustumPlanes[planeIndex].w;
                if(distance < -instance.radius)
                {
                    visible = false;
                    break;
                }
            }
            if(visible)
                visibleTransforms.push_back(instance.transform);
        }
        if(visibleTransforms.empty())
            continue;

        if(instancingSupported)
        {
            house.instanceBuffer->Write(visibleTransforms.data(),
                static_cast<int>(visibleTransforms.size() * sizeof(glm::mat4)));
            m_material->SetUniform("u_model", identity);
            m_material->SetUniform("u_normalMatrix", normalIdentity);
            m_material->SetUniform("u_useInstance", 1.0f);
            m_material->SetUniform("u_color", glm::vec3(1.0f));
            m_material->SetUniform("u_emissive", 0.0f);
            m_material->SetUniform("u_facade", 0.0f);
            m_material->SetUniform("u_roadAxis", 0.0f);
            m_material->SetUniform("u_useVertexColor", 1.0f);
            for(std::size_t rangeIndex = 0; rangeIndex < house.drawRanges.size(); ++rangeIndex)
            {
                const BuildingDrawRange& range = house.drawRanges[rangeIndex];
                if(range.vertexCount == 0)
                    continue;
                m_material->SetUniform("u_useTexture", range.texture ? 1.0f : 0.0f);
                if(range.texture)
                    m_material->SetTexture("u_diffuseTex", range.texture);
                m_material->Apply();
                house.mesh.declaration->Bind();
                glDrawArraysInstanced(GL_TRIANGLES, range.firstVertex, range.vertexCount,
                    static_cast<GLsizei>(visibleTransforms.size()));
            }
        }
        else
        {
            m_material->SetUniform("u_useInstance", 0.0f);
            m_material->SetUniform("u_color", glm::vec3(1.0f));
            m_material->SetUniform("u_emissive", 0.0f);
            m_material->SetUniform("u_facade", 0.0f);
            m_material->SetUniform("u_roadAxis", 0.0f);
            m_material->SetUniform("u_useVertexColor", 1.0f);
            for(std::size_t instanceIndex = 0;
                instanceIndex < visibleTransforms.size(); ++instanceIndex)
            {
                const glm::mat4& model = visibleTransforms[instanceIndex];
                m_material->SetUniform("u_model", model);
                m_material->SetUniform("u_normalMatrix",
                    glm::transpose(glm::inverse(glm::mat3(model))));
                for(std::size_t rangeIndex = 0;
                    rangeIndex < house.drawRanges.size(); ++rangeIndex)
                {
                    const BuildingDrawRange& range = house.drawRanges[rangeIndex];
                    if(range.vertexCount == 0)
                        continue;
                    m_material->SetUniform("u_useTexture", range.texture ? 1.0f : 0.0f);
                    if(range.texture)
                        m_material->SetTexture("u_diffuseTex", range.texture);
                    m_material->Apply();
                    house.mesh.declaration->Bind();
                    glDrawArrays(GL_TRIANGLES, range.firstVertex, range.vertexCount);
                }
            }
        }
    }
}

void CityRenderer::render(const CityLayout& layout, const glm::mat4& view,
                          const glm::mat4& projection, const glm::vec3& cameraPosition,
                          float dayFactor, const glm::vec3& sunDirection,
                          const glm::vec3& moonDirection, const glm::vec3& lightDirection,
                          const glm::vec3& lightColor)
{
    m_material->SetUniform("u_view", view);
    m_material->SetUniform("u_projection", projection);
    m_material->SetUniform("u_cameraPosition", cameraPosition);
    m_material->SetUniform("u_dayFactor", dayFactor);
    m_material->SetUniform("u_lightDirection", lightDirection);
    m_material->SetUniform("u_lightColor", lightColor);

    const GLboolean cullingWasEnabled = glIsEnabled(GL_CULL_FACE);
    glDisable(GL_CULL_FACE);
    rebuildStableProps(layout);
    drawStableProps();
    drawBatchedBuildings(layout, projection * view);

    if(sunDirection.y > -0.05f)
        drawSphere(sunDirection * 105.0f, glm::vec3(8.5f), {1.0f,0.78f,0.35f}, dayFactor);
    if(moonDirection.y > -0.05f)
        drawSphere(moonDirection * 105.0f, glm::vec3(3.6f), {0.72f,0.82f,1.0f},
                   1.0f - dayFactor);
    if(cullingWasEnabled)
        glEnable(GL_CULL_FACE);
}
