// PLAY-01E: opt-in real colony, timer/heartbeat, pending order and save roundtrip.
// Supply authorized tilesheets via KNOMIRA_TEST_CONTENT_DIR. Never uses player saves.
#include "../../src/base/config.h"
#include "../../src/base/db.h"
#include "../../src/base/gamestate.h"
#include "../../src/base/global.h"
#include "../../src/base/io.h"
#include "../../src/base/io_data_root.h"
#include "../../src/base/selection.h"
#include "../../src/base/util.h"
#include "../../src/game/game.h"
#include "../../src/game/stockpilemanager.h"
#include "../../src/game/farmingmanager.h"
#include "../../src/game/roommanager.h"
#include "../../src/game/gamemanager.h"
#include "../../src/game/gnomemanager.h"
#include "../../src/game/gnome.h"
#include "../../src/game/creaturemanager.h"
#include "../../src/game/inventory.h"
#include "../../src/game/job.h"
#include "../../src/game/jobmanager.h"
#include "../../src/game/militarymanager.h"
#include "../../src/game/newgamesettings.h"
#include "../../src/game/plant.h"
#include "../../src/game/pasture.h"
#include "../../src/game/workshop.h"
#include "../../src/game/workshopmanager.h"
#include "pasture_choices.h"
#include "../../src/game/world.h"
#include "../../src/gui/eventconnector.h"
#include "../../src/gui/strings.h"

#include <QApplication>
#include <QCryptographicHash>
#include <QDebug>
#include <QDirIterator>
#include <QEventLoop>
#include <QFile>
#include <QTemporaryDir>
#include <QTimer>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <algorithm>

#ifndef KNOMIRA_ISOLATED_TEST_DATA_ROOT
#error Colony tests require the guarded temporary data root
#endif

static void require(bool condition, const char* message)
{
    if (!condition) {
        std::fprintf(stderr, "Colony regression: %s\n", message);
        std::fflush(stderr);
        std::_Exit(1);
    }
}

static QMap<QString, QByteArray> saveHashes(const QString& path)
{
    require(QDir(path).canonicalPath().startsWith(IO::getDataFolder() + "/save/"),
            "save inspection escaped the test root");
    QMap<QString, QByteArray> result;
    QDirIterator files(path, QDir::Files, QDirIterator::Subdirectories);
    while (files.hasNext()) {
        QFile file(files.next());
        require(file.open(QIODevice::ReadOnly), "could not hash saved file");
        result.insert(QDir(path).relativeFilePath(file.fileName()),
                      QCryptographicHash::hash(file.readAll(), QCryptographicHash::Sha256));
    }
    require(result.size() >= 20, "save did not contain the original game collections");
    return result;
}

static void advanceTicks(GameManager& manager, quint64 ticks)
{
    const quint64 target = GameState::tick + ticks;
    QEventLoop loop;
    QTimer timeout;
    timeout.setSingleShot(true);
    QObject::connect(&timeout, &QTimer::timeout, &loop,
                     [] { require(false, "real simulation timer did not progress"); });
    QObject::connect(manager.eventConnector(), &EventConnector::signalHeartbeat, &loop, [&](int) {
        if (GameState::tick >= target) {
            manager.eventConnector()->onSetPause(true);
            loop.quit();
        }
    });
    manager.eventConnector()->onSetPause(false);
    timeout.start(60000);
    loop.exec();
    require(GameState::tick == target && manager.paused(), "unexpected tick/pause state");
}

// Exercise the real plant tick at its database growth rate. The clock inputs
// are supplied here so this does not require days of wall-clock simulation.
static void verifySeasonalWheat(Game* game, Position tile)
{
    const auto oldSeason = GameState::seasonString;
    const bool oldDaylight = GameState::daylight;
    require(game->w()->hasSunlight(tile), "seasonal wheat tile lacks sunlight");
    require(!game->w()->plants().contains(tile.toInt()), "seasonal wheat tile is occupied");
    GameState::seasonString = "Spring";
    GameState::daylight = false;
    game->w()->addPlant(Plant(tile, "Wheat", false, game));
    auto& wheat = game->w()->plants()[tile.toInt()];
    const auto initial = wheat.serialize().toMap();
    for (int i = 0; i < 1000; ++i) wheat.onTick(i, false, false);
    require(wheat.serialize().toMap().value("TTNS") == initial.value("TTNS"),
            "wheat grew without daylight");
    const int dayTicks = Global::util->ticksPerDay;
    for (int i = 0; i < 3 * dayTicks; ++i) {
        GameState::daylight = i % dayTicks < dayTicks / 2;
        wheat.onTick(i, i % dayTicks == 0, false);
    }
    require(wheat.serialize().toMap().value("State").toInt() > 0, "sunlit wheat did not grow");
    GameState::seasonString = "Winter";
    GameState::daylight = true;
    wheat.onTick(0, false, true);
    const auto winter = wheat.serialize().toMap();
    for (int i = 0; i < dayTicks; ++i) wheat.onTick(i, false, false);
    const auto frozen = wheat.serialize().toMap();
    require(!wheat.harvestable() && !wheat.growsThisSeason() && winter.value("State").toInt() == 0 &&
            frozen.value("State") == winter.value("State") && frozen.value("TTNS") == winter.value("TTNS"),
            "winter did not reset and stop wheat growth");
    GameState::seasonString = "Spring";
    wheat.onTick(0, false, true);
    for (int i = 0; i < 12 * dayTicks && !wheat.harvestable(); ++i) {
        GameState::daylight = i % dayTicks < dayTicks / 2;
        wheat.onTick(i, i % dayTicks == 0, false);
    }
    require(wheat.growsThisSeason() && wheat.harvestable(), "spring wheat did not reach harvest");
    game->w()->removePlant(tile);
    GameState::seasonString = oldSeason;
    GameState::daylight = oldDaylight;
}

