// Keeps the colony fed from its fields without the player: switches harvests, reuses idle plots
// and, when food or drink stays short, plants new plots. Farm zones the player drew come first.
// Ground around home is only used while the player allows it. Every action is written to History.
#pragma once
#include "colony_work_orders.h"
#include "grow_manager.h"
#include "colony_shelter.h"
#include "../../src/base/db.h"
#include "../../src/base/global.h"
#include "../../src/game/farm.h"
#include "../../src/game/farmingmanager.h"
#include "../../src/game/jobmanager.h"
#include "../../src/game/plant.h"
#include <cmath>

struct FarmManager {
    static constexpr int DayTicks = 14400, HourTicks = 600, SeasonDays = 12;
    static constexpr int Block = 4;           // plots are planned in 4 by 4 blocks
    static constexpr int TilesPerDay = 16;
    static constexpr int HomeRange = 18;      // around home while there is no closed wall
    static constexpr double PerDay = 36;      // hunger and thirst lost by one settler in a day
    static constexpr double WinterFactor = 4.0 / 3, Margin = 1.25;

    struct Crop {
        QString id, item, season;
        double first = 0, again = 0;          // days to the first harvest, and to the next one. 0: planted anew
        int amount = 0;                       // items a harvest always gives
        int value = 0;                        // hunger one item stills. Grain counts as the bread made from it
        bool grain = false, survivesWinter = false;
        double cycle() const { return again > 0 ? again : first; }
        double itemsPerTile() const { return amount / cycle(); }
        double foodPerTile() const { return value * itemsPerTile(); }
    };

    enum class Fit { Good, NoSeeds, OutOfSeason, TooLate, NeedsKitchen };

    bool enabled = true;                      // works together with the automatic food and drink orders
    bool useHome = false;                     // may plant around home when no zone has room
    bool swap = false;                        // may build a farmstead in place of fields that are not needed
    int surplus = 0;                          // percent the player wants on top of what the colony needs
    int waitHours = 12;
    static constexpr int EnoughDays = 48;     // a whole year with its winter and no shortage, before fields are given up
    static constexpr int ShrinkDays = 6;      // between two of them
    static constexpr double Reserve = .25;    // what has to be left on top of the need, for raids and bad harvests
    static constexpr double Real = .8;        // below this share of the target it is a shortage
    static constexpr int SwapSeeds = 100;     // spare seeds that make a farmstead worth building
    QSet<unsigned int> zone;                  // tiles the player drew
    QSet<unsigned int> own;                   // farms this manager made
    QSet<unsigned int> locked;                // farms the player keeps to himself
    QString status = "Fields are left to you.";
    bool needsPlayer = false;                 // short, and nothing left to do without the player

    // --- crops

    // Every crop that feeds settlers, best food per tile first. Read from the game database.
    static const QList<Crop>& crops() {
        static const QList<Crop> list = [] {
            QList<Crop> out;
            for (const auto& plant : DB::selectRows("Plants")) {
                Crop c;
                c.id = plant.value("ID").toString();
                c.season = plant.value("GrowsInSeason").toString();
                if (plant.value("Type").toString() != "Plant" || plant.value("SeedItemID").toString() != "Seed" ||
                    plant.value("GrowsIn").toString() != "Sun") continue;
                QMap<QString,int> yields;
                for (const auto& row : DB::selectRows("Plants_OnHarvest_HarvestedItem",c.id))
                    if (row.value("Chance").toDouble() == 0) ++yields[row.value("ItemID").toString()];
                for (auto it = yields.begin(); it != yields.end(); ++it) {
                    const bool grain = it.key() == "Grain";
                    const int value = grain ? 100 : DB::select("EatValue","Items",it.key()).toInt();
                    if (value <= 0) continue;
                    c.item = it.key(); c.amount = it.value(); c.value = value; c.grain = grain;
                }
                if (c.item.isEmpty()) continue;
                double planted = 0, growing = 0;
                for (const auto& row : DB::selectRows("Plants_States",c.id)) {
                    if (row.value("Harvest").toBool()) continue;
                    (row.value("ID2").toString() == "Planted" ? planted : growing) += row.value("GrowTime").toDouble();
                }
                c.first = planted + growing;
                if (DB::select("Action","Plants_OnHarvest",c.id).toString() == "StateOneBack") c.again = growing;
                c.survivesWinter = plant.value("IsKilledInSeason").toString().isEmpty();
                if (c.first > 0) out.append(c);
            }
            std::sort(out.begin(),out.end(),[](const Crop& a, const Crop& b) {
                return a.foodPerTile() != b.foodPerTile() ? a.foodPerTile() > b.foodPerTile() : a.id < b.id;
            });
            return out;
        }();
        return list;
    }

