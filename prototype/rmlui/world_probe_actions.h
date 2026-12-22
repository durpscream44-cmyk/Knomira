// Copyright (C) 2026 Knomira contributors.
#pragma once

#include <QString>
#include <array>

// Actions that the world probe forwards to the original selection handler.
inline bool isWorldProbeDesignation(const QString& action)
{
    constexpr std::array<const char*, 9> actions{
        "Mine", "FellTree", "CreateStockpile", "CreateFarm", "CreateRoom",
        "BuildFloor", "CreatePasture", "BuildWall", "BuildWorkshop"};
    for (const char* candidate : actions)
        if (action == QLatin1String(candidate)) return true;
    return false;
}
