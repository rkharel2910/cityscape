#include "../src/CityLayout.h"

#include <cassert>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace
{
const std::size_t BLOCKS_PER_AXIS = 3;
const std::size_t BUILDINGS_PER_BLOCK = 5;
const std::size_t BUILDINGS_PER_DISTRICT =
    BLOCKS_PER_AXIS * BLOCKS_PER_AXIS * BUILDINGS_PER_BLOCK;
const std::size_t TOTAL_BUILDINGS = 3 * BUILDINGS_PER_DISTRICT;

bool sameBuilding(const CityBuilding& a, const CityBuilding& b)
{
    return a.type == b.type &&
           a.position == b.position &&
           a.size == b.size &&
           a.variant == b.variant &&
           a.bottomTextureVariant == b.bottomTextureVariant &&
           a.middleTextureVariant == b.middleTextureVariant &&
           a.roofTextureVariant == b.roofTextureVariant;
}

void checkDistrict(const CityLayout& layout, CityBuildingType type,
                   bool positiveX, bool positiveZ)
{
    std::size_t count = 0;
    std::size_t blockCounts[BLOCKS_PER_AXIS][BLOCKS_PER_AXIS] = {};
    const std::vector<CityBuilding>& buildings = layout.getBuildings();
    for(std::size_t i = 0; i < buildings.size(); ++i)
    {
        const CityBuilding& building = buildings[i];
        if(building.type != type)
            continue;
        ++count;
        assert((building.position.x > 0.0f) == positiveX);
        assert((building.position.z > 0.0f) == positiveZ);
        assert(building.size.x > 0.0f && building.size.y > 0.0f && building.size.z > 0.0f);

        const std::size_t blockX = static_cast<std::size_t>(
            std::fabs(building.position.x) / 20.0f);
        const std::size_t blockZ = static_cast<std::size_t>(
            std::fabs(building.position.z) / 20.0f);
        assert(blockX < BLOCKS_PER_AXIS && blockZ < BLOCKS_PER_AXIS);
        ++blockCounts[blockX][blockZ];

        const float localX = std::fmod(std::fabs(building.position.x), 20.0f);
        const float localZ = std::fmod(std::fabs(building.position.z), 20.0f);
        const float halfWidth = building.size.x * 0.5f;
        const float halfDepth = building.size.z * 0.5f;
        assert(localX - halfWidth >= 2.2f);
        assert(20.0f - localX - halfWidth >= 2.2f);
        assert(localZ - halfDepth >= 2.2f);
        assert(20.0f - localZ - halfDepth >= 2.2f);
    }
    assert(count == BUILDINGS_PER_DISTRICT);
    for(std::size_t x = 0; x < BLOCKS_PER_AXIS; ++x)
        for(std::size_t z = 0; z < BLOCKS_PER_AXIS; ++z)
            assert(blockCounts[x][z] == BUILDINGS_PER_BLOCK);
}
}

int main()
{
    CityLayout first(42u);
    CityLayout repeat(42u);
    CityLayout next(43u);

    assert(first.getBuildings().size() == TOTAL_BUILDINGS);
    assert(repeat.getBuildings().size() == TOTAL_BUILDINGS);
    checkDistrict(first, CityBuildingType::Factory, false, false);
    checkDistrict(first, CityBuildingType::Skyscraper, true, false);
    checkDistrict(first, CityBuildingType::House, true, true);

    for(std::size_t i = 0; i < first.getBuildings().size(); ++i)
    {
        const CityBuilding& a = first.getBuildings()[i];
        for(std::size_t j = i + 1; j < first.getBuildings().size(); ++j)
        {
            const CityBuilding& b = first.getBuildings()[j];
            const bool separatedX = std::fabs(a.position.x - b.position.x) >=
                                    (a.size.x + b.size.x) * 0.5f;
            const bool separatedZ = std::fabs(a.position.z - b.position.z) >=
                                    (a.size.z + b.size.z) * 0.5f;
            assert(separatedX || separatedZ);
        }
    }

    bool changed = false;
    for(std::size_t i = 0; i < first.getBuildings().size(); ++i)
    {
        assert(sameBuilding(first.getBuildings()[i], repeat.getBuildings()[i]));
        if(!sameBuilding(first.getBuildings()[i], next.getBuildings()[i]))
            changed = true;
    }
    assert(changed);

    const std::size_t stablePropCount = first.getStableProps().size();
    first.regenerate(43u);
    assert(first.getBuildings().size() == TOTAL_BUILDINGS);
    assert(first.getStableProps().size() == stablePropCount);
    for(std::size_t i = 0; i < first.getBuildings().size(); ++i)
        assert(sameBuilding(first.getBuildings()[i], next.getBuildings()[i]));
    return 0;
}