    static const Crop* crop(const QString& id) {
        for (const auto& c : crops()) if (c.id == id) return &c;
        return nullptr;
    }

    // Days until the next winter begins, 0 during winter.
    static double daysToWinter() {
        static const QStringList order{"Spring","Summer","Autumn","Winter"};
        const int season = int(order.indexOf(GameState::seasonString));
        if (season < 0 || season == 3) return 0;
        const double today = GameState::day - 1 + (GameState::hour * 60 + GameState::minute) / 1440.0;
        return (3 - season) * SeasonDays - today;
    }

    static Fit fit(Game* game, const Crop& c) {
        if (!c.season.split('|').contains(GameState::seasonString)) return Fit::OutOfSeason;
        if (!c.survivesWinter && c.first > daysToWinter()) return Fit::TooLate;
        if (c.grain && !hasWorkshop(game,"FlourKitchen")) return Fit::NeedsKitchen;
        return seeds(game,c) > 0 ? Fit::Good : Fit::NoSeeds;
    }

    static QString why(Fit fit) {
        switch (fit) {
        case Fit::NoSeeds: return "no seeds";
        case Fit::OutOfSeason: return "not in season";
        case Fit::TooLate: return "would not ripen before winter";
        case Fit::NeedsKitchen: return "needs a kitchen for the grain";
        case Fit::Good: break;
        }
        return {};
    }

    static int seeds(Game* game, const Crop& c) { return int(game->inv()->itemCount("Seed",c.id)); }

    static const Crop* best(Game* game) {
        for (const auto& c : crops()) if (fit(game,c) == Fit::Good) return &c;
        return nullptr;
    }

    // --- how much is needed

    // Food and drink the fields should yield in a day, as hunger points. One fruit makes one wine.
    static double needPerDay(int settlers, const Crop& c, double drinkValue = 40) {
        return settlers * PerDay * (1 + c.value / (c.grain ? 50 : drinkValue)) * WinterFactor * Margin;
    }

    // Food and drink are counted apart: wine needs fruit and beer needs grain, vegetables only feed.
    struct Yield {
        double drinks = 0, drinkFood = 0, food = 0;   // a day: pieces that can be brewed, what they would feed instead, and the rest
        void add(const Crop& c, double tiles, double share = 1) {
            const double items = tiles * c.itemsPerTile() * share;
            if (c.item == "Fruit" || c.grain) { drinks += items; drinkFood += items * c.value; }
            else food += items * c.value;
        }
        static double thirst(int settlers) { return settlers * PerDay / 40 * WinterFactor * Margin; }
        static double hunger(int settlers) { return settlers * PerDay * WinterFactor * Margin; }
        double missingDrinks(int settlers, double target) const { return qMax(0.0,target * thirst(settlers) - drinks); }
        // What is brewed cannot be eaten.
        double missingFood(int settlers, double target) const {
            const double brewed = drinks > 0 ? qMin(1.0,target * thirst(settlers) / drinks) : 0;
            return qMax(0.0,target * hunger(settlers) - food - (1 - brewed) * drinkFood);
        }
        bool enough(int settlers, double target) const { return missingDrinks(settlers,target) <= 0 && missingFood(settlers,target) <= 0; }
    };

    // What the fields give, without those on their way out.
    static Yield fields(Game* game, const Farm* without = nullptr) {
        Yield out;
        for (auto* farm : game->fm()->allFarms())
            if (const auto* grown = crop(farm->plantType()); grown && farm != without && !farm->runningOut()) out.add(*grown,farm->countTiles());
        return out;
    }

