#include "CityLayout.h"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <random>

namespace
{
const std::size_t BLOCKS_PER_AXIS = 3;
const std::size_t LOTS_PER_BLOCK = 6;
const std::size_t BUILDINGS_PER_BLOCK = 5;
const std::size_t BUILDINGS_PER_BUILT_DISTRICT =
    BLOCKS_PER_AXIS * BLOCKS_PER_AXIS * BUILDINGS_PER_BLOCK;

struct DistrictProfile
{
    std::uint32_t salt;
    CityBuildingType type;
    int xSign;
    int zSign;
    float minWidth;
    float maxWidth;
    float minHeight;
    float maxHeight;
    float minDepth;
    float maxDepth;
};

std::vector<glm::vec2> makeBlockLotCandidates(
    int xSign, int zSign, std::size_t blockX, std::size_t blockZ)
{
    const float blockSpacing = 20.0f;
    const float lotX[] = {4.8f, 10.0f, 15.2f};
    const float lotZ[] = {6.0f, 14.0f};
    std::vector<glm::vec2> candidates;
    candidates.reserve(LOTS_PER_BLOCK);
    for(std::size_t x = 0; x < sizeof(lotX) / sizeof(lotX[0]); ++x)
    {
        for(std::size_t z = 0; z < sizeof(lotZ) / sizeof(lotZ[0]); ++z)
        {
            const glm::vec2 position(
                (blockX * blockSpacing + lotX[x]) * static_cast<float>(xSign),
                (blockZ * blockSpacing + lotZ[z]) * static_cast<float>(zSign));
            candidates.push_back(position);
        }
    }
    return candidates;
}

void generateDistrict(std::uint32_t seed, const DistrictProfile& profile,
                      std::vector<CityBuilding>& buildings)
{
    std::mt19937 random(seed ^ profile.salt);
    std::uniform_real_distribution<float> jitter(-0.25f, 0.25f);
    std::uniform_real_distribution<float> width(profile.minWidth, profile.maxWidth);
    std::uniform_real_distribution<float> height(profile.minHeight, profile.maxHeight);
    std::uniform_real_distribution<float> depth(profile.minDepth, profile.maxDepth);
    std::uniform_int_distribution<int> variant(0, 4);
    std::uniform_int_distribution<int> textureVariant(0, 4);

    for(std::size_t blockX = 0; blockX < BLOCKS_PER_AXIS; ++blockX)
    {
        for(std::size_t blockZ = 0; blockZ < BLOCKS_PER_AXIS; ++blockZ)
        {
            std::vector<glm::vec2> candidates = makeBlockLotCandidates(
                profile.xSign, profile.zSign, blockX, blockZ);
            std::shuffle(candidates.begin(), candidates.end(), random);
            assert(candidates.size() == LOTS_PER_BLOCK);

            for(std::size_t i = 0; i < BUILDINGS_PER_BLOCK; ++i)
            {
                CityBuilding building;
                building.type = profile.type;
                building.position = glm::vec3(
                    candidates[i].x + jitter(random), 0.0f,
                    candidates[i].y + jitter(random));
                building.size = glm::vec3(width(random), height(random), depth(random));
                building.variant = variant(random);
                if(profile.type == CityBuildingType::Skyscraper)
                {
                    building.bottomTextureVariant = textureVariant(random);
                    building.middleTextureVariant = textureVariant(random);
                    building.roofTextureVariant = textureVariant(random);
                }
                buildings.push_back(building);
            }
        }
    }
}

class IndustrialZoneGenerator : public ZoneGenerator
{
public:
    void generate(std::uint32_t seed, std::vector<CityBuilding>& buildings) const override
    {
        const DistrictProfile profile = {
            0xA341316Cu, CityBuildingType::Factory, -1, -1,
            3.8f, 4.4f, 5.0f, 11.0f, 5.0f, 6.8f
        };
        generateDistrict(seed, profile, buildings);
    }
};

class SkyscraperZoneGenerator : public ZoneGenerator
{
public:
    void generate(std::uint32_t seed, std::vector<CityBuilding>& buildings) const override
    {
        const DistrictProfile profile = {
            0xC8013EA4u, CityBuildingType::Skyscraper, 1, -1,
            3.8f, 4.4f, 18.0f, 42.0f, 5.0f, 6.8f
        };
        generateDistrict(seed, profile, buildings);
    }
};

class HousingZoneGenerator : public ZoneGenerator
{
public:
    void generate(std::uint32_t seed, std::vector<CityBuilding>& buildings) const override
    {
        const DistrictProfile profile = {
            0xAD90777Du, CityBuildingType::House, 1, 1,
            3.8f, 4.4f, 4.0f, 7.5f, 5.0f, 6.8f
        };
        generateDistrict(seed, profile, buildings);
    }
};
}

CityLayout::CityLayout(std::uint32_t seed)
    : m_seed(seed)
{
    createStableLayout();
    addZoneGenerator(std::unique_ptr<ZoneGenerator>(new IndustrialZoneGenerator()));
    addZoneGenerator(std::unique_ptr<ZoneGenerator>(new SkyscraperZoneGenerator()));
    addZoneGenerator(std::unique_ptr<ZoneGenerator>(new HousingZoneGenerator()));
    regenerate(seed);
}

