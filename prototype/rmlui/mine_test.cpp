// Hauling: how long a colony takes to store scattered goods, and that nothing is lost on the way.
#include <QPointer>
#include "embark_world.h"
#include "../../src/base/config.h"
#include "../../src/base/selection.h"
#include "../../src/game/stockpilemanager.h"
#include "../../src/game/stockpile.h"
#include "../../src/game/farm.h"
#include "../../src/game/farmingmanager.h"
#include "item_limits.h"
#include "mine_manager.h"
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
#include "stockpile_defaults.h"
#include "work_priorities.h"
#include "../../src/game/medicine.h"
#include "../../src/game/combat.h"
#include "../../src/game/creaturemanager.h"
#include "../../src/game/animal.h"
#include "../../src/game/monster.h"
#include "../../src/game/packs.h"
#include "../../src/game/room.h"
#include "../../src/game/roommanager.h"
#include "../../src/game/game.h"
#include "../../src/game/gamemanager.h"
#include "../../src/game/anatomy.h"
#include "../../src/game/gnome.h"
#include "../../src/game/gnomemanager.h"
#include "../../src/game/inventory.h"
#include "item_limits.h"
#include "mine_manager.h"
#include "../../src/game/plant.h"
#include "../../src/game/workshop.h"
#include "../../src/game/workshopmanager.h"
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
#include <QElapsedTimer>
#include <algorithm>
#include <cmath>
#include <queue>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>

