// Shelter regressions: recall must not starve settlers, and plans persist per colony.
#include <QPointer>
#include "colony_shelter.h"
#include "../../src/game/siege.h"
#include "colony_work_orders.h"
#include "item_limits.h"
#include "../../src/base/config.h"
#include "../../src/base/selection.h"
#include "../../src/game/stockpilemanager.h"
#include "../../src/game/stockpile.h"
#include "../../src/game/farm.h"
#include "../../src/game/farmingmanager.h"
#include "../../src/game/plant.h"
#include "../../src/game/world.h"
#include "../../src/game/job.h"
#include "../../src/game/jobmanager.h"
#include "../../src/game/workshop.h"
#include "../../src/game/workshopmanager.h"
#include "../../src/base/db.h"
#include "../../src/base/global.h"
#include "../../src/base/gamestate.h"
#include "../../src/base/io.h"
#include "../../src/base/io_data_root.h"
#include "../../src/base/util.h"
#include "../../src/game/game.h"
#include "../../src/game/gamemanager.h"
#include "../../src/game/anatomy.h"
#include "../../src/game/gnome.h"
#include "../../src/game/gnomemanager.h"
#include "../../src/game/inventory.h"
#include "../../src/game/newgamesettings.h"
#include "../../src/gui/eventconnector.h"
#include "../../src/gui/strings.h"

#include <QApplication>
#include <QDir>
#include <QEvent>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QTimer>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>

#ifndef KNOMIRA_ISOLATED_TEST_DATA_ROOT
#error Shelter test requires the isolated data root
#endif

static void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

static void advance(GameManager& manager, int ticks) {
    auto* game = manager.game();
    require(game, "No active game");
    manager.setPaused(false);
    // Drive the real loop directly without also delivering its timer.
    for (auto* timer : game->findChildren<QTimer*>(QString(), Qt::FindDirectChildrenOnly))
        timer->stop();
    const auto start = GameState::tick;
    for (int i = 0; i < ticks; ++i) {
        game->loop();
        if (i % 64 == 63) QCoreApplication::sendPostedEvents(nullptr, QEvent::MetaCall);
    }
    manager.setPaused(true);
    require(GameState::tick == start + ticks, "Simulation failed to advance every tick");
}

