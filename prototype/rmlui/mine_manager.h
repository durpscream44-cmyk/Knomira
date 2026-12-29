// Stone and ore when something needs them: a quarry first, then mining reserves the player drew, and nowhere else.
// Only adds ordinary mining jobs. Tiles the player marked himself count, but are never changed.
#pragma once
#include "colony_shelter.h"
#include "../../src/base/gamestate.h"
#include "../../src/base/util.h"
#include "../../src/base/logger.h"
#include "../../src/game/inventory.h"
#include "../../src/game/gnome.h"
#include "../../src/game/gnomemanager.h"
#include "../../src/game/jobmanager.h"
#include "../../src/game/workshop.h"
#include "../../src/game/workshopmanager.h"
#include "../../src/game/world.h"
#include <algorithm>

struct MineManager {
    static constexpr int MaxOpen = 8;    // unfinished tiles at once
    static constexpr int Prospect = 4;   // tiles at once while no vein is in sight
    QSet<unsigned int> zone;             // tiles the player drew
    bool danger = false;                 // set by the host while raiders are about
    QSet<unsigned int> home;             // walled-in ground, set by the host
    QList<Position> gates;
    QString status = "Stone and ore are left to you.";

    void save() const {
        auto sorted = zone.values();
        std::sort(sorted.begin(),sorted.end());
        QVariantList tiles;
        for (auto id : sorted) tiles.append(id);
        GameState::colonyPlan.insert("MiningReserve",tiles);
    }
    void restore() {
        *this = {};
        for (const auto& id : GameState::colonyPlan.value("MiningReserve").toList()) zone.insert(id.toUInt());
    }
    void addZone(const QList<Position>& tiles) { for (const auto& at : tiles) zone.insert(at.toInt()); status = "Mining reserve drawn."; save(); }
    void clearZone() { zone.clear(); status = "Mining reserves removed. Orders already given stay."; save(); }

    // Which kind of ground gives an item. The same table as Util::createRawMaterialItem.
    static bool gives(const QString& type, const QString& item) {
        return item == "RawStone" ? type == "Stone" : item == "RawOre" ? type == "Metal" : item == "RawCoal" ? type == "Coal" : item == "RawGem" ? type == "Gem"
            : item == "RawSoil" && (type == "Soil" || type == "Sand" || type == "Clay");
    }
    static bool mineable(const QString& item) { return items().contains(item); }
    static QStringList items() { return {"RawStone","RawOre","RawCoal","RawGem","RawSoil"}; }

    static QString type(unsigned short material) { return material ? Global::util->materialType(DBH::materialSID(material)) : QString(); }

    // The best pickaxe anyone could use.
    static int pick(Game* game) {
        int best = 0;
        for (const auto& material : game->inv()->materialsForItem("Pickaxe",1)) if (material != "any") best = qMax(best,Global::util->toolLevel(material));
        for (auto* gnome : game->gm()->gnomes())
            if (const auto held = gnome->equipment().rightHandHeld; held.item == "Pickaxe") best = qMax(best,Global::util->toolLevel(held.material));
        return best;
    }

    static QList<Workshop*> quarries(Game* game) {
        QList<Workshop*> out;
        for (auto* shop : game->wsm()->workshops()) if (shop->isQuarry()) out.append(shop);
        return out;
    }
    static int keep(Game* game) { const auto all = quarries(game); return all.isEmpty() ? 0 : all.first()->keep(); }
    static void adjustKeep(Game* game, int step) { for (auto* shop : quarries(game)) shop->setKeep((shop->keep() / 10 + step) * 10); }

    // Gets some of an item under way. False if there is no quarry and no reserve that has it.
    // With whenFree only settlers without other work go, and the status line stays as it is.
    bool supply(Game* game, const QString& item, int amount, QString& detail, bool whenFree = false) {
        if (!game || amount <= 0 || !mineable(item)) return false;
        const int level = pick(game);
        int slow = 0;   // stone the quarries bring within a day
        if (item == "RawStone") for (auto* shop : quarries(game)) {
            if (Global::util->requiredToolLevelByFloorMaterial(shop->pos()) > level) continue;
            shop->ask(whenFree);
            slow += Workshop::QuarryPerDay;
        }
        if (whenFree) {
            if (slow) return true;   // a quarry never runs out, a reserve does
            bool hard = false;
            return !danger && dig(game,item,amount,level,hard,true);
        }
        if (slow) detail = status = "The quarry is breaking stone.";
        if (amount <= slow) return true;
        if (danger) { if (!slow) detail = status = "Mining waits until the raiders are gone."; return true; }
        bool hard = false;
        const auto open = dig(game,item,amount - slow,level,hard);
        if (open) detail = status = QString("Mining %1 in the reserve.").arg(name(item));
        else if (!slow) detail = status = hard ? "The reserve needs a better pickaxe." : title(name(item)) +
            (item == "RawStone" ? " is short. Build a quarry or mark a mining reserve." : zone.isEmpty() ? " is short. Mark a mining reserve." : " is short and nothing is left in the mining reserve.");
        return open || slow;
    }

private:
    static QString name(const QString& item) { return item == "RawStone" ? "stone" : item == "RawOre" ? "ore" : item == "RawCoal" ? "coal" : item == "RawGem" ? "gems" : "soil"; }
    static QString title(QString text) { text[0] = text[0].toUpper(); return text; }
    static bool solid(const Tile& tile) {
        return (tile.wallType == WallType::WT_SOLIDWALL || tile.wallType == WallType::WT_ROUGH || tile.wallType == (WallType::WT_SOLIDWALL | WallType::WT_ROUGH) ||
                (tile.wallType & (WallType::WT_SOLIDWALL | WallType::WT_ROUGH))) && !(tile.wallType & (WallType::WT_CONSTRUCTED | WallType::WT_RAMP | WallType::WT_RAMPCORNER));
    }