    // Tiles of this crop that would cover what the present fields do not. Whole rows of a block.
    int missingTiles(Game* game, const Crop& c) const {
        const int settlers = int(game->gm()->gnomes().size());
        const auto have = fields(game);
        const bool brewed = c.item == "Fruit" || c.grain;
        double open = have.missingFood(settlers,target()) / c.foodPerTile();
        if (brewed) open += have.missingDrinks(settlers,target()) / c.itemsPerTile();
        const int tiles = int(std::ceil(open - 1e-6));
        return (tiles + Block - 1) / Block * Block;
    }

    // --- running

    void save() const {
        const auto list = [](const QSet<unsigned int>& ids) {
            auto sorted = ids.values();
            std::sort(sorted.begin(),sorted.end());
            QVariantList out;
            for (auto id : sorted) out.append(id);
            return out;
        };
        GameState::colonyPlan.insert("Fields",QVariantMap{{"On",enabled},{"Home",useHome},{"Wait",waitHours},{"Zone",list(zone)},
            {"Own",list(own)},{"Locked",list(locked)},{"ShortSince",shortSince},{"Extra",extra},{"Day",day},{"Today",today},{"Grown",grownTick},{"Swap",swap},{"Surplus",surplus},{"EnoughSince",enoughSince},{"NextShrink",nextShrink},{"Site",site}});
    }

    void restore() {
        *this = {};
        const auto in = GameState::colonyPlan.value("Fields").toMap();
        if (in.isEmpty()) return;
        const auto read = [&](const char* key) {
            QSet<unsigned int> out;
            for (const auto& id : in.value(key).toList()) out.insert(id.toUInt());
            return out;
        };
        enabled = in.value("On").toBool();
        useHome = in.value("Home").toBool();
        waitHours = qBound(1,in.value("Wait",12).toInt(),48);
        zone = read("Zone"); own = read("Own"); locked = read("Locked");
        shortSince = in.value("ShortSince").value<quint64>();
        extra = qBound(0,in.value("Extra").toInt(),200);
        day = in.value("Day").value<quint64>();
        today = in.value("Today").toInt();
        grownTick = in.value("Grown").value<quint64>();
        swap = in.value("Swap").toBool();
        surplus = qBound(0,in.value("Surplus").toInt(),200);
        enoughSince = in.value("EnoughSince").value<quint64>();
        nextShrink = in.value("NextShrink").value<quint64>();
        site = in.value("Site").toUInt();
    }

    void toggle() { enabled = !enabled; note(enabled ? "The colony tends its own fields." : "Fields are left to you."); }
    void toggleHome() { useHome = !useHome; needsPlayer = false; note(useHome ? "New fields may be planted around home." : "New fields only go into farm zones."); }

    void toggleSwap() { swap = !swap; note(swap ? "A farmstead may take the place of fields that are not needed." : "No farmstead is built in place of fields."); }
    void adjustSurplus(int direction) {
        surplus = qBound(0,surplus + 25 * direction,200);
        note(surplus ? QString("Fields grow %1 percent more than the colony needs.").arg(surplus) : QString("Fields grow what the colony needs."));
    }

    void addZone(const QList<Position>& tiles) {
        for (const auto& at : tiles) zone.insert(at.toInt());
        needsPlayer = false;
        note("Farm zone drawn.");
    }

    void clearZone() { zone.clear(); note("Farm zones removed. Existing fields stay."); }

    void toggleLock(unsigned int farm) {
        if (!locked.remove(farm)) locked.insert(farm);
        save();
    }