#ifndef KNOMIRA_ISOLATED_TEST_DATA_ROOT
#error Mine test requires the isolated data root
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

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    qputenv("ALSOFT_DRIVERS", "null");
    QApplication app(argc, argv);
    const QString content = qEnvironmentVariable("KNOMIRA_TEST_CONTENT_DIR");
    if (qEnvironmentVariableIntValue("KNOMIRA_RUN_MINES") != 1 || content.isEmpty()) {
        qInfo("SKIP: set KNOMIRA_RUN_MINES=1 and authorized KNOMIRA_TEST_CONTENT_DIR");
        return 77;
    }
    try {
        require(QDir::isAbsolutePath(content) && QFileInfo::exists(content + "/tilesheet/default.png"),
                "Invalid authorized content directory");
        QTemporaryDir root;
        require(root.isValid(), "Could not allocate temporary root");
        QFile marker(root.filePath(".knomira-isolated-test-root"));
        require(marker.open(QIODevice::WriteOnly) && marker.write("mines\n") > 0,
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
        configureEmbarkWorld(Global::newGameSettings, 4);
        Global::newGameSettings->setSeed("120531");
        Global::newGameSettings->setPeaceful(true);
        std::srand(120531);
        connector->onStartNewGame();
        auto* game = manager.game();
        require(game && game->gm()->gnomes().size() == 4, "Could not start test colony");
        auto* world = game->w();
        auto* inv = game->inv();
        const auto feed = [&] { for (auto* g : game->gm()->gnomes()) for (auto need : {"Thirst", "Hunger", "Sleep"}) g->addNeed(need, 90); };
        const auto run = [&](int ticks) { for (int i = 0; i < ticks; i += 20) { feed(); advance(manager, 20); } };
        const auto kind = [&](const Position& at) { return MineManager::type(world->getTile(at).wallMaterial); };

        // A cave in rock of one kind. Everyone works down there.
        Position corner;
        const int size = 16;
        for (int z = 97; z > 40 && corner.isZero(); --z) for (int y = 4; y < 34 && corner.isZero(); y += 5) for (int x = 4; x < 34 && corner.isZero(); x += 5) {
            bool ok = true;
            for (int dy = 0; dy < size + 8 && ok; ++dy) for (int dx = 0; dx < size && ok; ++dx) {
                const Position at(x + dx, y + dy, z);
                const auto& tile = world->getTile(at);
                ok = kind(at) == "Stone" && MineManager::type(tile.floorMaterial) == "Stone" && (tile.wallType & WallType::WT_SOLIDWALL) && !world->fluidLevel(at);
            }
            if (ok) corner = Position(x, y, z);
        }
        require(!corner.isZero(), "No solid rock");
        for (int y = 0; y < size; ++y) for (int x = 0; x < size; ++x) { Position at(corner.x + x, corner.y + y, corner.z), from = at; world->mineWall(at, from); }
        const Position middle(corner.x + 6, corner.y + 6, corner.z);
        for (auto* gnome : game->gm()->gnomes()) { gnome->forceMove(Position(corner.x + 14, corner.y + 2, corner.z)); gnome->setSkillPrios({"Hauling", "Construction", "Masonry", "Stonecarving", "Mining"}); }
        const auto stoneHere = DBH::materialSID(world->getTile(middle).floorMaterial);
        std::printf("Mine cave at %s in %s, pickaxe %d, needs %d\n", qPrintable(corner.toString()), qPrintable(stoneHere), MineManager::pick(game), Global::util->requiredToolLevelByFloorMaterial(middle));

        // Where a quarry can stand.
        const auto bed = [&](const Position& at, int turn = 0) { return Workshop::stoneBed("Quarry", at, turn, game); };
        require(bed(middle) == stoneHere && bed(middle, 1) == stoneHere, "Good rock was refused");
        const auto surface = ColonyShelter::base(game);
        Q_UNUSED(surface);
        {
            auto& tile = world->getTile(Position(middle.x + 2, middle.y + 2, middle.z));
            const auto was = tile;
            tile.floorMaterial = DBH::materialUID("Dirt");
            require(bed(middle).isEmpty(), "Soil under a quarry");
            tile.floorMaterial = DBH::materialUID(stoneHere == "Marble" ? "Granite" : "Marble");
            require(bed(middle).isEmpty(), "Two kinds of stone under a quarry");
            tile = was;
            tile.floorType = FloorType(FloorType::FT_SOLIDFLOOR | FloorType::FT_CONSTRUCTION);
            require(bed(middle).isEmpty(), "A laid floor under a quarry");
            tile = was;
        }
        const auto choose = [&](Position at) {
            Global::sel->setAction("BuildWorkshop");
            Global::sel->setItemID("Quarry");
            Global::sel->setMaterials({"any", "any"});
            Global::sel->updateSelection(at, false, false);
            const auto& tiles = Global::sel->getSelection();
            return !tiles.isEmpty() && tiles.first().second;
        };
        require(!choose(Position(corner.x + 2, corner.y + 2, corner.z)), "A quarry reaches into the wall");
        require(choose(middle), "The quarry cannot be placed");
        Position at = middle;
        Global::sel->leftClick(at, false, false);
        Global::sel->clear();
        const Position shelf(corner.x + 14, corner.y + 1, corner.z);
        for (int i = 0; i < 10; ++i) inv->createItem(shelf, "RawStone", "Granite");
        for (int i = 0; i < 8; ++i) inv->createItem(shelf, "Plank", "Pine");
        // Whatever the rock, someone can break it.
        inv->createItem(shelf, "Pickaxe", QList<unsigned int>{inv->createItem(shelf, "PickaxeBase", "Steel"), inv->createItem(shelf, "PickaxeHead", "Steel")});
        for (auto id : inv->getClosestItems(shelf, false, QString("Pickaxe"), QString("any"), 10)) std::printf("Mine pickaxe of %s\n", qPrintable(inv->materialSID(id)));
        const auto started = GameState::tick;
        for (int i = 0; i < 300 && !game->wsm()->workshopAt(middle); ++i) run(100);
        auto* quarry = game->wsm()->workshopAt(middle);
        require(quarry && quarry->isQuarry() && quarry->bed() == stoneHere, "The quarry was not built");
        std::printf("Mine quarry built after %llu ticks\n", (unsigned long long)(GameState::tick - started));

        const auto stone = [&] { return int(inv->itemCountWithInJob("RawStone", stoneHere)); };
        const auto working = [&] { int n = 0; for (const auto& job : game->jm()->allJobs()) n += job->type() == "Quarry"; return n; };
        for (auto* gnome : game->gm()->gnomes()) gnome->setSkillPrios({});
        game->gm()->gnomes().first()->setSkillPrios({"Mining"});
        for (auto id : inv->getClosestItems(shelf, false, QString("RawStone"), QString("any"), 1000)) inv->destroyObject(id);

        // How much one settler gets in a day, and that he stops at the limit.
        quarry->setKeep(15);
        run(14400);
        const int perDay = stone();
        std::printf("Mine quarry: %d stone in the first day\n", perDay);
        require(perDay >= Workshop::QuarryPerDay && perDay <= 15, "Unexpected quarry output");
        run(28800);
        std::printf("Mine quarry: %d stone at a limit of 15\n", stone());
        require(stone() == 15 && !working(), "The quarry did not stop at its limit");
        // Asked only for idle hands, the job waits below all others until stone is needed.
        quarry->ask(true);
        advance(manager, 3);
        require(quarry->currentJob() && quarry->currentJob()->priority() == Job::Spare, "Stone for the market goes before other work");
        quarry->ask();
        advance(manager, 3);
        require(quarry->currentJob() && quarry->currentJob()->priority() == 0, "Stone that is needed waits for idle hands");
        run(3000);
        require(stone() > 15 && stone() <= 21, "The quarry does not work when asked");
        GameState::colonyPlan.insert("MiningReserve", QVariantList{});

        // Saved in the middle of the work.
        run(400);
        require(working() == 1, "Nobody works in the quarry");
        connector->onSaveGame();
        QString folder = canonical + "/save";
        for (int level = 0; level < 2; ++level) {
            const auto entries = QDir(folder).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Time);
            require(!entries.isEmpty(), "No save was written");
            folder += "/" + entries.first();
        }
        const int kept = stone();
        connector->onEndGame();
        connector->onLoadGame(folder);
        game = manager.game();
        require(game, "Could not load the save");
        world = game->w(); inv = game->inv();
        quarry = game->wsm()->workshopAt(middle);
        require(quarry && quarry->bed() == stoneHere && quarry->keep() == 15 && quarry->quarryWanted(), "The quarry forgot something");
        run(4000);
        require(stone() > kept && working() <= 1, "The quarry does not go on after loading");

        // Full output: 20 stones that nobody carries away.
        run(14400);
        std::printf("Mine quarry: %d stone on its output tile\n", stone());

        // Reserves. Without one, nothing is dug.
        const auto digging = [&] { QList<Position> out; for (const auto& job : game->jm()->allJobs()) if (job->type() == "Mine") out.append(job->pos()); return out; };
        MineManager mines;
        QString detail;
        require(!mines.supply(game, "RawOre", 5, detail) && digging().isEmpty() && detail.contains("Mark a mining reserve"), "Dug without a reserve");
        require(mines.supply(game, "RawStone", 5, detail) && digging().isEmpty() && detail.contains("quarry"), "The quarry was not asked first");
        QList<Position> tiles;
        for (int y = 0; y < 4; ++y) for (int x = 2; x < 12; ++x) tiles.append(Position(corner.x + x, corner.y + size + y, corner.z));
        mines.addZone(tiles);
        require(mines.zone.size() == 40, "The reserve is not complete");
        MineManager again;
        again.restore();
        require(again.zone == mines.zone, "The reserve is not saved");

        // A quarter of it would open the walled-in ground to the outside, one tile holds up a stockpile, one is beside a gate.
        for (int y = 0; y < size; ++y) for (int x = 0; x < size; ++x) mines.home.insert(Position(corner.x + x, corner.y + y, corner.z).toInt());
        const Position hole(corner.x + 4, corner.y + size + 1, corner.z);
        { Position place = hole, from = hole; world->mineWall(place, from); }
        mines.gates = {Position(corner.x + 9, corner.y + size - 1, corner.z)};
        mines.danger = true;
        require(mines.supply(game, "RawStone", 30, detail) && digging().isEmpty(), "Went mining during a raid");
        mines.danger = false;
        require(mines.supply(game, "RawStone", Workshop::QuarryPerDay + 30, detail) && !digging().isEmpty(), "The reserve was not used");
        for (const auto& dug : digging()) {
            require(mines.zone.contains(dug.toInt()), "Mined outside of the reserve");
            require(abs(dug.x - hole.x) > 1 && abs(dug.x - mines.gates.first().x) > 2, "Mined through the wall of the shelter");
        }
        require(digging().size() <= MineManager::MaxOpen, "Too many tiles at once");
        const int first = digging().size();
        mines.supply(game, "RawStone", Workshop::QuarryPerDay + 1, detail);
        require(digging().size() == first, "Orders pile up");
        for (const auto& dug : digging()) game->jm()->cancelJob(dug);
        mines.home.clear();
        mines.gates.clear();

        // The amount that is missing, no more.
        const auto walls = [&] { int n = 0; for (auto id : mines.zone) n += bool(world->getTile(Position(id)).wallType); return n; };
        const int full = walls(), before = stone();
        for (auto* gnome : game->gm()->gnomes()) gnome->setSkillPrios({"Mining"});
        for (int i = 0; i < 400 && stone() < before + 12; ++i) { mines.supply(game, "RawStone", Workshop::QuarryPerDay + before + 12 - stone(), detail); run(120); }
        for (int i = 0; i < 60 && !digging().isEmpty(); ++i) run(100);
        std::printf("Mine reserve: %d of %d tiles dug for 12 stone\n", full - walls(), full);
        require(full - walls() >= 5 && full - walls() <= 14, "Not the right number of tiles");

        // A vein in sight goes first. One nobody can see is found by digging on.
        for (auto id : mines.zone) world->getTile(Position(id)).embeddedMaterial = 0;
        const Position vein(corner.x + 6, corner.y + size + 3, corner.z);
        world->getTile(vein).embeddedMaterial = DBH::materialUID("Iron");
        for (int i = 0; i < 600 && !inv->itemCountWithInJob("RawOre", "Iron"); ++i) { mines.supply(game, "RawOre", 1, detail); require(digging().size() <= MineManager::Prospect, "Digs too much for ore"); run(120); }
        require(inv->itemCountWithInJob("RawOre", "Iron") == 1, "The vein was not found");
        for (int i = 0; i < 60 && !digging().isEmpty(); ++i) run(100);

        // As an item limit, through the workshops that need it.
        GatherManager gather;
        gather.mines = &mines;
        require(ItemLimits().choices(game).contains("RawStone"), "Stone cannot be limited");
        ItemLimits limits;
        limits.minimums["RawOre"] = 500;
        for (int i = 0; i < 400 && walls(); ++i) { limits.nextCheck = 0; limits.update(game, gather); run(120); }
        limits.nextCheck = 0;
        limits.update(game, gather);
        std::printf("Mine limit: %s\n", qPrintable(limits.notes.value("RawOre")));
        require(!walls() && limits.notes.value("RawOre").contains("nothing is left"), "The empty reserve is not reported");
        mines.clearZone();
        require(mines.zone.isEmpty(), "The reserve is still there");

        // Taking it apart returns its parts and leaves the rock.
        Global::sel->setAction("Deconstruct");
        Position spot = middle;
        game->jm()->addJob("Deconstruct", spot, 0);
        Global::sel->clear();
        for (auto* gnome : game->gm()->gnomes()) gnome->setSkillPrios({"Construction", "Hauling", "Masonry", "Carpentry", "Woodcarving"});
        for (int i = 0; i < 200 && game->wsm()->workshopAt(middle); ++i) run(100);
        require(!game->wsm()->workshopAt(middle), "The quarry cannot be taken apart");
        run(200);
        std::printf("Mine taken apart: %d planks back\n", int(inv->itemCount("Plank", "Pine")));
        require(bed(middle) == stoneHere && !working(), "The ground is spoiled");
        Global::cfg = nullptr;
        qunsetenv("KNOMIRA_TEST_DATA_ROOT");
        std::puts("PASS: quarry and mining reserves.");
        return 0;
    } catch (const std::exception& error) {
        std::fflush(stdout);
        std::fprintf(stderr, "Mine: %s\n", error.what());
        std::fflush(stderr);
        std::_Exit(1);
    }
}