    // Marks tiles until enough is on its way. Returns whether anything is.
    bool dig(Game* game, const QString& item, int amount, int level, bool& hard, bool whenFree = false) {
        const auto from = ColonyShelter::base(game);
        if (from.isZero()) return false;
        struct Pick { Position at; bool sure; int cost; };
        QList<Pick> picks;
        int coming = 0, open = 0;
        auto* world = game->w();
        for (auto id : std::as_const(zone)) {
            const Position at(id);
            const auto& tile = world->getTile(at);
            if (!solid(tile)) continue;
            // Every wall gives its own material, and what is embedded in it on top.
            const int yield = gives(type(tile.wallMaterial),item) + gives(type(tile.embeddedMaterial),item);
            if (const auto job = game->jm()->getJobAtPos(at); !job.isNull()) {
                if (job->type() == "Mine") { coming += yield; ++open; if (!whenFree) game->jm()->promote(job); }
                continue;
            }
            if ((quint64)tile.flags & (quint64)TileFlag::TF_NOPASS || !allowed(game,at,from)) continue;
            if (Global::util->requiredToolLevelByWallMaterial(at) > level) { hard = true; continue; }
            picks.append({at,yield > 0,abs(at.x - from.x) + abs(at.y - from.y) + 3 * abs(at.z - from.z)});
        }
        std::sort(picks.begin(),picks.end(),[](const Pick& a, const Pick& b) { return a.sure != b.sure ? a.sure : a.cost != b.cost ? a.cost < b.cost : a.at.toInt() < b.at.toInt(); });
        int marked = 0;
        for (const auto& pick : std::as_const(picks)) {
            if (coming >= amount || open >= (whenFree ? 3 : pick.sure ? MaxOpen : Prospect)) break;
            // Ore hides behind the face of the rock. Stone does not.
            if (!pick.sure && item != "RawOre" && item != "RawCoal" && item != "RawGem") break;
            if (!game->jm()->addJob("Mine",pick.at,0)) continue;
            if (whenFree) game->jm()->whenFree(game->jm()->getJobAtPos(pick.at));
            coming += pick.sure; ++open; ++marked;
        }
        if (marked && !whenFree) Global::logger().log(LogType::COLONY,QString("Mining %1 in the reserve for %2.").arg(marked == 1 ? QString("a tile") : QString("%1 tiles").arg(marked)).arg(name(item)),0);
        return open;
    }

    // Only at the open face, and nothing that holds something up or keeps raiders out.
    bool allowed(Game* game, const Position& at, const Position& from) const {
        auto* world = game->w();
        bool face = false, inside = false, outside = false;
        for (int y = -1; y <= 1; ++y) for (int x = -1; x <= 1; ++x) {
            const Position next(at.x + x,at.y + y,at.z);
            if ((!x && !y) || !next.valid() || !world->isWalkable(next)) continue;
            (home.contains(next.toInt()) ? inside : outside) = true;
            face |= (!x || !y) && game->pf()->checkConnectedRegions(from,next);
        }
        if (!face || (inside && outside)) return false;
        for (const auto& gate : gates) if (gate.z == at.z && abs(gate.x - at.x) <= 2 && abs(gate.y - at.y) <= 2) return false;
        const auto above = at.aboveOf();
        constexpr auto Used = (quint64)TileFlag::TF_STOCKPILE | (quint64)TileFlag::TF_ROOM | (quint64)TileFlag::TF_WORKSHOP | (quint64)TileFlag::TF_FARM | (quint64)TileFlag::TF_GROVE | (quint64)TileFlag::TF_PASTURE;
        return !above.valid() || (!((quint64)world->getTile(above).flags & Used) && !world->wallConstructions().contains(above.toInt()));
    }
};