    void update(Game* game, bool autoOrders, const ColonyNeeds& needs, const ColonyShelter& shelter) {
        if (!game || GameState::tick < nextCheck) return;
        nextCheck = GameState::tick + 120;
        const int settlers = int(game->gm()->gnomes().size());
        if (!settlers) return;
        if (!enabled || !autoOrders) {
            status = enabled ? "Turn on automatic food and drink to let the colony farm." : "Fields are left to you.";
            needsPlayer = false;
            return;
        }
        for (auto* set : {&own,&locked}) // forget farms that are gone
            for (auto it = set->begin(); it != set->end();) it = game->fm()->getFarm(*it) ? std::next(it) : set->erase(it);
        harvests(game,settlers);
        const bool replanted = reuse(game);

        const auto have = ColonyWorkOrders::stock(game->inv(),ColonyShelter::base(game));
        const bool isShort = have.food < needs.foodMinimum(settlers) || have.drink < needs.drinkMinimum(settlers);
        // Stock dips a little below its target all the time while orders refill it. Only a real gap counts as a shortage here.
        const auto gap = [](int stock, int minimum) { return stock < Real * minimum; };
        const bool lacking = gap(have.food,needs.foodMinimum(settlers)) || gap(have.drink,needs.drinkMinimum(settlers));
        if (!isShort) {
            shortSince = 0;
            needsPlayer = false;
            status = describe(game);
            shrink(game,settlers,shelter);
            // More than needed is only grown when the player asks for it.
            if (surplus && surplus > extra && !shelter.danger() && !replanted && Workshop::growingSeason() && !fields(game).enough(settlers,target())) {
                extraWanted = true;
                expand(game,settlers,shelter);
                extraWanted = false;
            }
            return;
        }
        if (lacking) enoughSince = 0;
        else shrink(game,settlers,shelter);
        // Fields on their way out are wanted again.
        if (lacking) for (auto* farm : game->fm()->allFarms())
            if (farm->runningOut() && own.contains(farm->id())) { farm->setRunningOut(false); note("Food or drink is short. A field that was given up is planted again."); }
        if (!shortSince) { shortSince = GameState::tick; save(); }
        if (replanted) return;
        // Waiting is only safe while the stock lasts until something could ripen.
        const double left = have.food * 20.0 / (settlers * PerDay);
        const quint64 waited = GameState::tick - shortSince;
        if (waited < quint64(waitHours) * HourTicks && left > 2.2) {
            status = QString("Food or drink is short. New fields in %1 h if that lasts.").arg(waitHours - int(waited / HourTicks));
            return;
        }
        // Raiders outside make field work deadly.
        if (shelter.danger() && !shelter.active()) { status = "New fields wait until the raid is over."; return; }
        expand(game,settlers,shelter);
    }

    static QString describe(Game* game) {
        int tiles = 0, planted = 0, ripe = 0, leaving = 0;
        for (auto* farm : game->fm()->allFarms()) {
            int size, tilled, crops, ready;
            farm->getInfo(size,tilled,crops,ready);
            tiles += size; planted += crops; ripe += ready; leaving += farm->runningOut() ? size : 0;
        }
        return tiles ? QString("Fields: %1 plots, %2 planted, %3 ripe%4.").arg(tiles).arg(planted).arg(ripe).arg(leaving ? QString(", %1 given up after the harvest").arg(leaving) : QString()) : QString("No fields yet.");
    }

    // Free soil in the open where a plot may go.
    static bool usable(Game* game, const Position& at) {
        const auto& tile = game->w()->getTile(at);
        if (!(tile.floorType & FT_SOLIDFLOOR) || tile.wallType || !(tile.flags & TileFlag::TF_WALKABLE) || !(tile.flags & TileFlag::TF_SUNLIGHT) ||
            tile.floorType & FT_CONSTRUCTION || tile.flags & (TileFlag::TF_STOCKPILE + TileFlag::TF_GROVE + TileFlag::TF_FARM + TileFlag::TF_PASTURE +
            TileFlag::TF_ROOM + TileFlag::TF_NOPASS + TileFlag::TF_WORKSHOP + TileFlag::TF_OCCUPIED)) return false;
        static QHash<int,bool> soil;
        auto it = soil.find(tile.floorMaterial);
        if (it == soil.end()) it = soil.insert(tile.floorMaterial,DB::select("Type","Materials",DBH::materialSID(tile.floorMaterial)).toString() == "Soil");
        return *it && !game->w()->plants().contains(at.toInt()) && game->jm()->getJobAtPos(at).isNull() && !game->wsm()->workshopAt(at);
    }

private:
    quint64 nextCheck = 0, shortSince = 0, day = 0, grownTick = 0;
    quint64 enoughSince = 0, nextShrink = 0;
    unsigned int site = 0;   // where a farmstead was ordered
    int today = 0;   // tiles laid out this day
    int extra = 0;   // percent on top of the computed need, raised when a full set of fields is not enough
    QString lastReason;
    bool extraWanted = false;   // planting for the surplus, nothing is short

