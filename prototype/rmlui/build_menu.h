// Everything the engine can dig, build, place or mark, in one place: choose a kind, choose the
// thing, choose the material, click the map. Parts that are not in stock can be made on request.
#pragma once
#include "item_limits.h"
#include "../../src/base/db.h"
#include "../../src/base/gamestate.h"
#include "../../src/base/selection.h"
#include "../../src/game/game.h"
#include "../../src/game/inventory.h"
#include "../../src/gui/strings.h"
#include <algorithm>

struct BuildMenu {
    struct Entry {
        QString action, item, name, hint;
        QMap<QString,int> needs;   // for one piece
        int parts = 0;             // how many materials the job wants to hear about
    };
    struct Kind { QString name; QList<Entry> entries; };

    int kind = 0;
    QMap<int,int> chosen;          // one place per kind, so going back finds it again
    QString material = "any";
    QMap<QString,int> wanted;      // parts being made
    QString note;
    quint64 nextCheck = 0;

    static QString title(QString text) { if (!text.isEmpty()) text[0] = text[0].toUpper(); return text; }

    static const QList<Kind>& kinds() {
        static const QList<Kind> all = [] {
            QList<Kind> out;
            const QString area = "Click two corners.", tile = "Click a tile.";
            out.append({"Digging",{
                {"Mine","","Mine walls",area}, {"DigStairsDown","","Stairs down","Click a floor tile. Leads to the level below."},
                {"MineStairsUp","","Stairs up","Click a solid wall. Leads to the level above."}, {"DigRampDown","","Ramp down",area},
                {"DigHole","","Hole in the floor",area}, {"ExplorativeMine","","Search for ore",area},
                {"RemoveRamp","","Remove ramp",area}, {"RemoveFloor","","Remove floor",area}}});
            out.append({"Plants",{
                {"FellTree","","Fell trees",area}, {"Forage","","Gather plants",area}, {"HarvestTree","","Pick fruit",area}, {"RemovePlant","","Remove plants",area}}});
            out.append(Kind{"Workshops",{}});
            for (const auto& row : DB::selectRows("Workshops")) {
                Entry entry{"BuildWorkshop",row.value("ID").toString(),"","Click clear floor."};
                entry.name = title(S::s("$WorkshopName_" + entry.item));
                for (const auto& part : DB::selectRows("Workshops_Components","ID",entry.item))
                    if (const auto item = part.value("ItemID").toString(); !item.isEmpty()) { entry.needs[item] += qMax(1,part.value("Amount").toInt()); ++entry.parts; }
                if (Workshop::growsThings(entry.item)) entry.hint = "Click clear soil under the open sky, 5 by 5 tiles. Rests in winter.";
                if (entry.item == "Quarry") entry.hint = "Click clear, bare stone floor of one kind, 10 by 10 tiles.";
                if (entry.parts) out.last().entries.append(entry);
            }
            const auto constructions = [&](const QString& kindName, const QStringList& types, const QString& prefix = "Build", const QString& hint = {}) {
                Kind made{kindName,{}};
                for (const auto& type : types) for (const auto& row : DB::selectRows("Constructions","Type",type)) {
                    Entry entry{row.value("ID").toString() == "Scaffold" ? "BuildScaffold" : prefix + type,row.value("ID").toString(),"",
                        !hint.isEmpty() ? hint : type == "Stairs" ? "Click a floor tile with nothing above it." : type == "Ramp" ? "Click two corners. Needs a wall on its high side, turn it if needed." : area};
                    entry.name = title(S::s("$ConstructionName_" + entry.item));
                    for (const auto& part : DB::selectRows("Constructions_Components","ID",entry.item))
                        if (const auto item = part.value("ItemID").toString(); !item.isEmpty()) { entry.needs[item] += qMax(1,part.value("Amount").toInt()); ++entry.parts; }
                    if (entry.parts) made.entries.append(entry);
                }
                out.append(made);
            };
            constructions("Walls",{"Wall","WallFloor"});
            constructions("Floors",{"Floor"},"Build","Click two corners in open air: a hole, or one level up over a room.");
            constructions("New flooring",{"Floor"},"Replace","Click two corners on floor you want to change.");
            constructions("New wall face",{"Wall"},"Replace","Click two corners on walls you want to change.");
            constructions("Stairs and ramps",{"Stairs","Ramp","RampCorner"});
            constructions("Fences",{"Fence"});
            // Parts for workshops belong to a category of furniture too, but have no place of their own.
            const auto items = [&](const QString& kindName, const QList<QVariantMap>& rows) {
                Kind made{kindName,{}};
                for (const auto& row : rows) {
                    const auto id = row.value("ID").toString();
                    const auto tiles = DB::selectRows("Items_Tiles","ID",id);
                    if (tiles.isEmpty()) continue;
                    QStringList needed;
                    for (const auto& one : tiles) needed += one.value("Required").toString().split('|');
                    const QString where = needed.contains("AllowFurniture") ? "Click a tile inside a room." : needed.contains("Stockpile") ? "Click two corners inside a stockpile."
                        : needed.contains("Pasture") ? "Click a tile inside a pasture." : needed.contains("AllowBell") ? "Click a tile inside a dorm, dining room or hospital."
                        : needed.contains("GearBox") ? "Click a gear box." : needed.contains("Wall") ? "Click a tile beside a wall, turn it if needed." : tile;
                    made.entries.append({"BuildItem",id,title(S::s("$ItemName_" + id)),where,{{id,1}},1});
                }
                out.append(made);
            };
            items("Furniture",DB::selectRows("Items","Category","Furniture"));
            items("Containers",DB::selectRows("Containers","Buildable","1"));
            items("Doors, lights and machines",DB::selectRows("Items","Category","Utility"));
            out.append({"Rooms and areas",{
                {"CreateStockpile","","Stockpile",area}, {"CreateFarm","","Farm",area}, {"CreateGrove","","Grove",area}, {"CreatePasture","","Pasture",area},
                {"CreateDorm","","Shared dorm",area}, {"CreateRoom","","Personal room",area}, {"CreateDining","","Dining room",area},
                {"CreateHospital","","Hospital",area}, {"CreateNursery","","Nursery",area}, {"CreatePreschool","","Preschool",area}, {"CreateSchool","","School",area}, {"CreateTrophyHall","","Trophy hall",area}, {"CreateNoPass","","No entry",area}}});
            out.append({"Change and remove",{
                {"Deconstruct","","Take apart",area}, {"CancelJob","","Cancel orders",area}, {"RaisePrio","","Do sooner",area}, {"LowerPrio","","Do later",area},
                {"RemoveDesignation","","Remove rooms and areas",area}}});
            for (auto& one : out) if (one.name != "Digging" && one.name != "Plants" && one.name != "Rooms and areas" && one.name != "Change and remove")
                std::stable_sort(one.entries.begin(),one.entries.end(),[](const Entry& a, const Entry& b) { return a.name < b.name; });
            return out;
        }();
        return all;
    }