// One real raid against a walled dorm: warned, closed, besieged, abandoned, opened.
static void raidCycle(GameManager& manager, Room* dorm, Position corner) {
    auto* game = manager.game();
    const auto feed = [&]() {
        for (auto* g : game->gm()->gnomes()) { g->addNeed("Thirst", 60); g->addNeed("Hunger", 60); g->addNeed("Sleep", 60); }
    };
    // Two clear tiles around the dorm, then a ring of wall with one gap.
    const int x0 = corner.x - 3, y0 = corner.y - 3, x1 = corner.x + 5, y1 = corner.y + 5;
    const auto indoors = [&](Position p) { return p.z == corner.z && p.x > x0 && p.x < x1 && p.y > y0 && p.y < y1; };
    int away = 5;
    for (int i = 0; i < 200 && away; ++i) {
        feed();
        advance(manager, 60);
        away = 0;
        for (const auto& g : game->gm()->gnomes()) away += !indoors(g->getPos());
    }
    require(!away, "Settlers were not inside the test wall");
    Position gate;
    for (int y = y0; y <= y1; ++y) for (int x = x0; x <= x1; ++x) {
        if (x != x0 && x != x1 && y != y0 && y != y1) continue;
        const Position at(x, y, corner.z);
        if (!game->w()->isWalkableGnome(at)) continue;
        const bool side = (x == x0 || x == x1) != (y == y0 || y == y1);
        const Position out(x + (x == x1) - (x == x0), y + (y == y1) - (y == y0), corner.z);
        const Position in(x - (x == x1) + (x == x0), y - (y == y1) + (y == y0), corner.z);
        if (gate.isZero() && side && game->w()->isWalkableGnome(out) && game->w()->isWalkableGnome(in)) { gate = at; continue; }
        const auto block = game->inv()->createItem(corner, "Block", "Granite");
        require(game->w()->construct("BlockWall", at, 0, {block}, corner), "Test wall failed");
    }
    require(!gate.isZero(), "No gap for a gate");
    for (int i = 0; i < 4; ++i) game->inv()->createItem(corner, "Block", "Granite");
    GameState::alarm = 0;
    GameState::alarmRoomID = 0;
    advance(manager, 60);

    // A bush lets walkers through but takes no wall. Marking the gate has it removed.
    game->w()->addPlant(Plant(gate, "Strawberry", true, game));
    require(game->w()->isWalkableGnome(gate) && game->w()->plants().contains(gate.toInt()), "The bush blocks the gate");
    Global::sel->setAction("BuildWall");
    Global::sel->setItemID("BlockWall");
    Global::sel->setMaterials({"Granite"});
    Global::sel->updateSelection(gate, false, false);
    const bool refused = Global::sel->getSelection().isEmpty() || !Global::sel->getSelection().first().second;
    Global::sel->clear();
    require(refused, "A wall can be ordered on a bush");

    ColonyShelter shelter;
    shelter.toggleGate(game, gate);
    {
        // A stockpile laid over the gate later gives the tile back, with whatever lies on it. Anything else is reported.
        game->spm()->addStockpile(gate, {{gate, true}});
        require(game->spm()->getStockpileAtPos(gate), "No stockpile on the gate");
        for (int i = 0; i < 3; ++i) game->inv()->createItem(gate, "RawWood", "Pine");
        shelter.clearGates(game);
        require(!game->spm()->getStockpileAtPos(gate) && !(game->w()->getTile(gate).flags & TileFlag::TF_STOCKPILE) && shelter.obstructed.isEmpty() && shelter.status.startsWith("Took the gate"), "A stockpile lies on the gate");
        game->w()->setTileFlag(gate, TileFlag::TF_GROVE);
        shelter.clearGates(game);
        require(shelter.obstructed.size() == 1 && shelter.status.contains("cannot be closed"), "A blocked gate is not reported");
        game->w()->clearTileFlag(gate, TileFlag::TF_GROVE);
        shelter.clearGates(game);
        require(shelter.obstructed.isEmpty(), "The gate is still reported");
    }
    for (int i = 0; i < 100 && game->w()->plants().contains(gate.toInt()); ++i) { feed(); advance(manager, 60); }
    require(!game->w()->plants().contains(gate.toInt()), "The bush in the gate was not removed");
    require(shelter.gates.size() == 1 && shelter.check(game).isEmpty(), "Walled dorm is not a valid shelter");
    require(shelter.opening(game).isZero(), "A sealed wall reports an opening");
    ColonyShelter unsure;
    unsure.gates = {Position(1, 1, corner.z)};
    std::printf("Gap %s reported at %s\n", qPrintable(gate.toString()), qPrintable(unsure.opening(game).toString()));
    std::fflush(stdout);
    require(unsure.opening(game) == gate && unsure.check(game).contains(QString("%1 %2").arg(gate.x).arg(gate.y)),
            "The gap in the wall is reported in the wrong place");
    shelter.toggleAutomatic();

    GameState::peaceful = false;
    NeighborKingdom goblins;
    goblins.type = KingdomType::GOBLIN;
    goblins.distance = 14;
    game->em()->addRaidEvent(goblins);
    const auto start = quint64(GameState::tick), arrival = game->em()->nextRaid();
    require(arrival == start + 14 * 600, "Raid was not scheduled");

    quint64 warned = 0, closed = 0, gone = 0, opened = 0;
    int most = 0;
    while (GameState::tick < arrival + 5 * 14400 && !opened) {
        feed();
        advance(manager, 60);
        shelter.update(game);
        const auto now = quint64(GameState::tick);
        if (!shelter.warning.isEmpty() && !warned) warned = now;
        if (shelter.phase == ColonyShelter::Phase::Closed && !closed) closed = now;
        most = qMax(most, shelter.raiders);
        if (now > arrival && !shelter.raiders && !gone) gone = now;
        if (gone && shelter.phase == ColonyShelter::Phase::Open) opened = now;
        require(game->gm()->gnomes().size() == 5, "The raid reached the settlers");
    }
    std::fflush(stdout);
    std::printf("Raid: warned %lld closed %lld before arrival, %d raiders, gone %lld opened %lld after\n",
                qint64(arrival - warned), qint64(arrival - closed), most, qint64(gone - arrival), qint64(opened - arrival));
    std::fflush(stdout);
    std::fflush(stdout);
    require(warned && arrival - warned > 11 * 600 && arrival - warned <= 12 * 600, "Raid warning came at the wrong time");
    require(closed && closed < arrival, "Gates were not closed before the raid");
    require(!shelter.admissions, "A gate builder was shut outside");
    require(most == int(GameState::year) + 1, "Raiders did not arrive");
    require(gone >= arrival + 14400 && gone < arrival + 3 * 14400, "Raiders did not leave");
    require(opened && game->w()->isWalkableGnome(gate), "Gates did not open again");
    require(game->cm()->count("Goblin") == 0, "Raiders are still counted");

    // A gap that appears later is found and closed for the next raid like any other gate.
    Position gap;
    for (int x = x0 + 1; x < x1 && gap.isZero(); ++x) {
        const Position at(x, y1, corner.z);
        if (at != gate && !game->w()->isWalkableGnome(at) && game->w()->isWalkableGnome(at.northOf()) &&
            game->w()->isWalkableGnome(at.southOf())) gap = at;
    }
    require(!gap.isZero() && game->w()->deconstruct(gap, corner, true) && game->w()->isWalkableGnome(gap), "Test gap failed");
    for (int i = 0; i < 12; ++i) { feed(); advance(manager, 60); shelter.update(game); }
    require(shelter.gates.size() == 2 && shelter.gates.contains(gap), "A new gap in the wall was not found");

    // Open during a raid is the player's choice. Close straight after must not leave an opening order behind.
    game->em()->addRaidEvent(goblins);
    for (int i = 0; i < 200 && shelter.phase != ColonyShelter::Phase::Closed; ++i) { feed(); advance(manager, 60); shelter.update(game); }
    require(shelter.phase == ColonyShelter::Phase::Closed, "Second raid did not close the gates");
    shelter.toggle(game);
    advance(manager, 1);
    shelter.update(game);
    require(shelter.phase != ColonyShelter::Phase::Recall && shelter.held, "Automatic closing overrode the player");
    shelter.toggle(game);
    for (int i = 0; i < 60; ++i) { feed(); advance(manager, 60); shelter.update(game); }
    require(shelter.phase == ColonyShelter::Phase::Closed && !game->w()->isWalkableGnome(gate) &&
            !game->w()->isWalkableGnome(gap) && game->jm()->getJobAtPos(gate).isNull(), "A withdrawn opening order was still carried out");
    GameState::peaceful = true;

    // Raiders who wait long enough break a gate down. The gate goes first, although the walls are of the same stone.
    for (auto* one : game->cm()->monsters()) one->destroy();
    for (int i = 0; i < 20; ++i) { feed(); advance(manager, 60); }
    require(game->w()->deconstruct(gate, corner, true), "Could not take the gate down");
    const auto plank = game->inv()->createItem(corner, "Plank", "Pine");
    require(game->w()->construct("PlankWall", gate, 0, {plank}, corner) && Siege::toughness(gate, game) == Siege::Wood && Siege::toughness(gap, game) == Siege::Stone, "No wooden gate");
    shelter.save();
    Position out;
    for (const auto& at : {gate.northOf(), gate.eastOf(), gate.southOf(), gate.westOf()}) if (!indoors(at) && game->w()->isWalkableGnome(at)) out = at;
    require(!out.isZero(), "Nothing before the gate");
    QList<unsigned int> band;
    for (int i = 0; i < 3; ++i) {
        band << game->cm()->addCreature(CreatureType::MONSTER, "Goblin", out, Gender::MALE, true, false, 1);
        game->cm()->monster(band.last())->setRaider();
    }
    auto* siege = game->siege();
    const auto came = quint64(GameState::tick);
    quint64 begun = 0, halfway = 0, fallen = 0;
    while (!siege->takeNews().isEmpty()) {}
    QStringList told;
    while (GameState::tick < came + 14400 && !fallen) {
        feed();
        advance(manager, 20);
        for (auto one = siege->takeNews(); !one.isEmpty(); one = siege->takeNews()) told << one;
        if (!begun && siege->battering()) { begun = GameState::tick; require(siege->target() == gate, "They break the wrong wall"); }
        if (!halfway && siege->strength(gate) <= 50) {
            halfway = GameState::tick;
            const auto state = siege->serialize();
            siege->load(state);
            require(siege->serialize() == state && siege->target() == gate, "The damage is not saved");
        }
        if (game->w()->isWalkableGnome(gate)) fallen = GameState::tick;
    }
    std::printf("Siege: begun after %lld, half %lld, fallen %lld\n", qint64(begun - came), qint64(halfway - came), qint64(fallen - came));
    for (const auto& one : told) std::puts(qPrintable(one));
    std::fflush(stdout);
    require(begun >= came + Siege::Parley * 600 && halfway > begun && fallen > halfway, "The gate did not fall in its time");
    require(told.size() == 3 && told.last().contains("fallen") && siege->breached(), "Nobody was told");
    for (int i = 0; i < 60; ++i) { shelter.update(game); advance(manager, 1); }
    require(shelter.status.contains("broken in") && game->jm()->getJobAtPos(gate).isNull(), "A wall is ordered among raiders");
    // What was only damaged is mended when they are gone.
    for (auto id : band) if (auto* one = game->cm()->monster(id)) one->destroy();
    auto state = siege->serialize();
    state["Damage"] = QVariantList{QVariant(QVariantList{gap.toInt(), 1500})};
    siege->load(state);
    const int worn = siege->strength(gap);
    for (int i = 0; i < 90; ++i) { feed(); advance(manager, 60); }
    require(worn < 100 && siege->strength(gap) == 100 && !siege->breached(), "The wall was not mended");
    // The broken gate closes again like any other, also with somebody in it who wants to go out.
    require(shelter.phase != ColonyShelter::Phase::Recall, "Called home twice");
    auto* idler = game->gm()->gnomes().first();
    bool stood = false;
    // The nearest block lies outside, where nobody can fetch it now.
    const auto lost = game->inv()->createItem(out, "Block", "Granite");
    for (int i = 0; i < 100 && game->w()->isWalkableGnome(gate); ++i) {
        if (i < 3) { idler->forceMove(gate); stood = true; }
        shelter.nextCheck = 0;
        shelter.update(game);
        // The one who builds the wall or brings its block may stand there.
        const bool builder = ColonyShelter::builds(game, game->jm()->getJobAtPos(gate), idler->id());
        if (builder && idler->getPos() == gate) std::puts("The builder stands in the gate");
        if (shelter.phase == ColonyShelter::Phase::Closing) require(builder || idler->getPos() != gate, "Somebody stands in the closing gate");
        feed(); advance(manager, 60);
    }
    require(stood, "The gate was closed already");
    require(!game->w()->isWalkableGnome(gate), "The broken gate does not close again");
    require(game->inv()->itemExists(lost) && game->inv()->getItemPos(lost) == out, "The gate was closed with a block from outside");
}

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    qputenv("ALSOFT_DRIVERS", "null");
    QApplication app(argc, argv);
    const QString content = qEnvironmentVariable("KNOMIRA_TEST_CONTENT_DIR");
    if (qEnvironmentVariableIntValue("KNOMIRA_RUN_SHELTER") != 1 || content.isEmpty()) {
        qInfo("SKIP: set KNOMIRA_RUN_SHELTER=1 and authorized KNOMIRA_TEST_CONTENT_DIR");
        return 77;
    }
    try {
        require(QDir::isAbsolutePath(content) && QFileInfo::exists(content + "/tilesheet/default.png"),
                "Invalid authorized content directory");
        QTemporaryDir root;
        require(root.isValid(), "Could not allocate temporary root");
        QFile marker(root.filePath(".knomira-isolated-test-root"));
        require(marker.open(QIODevice::WriteOnly) && marker.write("shelter\n") > 0,
                "Could not mark temporary root");
        marker.close();
        const QString canonical = QDir(root.path()).canonicalPath();
        qputenv("KNOMIRA_TEST_DATA_ROOT", canonical.toLocal8Bit());
        require(Knomira::DataPaths::validateIsolatedTestRoot(canonical) == canonical &&
                IO::getDataFolder() == canonical, "Unsafe data root");
        Config config;
        require(config.valid(), "Config initialization failed");
        Global::cfg = &config;
        require(DB::init(), "Database initialization failed");
        DB::initStructs();
        require(Strings::gi().init(), "Strings initialization failed");
        config.set("dataPath", content);
        config.set("CurrentVersion", "0.9.0.0");
        GameManager manager;
        auto* connector = manager.eventConnector();
        QObject::connect(connector, &EventConnector::signalHeartbeat,
                         connector, &EventConnector::onHeartbeatResponse);
        auto* settings = Global::newGameSettings;
        settings->setSeed("120531");
        settings->setKingdomName("Shelter");
        settings->setWorldSize(64);
        settings->setZLevels(130);
        settings->setGround(100);
        settings->setNumGnomes(5);
        settings->setPeaceful(true);
        settings->setOceanSize(0);
        settings->setRivers(0);
        std::srand(120531);
        connector->onStartNewGame();
        auto* game = manager.game();
        require(game && game->gm()->gnomes().size() == 5, "Could not start test colony");

        auto* rooms = game->rm();
        const Position spawn = game->gm()->gnomes().first()->getPos();
        ColonyShelter shelter;
        shelter.toggle(game);
        require(!shelter.active() && shelter.status.startsWith("Mark a gate"), "Shelter started without gates");

        // A small dorm is the meeting place.
        Global::sel->setAction("CreateDorm");
        Position corner;
        int best = 1000000;
        for (int y = 3; y < 58; ++y) for (int x = 3; x < 58; ++x) {
            Position at(x, y, spawn.z);
            bool clear = at.distSquare(spawn) < best;
            for (int n = 0; n < 9 && clear; ++n) {
                Position tile(x + n % 3, y + n / 3, spawn.z);
                Global::sel->updateSelection(tile, false, false);
                const auto& tiles = Global::sel->getSelection();
                clear = !tiles.isEmpty() && tiles.first().second && game->w()->isWalkableGnome(tile);
            }
            if (clear) { corner = at; best = at.distSquare(spawn); }
        }
        require(!corner.isZero(), "No dorm space");
        Global::sel->updateSelection(corner, false, false);
        Global::sel->leftClick(corner, false, false);
        Position end(corner.x + 2, corner.y + 2, corner.z);
        Global::sel->updateSelection(end, false, false);
        require(Global::sel->leftClick(end, false, false), "Dorm failed");
        Global::sel->clear();
        auto* dorm = rooms->getRoomAtPos(corner);
        require(dorm, "Dorm missing");
        Position gate;
        for (int x = 3; x < 58 && gate.isZero(); ++x) {
            Position at(x, corner.y, corner.z);
            if (game->w()->isWalkableGnome(at) && !rooms->getRoomAtPos(at)) gate = at;
        }
        shelter.toggleGate(game, corner);
        require(shelter.gates.isEmpty(), "A dorm tile was accepted as a gate");
        shelter.toggleGate(game, gate);
        require(shelter.gates.size() == 1, "Gate was not marked");
        shelter.toggle(game);
        require(!shelter.active() && !GameState::alarm && shelter.status.startsWith("There are other openings") && shelter.opening(game).isZero(),
                "Shelter started inside an open wall");

        // Hold everyone under recall for more than three days, long enough to die of thirst.
        GameState::alarm = 2;
        GameState::alarmRoomID = dorm->id();
        advance(manager, 1200);
        int home = 0;
        for (const auto& g : game->gm()->gnomes()) if (rooms->getRoomAtPos(g->getPos()) == dorm) ++home;
        std::printf("Recall: %d of 5 in the dorm after 1200 ticks\n", home);
        require(home >= 3, "Recall did not bring settlers home");
        for (auto* g : game->gm()->gnomes()) { g->addNeed("Thirst", 20); g->addNeed("Hunger", 20); }
        for (int i = 0; i < 100; ++i) advance(manager, 500);
        int thirst = 1000, hunger = 1000;
        for (const auto& g : game->gm()->gnomes()) { thirst = qMin(thirst, g->need("Thirst")); hunger = qMin(hunger, g->need("Hunger")); }
        std::printf("After 50000 ticks under recall: living %d thirst %d hunger %d\n",
                    int(game->gm()->gnomes().size()), thirst, hunger);
        require(game->gm()->gnomes().size() == 5 && thirst > -20 && hunger > -20, "Recall starved the settlers");

        raidCycle(manager, dorm, corner);
        shelter.save();

        // Plans are stored with the colony. A new colony starts clean.
        ItemLimits limits;
        limits.selected = "Plank";
        for (int i = 0; i < 12; ++i) limits.adjust(1);
        ColonyWorkOrders orders;
        orders.toggle();
        orders.adjust(game, true, 1);
        shelter.toggleAutomatic();
        QVariantMap saved;
        GameState::serialize(saved);
        GameState::colonyPlan.clear();
        GameState::load(saved);
        ColonyShelter shelter2; ItemLimits limits2; ColonyWorkOrders orders2;
        shelter2.restore(); limits2.restore(); orders2.restore();
        require(shelter2.gates == shelter.gates && shelter2.automatic && limits2.minimums == limits.minimums && limits2.minimums.value("Plank") == 30 &&
                orders2.enabled && orders2.needs.foodSetting == orders.needs.foodSetting &&
                orders2.needs.drinkSetting == ColonyNeeds::Automatic, "Plans were not restored");
        require(!GameState::alarm, "Loaded into an alarm that nothing can end");
        saved.remove("colonyPlan");
        GameState::load(saved);
        shelter2.restore(); limits2.restore(); orders2.restore();
        require(shelter2.gates.isEmpty() && !shelter2.automatic && limits2.minimums.isEmpty() && !orders2.enabled, "Older save gained plans");
        connector->onEndGame();
        GameState::alarm = 2;
        GameState::init();
        require(!GameState::alarm && GameState::colonyPlan.isEmpty(), "A new colony inherited the recall");
        Global::cfg = nullptr;
        qunsetenv("KNOMIRA_TEST_DATA_ROOT");
        std::puts("PASS: shelter regressions.");
        return 0;
    } catch (const std::exception& error) {
        std::fprintf(stderr, "Shelter: %s\n", error.what());
        std::fflush(stderr);
        std::_Exit(1);
    }
}
