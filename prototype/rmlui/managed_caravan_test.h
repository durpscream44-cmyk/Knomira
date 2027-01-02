#pragma once
#include "../../src/game/legends.h"
#include "life_board.h"
#include "kingdom_board.h"
#include "caravan_board.h"
#include "../../src/game/forest.h"
#include "colony_work_orders.h"
#include "colony_shelter.h"
#include "gear.h"
#include "farm_manager.h"
#include "gather_manager.h"
#include "../../src/game/militarymanager.h"
#include "../../src/game/creaturemanager.h"
#include "resource_board.h"

// Only existing player orders. No item creation, simulated need resets, profession
// overrides or changes to clock speed. The deadline includes construction time.
static bool runManagedCaravan(GameManager& manager, QSet<unsigned int> crew, Workshop* kitchen,
                             Workshop* distillery, Room* dorm, Position home, quint64 start, int year) {
    auto* game = manager.game();
    auto* inv = game->inv();
    const int day = Global::util->ticksPerDay;
    require(day == 14400 && Global::util->ticksPerMinute == 10, "Unexpected game clock");
    const bool stress = qEnvironmentVariableIntValue("KNOMIRA_WALL_STRESS") == 1;
    const auto deadline = start + quint64(stress ? 5 : qEnvironmentVariableIsSet("KNOMIRA_MANAGED_DAYS") ? qEnvironmentVariableIntValue("KNOMIRA_MANAGED_DAYS") : 480) * day;
    const int opening[] = {32,32,0,128,32,0,32,64,128,64};
    int n = 0;
    for (const auto& r : ShellResources)
        require(inv->itemCountWithInJob(r.item, r.material) == opening[n++], "Unexpected caravan inventory");

    // Finish the beds before creating a competing backlog of work.
    for (int step=0; dorm->numBeds()<10 && step<100; ++step) advance(manager,64);
    require(dorm->numBeds()==10,"Unfinished beds");
    std::printf("Order %llu dorm complete at %d %d %d | prepare farms and defense\n",
        quint64(GameState::tick),home.x,home.y,home.z);
    QList<Position> land;
    for (int y=22; y<=41; ++y)
        for (int x=22; x<=41; ++x) land.append(Position(x,y,home.z));
    std::sort(land.begin(), land.end(), [&](Position a, Position b) {
        const auto da = a.distSquare(home), db = b.distSquare(home);
        return da == db ? a.toInt() < b.toInt() : da < db;
    });
    int plots = 0;
    const auto expand = [&](int available) {
        const int target = qMin(144,plots+available);
        const int prior = plots;
        while (plots < target && !land.isEmpty()) {
            Position tile = land.takeFirst();
            if (game->rm()->getRoomAtPos(tile) || game->wsm()->workshopAt(tile) ||
                game->w()->plants().contains(tile.toInt())) continue;
            Global::sel->setAction("CreateFarm");
            Global::sel->updateSelection(tile, false, false);
            const auto& sel = Global::sel->getSelection();
            if (sel.isEmpty() || !sel.first().second) continue;
            require(!Global::sel->leftClick(tile,false,false), "Farm start");
            Global::sel->updateSelection(tile,false,false);
            require(Global::sel->leftClick(tile,false,false), "Farm end");
            auto* farm = game->fm()->getFarmAtPos(tile);
            require(farm, "Missing strawberry farm");
            farm->setPlantType("Strawberry");
            Global::sel->clear();
            ++plots;
        }
        if (plots>prior) std::printf("Order %llu plant %d strawberry plots total %d | free seeds %d\n",
                                    quint64(GameState::tick),plots-prior,plots,available);
    };
    // Nobody plants or switches harvests, the colony does it around home.
    const bool selfRunning = qEnvironmentVariableIntValue("KNOMIRA_SELF_RUNNING") == 1;
    FarmManager fields;
    GatherManager gathering;
    MineManager mines;
    if (qEnvironmentVariableIntValue("KNOMIRA_MARKET")) gathering.mines = &mines;
    fields.useHome = true;
    // KNOMIRA_FIELD_SWAP: a farmstead may take the place of spare fields, and uses up leftovers.
    fields.swap = qEnvironmentVariableIntValue("KNOMIRA_FIELD_SWAP") == 1;
    GrowManager grow;
    const ItemLimits noLimits;
    if (!selfRunning) expand(32);
    // Keep the farms in the central square. Reserve the outer band for walls.
    const QRect zones[] = {{13,13,38,9},{22,42,8,9},{13,22,9,29},{42,22,9,16},
                           {42,38,9,4},{42,42,3,9},{30,42,12,9},
                           {45,42,2,9},{47,42,2,9},{49,42,2,9}};
    QList<unsigned int> piles;
    for (const auto& r : ShellResources) {
        const auto zone = zones[piles.size()];
        Global::sel->setAction("CreateStockpile");
        Position first;
        for (int y = zone.top(); y <= zone.bottom() && first.isZero(); ++y)
            for (int x = zone.left(); x <= zone.right(); ++x) {
                Position tile(x,y,home.z);
                Global::sel->updateSelection(tile,false,false);
                const auto& sel = Global::sel->getSelection();
                if (!sel.isEmpty() && sel.first().second && !game->wsm()->workshopAt(tile)) { first = tile; break; }
            }
        require(!first.isZero(), "No stockpile anchor");
        Global::sel->updateSelection(first,false,false);
        require(!Global::sel->leftClick(first,false,false), "Stockpile start");
        Position last(zone.right(),zone.bottom(),home.z);
        Global::sel->updateSelection(last,false,false);
        require(Global::sel->leftClick(last,false,false), "Stockpile end");
        Global::sel->clear();
        auto* pile = game->spm()->getStockpileAtPos(first);
        require(pile && !piles.contains(pile->id()), "Missing or merged stockpile");
        configureResourceStockpile(*pile,*inv,r);
        const auto filter = pile->filter().getActive();
        require(filter.size() == 1 && filter.contains(QPair<QString,QString>{r.item,r.material}), "Nonexclusive pile");
        piles.append(pile->id());
        std::printf("Pile %u %s %s fields %d\n",pile->id(),r.item,r.material,pile->countFields());
    }
    std::fflush(stdout);
    struct Hauls {
        int sent = 0, completed = 0, canceled = 0, assignedItems = 0, storedItems = 0;
        quint64 completedTicks = 0;
    };
    struct Trip { unsigned int pile; quint64 tick; QList<unsigned int> items; };
    QMap<unsigned int, Hauls> counts;
    QMap<unsigned int, Trip> trips;
    int unmatched = 0;
    QObject observer;
    QObject::connect(game->spm(), &StockpileManager::signalHaulDispatched, &observer,
        [&](unsigned int id) {
            auto job = game->spm()->getJob(id);
            if (!job || !piles.contains(job->stockpile()) || trips.contains(id)) { ++unmatched; return; }
            auto& trip = trips[id];
            trip.pile = job->stockpile();
            trip.tick = GameState::tick;
            for (auto item : job->itemsToHaul()) trip.items.append(item);
            ++counts[trip.pile].sent;
            counts[trip.pile].assignedItems += int(trip.items.size());
        },Qt::DirectConnection);
    QObject::connect(game->spm(), &StockpileManager::signalHaulEnded, &observer,
        [&](unsigned int id, bool completed) {
            if (!trips.contains(id)) { ++unmatched; return; }
            auto trip = trips.take(id);
            auto& stats = counts[trip.pile];
            if (!completed) { ++stats.canceled; return; }
            ++stats.completed;
            stats.completedTicks += GameState::tick - trip.tick;
            for (auto item : trip.items)
                if (inv->itemExists(item) && inv->isInStockpile(item) == trip.pile) ++stats.storedItems;
        },Qt::DirectConnection);
    const auto reportHauls = [&]() {
        for (auto id : piles) {
            const auto& h = counts[id];
            std::printf("Haul %llu %u sent %d completed %d canceled %d active %d assignedItems %d storedItems %d completedTicks %llu\n",
                quint64(GameState::tick),id,h.sent,h.completed,h.canceled,h.sent-h.completed-h.canceled,
                h.assignedItems,h.storedItems,h.completedTicks);
        }
    };
    // Select a continuous buildable perimeter using only the carried materials.
    // Prefer a tight rectangle with few gaps from obstructed terrain.
    QSet<unsigned int> buildable;
    Global::sel->setAction("BuildWall");
    Global::sel->setItemID("PlankWall");
    Global::sel->setMaterials({"Pine"});
    for (int y=7;y<=56;++y) for(int x=7;x<=56;++x) {
        if (x>12 && x<51 && y>12 && y<51) continue;
        Position pos(x,y,home.z);
        Global::sel->updateSelection(pos,false,false);
        const auto& sel=Global::sel->getSelection();
        if (!sel.isEmpty() && sel.first().second) buildable.insert(pos.toInt());
    }
    Global::sel->clear();
    QList<Position> wall;
    int best=1000000;
    QRect inside;
    for(int x=7;x<=12;++x) for(int y=7;y<=12;++y)
    for(int right=51;right<=56;++right) for(int bottom=51;bottom<=56;++bottom) {
        QList<Position> tiles;
        int gaps=0;
        const auto add = [&](Position pos) {
            if (buildable.contains(pos.toInt())) tiles.append(pos);
            else if (game->w()->isWalkableGnome(pos)) ++gaps;
        };
        for(int i=x;i<=right;++i) { add(Position(i,y,home.z)); add(Position(i,bottom,home.z)); }
        for(int i=y+1;i<bottom;++i) { add(Position(x,i,home.z)); add(Position(right,i,home.z)); }
        const int score=gaps*1000+int(tiles.size());
        if (tiles.size()<=192 && score<best) { wall=tiles; best=score; inside=QRect(QPoint(x+1,y+1),QPoint(right-1,bottom-1)); }
    }
    bool fortified=false;
    // Optional raid plans built only from existing player commands.
    // militia: one squad that hunts goblins and ignores every other creature.
    // seal: wall the four lanes once everyone is home; reopen one for a straggler.
    const QString plan = qEnvironmentVariable("KNOMIRA_RAID_PLAN");
    const bool militia = plan == "militia" || plan == "both", seal = plan == "seal" || plan == "both";
    // shelter: the same idea through the control the player uses.
    // raids: gates stand open and close by themselves for each raid.
    const bool raids = plan == "raids", useShelter = plan == "shelter" || raids;
    quint64 openTicks = 0, shutTicks = 0, watched = 0;
    int raidClosings = 0;
    QString raidWarning;
    ColonyShelter shelter;
    QString shelterStatus;
    require(plan.isEmpty() || militia || seal || useShelter, "Unknown raid plan");
    if (militia) {
        auto* mil = game->mil();
        const auto squad = mil->squads().first().id;
        for (auto id : crew) {
            if (!mil->getSquadForGnome(id)) mil->moveGnomeDown(id);
            require(mil->getSquadForGnome(id) && mil->getSquadForGnome(id)->id == squad, "Militia assignment failed");
        }
        bool goblins = false;
        for (const auto& prio : mil->squads().first().priorities) goblins |= prio.type == "Goblin";
        require(goblins, "Goblins are not a squad target type");
        for (const auto& type : game->cm()->types())
            mil->onSetAttitude(squad,type,type == "Goblin" ? MilAttitude::HUNT : MilAttitude::FLEE);
        std::printf("Order %llu militia %d hunts goblins only\n",quint64(GameState::tick),int(crew.size()));
    }
    QList<Position> lanes;
    bool sealed = false;
    quint64 strandedSince = 0;
    int closings = 0, reopenings = 0;
    const auto placeWall = [&](Position pos) {
        Global::sel->setAction("BuildWall");
        Global::sel->setItemID("BlockWall");
        Global::sel->setMaterials({"Granite"});
        Global::sel->updateSelection(pos,false,false);
        const auto& sel = Global::sel->getSelection();
        if (sel.isEmpty() || !sel.first().second || Global::sel->leftClick(pos,false,false)) { Global::sel->clear(); return false; }
        Global::sel->updateSelection(pos,false,false);
        const bool placed = Global::sel->leftClick(pos,false,false);
        Global::sel->clear();
        return placed;
    };
    quint64 historyCursor = 0;
    const auto recordEvents = [&]() {
        for (const auto& e : Global::logger().since(historyCursor))
            std::printf("Event %llu %u %d %s | %s\n",e.tick,e.source,int(e.type),
                        qPrintable(e.dateTime),qPrintable(e.message));
    };
    ColonyWorkOrders orders;
    orders.update(game);
    require(kitchen->jobList().isEmpty() && distillery->jobList().isEmpty(),"Unexpected opening orders");
    orders.toggle();
    orders.update(game);
    require(kitchen->jobList().size()==1 && kitchen->jobList().first().craftID=="FlourKitchen",
            "Missing first automatic milling order");
    const auto firstOrder = kitchen->jobList().first().id;
    orders.toggle();
    orders.update(game);
    orders.toggle();
    orders.update(game);
    require(kitchen->jobList().size()==1 && kitchen->jobList().first().id==firstOrder,
            "Automatic orders replaced or duplicated existing work");
    bool harvesting = true;
    QSet<unsigned int> lost;
    QMap<unsigned int,QPair<int,int>> previous;
    quint64 report = GameState::tick;
    int lastFruit = -1, lastWine = -1;
    QMap<unsigned int,QStringList> trails;
    QSet<unsigned int> indoors;
    bool leaking = false;
    quint64 packNote = 0;
    const bool guards = qEnvironmentVariableIntValue("KNOMIRA_RAID_SQUAD") == 1;
    unsigned int guardPlace = 0;
    int alertChecks = 0, guardsPosted = 0, guardsArmed = 0;
    while (GameState::tick < deadline) {
        const auto now = quint64(GameState::tick);
        recordEvents();
        gathering.danger = shelter.danger();
        if (selfRunning) gathering.feed(game,orders);
        if (selfRunning) fields.update(game,orders.enabled,orders.needs,shelter);
        if (fields.swap) grow.update(game,noLimits,GatherManager::shortOfFood(game,orders),shelter.danger());
        else if (plots<144) {
            int planted = 0;
            for (auto* farm : game->fm()->allFarms()) {
                int total,tilled,count,ripe;
                farm->getInfo(total,tilled,count,ripe);
                planted += count;
            }
            if (planted==plots) expand(inv->itemCount("Seed","Strawberry"));
        }
        if (!fortified && now >= start + (stress ? 1 : 16)*day) {
            int ordered=0;
            for (auto pos : wall) {
                // Keep a lane open on each side so builders can return home.
                if (pos.x == 32 || pos.y == 32) continue;
                const bool wood=ordered<128;
                Global::sel->setAction("BuildWall");
                Global::sel->setItemID(wood ? "PlankWall":"BlockWall");
                Global::sel->setMaterials({wood ? "Pine":"Granite"});
                Global::sel->updateSelection(pos,false,false);
                const auto& sel=Global::sel->getSelection();
                if(sel.isEmpty() || !sel.first().second) continue;
                require(!Global::sel->leftClick(pos,false,false),"Wall first corner");
                Global::sel->updateSelection(pos,false,false);
                require(Global::sel->leftClick(pos,false,false),"Wall last corner");
                Global::sel->clear();
                ++ordered;
            }
            std::printf("Order %llu wall jobs %d planned %d terrain gaps %d | guard the dorm and farms\n",
                        now,ordered,int(wall.size()),best/1000);
            fortified=true;
        }
        if (useShelter && fortified) {
            if (shelter.gates.isEmpty()) {
                int open = 0, entrances = 0; // Fewer than four when a tree already blocks a lane.
                for (auto pos : wall) {
                    if (game->w()->isWalkableGnome(pos)) ++open;
                    entrances += pos.x == 32 || pos.y == 32;
                }
                if (open == entrances)
                    for (auto pos : wall) if (pos.x == 32 || pos.y == 32) shelter.toggleGate(game,pos);
                // Terrain can leave a hole that takes no wall order at first. The shelter says where.
                for (int i = 0; i < 4 && !shelter.gates.isEmpty(); ++i) {
                    const auto hole = shelter.opening(game);
                    if (hole.isZero()) break;
                    const auto& tile = game->w()->getTile(hole);
                    std::printf("Order %llu also gate the opening at %s: wall %d floor %d flags %llx plant %d\n",now,qPrintable(hole.toString()),
                        int(tile.wallType),int(tile.floorType),quint64(tile.flags),int(game->w()->plants().contains(hole.toInt())));
                    shelter.toggleGate(game,hole);
                }
                if (!shelter.gates.isEmpty()) raids ? shelter.toggleAutomatic() : shelter.toggle(game);
            }
            if (qEnvironmentVariableIntValue("KNOMIRA_HAUL_GEAR") && now >= packNote) { packNote = now + 14400 * 12; int bags = 0; for (auto* g : game->gm()->gnomes()) bags += g->wearsBackpack(); std::printf("Packs %llu carters %d handed out %llu backpacks %d\n",(unsigned long long)now,game->packs()->carters(),(unsigned long long)game->packs()->handedOut,bags); }
            {
                static quint64 noted = 0;
                // For comparison: crops picked one by one, as before T155.
                if (qEnvironmentVariableIntValue("KNOMIRA_NO_PICK")) game->jm()->harvestTrips = false;
                if (noted / (14400 * 12) != now / (14400 * 12)) {
                    noted = now;
                    const auto crew = game->producers()->report(Producers::Crew);
                    QStringList skill;
                    for (auto* gnome : game->gm()->gnomes()) if (game->mil()->getSquadForGnome(gnome->id())) skill << QString("%1/%2").arg(qMax(gnome->getSkillLevel("Melee"),gnome->getSkillLevel("Crossbow"))).arg(gnome->getSkillLevel("Dodge"));
                    std::printf("Crew %llu day %llu work %d practice %d needs %d duty %d idle %d | %s\n",(unsigned long long)now,(unsigned long long)now / 14400,crew.percent(Producers::BUSY),crew.percent(Producers::PRACTICE),crew.percent(Producers::NEEDS),crew.percent(Producers::ON_DUTY),crew.percent(Producers::IDLE),qPrintable(skill.join(" ")));
                    ResourceBoard screen;
                    for (int list : {ResourceBoard::Shops, ResourceBoard::Fields}) {
                        screen.list = list;
                        for (const auto& maker : screen.makers(game)) std::printf("Maker %llu %s | %s | %s | %s\n",(unsigned long long)now,qPrintable(maker.name),qPrintable(maker.made),qPrintable(maker.busy),qPrintable(maker.remark));
                    }
                }
            }
            if (qEnvironmentVariableIntValue("KNOMIRA_MARKET")) {
                static TradeBoard market;
                static const ItemLimits none;
                market.sells = true;
                if (qEnvironmentVariableIntValue("KNOMIRA_MARKET") == 3) market.crafts.extra = 0;
                static quint64 counted = 0;
                if (now >= counted) {
                    counted = now + 14400 * 5;
                    std::printf("Forest %llu day %llu trees %d logs %d stones %d credit %d\n",(unsigned long long)now,(unsigned long long)now / 14400,GatherManager::forest(game),int(inv->itemCount("RawWood","any")),int(inv->itemCount("RawStone","any")),game->trade()->credit());
                }
                if (const auto sold = market.update(game,none,gathering,game->tactics()->raidAlert()); !sold.isEmpty()) std::printf("Market %llu %s Credit %d, %d unsold\n",(unsigned long long)now,qPrintable(sold),game->trade()->credit(),Handicraft::unsold(game));
            }
            for (auto tale = game->legends()->takeNews(); !tale.isEmpty(); tale = game->legends()->takeNews()) std::printf("Legend %llu %s\n",(unsigned long long)now,qPrintable(tale));
            if (static quint64 asked = 0; game->festivals()->on() && GameState::hour == Festivals::Begins + 2 && now > asked + 14400) {
                asked = now;
                for (auto* gnome : game->gm()->gnomes()) if (!game->festivals()->there(gnome->getPos())) {
                    QVariantMap what; gnome->serialize(what);
                    std::printf("Absent %s sleep %d hunger %d mission %d %s job %u invited %d\n",qPrintable(gnome->name()),gnome->need("Sleep"),gnome->need("Hunger"),gnome->isOnMission(),qPrintable(what.value("CurrentAction").toString()),what.value("JobID").toUInt(),game->festivals()->invites(*gnome));
                }
            }
            {
                bool urgent = false;
                for (auto tale = game->diplomacy()->takeNews(urgent); !tale.isEmpty(); tale = game->diplomacy()->takeNews(urgent)) std::printf("Kingdom %llu day %llu means %d | %s\n",(unsigned long long)now,(unsigned long long)now / 14400,game->diplomacy()->means(),qPrintable(tale));
                // Like a careful player: pays what is cheap for the colony, helps when it can, and buys peace when it is rich.
                if (qEnvironmentVariableIsSet("KNOMIRA_DIPLOMACY") && now % 1000 < 50) {
                    const auto asks = game->diplomacy()->messages();
                    for (const auto& one : asks) {
                        if (one.kind == Diplomacy::DEMAND && one.amount * 3 > game->diplomacy()->means()) continue;
                        if (one.kind == Diplomacy::FIGHTERS && !game->caravans()->all().isEmpty()) continue;
                        if (game->diplomacy()->obstacle(one,2).isEmpty()) std::printf("Kingdom answer %s\n",qPrintable(game->diplomacy()->accept(one.id,2)));
                    }
                    for (const auto& one : game->nm()->kingdoms()) {
                        if (game->diplomacy()->hostile(one.realm) && !game->diplomacy()->asked(one.realm) && game->diplomacy()->odds(one.realm) >= 40 && game->diplomacy()->price(one.realm) * 4 < game->diplomacy()->means()) std::printf("Kingdom peace %s\n",qPrintable(game->diplomacy()->askPeace(one.realm)));
                        if (game->em()->raidFrom() >= 0 && game->diplomacy()->helper() < 0 && one.distance <= Diplomacy::Near && !game->overworld()->realms()[one.realm].hub && game->overworld()->realms()[one.realm].toPlayer >= Diplomacy::Friend + 15 && !game->diplomacy()->hostile(one.realm)) std::printf("Kingdom help %s\n",qPrintable(game->diplomacy()->askHelp(one.realm)));
                    }
                }
            }
            for (auto tale = game->festivals()->takeNews(); !tale.isEmpty(); tale = game->festivals()->takeNews()) std::printf("Feast %llu day %llu mood %d crops %d food %d drink %d | %s\n",(unsigned long long)now,(unsigned long long)now / 14400,LifeBoard::average(game),game->festivals()->crops(),game->inv()->numFoodItems(),game->inv()->numDrinkItems(),qPrintable(tale));
            const bool wasActive = shelter.active(), wasClosed = shelter.phase == ColonyShelter::Phase::Closed;
            shelter.update(game);
            if (shelter.active() && !wasActive) ++raidClosings;
            if (watched && !shelter.gates.isEmpty())
                (shelter.phase == ColonyShelter::Phase::Open ? openTicks : shutTicks) += now - watched;
            watched = now;
            if (raids && shelter.raiders && !shelter.leaving && shelter.phase != ColonyShelter::Phase::Closed &&
                raidWarning != shelter.warning) std::printf("Exposed %llu phase %d raiders %d\n",now,int(shelter.phase),shelter.raiders);
            raidWarning = shelter.warning;
            if (raids && shelter.phase == ColonyShelter::Phase::Closed && !wasClosed)
                for (auto gate : shelter.gates) if (game->w()->isWalkableGnome(gate))
                    std::printf("Blocked gate %llu %s neighbours %d\n",now,qPrintable(gate.toString()),
                        int(game->w()->connectedNeighbors(gate).size()));
            // One squad with an order for raids: to a position behind a gate.
            if (guards && !guardPlace && !shelter.gates.isEmpty()) {
                QList<Position> tiles;
                const auto gate = shelter.gates.first();
                bool leak = false;
                const auto safe = shelter.sheltered(game,leak);
                for (int y = -6; y <= 6; ++y) for (int x = -6; x <= 6; ++x)
                    if (const Position at(gate.x+x,gate.y+y,gate.z); at.valid() && qMax(abs(x),abs(y)) > 2 && safe.contains(at.toInt())) tiles.append(at);
                if (!leak && tiles.size() >= 8) {
                    GameState::squadRules = true;
                    guardPlace = game->mil()->addPlace(tiles,false);
                    const auto squad = game->mil()->squads().first().id;
                    for (int i = 0; i < 5; ++i) game->mil()->moveGnomeDown(game->gm()->gnomes()[i]->id());
                    game->mil()->setDuty(squad,{SquadDuty::DEFEND,guardPlace},true);
                    // KNOMIRA_RAID_ARMED: two crossbows and three swords to fetch, with bolts for years.
                    if (qEnvironmentVariableIntValue("KNOMIRA_RAID_ARMED")) {
                        auto* inv = game->inv();
                        const auto shelf = tiles.first();
                        for (int i = 0; i < 5; ++i) {
                            const bool bow = i < 2;
                            Gear::give(game,game->gm()->gnomes()[i],{bow ? "Crossbow" : "Sword","None"});
                            inv->createItem(shelf,bow ? "Crossbow" : "Sword",QList<unsigned int>{inv->createItem(shelf,bow ? "CrossbowBow" : "SwordBlade","Iron"),inv->createItem(shelf,bow ? "CrossbowStock" : "Hilt","Oak")});
                        }
                        for (int i = 0; i < 200; ++i) inv->createItem(shelf,"CrossbowBolt","Iron");
                        for (int i = 0; i < 2; ++i) inv->createItem(shelf,"Dagger",QList<unsigned int>{inv->createItem(shelf,"Bar","Iron"),inv->createItem(shelf,"Hilt","Oak")});
                    }
                    // KNOMIRA_HAUL_GEAR: backpacks, wheelbarrows and carts, with animals to pull and one for the squad.
                    if (qEnvironmentVariableIntValue("KNOMIRA_HAUL_GEAR")) {
                        auto* inv = game->inv();
                        const auto shelf = tiles.first();
                        for (int i = 0; i < game->gm()->gnomes().size(); ++i) inv->createItem(shelf,"Backpack","CowLeather");
                        for (int i = 0; i < 2; ++i) { inv->createItem(shelf,"Wheelbarrow","Pine"); inv->createItem(shelf,"Cart","Pine"); }
                        unsigned int beast = 0;
                        for (int i = 0; i < 6; ++i) beast = game->cm()->addCreature(CreatureType::ANIMAL,"Llama",shelf,i % 3 ? Gender::FEMALE : Gender::MALE,true,true,1);
                        require(qEnvironmentVariableIntValue("KNOMIRA_SQUAD_CART") ? game->packs()->takeCart(squad) : game->packs()->take(beast,squad),"No pack beast or cart for the squad");
                        // Something for the mining cart.
                        inv->createItem(shelf,"MineCart","Pine");
                    }
                    // KNOMIRA_MARKET: a stall and benches for trade goods. Everything is sold, nothing is given.
                    // With 2 there is no material to start with, with 3 nobody fetches any in free time either.
                    if (qEnvironmentVariableIntValue("KNOMIRA_MARKET")) {
                        const auto from = tiles.first();
                        const auto ground = shelter.homeGround(game);   // clear of the gates
                        for (const QString type : {"MarketStall","Woodcarver","Stonecarver","Stonecutter","Bonecarver","Sawmill","Quarry"}) {
                            bool built = false;
                            const int low = type == "Quarry" ? -4 : -2, high = type == "Quarry" ? 5 : 3;
                            for (int r = 3; r < 30 && !built; ++r) for (int dy = -r; dy <= r && !built; ++dy) for (int dx = -r; dx <= r && !built; ++dx) {
                                if (qMax(abs(dx),abs(dy)) != r) continue;
                                Position middle(from.x + dx,from.y + dy,from.z);
                                bool clear = true;
                                for (int y = low; clear && y <= high; ++y) for (int x = low; clear && x <= high; ++x) {
                                    Position tile(middle.x + x,middle.y + y,middle.z);
                                    clear = ground.contains(tile.toInt()) && game->w()->isWalkableGnome(tile) && !game->w()->plants().contains(tile.toInt()) && !game->wsm()->workshopAt(tile) && !game->spm()->getStockpileAtPos(tile) && !game->fm()->getFarmAtPos(tile) && !game->inv()->countItemsAtPos(tile);
                                }
                                // A quarry needs bare rock, which few homes stand on.
                                if (clear && type == "Quarry") for (int y = low; y <= high; ++y) for (int x = low; x <= high; ++x) {
                                    auto& tile = game->w()->getTile(Position(middle.x + x,middle.y + y,middle.z));
                                    tile.floorMaterial = DBH::materialUID("Granite");
                                    tile.floorType = FloorType::FT_SOLIDFLOOR;
                                }
                                if (clear) built = game->wsm()->addWorkshop(type,middle,0) != nullptr;
                            }
                            std::printf("Market: %s %d\n",qPrintable(type),built);
                        }
                        inv->createItem(from,"Pickaxe",QList<unsigned int>{inv->createItem(from,"PickaxeBase","Steel"),inv->createItem(from,"PickaxeHead","Steel")});
                        // Room for the goods, and apart from them for logs and stone, which fill a pile one to a tile. The other piles take one thing each.
                        for (const QStringList& kinds : {QStringList{"Plank","Block"} + Trade::tradeGoods().values(),QStringList{"RawWood","RawStone"}}) {
                            QList<QPair<Position,bool>> room;
                            for (int r = 3; r < 30 && room.size() < 64; ++r) for (int dy = -r; dy <= r && room.size() < 64; ++dy) for (int dx = -r; dx <= r && room.size() < 64; ++dx) {
                                Position at(from.x + dx,from.y + dy,from.z);
                                if (qMax(abs(dx),abs(dy)) != r || !ground.contains(at.toInt()) || !game->w()->isWalkableGnome(at) || game->w()->plants().contains(at.toInt()) || game->wsm()->workshopAt(at) || game->spm()->getStockpileAtPos(at) || game->fm()->getFarmAtPos(at)) continue;
                                room.append({at,true});
                            }
                            if (!room.isEmpty()) {
                                game->spm()->addStockpile(room.first().first,room);
                                auto* pile = game->spm()->getStockpileAtPos(room.first().first);
                                for (const auto& category : inv->categories()) pile->setCheckState(false,category);
                                for (const auto& item : kinds) { const auto row = DB::selectRow("Items",item); pile->setCheckState(true,row.value("Category").toString(),row.value("ItemGroup").toString(),item); }
                            }
                            std::printf("Market: room %d\n",int(room.size()));
                        }
                        // Something left over. The colony itself gathers no more than it needs.
                        if (qEnvironmentVariableIntValue("KNOMIRA_MARKET") == 1) for (int i = 0; i < 300; ++i) { game->inv()->createItem(from,"RawWood","Pine"); game->inv()->createItem(from,"RawStone","Granite"); }
                    }
                    // KNOMIRA_TRAINING: a training ground on the nearest free spot.
                    if (qEnvironmentVariableIntValue("KNOMIRA_TRAINING")) {
                        const auto from = tiles.first();
                        bool built = false;
                        for (int r = 3; r < 24 && !built; ++r) for (int dy = -r; dy <= r && !built; ++dy) for (int dx = -r; dx <= r && !built; ++dx) {
                            if (qMax(abs(dx),abs(dy)) != r) continue;
                            Position middle(from.x + dx,from.y + dy,from.z);
                            bool clear = true;
                            for (int y = -2; clear && y <= 2; ++y) for (int x = -2; clear && x <= 2; ++x) {
                                Position tile(middle.x + x,middle.y + y,middle.z);
                                clear = game->w()->isWalkableGnome(tile) && !game->w()->plants().contains(tile.toInt()) && !game->wsm()->workshopAt(tile) && !game->spm()->getStockpileAtPos(tile) && !game->fm()->getFarmAtPos(tile) && !game->inv()->countItemsAtPos(tile);
                            }
                            if (clear) built = game->wsm()->addWorkshop("MeleeTraining",middle,0) != nullptr;
                        }
                        std::printf("Training ground %d\n",built);
                    }
                    std::printf("Guards %llu %d tiles behind the gate at %s\n",now,int(tiles.size()),qPrintable(gate.toString()));
                }
            }
            // Whoever falls is replaced, as a player would do.
            if (guardPlace && !game->tactics()->raidAlert() && now % day < 600) {
                auto& squad = game->mil()->squads().first();
                for (auto* one : game->gm()->gnomes()) if (squad.gnomes.size() < 5 && !squad.gnomes.contains(one->id()) && !one->isDead() && game->families()->adult(one->id())) game->mil()->moveGnomeDown(one->id());
            }
            if (guardPlace && game->tactics()->raidAlert()) {
                ++alertChecks;
                for (auto id : game->mil()->squads().first().gnomes)
                    if (auto* g = game->gm()->gnome(id); g && game->mil()->place(guardPlace)->tiles.contains(g->getPos())) { ++guardsPosted; const auto item = g->equipment().rightHandHeld.item; guardsArmed += item == "Sword" || item == "Crossbow"; }
            }
            // Nobody may leave while the gates are closed. Remember the last steps to explain it if someone does.
            if (shelter.phase == ColonyShelter::Phase::Closed) {
                bool leak = false;
                const auto safe = shelter.sheltered(game,leak);
                if (leak && !leaking) std::printf("Breach %llu closed shelter leaks at %s\n",now,qPrintable(shelter.opening(game).toString()));
                leaking = leak;
                for (auto* g : game->gm()->gnomes()) {
                    auto& trail = trails[g->id()];
                    QSharedPointer<Job> job;
                    for (const auto& j : game->jm()->allJobs()) if (j->isWorked() && j->workedBy() == g->id()) job = j;
                    const auto line = QString("%1 %2 %3 %4").arg(now).arg(g->getPos().toString(),job ? job->type() + " at " + job->pos().toString() : QString("no job"),g->thoughtBubble());
                    trail.append(line);
                    if (trail.size() > 12) trail.removeFirst();
                    const bool out = !safe.contains(g->getPos().toInt());
                    if (out && indoors.contains(g->id())) std::printf("Escaped %s\n  %s\n",qPrintable(g->name()),qPrintable(trail.join("\n  ")));
                    if (out) indoors.remove(g->id()); else indoors.insert(g->id());
                }
            } else { trails.clear(); indoors.clear(); leaking = false; }
            // A gate that takes too long to close, and what is in the way.
            static quint64 closing = 0;
            if (shelter.phase != ColonyShelter::Phase::Closing) closing = 0;
            else if (!closing) closing = now;
            else if (now - closing > 1800 && (now - closing) % 1200 == 0)
                for (auto gate : shelter.gates) if (game->w()->isWalkableGnome(gate)) {
                    const auto job = game->jm()->getJobAtPos(gate);
                    std::printf("Stuck %llu gate %s, %d items on it, %d people, job %s\n",now,qPrintable(gate.toString()),int(inv->countItemsAtPos(gate)),int(game->gm()->gnomesAtPosition(gate).size()),
                        job.isNull() ? "none" : qPrintable(QString("%1 %2 %3 by %4 missing %5 spots %6 of %7 %8").arg(job->type(),job->item(),job->material()).arg(job->workedBy()).arg(job->componentMissing()).arg(job->possibleWorkPositions().size()).arg(job->origWorkPosOffsets().size()).arg(job->description())));
                    for (auto* one : game->gm()->gnomes()) std::printf("  %s%s at %s, target %s, %s, builds %d\n",!job.isNull() && one->id() == job->workedBy() ? "* " : "",qPrintable(one->name()),qPrintable(one->getPos().toString()),qPrintable(one->currentTarget().toString()),qPrintable(one->getActivity()),int(!job.isNull() && one->doesWork(job->requiredSkill())));
                }
            if (shelter.status != shelterStatus) {
                shelterStatus = shelter.status;
                std::printf("Shelter %llu %s\n",now,qPrintable(shelterStatus));
            }
        }
        if (seal && fortified) {
            if (lanes.isEmpty()) for (auto pos : wall) if (pos.x == 32 || pos.y == 32) lanes.append(pos);
            int open = 0, outside = 0;
            for (auto pos : wall) if (game->w()->isWalkableGnome(pos)) ++open;
            for (const auto& g : game->gm()->gnomes())
                if (!inside.contains(g->getPos().x,g->getPos().y)) ++outside;
            if (!sealed && open <= lanes.size() && !outside) {
                int placed = 0;
                for (auto pos : lanes) if (game->w()->isWalkableGnome(pos) && game->jm()->getJobAtPos(pos).isNull()) placed += placeWall(pos);
                sealed = true;
                ++closings;
                std::printf("Order %llu close %d lanes with everyone inside\n",now,placed);
            } else if (sealed && !open && outside) {
                if (!strandedSince) strandedSince = now;
                if (now - strandedSince >= 600) {
                    std::printf("Order %llu %d outside closed walls\n",now,outside);
                    Global::sel->setAction("Deconstruct");
                    Global::sel->updateSelection(lanes.first(),false,false);
                    Global::sel->leftClick(lanes.first(),false,false);
                    Global::sel->updateSelection(lanes.first(),false,false);
                    Global::sel->leftClick(lanes.first(),false,false);
                    Global::sel->clear();
                    sealed = false; strandedSince = 0; ++reopenings;
                }
            } else strandedSince = 0;
        }
        QSet<unsigned int> missing = crew;
        int hungry = 200, thirsty = 200;
        for (const auto& g : game->gm()->gnomes()) {
            missing.remove(g->id());
            const auto h = g->need("Hunger"), t = g->need("Thirst");
            previous[g->id()] = {h,t};
            hungry = qMin(hungry,h);
            thirsty = qMin(thirsty,t);
        }
        for (auto id : missing - lost) {
            std::printf("Loss %llu %u priorHunger %d priorThirst %d\n",now,id,previous[id].first,previous[id].second);
            std::fflush(stdout);
        }
        lost.unite(missing);
        if (game->gm()->gnomes().isEmpty()) break;
        const int fruit = inv->itemCount("Fruit","Strawberry");
        const int wine = inv->itemCount("Wine","Apple")+inv->itemCount("Wine","Strawberry");
        orders.update(game);
        // KNOMIRA_CARAVANS: whenever the last one is home and there is something to sell, two or three go to one of the nearest towns.
        if (static quint64 nextTrip = 14400 * 24; qEnvironmentVariableIntValue("KNOMIRA_CARAVANS") && now >= nextTrip) {
            nextTrip = now + 14400;
            static CaravanBoard board;
            static int trips = 0, home = 0;
            static const ItemLimits none;
            if (const int seen = trips - int(game->caravans()->all().size()); seen > home) { home = seen; std::printf("Caravan home %llu %s\n",(unsigned long long)now,qPrintable(game->caravans()->reports().value(0))); }
            const auto open = game->caravans()->towns();
            if (game->caravans()->all().isEmpty() && !open.isEmpty()) {
                board.town = open.at(int(now / 14400) % qMin(6,int(open.size())));
                board.people.clear(); board.wishes.clear();
                for (int i = 0; i < 2 + trips % 2; ++i) board.act(game,none,"who","caravan_pick",1);
                board.beasts = qMin(1,game->caravans()->freeBeasts());
                board.act(game,none,"cargo","caravan_pack",1);
                const auto shelf = CaravanBoard::wares(game,board.town);
                for (const auto& ware : shelf) if ((ware.good == "metal" || ware.good == "food" || ware.good == "wood") && board.wishes.size() < 3) board.wishes[ware.key] = 5;
                const auto plan = board.plan();
                const auto no = game->caravans()->refusal(plan);
                if (!plan.cargo.isEmpty() && no.isEmpty() && game->caravans()->send(plan)) { ++trips; std::printf("Caravan leaves %llu for %s, %d people, %d pieces\n",(unsigned long long)now,qPrintable(game->overworld()->towns()[plan.town].name),int(plan.people.size()),Caravans::pieces(plan.cargo)); }
                else if (now / 14400 % 24 == 0) std::printf("Caravan stays %llu: %s. People %d, meals stored %d, drinks %d, they need %s, goods to offer %d\n",(unsigned long long)now,plan.cargo.isEmpty() ? "nothing to sell" : qPrintable(no),int(plan.people.size()),game->caravans()->stored(true),game->caravans()->stored(false),qPrintable(game->overworld()->market(plan.town).needs.join(' ')),int(CaravanBoard::goods(game,plan.town).size()));
            }
        }
        if (static quint64 nextLine = 0; now >= nextLine) {
            nextLine = now + 14400 * 12;
            int grown = 0, young = 0;
            for (auto& plant : game->w()->plants()) if (plant.isTree()) ++(plant.matureWood() ? grown : young);
            const auto have = ColonyWorkOrders::stock(inv);
            std::printf("Wild day %llu trees %d young %d of %d | meals %d of %d food %d drink %d\n",(unsigned long long)now / 14400,grown,young,game->forest()->full(),Cooking::cooked(inv),orders.needs.mealTarget(int(game->gm()->gnomes().size())),have.food,have.drink);
            {
                QMap<QString,int> feelings;
                for (auto* gnome : game->gm()->gnomes()) for (const auto* one : gnome->mood().all(now)) ++feelings[one->id];
                QStringList out; for (auto it = feelings.begin(); it != feelings.end(); ++it) out << it.key() + " " + QString::number(it.value());
                std::printf("Mood day %llu average %d of %d settlers: %s\n",(unsigned long long)now / 14400,LifeBoard::average(game),int(game->gm()->gnomes().size()),qPrintable(out.join(", ")));
            }
        }
        if (!selfRunning && ((harvesting && fruit > 530) || (!harvesting && fruit < 430))) {
            harvesting = !harvesting;
            for (auto* f : game->fm()->allFarms()) f->setHarvest(harvesting);
            std::printf("Order %llu harvest %d fruit %d wine %d | avoid excess hauling and maintain winter food\n",
                        now,harvesting,fruit,wine);
        }
        if (now >= report) {
            int planted = 0, ripe = 0;
            for (auto* f : game->fm()->allFarms()) {
                int size,tilled,crop,ready;
                f->getInfo(size,tilled,crop,ready);
                planted += crop; ripe += ready;
            }
            if (fortified) {
                int open=0;
                for (auto pos : wall) if (game->w()->isWalkableGnome(pos)) ++open;
                std::printf("Perimeter %llu planned %d stillWalkableIncludingEntrances %d\n",now,int(wall.size()),open);
            }
            std::printf("Day %llu tick %llu year %d %s living %d original %d beds %d planted %d ripe %d hunger %d thirst %d\n",
                (now-start)/day,now,int(GameState::year),qPrintable(GameState::seasonString),
                int(game->gm()->gnomes().size()),int(crew.size()-lost.size()),dorm->numBeds(),planted,ripe,hungry,thirsty);
            for (int i=0; i<piles.size(); ++i) {
                auto* pile = game->spm()->getStockpile(piles[i]);
                const auto& r = ShellResources[i];
                require(pile,"Lost a stockpile");
                std::printf("Stock %llu %u %s %s free %u stored %d fields %d pending %d\n", now,piles[i],r.item,r.material,
                    inv->itemCount(r.item,r.material),pile->count(r.item,r.material),pile->countFields(),int(pile->stillHasJobs()));
            }
            std::fflush(stdout);
            reportHauls();
            report = start + ((now-start)/day + 1)*day;
        }
        lastFruit = fruit; lastWine = wine;
        advance(manager,int(qMin<quint64>(120,deadline-now)));
    }
    recordEvents();
    reportHauls();
    if (useShelter) std::printf("Shelter closings %d admissions %d openDays %llu shutDays %llu\n",
        raidClosings,shelter.admissions,openTicks/day,shutTicks/day);
    if (seal) std::printf("Lanes closings %d reopenings %d\n",closings,reopenings);
    if (guards) {
        QStringList held;
        for (auto* gnome : game->gm()->gnomes()) if (gnome->roleID()) held << QString("%1 %2 bolts").arg(gnome->equipment().rightHandHeld.item).arg(gnome->carriedBolts());
        std::printf("Guards hold: %s. Shots %llu, hits %llu, armed when checked %d of %d\n",qPrintable(held.join(", ")),game->combat()->stats.shots,game->combat()->stats.shotHits,guardsArmed,guardsPosted);
    }
    if (guards) std::printf("Guards posted %.1f of 5 during %d checks in raid alerts\n",alertChecks ? double(guardsPosted)/alertChecks : 0.0,alertChecks);
    std::printf("UnmatchedHauls %d\n",unmatched);
    require(!unmatched,"Unmatched stockpile dispatch or return");
    if (stress) {
        int built = 0;
        for (auto pos : wall) if (!game->w()->isWalkableGnome(pos)) ++built;
        std::printf("Wall stress only: built %d of %d, beds %d, living %d\n", built,int(wall.size()),dorm->numBeds(),int(game->gm()->gnomes().size()));
        return GameState::tick == deadline && built >= 100 && dorm->numBeds()==10 && lost.isEmpty()
            && inv->itemCountWithInJob("Bread","Wheat") > 0;
    }
    QSet<unsigned int> endMissing = crew;
    for (const auto& g : game->gm()->gnomes()) endMissing.remove(g->id());
    lost.unite(endMissing);
    std::printf("Finish ticks %llu years %d originals %d lastFruit %d lastWine %d\n",quint64(GameState::tick-start),
        int(GameState::year)-year,int(crew.size()-lost.size()),lastFruit,lastWine);
    return GameState::tick == deadline && int(GameState::year) >= year+10 && lost.isEmpty();
}