    static bool known(const QString& action) {
        static const QSet<QString> actions = [] {
            QSet<QString> out;
            for (const auto& one : kinds()) for (const auto& entry : one.entries) out.insert(entry.action);
            return out;
        }();
        return actions.contains(action);
    }

    const Kind& at() const { return kinds().at(kind); }
    const Entry& entry() const { return at().entries.at(qBound(0,chosen.value(kind),int(at().entries.size()) - 1)); }

    // Opens the thing the map is being marked with already, so the panel and the map agree.
    bool active() const {
        return Global::sel && Global::sel->action() == entry().action && (entry().item.isEmpty() || Global::sel->itemID() == entry().item);
    }

    void turnKind(int step) { kind = (kind + step + int(kinds().size())) % int(kinds().size()); material = "any"; note.clear(); }
    void browse(int step) { const int size = int(at().entries.size()); chosen[kind] = (chosen.value(kind) + step + size) % size; material = "any"; note.clear(); }

    bool select(const QString& action, const QString& item = {}) {
        for (int k = 0; k < kinds().size(); ++k) for (int i = 0; i < kinds().at(k).entries.size(); ++i)
            if (const auto& one = kinds().at(k).entries.at(i); one.action == action && one.item == item) { kind = k; chosen[k] = i; material = "any"; return true; }
        return false;
    }