    double target() const { return 1 + qMax(extra,surplus) / 100.0; }

    static int spareSeeds(Game* game) {
        int spare = 0;
        for (const auto& c : crops()) spare += qMax(0,seedsLeft(game,c) - GrowManager::SeedsKept);
        return spare;
    }

    // What farmsteads can add for two seasons from the seeds that are left over, at sixty percent of the open field.
    static void farmsteads(Game* game, Yield& out) {
        double open = 0;   // batches of five seeds in a day
        for (auto* shop : game->wsm()->workshops()) open += shop->type() == "Farmstead" ? 3 : 0;
        auto list = crops();
        std::stable_sort(list.begin(),list.end(),[](const Crop& a, const Crop& b) { return a.amount * a.value > b.amount * b.value; });
        for (const auto& c : list) {
            if (open <= 0) return;
            const double batches = std::min(open,qMax(0,seedsLeft(game,c) - GrowManager::SeedsKept) / 5.0 / (2 * SeasonDays));
            open -= batches;
            // As many tiles as would give the same harvest.
            out.add(c,batches * 5 * .6 * c.amount / c.itemsPerTile());
        }
    }

    // After a year without a shortage, own fields beyond the need are given up one at a time, after their harvest.
    // Fields of the player are counted, but never touched.
    void shrink(Game* game, int settlers, const ColonyShelter& shelter) {
        const quint64 now = GameState::tick;
        for (auto id : own.values()) {
            auto* farm = game->fm()->getFarm(id);
            if (!farm || !farm->runningOut() || !farm->finished()) continue;
            const int tiles = farm->countTiles();
            const auto kind = farm->plantType();
            game->fm()->removeFarm(id);
            own.remove(id);
            note(QString("Gave up %1 plots of %2. The ground is free again.").arg(tiles).arg(kind));
        }
        if (!enoughSince) { enoughSince = now; save(); }
        if (now - enoughSince < quint64(EnoughDays) * DayTicks || now < nextShrink) return;
        // In spring and summer there is time to notice a mistake.
        if (GameState::seasonString != "Spring" && GameState::seasonString != "Summer") return;
        nextShrink = now + ShrinkDays * DayTicks;
        // More was planted once than the plan says. Take that back first, slowly.
        if (extra > 0) { extra -= 25; enoughSince = now; save(); return; }
        if (swap && farmstead(game,shelter)) return;

        // The weakest crop first, and only a field without which there is still enough to eat and to drink.
        QList<Farm*> mine;
        for (auto* farm : game->fm()->allFarms())
            if (own.contains(farm->id()) && !locked.contains(farm->id()) && !farm->runningOut() && crop(farm->plantType())) mine.append(farm);
        std::sort(mine.begin(),mine.end(),[](Farm* a, Farm* b) {
            const double x = crop(a->plantType())->foodPerTile(), y = crop(b->plantType())->foodPerTile();
            return x != y ? x < y : a->id() > b->id();
        });
        Farm* weakest = nullptr;
        for (auto* farm : mine) {
            auto rest = fields(game,farm);
            farmsteads(game,rest);
            if (rest.enough(settlers,target() + Reserve)) { weakest = farm; break; }
        }
        if (!weakest) return;
        weakest->setRunningOut(true);
        note(QString("There was enough for %1 days, so %2 plots of %3 are given up after the harvest.").arg((now - enoughSince) / DayTicks).arg(weakest->countTiles()).arg(weakest->plantType()));
    }

