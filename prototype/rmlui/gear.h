// Weapons and armor for settlers. A choice becomes a role with a uniform, which the settlers
// fetch themselves. What is missing is made in the workshops, like items below their limit.
#pragma once
#include "item_limits.h"
#include "../../src/base/db.h"
#include "../../src/game/combat.h"
#include "../../src/game/gnome.h"
#include "../../src/game/gnomemanager.h"
#include "../../src/game/inventory.h"
#include "../../src/game/militarymanager.h"
#include "../../src/game/packs.h"
#include "../../src/game/stockpilemanager.h"
#include "../../src/game/squadtactics.h"
#include "../../src/gui/strings.h"

struct Gear {
    static constexpr int BoltsSpare = 20;
    static constexpr quint64 HaulGearFrom = 14400 * 5;
    static QStringList weapons() { return {"None","Sword","HandAxe","BattleAxe","Claymore","Hammer","Warhammer","Crossbow"}; }
    static QStringList armors() { return {"None","Leather","Bone","Chainmail","Plate","HeavyPlate"}; }
    static QStringList pieces() { return {"HeadArmor","ChestArmor","ArmArmor","HandArmor","LegArmor","FootArmor","RightHandHeld"}; }

    struct Kit {
        QString weapon = "None", armor = "None", sidearm = "Dagger";   // the sidearm only beside a crossbow
        bool operator==(const Kit&) const = default;
        QString name() const { return "Gear: " + weapon + (weapon == "Crossbow" && sidearm != "Dagger" ? (sidearm == "None" ? QString(" alone") : " and " + sidearm) : QString()) + ", " + armor; }
    };

    static QStringList sidearms() { return {"Dagger","Sword","HandAxe","Hammer","None"}; }

    // Strength carries the armor and the sidearm. A dagger always goes.
    static int weight(const Kit& kit) {
        static const QMap<QString,int> armor{{"Leather",1},{"Bone",2},{"Chainmail",3},{"Plate",4},{"HeavyPlate",5}};
        return armor.value(kit.armor) + Combat::sidearms().value(kit.sidearm).weight;
    }
    static bool tooHeavy(Gnome* gnome, const Kit& kit) {
        return kit.weapon == "Crossbow" && Combat::sidearms().value(kit.sidearm).weight && weight(kit) > gnome->attribute("Str");
    }

    static bool makes() { return !GameState::colonyPlan.value("GearByHand").toBool(); }
    static void setMakes(bool on) { GameState::colonyPlan.insert("GearByHand",!on); }

    // Roles made elsewhere are read by their uniform.
    static Kit kitOf(Game* game, Gnome* gnome) {
        Kit kit;
        if (const auto* uniform = gnome->roleID() ? game->mil()->uniform(gnome->roleID()) : nullptr) {
            if (const auto type = uniform->parts.value("RightHandHeld").type; weapons().contains(type)) kit.weapon = type;
            if (uniform->parts.contains("Sidearm")) if (const auto type = uniform->parts.value("Sidearm").type; sidearms().contains(type)) kit.sidearm = type;
            if (const auto type = uniform->parts.value("ChestArmor").type; armors().contains(type)) kit.armor = type;
        }
        return kit;
    }

    static void give(Game* game, Gnome* gnome, Kit kit) {
        if (kit.weapon != "Crossbow" || tooHeavy(gnome,kit)) kit.sidearm = "Dagger";
        if (kit == Kit()) { gnome->setRole(0); return; }
        unsigned int id = 0;
        for (const auto& role : game->mil()->roles()) if (role.name == kit.name()) id = role.id;
        if (!id) {
            id = game->mil()->addRole();
            game->mil()->renameRole(id,kit.name());
            // Gear alone does not send anyone out during an alarm. Squad duty decides that.
            game->mil()->setRoleCivilian(id,true);
            static const auto known = [] {
                QSet<QString> out;
                for (const auto& row : DB::selectRows("Uniform_Slots")) out.insert(row.value("ID").toString() + row.value("Type").toString());
                return out;
            }();
            for (const auto& slot : pieces())
                if (const auto type = slot == "RightHandHeld" ? kit.weapon : kit.armor; known.contains(slot + type))
                    game->mil()->setArmorType(id,slot,type,"any");
        }
        if (kit.weapon == "Crossbow") game->mil()->setArmorType(id,"Sidearm",kit.sidearm,"any");
        gnome->setRole(id);
    }

    static QString next(const QStringList& list, const QString& now) { return list.at((list.indexOf(now) + 1) % list.size()); }

    static QString act(Game* game, unsigned int settler, const QString& action) {
        if (action == "gear_make") {
            setMakes(!makes());
            return makes() ? "Workshops make missing gear." : "Missing gear is only made when you order it.";
        }
        auto* gnome = game->gm()->gnome(settler);
        if (!gnome) return "Select a settler first.";
        auto kit = kitOf(game,gnome);
        if (action == "gear_weapon") kit.weapon = next(weapons(),kit.weapon);
        if (action == "gear_armor") kit.armor = next(armors(),kit.armor);
        if (action == "gear_squad") {
            const auto* squad = game->mil()->getSquadForGnome(settler);
            if (!squad) return gnome->name() + " is in no squad.";
            int count = 0;
            for (auto id : squad->gnomes) if (auto* member = game->gm()->gnome(id)) { give(game,member,kit); ++count; }
            return QString("%1 settlers get the same gear.").arg(count);
        }
        give(game,gnome,kit);
        return "";
    }