    // Only things made of one kind of part have a material to choose.
    QStringList materials(Game* game) const {
        QStringList out{"any"};
        if (game && entry().needs.size() == 1) for (const auto& id : game->inv()->materialsForItem(entry().needs.firstKey(),1)) if (id != "any") out << id;
        return out;
    }
    void turnMaterial(Game* game) {
        const auto list = materials(game);
        material = list.at((list.indexOf(material) + 1) % list.size());
    }

    // The same steps as the original build menu.
    void place() const {
        Global::sel->setAction(entry().action);
        if (entry().parts) {
            QStringList list;
            for (int i = 0; i < entry().parts; ++i) list << material;
            Global::sel->setMaterials(list);
        }
        Global::sel->setItemID(entry().item);
    }

    static QMap<QString,int> missing(Game* game, const Entry& entry) {
        QMap<QString,int> out;
        for (auto it = entry.needs.begin(); it != entry.needs.end(); ++it)
            if (const int left = it.value() - int(game->inv()->itemCount(it.key(),"any")); left > 0) out[it.key()] = left;
        return out;
    }

    QString status(Game* game) const {
        QStringList parts;
        for (auto it = entry().needs.begin(); it != entry().needs.end(); ++it) {
            const int have = game ? int(game->inv()->itemCount(it.key(),"any")) : 0;
            parts << QString("%1 %2 (%3)").arg(it.value()).arg(S::s("$ItemName_" + it.key())).arg(have >= it.value() ? QString("have %1").arg(have) : have ? QString("only %1").arg(have) : QString("none"));
        }
        QString out = parts.isEmpty() ? entry().hint : "Needs " + parts.join(", ") + ". " + entry().hint;
        if (!note.isEmpty()) out += " " + note;
        return out;
    }

    void askForParts(Game* game) {
        const auto left = missing(game,entry());
        if (left.isEmpty()) { note = "Everything is in stock."; return; }
        for (auto it = entry().needs.begin(); it != entry().needs.end(); ++it) if (left.contains(it.key())) wanted[it.key()] = qMax(wanted.value(it.key()),it.value());
        nextCheck = 0;
        note = "Making what is missing.";
        save();
    }

    void save() const {
        QVariantMap out;
        for (auto it = wanted.begin(); it != wanted.end(); ++it) out.insert(it.key(),it.value());
        GameState::colonyPlan.insert("BuildParts",out);
    }
    void restore() {
        *this = {};
        const auto in = GameState::colonyPlan.value("BuildParts").toMap();
        for (auto it = in.begin(); it != in.end(); ++it) wanted.insert(it.key(),qBound(1,it.value().toInt(),99));
    }

    void update(Game* game, const GatherManager& gathering, bool foodShort) {
        if (!game || wanted.isEmpty() || GameState::tick < nextCheck) return;
        nextCheck = GameState::tick + 240;
        QStringList stuck;
        for (const auto& item : wanted.keys()) {
            const int left = wanted.value(item) - int(game->inv()->itemCount(item,"any"));
            QString detail;
            if (left <= 0) wanted.remove(item);
            else if (!ItemLimits::produce(game,item,left,gathering,foodShort,detail)) stuck << title(S::s("$ItemName_" + item)) + ": " + detail;
        }
        note = wanted.isEmpty() ? "All parts are ready." : stuck.isEmpty() ? "Making what is missing." : stuck.join(" ");
        if (wanted.isEmpty()) save();
    }
};
