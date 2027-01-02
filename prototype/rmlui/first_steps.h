// What a new colony needs, in the order it needs it. Each step can hand over its own tool.
#pragma once
#include "colony_needs.h"
#include "../../src/base/gamestate.h"
#include "../../src/game/farm.h"
#include "../../src/game/farmingmanager.h"
#include "../../src/game/game.h"
#include "../../src/game/gnomemanager.h"
#include "../../src/game/inventory.h"
#include "../../src/game/job.h"
#include "../../src/game/jobmanager.h"
#include "../../src/game/militarymanager.h"
#include "../../src/game/room.h"
#include "../../src/game/roommanager.h"
#include "../../src/game/stockpilemanager.h"
#include "../../src/game/workshop.h"
#include "../../src/game/workshopmanager.h"

struct FirstSteps {
    struct Step { QString text, action, item, screen; };

    static bool hidden() { return GameState::colonyPlan.value("FirstStepsHidden").toBool(); }
    static void hide(bool value = true) { GameState::colonyPlan.insert("FirstStepsHidden", value); }

    // Long runs: 144 tiles fed 27 settlers through a year only just, and not 30. This leaves something for a bad harvest.
    static constexpr int TilesEach = 8;
    static int feeds(Game* game) {
        int tiles = 0;
        for (auto* farm : game->fm()->allFarms()) tiles += farm->countTiles();
        return tiles / TilesEach;
    }
    // What to weigh before others are taken in.
    static QString supplies(Game* game) {
        const int settlers = std::max(1, int(game->gm()->gnomes().size()));
        return QString("You have %1 settlers, food for about %2 days and fields for about %3.").arg(settlers)
            .arg(game->inv()->numFoodItems() / (ColonyNeeds::FoodADay * settlers)).arg(feeds(game));
    }

    // The first thing that is still missing. Empty once the colony can look after itself.
    static Step next(Game* game) {
        if (!game || hidden()) return {};
        const auto shop = [&](const QString& type) {
            for (auto* one : game->wsm()->workshops()) if (one->type() == type) return true;
            // Ordered is enough: the settlers take it from there.
            for (const auto& job : game->jm()->allJobs()) if (job && job->type() == "BuildWorkshop" && job->item() == type) return true;
            return false;
        };
        int beds = 0;
        bool dorm = false;
        for (auto* room : game->rm()->allRooms()) if (room->type() == RoomType::Dorm) { dorm = true; beds += room->numBeds(); }
        const int settlers = int(game->gm()->gnomes().size());
        bool guarded = false;
        for (auto* gnome : game->gm()->gnomes()) guarded = guarded || game->mil()->getSquadForGnome(gnome->id());

        if (game->spm()->allStockpiles().isEmpty())
            return {"Mark a stockpile of about 8 by 8 tiles near your settlers. They bring everything there.", "CreateStockpile", "", ""};
        if (!shop("Kitchen")) return {"Build a kitchen. The parts are in your caravan.", "BuildWorkshop", "Kitchen", ""};
        if (!shop("Distillery")) return {"Build a distillery, so that there is always something to drink.", "BuildWorkshop", "Distillery", ""};
        if (!game->fm()->countFarms()) return {"Mark a farm of about 9 by 9 tiles on open soil.", "CreateFarm", "", ""};
        if (!dorm) return {"Mark a shared dorm of 5 by 2 tiles.", "CreateDorm", "", ""};
        if (beds < settlers)
            return {QString("Put beds in the dorm, one click for each. %1 of %2 are ready.").arg(beds).arg(settlers), "BuildItem", "Bed", ""};
        if (feeds(game) < settlers && settlers > 6)
            return {QString("Mark another farm. Your fields feed about %1 settlers, and you have %2.").arg(feeds(game)).arg(settlers), "CreateFarm", "", ""};
        if (!shop("Sawmill")) return {"Build a sawmill. It turns logs into planks.", "BuildWorkshop", "Sawmill", ""};
        if (!game->inv()->itemCount("RawStone", "any") && !shop("Stonecutter") && !shop("Stonecarver") && !shop("Quarry"))
            return {"Dig stairs down and mine for stone. The mouse wheel shows the level below.", "DigStairsDown", "", ""};
        if (!guarded) return {"Put some settlers in a squad before the first raid comes.", "", "", "squads"};
        return {};
    }
};
