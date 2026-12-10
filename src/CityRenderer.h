#pragma once

#include "CityLayout.h"
#include "../wolf/wolf.h"

#include <cstdint>
#include <vector>

struct CityBuildingVertex
{
    float position[3];
    float normal[3];
    float uv[2];
    float color[4];
    float emissive;
};

class CityRenderer
{
public:
    struct Mesh
    {
        wolf::VertexBuffer* vertexBuffer = nullptr;
        wolf::VertexDeclaration* declaration = nullptr;
        int vertexCount = 0;
    };

    struct BuildingDrawRange
    {
        int firstVertex = 0;
        int vertexCount = 0;
        wolf::Texture* texture = nullptr;
    };

    struct HouseModel
    {
        struct Instance
        {
            glm::mat4 transform;
            glm::vec3 center;
            float radius;
        };

        Mesh mesh;
        std::vector<BuildingDrawRange> drawRanges;
        std::vector<wolf::Texture*> textures;
        std::vector<Instance> instances;
        wolf::VertexBuffer* instanceBuffer = nullptr;
        glm::vec3 boundsMin = glm::vec3(0.0f);
        glm::vec3 boundsMax = glm::vec3(0.0f);
    };

    CityRenderer();
    ~CityRenderer();

    void render(const CityLayout& layout, const glm::mat4& view, const glm::mat4& projection,
                const glm::vec3& cameraPosition, float dayFactor,
                const glm::vec3& sunDirection, const glm::vec3& moonDirection,
                const glm::vec3& lightDirection, const glm::vec3& lightColor);

private:
    void createMeshes();
    void loadApartmentTextures();
    void loadHouseModels();
    void drawMesh(const Mesh& mesh, const glm::vec3& position, const glm::vec3& size,
                  const glm::vec3& color, float emissive = 0.0f,
                  wolf::Texture* texture = nullptr, bool facade = false,
                  float roadAxis = 0.0f);
    void drawCube(const glm::vec3& position, const glm::vec3& size,
                  const glm::vec3& color, float emissive = 0.0f,
                  wolf::Texture* texture = nullptr, bool facade = false,
                  float roadAxis = 0.0f);
    void drawCylinder(const glm::vec3& position, const glm::vec3& size,
                      const glm::vec3& color, float emissive = 0.0f);
    void drawCone(const glm::vec3& position, const glm::vec3& size,
                  const glm::vec3& color);
    void drawSphere(const glm::vec3& position, const glm::vec3& size,
                    const glm::vec3& color, float emissive);
    void drawRoof(const glm::vec3& position, const glm::vec3& size,
                  const glm::vec3& color);
    void drawBuilding(const CityBuilding& building);
    void rebuildStableProps(const CityLayout& layout);
    void drawStableProps();
    void rebuildBuildingGeometry(const CityLayout& layout);
    void drawBatchedBuildings(const CityLayout& layout, const glm::mat4& viewProjection);
    void drawHouseModels(const glm::mat4& viewProjection);

    Mesh m_cube;
    Mesh m_cylinder;
    Mesh m_cone;
    Mesh m_roof;
    Mesh m_sphere;
    Mesh m_stablePropsMesh;
    std::vector<BuildingDrawRange> m_stablePropsDrawRanges;
    bool m_stablePropsReady = false;
    Mesh m_buildingMesh;
    std::vector<BuildingDrawRange> m_buildingDrawRanges;
    std::vector<HouseModel> m_houseModels;
    std::uint32_t m_buildingSeed = 0;
    bool m_buildingGeometryReady = false;
    wolf::Material* m_material = nullptr;
    std::vector<wolf::Texture*> m_bottomTextures;
    std::vector<wolf::Texture*> m_middleTextures;
    std::vector<wolf::Texture*> m_roofTextures;
};