    // Orders a farmstead in the zone, or around home if that is allowed. True while one is on the way.
    bool farmstead(Game* game, const ColonyShelter& shelter) {
        for (auto* shop : game->wsm()->workshops()) if (shop->type() == "Farmstead") { site = 0; return false; }
        if (site && !game->jm()->getJobAtPos(Position(site)).isNull()) return true;
        site = 0;
        if (own.isEmpty() || !Workshop::growingSeason() || shelter.danger() || spareSeeds(game) < SwapSeeds) return false;
        QMap<QString,int> parts;
        for (const auto& part : DB::selectRows("Workshops_Components","ID","Farmstead"))
            if (const auto item = part.value("ItemID").toString(); !item.isEmpty()) parts[item] += part.value("Amount").toInt();
        const auto center = middle(game);
        for (auto it = parts.begin(); it != parts.end(); ++it) if (int(game->inv()->reachableCount(it.key(),center)) < it.value()) return false;
        QList<Position> ground;
        for (auto id : zone) if (const Position at(id); usable(game,at)) ground.append(at);
        const auto place = [&]() -> Position {
            const QSet<unsigned int> free = [&] { QSet<unsigned int> out; for (const auto& at : ground) out.insert(at.toInt()); return out; }();
            Position best;
            for (const auto& at : ground) {
                if (!best.isZero() && at.distSquare(center) >= best.distSquare(center)) continue;
                bool fits = true;
                for (int y = -2; y <= 2 && fits; ++y) for (int x = -2; x <= 2 && fits; ++x) {
                    const Position tile(at.x + x,at.y + y,at.z);
                    fits = tile.valid() && free.contains(tile.toInt());
                }
                if (fits && Workshop::growBed("Farmstead",at,0,game)) best = at;
            }
            return best;
        };
        auto at = place();
        if (at.isZero() && useHome) { ground = homeGround(game,center,shelter); at = place(); }
        if (at.isZero()) return false;
        QStringList materials;
        for (const auto& part : DB::selectRows("Workshops_Components","ID","Farmstead")) if (!part.value("ItemID").toString().isEmpty()) materials << "any";
        if (!game->jm()->addJob("BuildWorkshop",at,"Farmstead",materials,0)) return false;
        site = at.toInt();
        note(QString("There is enough food and there are %1 spare seeds. A farmstead will take the place of some fields.").arg(spareSeeds(game)));
        return true;
    }

    static bool hasWorkshop(Game* game, const QString& craft) {
        for (auto* shop : game->wsm()->workshops()) if (shop->crafts().contains(craft)) return true;
        return false;
    }

    void note(const QString& text) {
        status = text;
        Global::logger().log(LogType::COLONY,text,0);
        save();
    }

    void ask(const QString& text) {
        status = text;
        needsPlayer = true;
        if (lastReason == text) return;
        lastReason = text;
        Global::logger().log(LogType::COLONY,text,0);
    }

    // Leave ripe crops standing while the piles are full. Nothing spoils on the plant before winter.
    void harvests(Game* game, int settlers) {
        for (auto* farm : game->fm()->allFarms()) {
            if (locked.contains(farm->id())) continue;
            const auto* c = crop(farm->plantType());
            if (!c) continue;
            if (farm->runningOut()) { farm->setHarvest(true); continue; }
            const int stock = int(game->inv()->itemCount(c->item,"any"));
            if (farm->harvest() && stock > 53 * settlers) farm->setHarvest(false);
            else if (!farm->harvest() && stock < 43 * settlers) farm->setHarvest(true);
        }
    }

    // Plots without a crop in the ground and without seeds for it get one that can grow.
    bool reuse(Game* game) {
        bool changed = false;
        for (auto* farm : game->fm()->allFarms()) {
            if (locked.contains(farm->id()) || farm->runningOut()) continue;
            int size, tilled, planted, ripe;
            farm->getInfo(size,tilled,planted,ripe);
            const auto* now = crop(farm->plantType());
            // Seeds on their way to the plot are not free, but they are not gone either.
            if (planted || (now && game->inv()->itemCountWithInJob("Seed",now->id) > 0) || (!farm->plantType().isEmpty() && !now)) continue;
            const auto* next = best(game);
            if (!next || next == now) continue;
            const auto old = farm->plantType();
            farm->setPlantType(next->id);
            note(old.isEmpty() ? QString("An empty farm now grows %1.").arg(next->id)
                               : QString("No seeds left for %1, so that farm now grows %2.").arg(old,next->id));
            changed = true;
        }
        return changed;
    }