static void verifySettlerNeedDecay(Gnome* settler)
{
    const auto disabled = Global::disabledNeedDecays;
    const float multiplier = Global::debugNeedDecayMultiplier;
    require(Global::needIDs.contains("Hunger") && Global::needIDs.contains("Thirst") &&
            Global::needDecays.value("Hunger") < 0 && Global::needDecays.value("Thirst") < 0,
            "settler hunger or thirst decay is missing");
    Global::disabledNeedDecays.remove("Hunger");
    Global::disabledNeedDecays.remove("Thirst");
    Global::debugNeedDecayMultiplier = 1.0f;
    settler->addNeed("Hunger", 80);
    settler->addNeed("Thirst", 80);
    for (int i = 0; i < 100; ++i) settler->evalNeeds(false, false, false, false);
    require(settler->need("Hunger") == 80 && settler->need("Thirst") == 80,
            "needs decayed without a minute change");
    for (int i = 0; i < 100; ++i) settler->evalNeeds(false, false, false, true);
    require(settler->need("Hunger") >= 76 && settler->need("Hunger") <= 78 &&
            settler->need("Thirst") >= 76 && settler->need("Thirst") <= 78,
            "minute changes did not decay hunger and thirst at the database rate");
    Global::disabledNeedDecays.insert("Hunger");
    Global::disabledNeedDecays.insert("Thirst");
    const int hunger = settler->need("Hunger"), thirst = settler->need("Thirst");
    for (int i = 0; i < 100; ++i) settler->evalNeeds(false, false, false, true);
    require(settler->need("Hunger") == hunger && settler->need("Thirst") == thirst,
            "disabled needs continued to decay");
    Global::disabledNeedDecays = disabled;
    Global::debugNeedDecayMultiplier = multiplier;
}

static void completeTreeOrder(GameManager& manager, unsigned int order, unsigned int tree)
{
    QEventLoop loop;
    QTimer timeout;
    timeout.setSingleShot(true);
    QObject::connect(&timeout, &QTimer::timeout, &loop,
                     [] { require(false, "settler did not complete the restored tree order in 60 seconds"); });
    const quint64 startTick = GameState::tick;
    QObject::connect(manager.eventConnector(), &EventConnector::signalHeartbeat, &loop, [&](int) {
        require(GameState::tick - startTick < 2000, "restored order exceeded 2000 simulation ticks");
        if (!manager.game()->jm()->allJobs().contains(order)) {
            manager.eventConnector()->onSetPause(true);
            loop.quit();
        }
    });
    manager.eventConnector()->onSetGameSpeed(GameSpeed::Fast);
    require(manager.gameSpeed() == GameSpeed::Fast, "real fast-speed command failed");
    manager.eventConnector()->onSetPause(false);
    timeout.start(60000);
    loop.exec();
    require(!manager.game()->w()->plants().contains(tree), "restored order disappeared without felling the tree");
}