void CityLayout::addZoneGenerator(std::unique_ptr<ZoneGenerator> generator)
{
    if(generator)
        m_zoneGenerators.push_back(std::move(generator));
}

void CityLayout::regenerate(std::uint32_t seed)
{
    m_seed = seed;
    m_buildings.clear();
    for(std::size_t i = 0; i < m_zoneGenerators.size(); ++i)
        m_zoneGenerators[i]->generate(seed, m_buildings);

    assert(m_buildings.size() == 3 * BUILDINGS_PER_BUILT_DISTRICT);
    for(std::size_t i = 0; i < m_buildings.size(); ++i)
    {
        assert(m_buildings[i].size.x > 0.0f);
        assert(m_buildings[i].size.y > 0.0f);
        assert(m_buildings[i].size.z > 0.0f);
    }
    std::printf("Generated city: %zu buildings (45 in each built district), seed=%u\n",
                m_buildings.size(), m_seed);
}

void CityLayout::createStableLayout()
{
    m_stableProps.push_back(CityProp{CityPropType::Ground,
        glm::vec3(0.0f, -0.3f, 0.0f), glm::vec3(120.0f, 0.5f, 120.0f), 0});

    // A regular avenue grid divides the four districts into Manhattan-style blocks.
    const float streets[] = {-40.0f, -20.0f, 0.0f, 20.0f, 40.0f};
    for(std::size_t i = 0; i < sizeof(streets) / sizeof(streets[0]); ++i)
    {
        m_stableProps.push_back(CityProp{CityPropType::Road,
            glm::vec3(streets[i], 0.0f, 0.0f), glm::vec3(2.8f, 0.08f, 120.0f), 0});
        m_stableProps.push_back(CityProp{CityPropType::Road,
            glm::vec3(0.0f, 0.0f, streets[i]), glm::vec3(120.0f, 0.08f, 2.8f), 0});
        for(int side = -1; side <= 1; side += 2)
        {
            m_stableProps.push_back(CityProp{CityPropType::Pavement,
                glm::vec3(streets[i] + side * 1.8f, 0.015f, 0.0f),
                glm::vec3(0.8f, 0.06f, 120.0f), 0});
            m_stableProps.push_back(CityProp{CityPropType::Pavement,
                glm::vec3(0.0f, 0.015f, streets[i] + side * 1.8f),
                glm::vec3(120.0f, 0.06f, 0.8f), 0});
        }
    }
    m_stableProps.push_back(CityProp{CityPropType::Road,
        glm::vec3(-57.0f, 0.0f, 0.0f), glm::vec3(2.0f, 0.08f, 120.0f), 0});
    m_stableProps.push_back(CityProp{CityPropType::Road,
        glm::vec3(57.0f, 0.0f, 0.0f), glm::vec3(2.0f, 0.08f, 120.0f), 0});
    m_stableProps.push_back(CityProp{CityPropType::Road,
        glm::vec3(0.0f, 0.0f, -57.0f), glm::vec3(120.0f, 0.08f, 2.0f), 0});
    m_stableProps.push_back(CityProp{CityPropType::Road,
        glm::vec3(0.0f, 0.0f, 57.0f), glm::vec3(120.0f, 0.08f, 2.0f), 0});

    m_stableProps.push_back(CityProp{CityPropType::Park,
        glm::vec3(-30.0f, 0.02f, 30.0f), glm::vec3(16.0f, 0.12f, 16.0f), 0});
    m_stableProps.push_back(CityProp{CityPropType::Pond,
        glm::vec3(-30.0f, 0.12f, 30.0f), glm::vec3(5.5f, 0.16f, 4.0f), 0});

    const float treePositions[][2] = {
        {-37,23}, {-33,23}, {-27,23}, {-23,23},
        {-37,27}, {-23,27}, {-37,33}, {-23,33},
        {-37,37}, {-33,37}, {-27,37}, {-23,37},
        {-34,30}, {-26,30}
    };
    for(std::size_t i = 0; i < sizeof(treePositions) / sizeof(treePositions[0]); ++i)
    {
        m_stableProps.push_back(CityProp{
            CityPropType::Tree,
            glm::vec3(treePositions[i][0], 0.0f, treePositions[i][1]),
            glm::vec3(1.0f, 4.0f + static_cast<float>(i % 3), 1.0f),
            static_cast<int>(i % 3)
        });
    }

    for(int i = -2; i <= 2; ++i)
    {
        if(i == 0)
            continue;
        const float offset = static_cast<float>(i) * 18.0f;
        m_stableProps.push_back(CityProp{CityPropType::StreetLamp,
            glm::vec3(-3.3f, 0.0f, offset), glm::vec3(1.0f, 4.5f, 1.0f), 0});
        m_stableProps.push_back(CityProp{CityPropType::StreetLamp,
            glm::vec3(3.3f, 0.0f, offset), glm::vec3(1.0f, 4.5f, 1.0f), 0});
        m_stableProps.push_back(CityProp{CityPropType::StreetLamp,
            glm::vec3(offset, 0.0f, -3.3f), glm::vec3(1.0f, 4.5f, 1.0f), 0});
        m_stableProps.push_back(CityProp{CityPropType::StreetLamp,
            glm::vec3(offset, 0.0f, 3.3f), glm::vec3(1.0f, 4.5f, 1.0f), 0});
    }
}