    void expand(Game* game, int settlers, const ColonyShelter& shelter) {
        const quint64 now = GameState::tick;
        if (now / DayTicks != day) { day = now / DayTicks; today = 0; }
        const auto* c = best(game);
        if (!c) {
            if (daysToWinter() <= 0) { status = "Food or drink is short, and nothing grows in winter."; needsPlayer = true; return; }
            // Seeds already in the ground or on the way are not a problem yet.
            if (game->fm()->countFarms()) status = "Food or drink is short. The planted fields have to ripen.";
            else ask("Food is short and there are no seeds that would still ripen.");
            return;
        }
        // The best crop may be a vegetable while it is drinks that are missing.
        const bool open = std::any_of(crops().begin(),crops().end(),[&](const Crop& next) { return fit(game,next) == Fit::Good && missingTiles(game,next) > 0; });
        if (!open) {
            // Enough fields on paper. Give them time to carry, then plan for more.
            if (!grownTick) grownTick = now;
            if (now - grownTick < 4 * DayTicks || extra >= 200 || enoughSince) { status = "Food or drink is short. The planted fields have to ripen."; return; }
            extra += 25;
            grownTick = now;
        }
        // Best crop first, then the next with seeds, so that a handful of one kind does not hold up the rest.
        bool planted = false, room = true;
        for (const auto& next : crops()) {
            if (fit(game,next) != Fit::Good) continue;
            // Whole rows, so that a few seeds at a time do not scatter single plots.
            const int budget = std::min({missingTiles(game,next),TilesPerDay - today,seedsLeft(game,next)}) / Block * Block;
            if (budget <= 0) continue;
            if (!plant(game,next,budget,shelter)) { room = false; break; }
            planted = true;
        }
        if (!planted && room && !extraWanted) status = "Food or drink is short. More fields follow when there are seeds and hands for them.";
    }

    // Lays out plots for one crop. False when there is no ground for them.
    bool plant(Game* game, const Crop& c, int budget, const ColonyShelter& shelter) {
        const auto center = middle(game);
        QList<Position> candidates;
        for (auto id : zone) if (const Position at(id); usable(game,at)) candidates.append(at);
        bool home = false;
        if (candidates.size() < Block && useHome) { candidates = homeGround(game,center,shelter); home = true; }
        const auto tiles = pick(game,candidates,center,budget);
        if (tiles.isEmpty() && extraWanted) { status = "No room to grow more than needed. Draw a farm zone."; return false; }
        if (tiles.isEmpty()) {
            ask(useHome ? "Food is short and there is no free soil near home. Draw a farm zone."
                        : "Food is short and there is no room in a farm zone. Draw one, or allow fields around home.");
            return false;
        }
        needsPlayer = false;
        lastReason.clear();
        QMap<QPair<int,int>,QList<QPair<Position,bool>>> blocks;
        for (const auto& at : tiles) blocks[{at.x / Block,at.y / Block}].append({at,true});
        for (const auto& block : blocks) {
            // Continue a block begun earlier with the same crop.
            Position first = block.first().first;
            for (auto id : own)
                if (auto* farm = game->fm()->getFarm(id); farm && farm->plantType() == c.id)
                    for (int y = 0; y < Block; ++y) for (int x = 0; x < Block; ++x)
                        if (const Position at(first.x / Block * Block + x,first.y / Block * Block + y,first.z); game->fm()->getFarmAtPos(at) == farm) first = at;
            const bool begun = game->fm()->isFarm(first);
            game->fm()->addFarm(first,block);
            if (auto* farm = game->fm()->getFarmAtPos(first); farm && !begun) {
                farm->setPlantType(c.id);
                own.insert(farm->id());
            }
        }
        today += int(tiles.size());
        grownTick = GameState::tick;
        const auto where = QString("Planting %1 on %2 new plots %3.").arg(c.id).arg(tiles.size()).arg(home ? "around home" : "in the farm zone");
        note(extraWanted ? where + QString(" You want %1 percent more than needed.").arg(surplus) : where + QString(" Food or drink was short for %1 hours.").arg((GameState::tick - shortSince) / HourTicks));
        return true;
    }

