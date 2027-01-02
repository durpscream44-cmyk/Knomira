#pragma once

#include "../../src/game/newgamesettings.h"
#include "../../src/game/overworld.h"

// Keep the disposable simulation comparisons on the playable world's settings.
inline void configureEmbarkWorld(NewGameSettings* embark, int settlers) {
#ifdef KNOMIRA_PLAYER
    embark->setWorldSize(100);
#else
    embark->setWorldSize(64);   // small and quick for tests
#endif
    embark->setZLevels(130);
    embark->setGround(100);
    embark->setNumGnomes(settlers);
    embark->setPeaceful(false);
    embark->setOceanSize(0);
    embark->setRivers(0);

    // One assembly kit for each workshop in the playable build. Reconfiguring
    // an existing embark must not accumulate parts or reduce larger supplies.
    const auto pack = [embark](QString id, int count, QString material, QString secondary = {}) {
        for (const auto& item : embark->startingItems())
            if (item.itemSID == id && item.mat1 == material && item.mat2 == secondary)
                count -= item.amount;
        if (count > 0) embark->addStartingItem(id, material, secondary, count);
    };
    pack("Bed", settlers, "Pine");
    pack("RawWood", 64, "Pine");
    pack("Plank", 128, "Pine");
    pack("Block", 64, "Granite");
    pack("Chair", 2, "Pine");
    pack("Table", 2, "Pine");
    pack("Barrel", 2, "Pine");
    pack("Workbench", 1, "Pine");
    pack("Sawblade", 1, "Iron");
    pack("Knife", 1, "Iron", "Pine");
}

// Trees, wild plants and animals of the place chosen on the world map.
inline void applyClimate(NewGameSettings* embark, const Overworld& world) {
    const auto land = world.land(world.homeX(), world.homeY());
    int trees = 45, plants = 60;
    switch (land) {
        case Overworld::Forest: trees = 75; plants = 50; break;
        case Overworld::Swamp: trees = 62; plants = 70; break;
        case Overworld::Hills: trees = 35; plants = 45; break;
        case Overworld::Tundra: trees = 15; plants = 20; break;
        case Overworld::Desert: trees = 5; plants = 12; break;
        default: break;
    }
    embark->setTreeDensity(trees);
    embark->setPlantDensity(plants);
    static const int wild[] = {0, 30, 100, 200}, each[] = {0, 2, 0, 0};
    const int level = qBound(0, world.settings().wildlife, 3);
    embark->setNumWildAnimals(embark->numWildAnimals() * wild[level] / 100);
    if (each[level]) embark->setMaxPerType(qMin(embark->globalMaxPerType(), each[level]));
    else if (level == 3) embark->setMaxPerType(embark->globalMaxPerType() * 2);
    embark->setPeaceful(!world.settings().threat);
}
