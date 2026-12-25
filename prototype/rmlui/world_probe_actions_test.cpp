// Copyright (C) 2026 Knomira contributors.
#include "world_probe_actions.h"
#include <QDebug>

int main()
{
    for (const char* action : {"Mine", "FellTree", "CreateStockpile", "CreateFarm", "CreateRoom", "CreateDorm", "BuildItem",
                               "BuildFloor", "CreatePasture", "BuildWall", "BuildWorkshop"}) {
        if (!isWorldProbeDesignation(QLatin1String(action))) {
            qCritical() << "Missing world designation action:" << action;
            return 1;
        }
    }
    if (isWorldProbeDesignation(QString()) || isWorldProbeDesignation("Inspect")) return 2;
    return 0;
}