    // Seeds that no plot is waiting for.
    static int seedsLeft(Game* game, const Crop& c) {
        int waiting = 0;
        for (auto* farm : game->fm()->allFarms()) {
            if (farm->plantType() != c.id || farm->runningOut()) continue;
            int size, tilled, planted, ripe;
            farm->getInfo(size,tilled,planted,ripe);
            waiting += size - planted;
        }
        return seeds(game,c) - waiting;
    }

    static Position middle(Game* game) {
        if (const auto dorm = ColonyShelter::homeTile(game); !dorm.isZero()) return dorm;
        qint64 x = 0, y = 0;
        const auto& gnomes = game->gm()->gnomes();
        for (auto* gnome : gnomes) { x += gnome->getPos().x; y += gnome->getPos().y; }
        const Position mean(int(x / gnomes.size()),int(y / gnomes.size()),gnomes.first()->getPos().z);
        Position best = gnomes.first()->getPos();
        for (auto* gnome : gnomes) if (gnome->getPos().distSquare(mean) < best.distSquare(mean)) best = gnome->getPos();
        return best;
    }

    // Inside the closed wall if there is one, otherwise what is near.
    static QList<Position> homeGround(Game* game, const Position& center, const ColonyShelter& shelter) {
        QList<Position> out;
        const auto walled = shelter.homeGround(game);
        for (auto id : walled) if (const Position at(id); usable(game,at)) out.append(at);
        if (!walled.isEmpty()) return out;
        for (int y = -HomeRange; y <= HomeRange; ++y) for (int x = -HomeRange; x <= HomeRange; ++x)
            if (const Position at(center.x + x,center.y + y,center.z); at.valid() && usable(game,at) &&
                game->w()->regionMap().checkConnectedRegions(center,at)) out.append(at);
        return out;
    }

    // Whole blocks close to home, filled row by row. Same input, same plots.
    static QList<Position> pick(Game* game, const QList<Position>& candidates, const Position& center, int budget) {
        QMap<QPair<int,QPair<int,int>>,QList<Position>> blocks; // by level, then block
        for (const auto& at : candidates) blocks[{at.z,{at.y / Block,at.x / Block}}].append(at);
        struct Choice { int score; QList<Position> tiles; };
        QList<Choice> order;
        for (auto it = blocks.begin(); it != blocks.end(); ++it) {
            auto tiles = it.value();
            const Position corner(it.key().second.second * Block,it.key().second.first * Block,it.key().first);
            int begun = 0;
            for (int y = 0; y < Block; ++y) for (int x = 0; x < Block; ++x) begun += game->fm()->isFarm(Position(corner.x + x,corner.y + y,corner.z));
            // Scraps make long walks for little food, unless they finish a block.
            if (tiles.size() < Block) continue;
            std::sort(tiles.begin(),tiles.end(),[](const Position& a, const Position& b) { return a.toInt() < b.toInt(); });
            const int dx = corner.x + 2 - center.x, dy = corner.y + 2 - center.y, dz = corner.z - center.z;
            order.append({int(std::sqrt(dx * dx + dy * dy) * 4) + 40 * std::abs(dz) + 2 * int(Block * Block - tiles.size() - begun) - (begun ? 40 : 0),tiles});
        }
        std::stable_sort(order.begin(),order.end(),[](const Choice& a, const Choice& b) { return a.score < b.score; });
        QList<Position> out;
        for (const auto& choice : order) for (const auto& at : choice.tiles) if (out.size() < budget) out.append(at);
        return out;
    }
};
