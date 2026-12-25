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
}
