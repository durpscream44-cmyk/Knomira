#pragma once

#include "../../src/game/newgamesettings.h"

// Keep the disposable simulation comparisons on the playable world's settings.
inline void configureEmbarkWorld(NewGameSettings* embark, int settlers) {
    embark->setWorldSize(64);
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
