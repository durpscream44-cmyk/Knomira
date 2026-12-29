// Gathers what no workshop makes: fells wild trees and picks wild plants near home when an item is short.
// Only marks jobs. Groves, farms and anything the player marked are left alone.
#pragma once
#include "colony_work_orders.h"
#include "mine_manager.h"
#include "../../src/base/db.h"
#include "../../src/game/inventory.h"
#include "../../src/game/plant.h"
#include <algorithm>

struct GatherManager {
    struct Source { bool fell = false; double yield = 0; };   // items from one plant
    static constexpr int Radius = 30;      // tiles from home
    static constexpr int Brewable = 8;     // fruit per settler that is enough for the distillery
    static constexpr int MaxOpen = 6;      // unfinished jobs per item
    bool enabled = true;
    bool danger = false;                   // set by the host while raiders are about
    quint64 nextFeed = 0;
    MineManager* mines = nullptr;          // set by the host

    void save() const { GameState::colonyPlan.insert("Gather",enabled); }
    void restore() { auto* kept = mines; *this = {}; mines = kept; enabled = GameState::colonyPlan.value("Gather",true).toBool(); }
    void toggle() { enabled = !enabled; save(); }

    // Item to plants, read from the game database.
    static const QMap<QString,QMap<QString,Source>>& sources() {
        static const auto all = [] {
            QMap<QString,QMap<QString,Source>> out;
            for (const auto& plant : DB::selectRows("Plants")) {
                const auto id = plant.value("ID").toString();
                const bool tree = plant.value("Type").toString() == "Tree";
                if (tree) for (const auto& row : DB::selectRows("Plants_OnFell",id))
                    if (row.value("Random").toInt() == 0)
                        out[row.value("ItemID").toString()][id] = {true,double(DB::selectRows("TreeLayouts_Layout",id).size())};
                for (const auto& row : DB::selectRows("Plants_OnHarvest_HarvestedItem",id)) {
                    const auto item = row.value("ItemID").toString();
                    if (row.value("Chance").toDouble() > 0 || item == "Seed" || item == "Straw") continue;
                    auto& source = out[item][id];
                    source.yield += tree ? qMax(1.0,plant.value("NumFruitsPerSeason").toDouble()) : 1;
                }
            }
            return out;
        }();
        return all;
    }

    static bool gatherable(const QString& item) { return sources().contains(item); }

    // Wild trees near the dorm that can be felled and bear no fruit. What a player means by his forest.
    // Zero without a dorm: settlers walk about, so there would be no fixed place to count from.
    static int forest(Game* game) {
        const auto home = game ? ColonyShelter::anchor(game) : Position();
        if (home.isZero()) return 0;
        int standing = 0;
        for (auto& plant : game->w()->plants()) {
            const auto at = plant.getPos();
            standing += plant.matureWood() && !plant.isFruitTree() && near(at,home) && !(game->w()->getTile(at).flags & (TileFlag::TF_GROVE + TileFlag::TF_FARM));
        }
        return standing;
    }
    static bool near(const Position& at, const Position& home) { return abs(at.x - home.x) <= Radius && abs(at.y - home.y) <= Radius && abs(at.z - home.z) <= 5; }

