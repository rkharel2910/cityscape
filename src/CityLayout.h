#pragma once

#include <cstdint>
#include <memory>
#include <vector>
#include <glm/glm.hpp>

enum class CityPropType
{
    Ground,
    Road,
    Pavement,
    Park,
    Pond,
    Tree,
    StreetLamp
};

enum class CityBuildingType
{
    Factory,
    Skyscraper,
    House
};

struct CityProp
{
    CityPropType type;
    glm::vec3 position;
    glm::vec3 size;
    int variant;
};

struct CityBuilding
{
    CityBuildingType type;
    glm::vec3 position;
    glm::vec3 size;
    int variant;
    int bottomTextureVariant = 0;
    int middleTextureVariant = 0;
    int roofTextureVariant = 0;
};

class ZoneGenerator
{
public:
    virtual ~ZoneGenerator() {}
    virtual void generate(std::uint32_t seed, std::vector<CityBuilding>& buildings) const = 0;
};

class CityLayout
{
public:
    explicit CityLayout(std::uint32_t seed);

    void addZoneGenerator(std::unique_ptr<ZoneGenerator> generator);
    void regenerate(std::uint32_t seed);

    const std::vector<CityProp>& getStableProps() const { return m_stableProps; }
    const std::vector<CityBuilding>& getBuildings() const { return m_buildings; }
    std::uint32_t getSeed() const { return m_seed; }

private:
    void createStableLayout();

    std::vector<CityProp> m_stableProps;
    std::vector<CityBuilding> m_buildings;
    std::vector<std::unique_ptr<ZoneGenerator> > m_zoneGenerators;
    std::uint32_t m_seed;
};