    // Pieces the settler should wear and does not, with bolts counted one by one.
    static QMap<QString,int> missing(Game* game, Gnome* gnome) {
        QMap<QString,int> out;
        const auto* uniform = gnome->roleID() ? game->mil()->uniform(gnome->roleID()) : nullptr;
        if (!uniform) return out;
        auto worn = gnome->equipment();
        for (const auto& slot : pieces()) {
            const auto item = uniform->parts.value(slot).item;
            if (item.isEmpty() || item == "none") continue;
            if (worn.getSlot(Global::creaturePartLookUp.value(slot)).item != item) ++out[item];
            // The crossbow comes first, its bolts after that.
            else if (item == "Crossbow") {
                if (gnome->carriedBolts() < Combat::BoltsCarried) out["CrossbowBolt"] += Combat::BoltsCarried - gnome->carriedBolts();
                if (const auto side = Combat::sidearmOf(uniform); !side.isEmpty() && !gnome->sidearm()) ++out[side];
            }
        }
        return out;
    }

    static QString status(Game* game, Gnome* gnome) {
        const auto kit = kitOf(game,gnome);
        if (kit == Kit()) return gnome->name() + " has no gear of his own.";
        QStringList parts;
        const auto need = missing(game,gnome);
        for (auto it = need.begin(); it != need.end(); ++it)
            parts << (it.value() > 1 ? QString::number(it.value()) + " " : QString()) + S::s("$ItemName_" + it.key()) + (game->inv()->itemCount(it.key(),"any") ? "" : " (none in stock)");
        QString out = gnome->name() + (parts.isEmpty() ? " wears everything." : " still needs: " + parts.join(", ") + ".");
        if (kit.weapon == "Crossbow") out += QString(" %1 bolts%2.").arg(gnome->carriedBolts()).arg(gnome->sidearm() ? " and a " + S::s("$ItemName_" + game->inv()->itemSID(gnome->sidearm())) : QString());
        return out;
    }

    // A mining cart pays off with a quarry, or when a full load of stone and ore lies about.
    static bool digs(Game* game) {
        for (auto* shop : game->wsm()->workshops()) if (shop->isQuarry()) return true;
        int loose = 0;
        for (const auto* item : {"RawStone","RawOre","RawCoal","RawGem"}) loose += int(game->inv()->itemCountNotInStockpile(item,"any"));
        return loose >= 60;
    }

    // What haulers use: a backpack each, a wheelbarrow for three of them, a cart for eight and as many mining carts.
    static constexpr int PerBarrow = 3, PerCart = 8;
    static QMap<QString,int> haulGear(Game* game) {
        QMap<QString,int> out;
        int haulers = 0;
        for (auto* gnome : game->gm()->gnomes()) haulers += !gnome->isDead() && gnome->wantsBackpack();
        if (!haulers || game->spm()->allStockpiles().isEmpty()) return out;
        const auto lack = [&](const QString& item, int wanted) {
            const int left = wanted - int(game->inv()->itemCountWithInJob(item,"any")) + (item == "Cart" ? game->packs()->squadCarts() : 0);
            if (left > 0) out[item] = left;
        };
        lack("Wheelbarrow",qMax(1,haulers / PerBarrow));
        if (out.isEmpty()) lack("Cart",qMax(1,haulers / PerCart));
        if (out.isEmpty() && digs(game)) lack("MineCart",qMax(1,haulers / PerCart));
        lack("Backpack",haulers);
        return out;
    }

    QMap<QString,QString> notes; // what is being made, or why not
    quint64 nextCheck = 0;
    int turn = 0;

    void update(Game* game, const GatherManager& gathering, bool foodShort) {
        if (!game || !makes() || GameState::tick < nextCheck) return;
        nextCheck = GameState::tick + 240;
        QMap<QString,int> need;
        bool bows = false;
        for (auto* gnome : game->gm()->gnomes()) {
            const auto some = missing(game,gnome);
            for (auto it = some.begin(); it != some.end(); ++it) need[it.key()] += it.value();
            // Reserved pieces are no longer in the count of free stock.
            if (const auto id = gnome->claimedGear(); id && game->inv()->itemExists(id)) --need[game->inv()->itemSID(id)];
            bows |= gnome->equipment().rightHandHeld.item == "Crossbow";
        }
        if (bows) need["CrossbowBolt"] += BoltsSpare;
        notes.clear();
        const auto home = ColonyShelter::base(game);
        for (auto it = need.begin(); it != need.end();) {
            it.value() -= int(game->inv()->reachableCount(it.key(),home));
            if (it.value() > 0) ++it; else it = need.erase(it);
        }
        // Haulers get theirs one at a time, once fighters have everything and the colony has settled in.
        if (need.isEmpty() && !foodShort && GameState::tick > HaulGearFrom)
            if (const auto kinds = haulGear(game).keys(); !kinds.isEmpty()) need[kinds.at(turn % kinds.size())] = 1;
        const auto items = need.keys();
        for (int i = 0; i < items.size(); ++i) {
            const auto item = items.at((i + turn) % items.size());
            QString detail;
            ItemLimits::produce(game,item,need.value(item),gathering,foodShort,detail);
            notes[item] = detail;
        }
        ++turn; // another piece gets the first try next time
    }
};