    // Marks enough plants for the missing amount. Returns false if nothing near home gives the item.
    // Runs only while something is short, so looking at every plant is cheap enough.
    bool gather(Game* game, const QString& item, int missing, bool spareFruitTrees, QString& detail, int most = MaxOpen, bool whenFree = false) const {
        if (!enabled || danger || !game || missing <= 0 || !gatherable(item)) return false;
        const auto home = ColonyShelter::base(game);
        if (home.isZero()) return false;
        const auto dorm = ColonyShelter::anchor(game);
        const auto middle = dorm.isZero() ? home : dorm;
        const auto& from = sources()[item];
        struct Pick { Position at; Source source; int cost; };
        QList<Pick> picks;
        double coming = 0;
        int open = 0;
        auto& plants = game->w()->plants();
        for (auto it = plants.begin(); it != plants.end(); ++it) {
            auto& plant = it.value();
            const auto source = from.constFind(plant.plantID());
            if (source == from.constEnd() || (source->fell ? !plant.matureWood() : !plant.harvestable())) continue;
            const auto at = plant.getPos();
            if (!near(at,middle)) continue;
            if (game->w()->getTile(at).flags & (TileFlag::TF_GROVE + TileFlag::TF_FARM + TileFlag::TF_NOPASS)) continue;
            if (const auto job = game->jm()->getJobAtPos(at); !job.isNull()) {
                coming += source->yield;
                ++open;
                if (!whenFree) game->jm()->promote(job);   // needed now, not some day
                continue;
            }
            const bool fruit = source->fell && plant.isFruitTree();
            if (fruit && spareFruitTrees) continue;
            picks.append({at,*source,abs(at.x - home.x) + abs(at.y - home.y) + 3*abs(at.z - home.z) + (fruit ? 1000 : 0)});
        }
        std::sort(picks.begin(),picks.end(),[](const Pick& a, const Pick& b) { return a.cost != b.cost ? a.cost < b.cost : a.at.toInt() < b.at.toInt(); });
        int marked = 0;
        bool felling = false;
        for (const auto& pick : picks) {
            if (coming >= missing || open >= most) break;
            if (!reachable(game,home,pick.at)) continue;
            const auto job = pick.source.fell ? "FellTree" : plants[pick.at.toInt()].isTree() ? "HarvestTree" : "Harvest";
            if (!game->jm()->addJob(job,pick.at,0)) continue;
            if (whenFree) game->jm()->whenFree(game->jm()->getJobAtPos(pick.at));
            coming += pick.source.yield;
            felling |= pick.source.fell;
            ++open; ++marked;
        }
        if (marked && !whenFree) Global::logger().log(LogType::COLONY,QString("%1 %2 near home for %3.")
            .arg(felling ? "Felling" : "Picking").arg(marked == 1 ? (felling ? "a tree" : "a plant") : QString::number(marked) + (felling ? " trees" : " plants")).arg(item),0);
        if (!open) return false;
        detail = "Gathering " + item + " near home.";
        return true;
    }

    // Wild food while food or drink is under its minimum. Works next to the fields, which take days.
    void feed(Game* game, const ColonyWorkOrders& orders) {
        if (!enabled || danger || !game || !orders.enabled || GameState::tick < nextFeed) return;
        nextFeed = GameState::tick + 600;
        const int settlers = int(game->gm()->gnomes().size());
        const auto have = ColonyWorkOrders::stock(game->inv(),ColonyShelter::base(game));
        const int food = orders.needs.foodMinimum(settlers) - have.food, drink = orders.needs.drinkMinimum(settlers) - have.drink;
        QString detail;
        // Fruit for wine only until there is enough to brew from. The rest is up to the distillery.
        const int brew = drink > 0 ? qMin(drink,Brewable*settlers - have.fruit) : 0;
        if (food > 0 || brew > 0) gather(game,"Fruit",qMax(food,brew),true,detail);
        if (food > 0) for (const auto item : {"Berries","Vegetable"}) gather(game,item,food,true,detail);
    }

    static bool shortOfFood(Game* game, const ColonyWorkOrders& orders) {
        return game && orders.enabled && ColonyWorkOrders::stock(game->inv(),ColonyShelter::base(game)).food < orders.needs.foodMinimum(int(game->gm()->gnomes().size()));
    }

private:
    // A tree fills its own tile, so ask for a neighbor.
    static bool reachable(Game* game, const Position& home, const Position& at) {
        for (const auto& step : {Position(0,0,0),Position(1,0,0),Position(-1,0,0),Position(0,1,0),Position(0,-1,0)}) {
            const Position next(at.x + step.x,at.y + step.y,at.z);
            if (next.valid() && game->w()->isWalkable(next) && game->pf()->checkConnectedRegions(home,next)) return true;
        }
        return false;
    }
};