int main(int argc, char** argv)
{
    qInstallMessageHandler([](QtMsgType type, const QMessageLogContext&, const QString& message) {
        std::fprintf(stderr, "%s\n", message.toLocal8Bit().constData());
        std::fflush(stderr);
        if (type == QtFatalMsg) std::_Exit(1);
    });
    std::set_terminate([] {
        try {
            if (std::current_exception()) std::rethrow_exception(std::current_exception());
        } catch (const std::exception& error) {
            std::fprintf(stderr, "Colony exception: %s\n", error.what());
        } catch (...) { std::fprintf(stderr, "Unknown colony exception\n"); }
        std::fflush(stderr);
        std::_Exit(1);
    });
    qputenv("QT_QPA_PLATFORM", "offscreen");
    qputenv("ALSOFT_DRIVERS", "null");
    QApplication app(argc, argv);
    const QString content = qEnvironmentVariable("KNOMIRA_TEST_CONTENT_DIR");
    if (content.isEmpty()) {
        qInfo("SKIP: set KNOMIRA_TEST_CONTENT_DIR to an authorized content directory with tilesheets");
        return 77;
    }
    require(QDir::isAbsolutePath(content) && QFileInfo::exists(content + "/tilesheet/default.png"),
            "explicit content directory is invalid");
    QTemporaryDir sandbox;
    require(sandbox.isValid(), "temporary root unavailable");
    QFile marker(sandbox.filePath(".knomira-isolated-test-root"));
    require(marker.open(QIODevice::WriteOnly) && marker.write("PLAY-01E\n") > 0, "root marker failed");
    marker.close();
    const QString root = QDir(sandbox.path()).canonicalPath();
    require(qputenv("KNOMIRA_TEST_DATA_ROOT", root.toLocal8Bit()) &&
            Knomira::DataPaths::validateIsolatedTestRoot(root) == root && IO::getDataFolder() == root,
            "unsafe test data root");
    Config config;
    require(config.valid(), "Config startup failed");
    Global::cfg = &config;
    require(DB::init(), "DB startup failed");
    DB::initStructs();
    require(Strings::gi().init(), "Strings startup failed");
    // Only read this external asset directory. All persisted state uses the
    // separately guarded IO root, including any automatic save from Game::start.
    config.set("dataPath", content);
    config.set("CurrentVersion", "0.9.0.0");
    for (const auto& row : DB::selectRows("BaseSprites"))
        require(QFileInfo::exists(content + "/tilesheet/" + row.value("Tilesheet").toString()),
                "a DB-referenced tilesheet is missing");

    {
        GameManager manager;
        auto* connector = manager.eventConnector();
        QObject::connect(connector, &EventConnector::signalHeartbeat,
                         connector, &EventConnector::onHeartbeatResponse);
        int starts = 0;
        int loads = 0;
        bool expectLoadFailure = false;
        QObject::connect(connector, &EventConnector::startGame, &app, [&] { ++starts; });
        QObject::connect(connector, &EventConnector::signalLoadGameDone, &app,
                         [&](bool success) {
            require(success != expectLoadFailure, "unexpected real save load result");
            ++loads;
        });
        auto* settings = Global::newGameSettings;
        settings->setSeed("120531");
        settings->setKingdomName("Lifecycle Colony");
        settings->setWorldSize(64);
        settings->setZLevels(130);
        settings->setGround(100);
        settings->setNumGnomes(1);
        // Exercise the original military setup in a non-peaceful disposable world.
        settings->setPeaceful(false);
        settings->setOceanSize(0);
        settings->setRivers(0);
        std::srand(120531);
        connector->onStartNewGame();
        auto* game = manager.game();
        require(starts == 1 && game && game->w() && connector->game() == game &&
                game->w()->world().size() == 64 * 64 * 130 && game->gm()->gnomes().size() == 1,
                "real New Game did not create a populated world");
        require(game->mil()->squads().size() == 1, "default squad initialization failed");
        // Raiders must be a target before the first raid, or squads cannot be told to fight them.
        require(std::any_of(game->mil()->squads().first().priorities.begin(), game->mil()->squads().first().priorities.end(),
                            [](const TargetPriority& p) { return p.type == "Goblin"; }),
                "default squad cannot target goblins");
        const auto firstSquad = game->mil()->squads().first().id;
        const auto secondSquad = game->mil()->addSquad();
        game->mil()->moveSquadUp(secondSquad);
        require(game->mil()->squads().first().id == secondSquad, "squad reordering failed");
        const unsigned int settlerId = game->gm()->gnomes().first()->id();
        require(game->mil()->moveGnomeDown(settlerId) &&
                game->mil()->getSquadForGnome(settlerId) &&
                game->mil()->getSquadForGnome(settlerId)->id == secondSquad,
                "unassigned settler was not assigned to the first squad");
        require(game->mil()->moveGnomeDown(settlerId) &&
                game->mil()->getSquadForGnome(settlerId)->id == firstSquad,
                "settler did not move to the next squad");
        advanceTicks(manager, 3);
        // Pause must prevent timer callbacks from advancing the simulation.
        const quint64 pausedTick = GameState::tick;
        QEventLoop pausedWait;
        QTimer::singleShot(150, &pausedWait, &QEventLoop::quit);
        pausedWait.exec();
        require(GameState::tick == pausedTick, "pause did not stop simulation progression");

        // Create a stockpile through the same selection path as the HUD.
        Global::sel->setAction("CreateStockpile");
        Position stockpileTile;
        bool foundStockpileTile = false;
        const int stockpilesBefore = game->spm()->allStockpiles().size();
        const Position home = game->gm()->gnomes().first()->getPos();
        for (int y = 1; y < 63 && !foundStockpileTile; ++y) {
            for (int x = 1; x < 63 && !foundStockpileTile; ++x) {
                Position candidate(x, y, home.z);
                Global::sel->updateSelection(candidate, false, false);
                const auto& selection = Global::sel->getSelection();
                if (!selection.isEmpty() && selection.first().second &&
                    !game->w()->plants().contains(candidate.toInt()) &&
                    !game->spm()->getStockpileAtPos(candidate)) {
                    stockpileTile = candidate;
                    foundStockpileTile = true;
                }
            }
        }
        require(foundStockpileTile && game->spm()->allStockpiles().size() == stockpilesBefore,
                "stockpile preview changed the world or no valid floor was found");
        require(!Global::sel->leftClick(stockpileTile, false, false), "stockpile did not wait for a second corner");
        Global::sel->updateSelection(stockpileTile, false, false);
        require(Global::sel->leftClick(stockpileTile, false, false) &&
                game->spm()->allStockpiles().size() == stockpilesBefore + 1 &&
                game->spm()->getStockpileAtPos(stockpileTile), "stockpile creation failed");
        Global::sel->clear();

        Global::sel->setAction("CreateFarm");
        Position farmTile;
        bool foundFarmTile = false;
        const int farmsBefore = game->fm()->countFarms();
        for (int y = 1; y < 63 && !foundFarmTile; ++y) {
            for (int x = 1; x < 63 && !foundFarmTile; ++x) {
                Position candidate(x, y, home.z);
                Global::sel->updateSelection(candidate, false, false);
                const auto& selection = Global::sel->getSelection();
                if (!selection.isEmpty() && selection.first().second &&
                    !game->spm()->getStockpileAtPos(candidate) && !game->fm()->getFarmAtPos(candidate) &&
                    !game->w()->plants().contains(candidate.toInt()) && game->jm()->getJobAtPos(candidate).isNull()) {
                    farmTile = candidate;
                    foundFarmTile = true;
                }
            }
        }
        require(foundFarmTile && game->fm()->countFarms() == farmsBefore,
                "farm preview changed the world or no valid soil was found");
        require(!Global::sel->leftClick(farmTile, false, false), "farm did not wait for a second corner");
        Global::sel->updateSelection(farmTile, false, false);
        require(Global::sel->leftClick(farmTile, false, false) &&
                game->fm()->countFarms() == farmsBefore + 1 && game->fm()->getFarmAtPos(farmTile),
                "farm creation failed");
        game->fm()->getFarmAtPos(farmTile)->setPlantType("Wheat");
        require(game->fm()->getFarmAtPos(farmTile)->plantType() == "Wheat", "farm crop selection failed");
        Global::sel->clear();

        Global::sel->setAction("CreatePasture");
        Position pastureTile;
        bool foundPastureTile = false;
        const int pasturesBefore = game->fm()->countPastures();
        for (int y = 1; y < 63 && !foundPastureTile; ++y) {
            for (int x = 1; x < 63 && !foundPastureTile; ++x) {
                Position candidate(x, y, home.z);
                Global::sel->updateSelection(candidate, false, false);
                const auto& selection = Global::sel->getSelection();
                if (!selection.isEmpty() && selection.first().second &&
                    !game->fm()->getPastureAtPos(candidate)) {
                    pastureTile = candidate;
                    foundPastureTile = true;
                }
            }
        }
        require(foundPastureTile && game->fm()->countPastures() == pasturesBefore,
                "pasture preview changed the world or no valid soil was found");
        require(!Global::sel->leftClick(pastureTile, false, false), "pasture did not wait for second corner");
        Global::sel->updateSelection(pastureTile, false, false);
        require(Global::sel->leftClick(pastureTile, false, false) &&
                game->fm()->countPastures() == pasturesBefore + 1 &&
                game->fm()->getPastureAtPos(pastureTile), "pasture creation failed");
        Global::sel->clear();
        const auto pastureAnimal = nextPastureAnimal({});
        require(!pastureAnimal.isEmpty(), "no eligible pasture animal in content");
        game->fm()->getPastureAtPos(pastureTile)->setAnimalType(pastureAnimal);
        require(game->fm()->getPastureAtPos(pastureTile)->animalType() == pastureAnimal,
                "pasture animal selection failed");

        Global::sel->setAction("CreateRoom");
        Position roomTile;
        bool foundRoomTile = false;
        const int roomsBefore = game->rm()->allRooms().size();
        for (int y = 1; y < 63 && !foundRoomTile; ++y) {
            for (int x = 1; x < 63 && !foundRoomTile; ++x) {
                Position candidate(x, y, home.z);
                Global::sel->updateSelection(candidate, false, false);
                const auto& selection = Global::sel->getSelection();
                if (!selection.isEmpty() && selection.first().second &&
                    !game->spm()->getStockpileAtPos(candidate) && !game->fm()->getFarmAtPos(candidate) &&
                    !game->rm()->getRoomAtPos(candidate)) {
                    roomTile = candidate;
                    foundRoomTile = true;
                }
            }
        }
        require(foundRoomTile && game->rm()->allRooms().size() == roomsBefore,
                "room preview changed the world or no clear floor was found");
        require(!Global::sel->leftClick(roomTile, false, false), "room did not wait for a second corner");
        Global::sel->updateSelection(roomTile, false, false);
        require(Global::sel->leftClick(roomTile, false, false) &&
                game->rm()->allRooms().size() == roomsBefore + 1 && game->rm()->getRoomAtPos(roomTile),
                "room creation failed");
        Global::sel->clear();

        // Floor placement uses the same action, item and material as the HUD.
        Global::sel->setAction("BuildFloor");
        Global::sel->setItemID("PlankFloor");
        Global::sel->setMaterials({"Pine"});
        Position floorTile;
        bool foundFloorTile = false;
        const auto jobsBeforeFloor = game->jm()->allJobs().size();
        for (int y = 1; y < 63 && !foundFloorTile; ++y) {
            for (int x = 1; x < 63 && !foundFloorTile; ++x) {
                Position candidate(x, y, home.z + 1);
                Global::sel->updateSelection(candidate, false, false);
                const auto& selection = Global::sel->getSelection();
                if (!selection.isEmpty() && selection.first().second &&
                    game->jm()->getJobAtPos(candidate).isNull()) {
                    floorTile = candidate;
                    foundFloorTile = true;
                }
            }
        }
        require(foundFloorTile && game->jm()->allJobs().size() == jobsBeforeFloor,
                "floor preview changed jobs or no valid location was found");
        require(!Global::sel->leftClick(floorTile, false, false), "floor did not wait for second corner");
        Global::sel->updateSelection(floorTile, false, false);
        require(Global::sel->leftClick(floorTile, false, false) &&
                game->jm()->allJobs().size() == jobsBeforeFloor + 1 &&
                !game->jm()->getJobAtPos(floorTile).isNull(), "floor construction job was not queued");
        auto floorJob = game->jm()->getJobAtPos(floorTile);
        const auto floorJobID = floorJob->id();
        floorJob.clear();
        Global::sel->clear();

        Global::sel->setAction("BuildWall");
        Global::sel->setItemID("PlankWall");
        Global::sel->setMaterials({"Pine"});
        Position wallTile;
        bool foundWallTile = false;
        const auto jobsBeforeWall = game->jm()->allJobs().size();
        for (int y = 1; y < 63 && !foundWallTile; ++y) {
            for (int x = 1; x < 63 && !foundWallTile; ++x) {
                Position candidate(x, y, home.z);
                Global::sel->updateSelection(candidate, false, false);
                const auto& selection = Global::sel->getSelection();
                if (!selection.isEmpty() && selection.first().second && game->jm()->getJobAtPos(candidate).isNull()) {
                    wallTile = candidate;
                    foundWallTile = true;
                }
            }
        }
        require(foundWallTile && game->jm()->allJobs().size() == jobsBeforeWall,
                "wall preview changed jobs or no valid floor was found");
        require(!Global::sel->leftClick(wallTile, false, false), "wall did not wait for second corner");
        Global::sel->updateSelection(wallTile, false, false);
        require(Global::sel->leftClick(wallTile, false, false) &&
                game->jm()->allJobs().size() == jobsBeforeWall + 1 &&
                !game->jm()->getJobAtPos(wallTile).isNull(), "wall construction job was not queued");
        auto wallJob = game->jm()->getJobAtPos(wallTile);
        const auto wallJobID = wallJob->id();
        wallJob.clear();
        Global::sel->clear();

        QList<unsigned int> trees;
        const Position settler = game->gm()->gnomes().first()->getPos();
        for (auto it = game->w()->plants().begin(); it != game->w()->plants().end(); ++it)
            if (it.value().matureWood() && it.value().getPos().z == settler.z) trees.append(it.key());
        std::sort(trees.begin(), trees.end(), [&](unsigned int a, unsigned int b) {
            const int da = Position(a).distSquare(settler);
            const int db = Position(b).distSquare(settler);
            return da == db ? a < b : da < db;
        });
        require(!trees.isEmpty(), "fixed-seed world has no tree for order regression");
        const unsigned int tree = trees.first();
        Position treePos(tree);
        Global::sel->setAction("FellTree");
        const auto jobsBeforeTree = game->jm()->allJobs().size();
        Global::sel->updateSelection(treePos, false, false);
        require(!Global::sel->getSelection().isEmpty() && Global::sel->getSelection().first().second &&
                game->jm()->allJobs().size() == jobsBeforeTree, "tree preview was invalid or created a job");
        require(!Global::sel->leftClick(treePos, false, false) && Global::sel->hasFirstClick(),
                "tree designation did not retain its first corner");
        Global::sel->updateSelection(treePos, false, false);
        require(Global::sel->leftClick(treePos, false, false) &&
                game->jm()->allJobs().size() == jobsBeforeTree + 1,
                "tree designation did not create exactly one job");
        Global::sel->clear();
        auto order = game->jm()->getJobAtPos(Position(tree));
        require(!order.isNull(), "tree designation failed to create a job at the selected tree");
        const auto orderID = order->id();
        order.clear();
        const auto tiles = game->w()->world().size();
        const auto items = game->inv()->allItems().size();
        const auto plants = game->w()->plants().size();
        const auto creatures = game->cm()->count();
        const auto tick = GameState::tick;
        QPointer<Game> oldGame(game);
        QPointer<Selection> oldSelection(Global::sel);
        // Save through the same bus as the UI while running; it must restore
        // the previous running state, then load the paused snapshot explicitly.
        connector->onSetPause(false);
        connector->onSaveGame();
        require(!manager.paused(), "save failed to restore running state");
        connector->onSetPause(true);
        const QString slot = root + "/save/LifecycleColony/1";
        const auto hashes = saveHashes(slot);
        require(hashes.contains("world.dat") && hashes.contains("game.json"), "world save missing");
        connector->onLoadGame(slot);
        game = manager.game();
        require(!oldGame && !oldSelection && starts == 2 && loads == 1 && game && Global::sel &&
                game->w()->world().size() == tiles && game->gm()->gnomes().size() == 1 &&
                game->inv()->allItems().size() == items && game->w()->plants().size() == plants &&
                game->cm()->count() == creatures && GameState::tick == tick,
                "save/reload changed world population, inventory or clock");
        require(game->mil()->getSquadForGnome(settlerId) &&
                game->mil()->getSquadForGnome(settlerId)->id == firstSquad,
                "squad assignment lost on reload");
        require(!game->jm()->getJob(orderID).isNull(), "pending terrain job lost on reload");
        require(!game->jm()->getJob(floorJobID).isNull(), "pending floor construction lost on reload");
        require(!game->jm()->getJob(wallJobID).isNull(), "pending wall construction lost on reload");
        require(game->spm()->getStockpileAtPos(stockpileTile), "stockpile tile lost on reload");
        require(game->fm()->getFarmAtPos(farmTile), "farm tile lost on reload");
        require(game->fm()->getFarmAtPos(farmTile)->plantType() == "Wheat", "farm crop lost on reload");
        require(game->fm()->getPastureAtPos(pastureTile), "pasture tile lost on reload");
        require(game->fm()->getPastureAtPos(pastureTile)->animalType() == pastureAnimal,
                "pasture animal lost on reload");
        require(game->rm()->getRoomAtPos(roomTile), "room tile lost on reload");
        require(game->mil()->squads().size() == 2 && game->mil()->squads()[0].id == secondSquad &&
                game->mil()->squads()[1].id == firstSquad, "squad identity/order lost on reload");
        require(saveHashes(slot) == hashes, "loading modified the saved files");
        const auto farmJobsBefore = game->jm()->allJobs().size();
        game->fm()->getFarmAtPos(farmTile)->onTick(GameState::tick);
        require(game->jm()->allJobs().size() == farmJobsBefore + 1 &&
                !game->jm()->getJobAtPos(farmTile).isNull(), "farm did not queue its first tilling job");
        game->fm()->getFarmAtPos(farmTile)->onTick(GameState::tick);
        require(game->jm()->allJobs().size() == farmJobsBefore + 1, "farm duplicated its tilling job");
        game->jm()->deleteJobAt(farmTile);
        game->w()->addPlant(Plant(farmTile, "Wheat", true, game));
        require(game->w()->plants()[farmTile.toInt()].harvestable(), "test wheat is not harvestable");
        auto* farm = game->fm()->getFarmAtPos(farmTile);
        farm->setHarvest(false);
        const auto harvestJobsBefore = game->jm()->allJobs().size();
        farm->onTick(GameState::tick);
        require(game->jm()->allJobs().size() == harvestJobsBefore && game->jm()->getJobAtPos(farmTile).isNull(),
                "disabled farm queued a harvest");
        farm->setHarvest(true);
        farm->onTick(GameState::tick);
        require(!game->jm()->getJobAtPos(farmTile).isNull(), "enabled farm did not queue a harvest");
        game->jm()->deleteJobAt(farmTile);
        game->w()->removePlant(farmTile);
        verifySeasonalWheat(game, farmTile);
        const auto woodBefore = game->inv()->itemCount("RawWood", "any");
        advanceTicks(manager, 2);
        completeTreeOrder(manager, orderID, tree);
        require(game->inv()->itemCount("RawWood", "any") > woodBefore,
                "completed tree order produced no usable wood");
        // Isolate construction from unrelated pending test orders and farm jobs.
        game->fm()->getFarmAtPos(farmTile)->setActive(false);
        const auto pendingJobs = game->jm()->allJobs().keys();
        for (const auto id : pendingJobs) game->jm()->deleteJob(id);
        Global::sel->setAction("BuildWorkshop");
        Global::sel->setItemID("Sawmill");
        QList<QString> workshopMaterials;
        for (const auto& component : DB::selectRows("Workshops_Components", "ID", "Sawmill"))
            if (!component.value("ItemID").toString().isEmpty()) workshopMaterials.append("any");
        require(!workshopMaterials.isEmpty(), "sawmill has no construction components");
        Global::sel->setMaterials(workshopMaterials);
        Position sawmillTile;
        bool foundSawmillTile = false;
        const Position workerPos = game->gm()->gnomes().first()->getPos();
        int bestDistance = 1000000;
        for (int y = 2; y < 62; ++y) {
            for (int x = 2; x < 62; ++x) {
                Position candidate(x, y, home.z);
                const int distance = candidate.distSquare(workerPos);
                if (distance >= bestDistance) continue;
                Global::sel->updateSelection(candidate, false, false);
                const auto& selection = Global::sel->getSelection();
                if (!selection.isEmpty() && selection.first().second && game->jm()->getJobAtPos(candidate).isNull()) {
                    sawmillTile = candidate;
                    foundSawmillTile = true;
                    bestDistance = distance;
                }
            }
        }
        require(foundSawmillTile, "no valid sawmill location");
        Global::sel->updateSelection(sawmillTile, false, false);
        require(Global::sel->leftClick(sawmillTile, false, false) &&
                !game->jm()->getJobAtPos(sawmillTile).isNull(), "sawmill construction job not queued");
        Global::sel->clear();
        const auto buildOrder = game->jm()->getJobAtPos(sawmillTile)->id();
        const auto inputs = game->jm()->getJobAtPos(sawmillTile)->requiredItems();
        require(!inputs.isEmpty(), "sawmill construction has no inputs");
        const Position supplyPos = game->gm()->gnomes().first()->getPos();
        for (const auto& input : inputs) {
            const auto types = DB::select("AllowedMaterialTypes", "Items", input.itemSID).toString().split('|');
            const QString material = types.contains("Wood") ? "Pine" : "Iron";
            for (int i = 0; i < input.count; ++i)
                require(game->inv()->createItem(supplyPos, input.itemSID, material), "could not supply construction input");
        }
        {
            QEventLoop loop;
            QTimer timeout;
            timeout.setSingleShot(true);
            QObject::connect(&timeout, &QTimer::timeout, &loop,
                             [] { require(false, "sawmill construction timed out"); });
            const auto start = GameState::tick;
            QObject::connect(connector, &EventConnector::signalHeartbeat, &loop, [&](int) {
                require(GameState::tick - start < 2000, "sawmill construction exceeded 2000 ticks");
                if (!game->jm()->allJobs().contains(buildOrder)) {
                    connector->onSetPause(true);
                    loop.quit();
                }
            });
            connector->onSetGameSpeed(GameSpeed::Fast);
            connector->onSetPause(false);
            timeout.start(60000);
            loop.exec();
        }
        auto* sawmill = game->wsm()->workshopAt(sawmillTile);
        const auto woodMaterials = game->inv()->materialsForItem("RawWood", 1);
        require(sawmill && !woodMaterials.isEmpty(), "sawmill or raw wood unavailable");
        sawmill->addJob("Plank", int(CraftMode::CraftNumber), 1, {woodMaterials.first()});
        require(sawmill->jobList().size() == 1, "plank order not queued");
        game->inv()->createItem(sawmill->inputPos(), "RawWood", woodMaterials.first());
        sawmill->onTick(GameState::tick);
        require(!game->jm()->getJobAtPos(sawmillTile).isNull(), "sawmill did not create a craft job");
        const auto plankOrder = game->jm()->getJobAtPos(sawmillTile)->id();
        const auto planksBefore = game->inv()->itemCount("Plank", "any");
        {
            QEventLoop loop;
            QTimer timeout;
            timeout.setSingleShot(true);
            QObject::connect(&timeout, &QTimer::timeout, &loop,
                             [] { require(false, "settler did not finish the plank order in 60 seconds"); });
            const auto start = GameState::tick;
            QObject::connect(connector, &EventConnector::signalHeartbeat, &loop, [&](int) {
                require(GameState::tick - start < 2000, "plank order exceeded 2000 ticks");
                if (!game->jm()->allJobs().contains(plankOrder)) {
                    connector->onSetPause(true);
                    loop.quit();
                }
            });
            connector->onSetGameSpeed(GameSpeed::Fast);
            connector->onSetPause(false);
            timeout.start(60000);
            loop.exec();
        }
        require(game->inv()->itemCount("Plank", "any") > planksBefore, "completed plank order produced no plank");
        farm->setActive(true);
        require(game->inv()->createItem(supplyPos, "Seed", "Wheat"), "could not supply wheat seed");
        const auto grainBefore = game->inv()->itemCount("Grain", "Wheat");
        bool plantedWheat = false;
        bool ripeWheat = false;
        {
            QEventLoop loop;
            QTimer timeout;
            timeout.setSingleShot(true);
            QObject::connect(&timeout, &QTimer::timeout, &loop,
                             [] { require(false, "wheat cycle timed out"); });
            const auto start = GameState::tick;
            QObject::connect(connector, &EventConnector::signalHeartbeat, &loop, [&](int) {
                if (GameState::tick - start >= 6000) {
                    const auto job = game->jm()->getJobAtPos(farmTile);
                    std::fprintf(stderr, "Wheat timeout planted=%d ripe=%d job=%u seed=%u grain=%u\n",
                                 plantedWheat, ripeWheat, job ? job->id() : 0,
                                 game->inv()->itemCount("Seed", "Wheat"),
                                 game->inv()->itemCount("Grain", "Wheat"));
                    const auto* idle = game->gm()->gnomes().first();
                    std::fprintf(stderr, "Settler activity %s hunger %d thirst %d sleep %d distance %d job worked %d priority %d\n",
                                 qPrintable(game->gm()->gnomes().first()->getActivity()), game->gm()->gnomes().first()->need("Hunger"),
                                 game->gm()->gnomes().first()->need("Thirst"), game->gm()->gnomes().first()->need("Sleep"),
                                 int(idle->getPos().distSquare(farmTile)), job ? int(job->isWorked()) : -1, job ? job->priority() : -1);
                    require(false, "wheat cycle exceeded 6000 ticks");
                }
                auto it = game->w()->plants().find(farmTile.toInt());
                if (it != game->w()->plants().end()) {
                    plantedWheat = true;
                    if (it.value().harvestable()) ripeWheat = true;
                    else it.value().speedUpGrowth(1000000); // Accelerate growth in this test only.
                }
                // Harvest may finish between heartbeats. The inventory increase
                // proves completion even if the ripe state was never observed.
                if (plantedWheat && game->inv()->itemCount("Grain", "Wheat") > grainBefore) {
                    connector->onSetPause(true);
                    loop.quit();
                }
            });
            connector->onSetPause(false);
            timeout.start(90000);
            loop.exec();
        }
        require(plantedWheat && game->inv()->itemCount("Grain", "Wheat") > grainBefore,
                "wheat did not reach harvest through the farm cycle");
        connector->onSaveGame();
        require(QFileInfo::exists(root + "/save/LifecycleColony/2/world.dat") &&
                saveHashes(slot) == hashes, "second save overwrote the original slot");
        // Use the same two-click selection path as the disposable mining HUD.
        Global::sel->setAction("Mine");
        Position mineTile;
        bool foundMineTile = false;
        const auto jobsBeforePreview = game->jm()->allJobs().size();
        for (int z = 100; z >= 1 && !foundMineTile; --z) {
            for (int y = 1; y < 63 && !foundMineTile; ++y) {
                for (int x = 1; x < 63 && !foundMineTile; ++x) {
                    Position candidate(x, y, z);
                    Global::sel->updateSelection(candidate, false, false);
                    const auto& selection = Global::sel->getSelection();
                    if (!selection.isEmpty() && selection.first().second &&
                        game->jm()->getJobAtPos(candidate).isNull()) {
                        mineTile = candidate;
                        foundMineTile = true;
                    }
                }
            }
        }
        require(foundMineTile && game->jm()->allJobs().size() == jobsBeforePreview,
                "mining preview changed jobs or no valid tile was found");
        require(!Global::sel->hasFirstClick() && !Global::sel->leftClick(mineTile, false, false) &&
                Global::sel->hasFirstClick(), "mining did not retain its first corner");
        Global::sel->rightClick(mineTile);
        require(!Global::sel->hasFirstClick() && Global::sel->action() == "Mine" &&
                game->jm()->allJobs().size() == jobsBeforePreview,
                "canceling the first corner changed jobs or ended the mining mode");
        require(!Global::sel->leftClick(mineTile, false, false),
                "mining designation did not wait for the second corner");
        Global::sel->updateSelection(mineTile, false, false);
        require(Global::sel->leftClick(mineTile, false, false) &&
                game->jm()->allJobs().size() == jobsBeforePreview + 1 &&
                !game->jm()->getJobAtPos(mineTile).isNull(),
                "mining designation did not queue exactly one job");
        Global::sel->clear();
        // Exercise the normal population cleanup path for an assigned settler.
        // The two saved slots remain intact and all data stays in the test root.
        auto* settlerToRemove = game->gm()->gnomes().first();
        verifySettlerNeedDecay(settlerToRemove);
        require(settlerToRemove->id() == settlerId && settlerToRemove->kill(false),
                "could not transition the assigned settler to the dead state");
        game->gm()->onTick(GameState::tick, false, false, false, false);
        require(game->gm()->gnomes().isEmpty() && game->gm()->deadGnomes().size() == 1 &&
                game->gm()->deadGnomes().first()->id() == settlerId &&
                !game->mil()->getSquadForGnome(settlerId),
                "dead settler remained in the active population or squad");
        game->gm()->onTick(GameState::tick, false, false, false, false);
        require(!game->mil()->getSquadForGnome(settlerId) && saveHashes(slot) == hashes,
                "repeated cleanup changed squad membership or the original save");
        oldGame = game;
        oldSelection = Global::sel;
        connector->onEndGame();
        connector->onEndGame();
        require(!oldGame && !oldSelection && !manager.game() && !connector->game() &&
                !Global::sel && Global::util, "ending a colony left live session objects");
        // Corrupt only the second disposable slot. The first slot must remain
        // intact, and a failed load must leave no partially initialized game.
        QFile damaged(root + "/save/LifecycleColony/2/world.dat");
        require(damaged.open(QIODevice::ReadWrite) && damaged.resize(1),
                "could not truncate disposable world fixture");
        damaged.close();
        expectLoadFailure = true;
        connector->onLoadGame(root + "/save/LifecycleColony/2");
        require(loads == 2 && !manager.game() && !connector->game() &&
                !Global::sel && saveHashes(slot) == hashes,
                "truncated world left a live session or modified the original slot");
        // A failed load must leave the session ready for a fresh game.
        expectLoadFailure = false;
        Global::newGameSettings->setKingdomName("Recovery Colony");
        Global::newGameSettings->setPeaceful(true);
        connector->onStartNewGame();
        require(manager.game() && connector->game() && Global::sel,
                "could not start a colony after a failed load");
        connector->onEndGame();
        require(!manager.game() && !connector->game() && !Global::sel && saveHashes(slot) == hashes,
                "recovery session changed the original save or left live objects");
        qInfo() << "Original colony lifecycle passed:" << tiles << "tiles," << items << "items,"
                << plants << "plants," << creatures << "creatures; restored job completed, wood produced, two save slots preserved.";
    }
    require(!Global::util && !Global::sel && !Global::eventConnector && !Global::newGameSettings,
            "manager teardown left globals after active-colony test");
    Global::cfg = nullptr;
    return 0;
}
