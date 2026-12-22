// Disposable kitchen construction and grain-to-bread production regression.
// Construction inputs and seed are supplied explicitly. The settler grows
// wheat and completes construction and crafting through the real game loop.
#include <QPointer>
#include "../../src/base/config.h"
#include "../../src/base/selection.h"
#include "../../src/game/stockpilemanager.h"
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
#include <cstdlib>
#include <stdexcept>

#ifndef KNOMIRA_ISOLATED_TEST_DATA_ROOT
#error Food production test requires the isolated data root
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
    if (qEnvironmentVariableIntValue("KNOMIRA_RUN_FOOD_PRODUCTION") != 1 || content.isEmpty()) {
        qInfo("SKIP: set KNOMIRA_RUN_FOOD_PRODUCTION=1 and authorized KNOMIRA_TEST_CONTENT_DIR");
        return 77;
    }
    try {
        require(QDir::isAbsolutePath(content) && QFileInfo::exists(content + "/tilesheet/default.png"),
                "Invalid authorized content directory");
        QTemporaryDir root;
        require(root.isValid(), "Could not allocate temporary root");
        QFile marker(root.filePath(".knomira-isolated-test-root"));
        require(marker.open(QIODevice::WriteOnly) && marker.write("food-production\n") > 0,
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
        settings->setKingdomName("Food Production");
        settings->setWorldSize(64);
        settings->setZLevels(130);
        settings->setGround(100);
        settings->setNumGnomes(1);
        settings->setPeaceful(true);
        settings->setOceanSize(0);
        settings->setRivers(0);
        std::srand(120531);
        connector->onStartNewGame();
        auto* game = manager.game();
        require(game && game->gm()->gnomes().size() == 1, "Could not start test colony");

        const Position worker = game->gm()->gnomes().first()->getPos();
        Global::sel->setAction("BuildWorkshop");
        Global::sel->setItemID("Kitchen");
        QList<QString> materials;
        for (const auto& component : DB::selectRows("Workshops_Components", "ID", "Kitchen"))
            if (!component.value("ItemID").toString().isEmpty()) materials.append("any");
        require(!materials.isEmpty(), "Kitchen has no construction components");
        Global::sel->setMaterials(materials);
        Position tile;
        bool found = false;
        int distance = 1000000;
        for (int y = 2; y < 62; ++y) for (int x = 2; x < 62; ++x) {
            Position candidate(x, y, worker.z);
            if (candidate.distSquare(worker) >= distance) continue;
            Global::sel->updateSelection(candidate, false, false);
            const auto& selection = Global::sel->getSelection();
            if (!selection.isEmpty() && selection.first().second &&
                game->jm()->getJobAtPos(candidate).isNull()) {
                tile = candidate;
                distance = candidate.distSquare(worker);
                found = true;
            }
        }
        require(found, "No valid kitchen location");
        Global::sel->updateSelection(tile, false, false);
        require(Global::sel->leftClick(tile, false, false) &&
                !game->jm()->getJobAtPos(tile).isNull(), "Kitchen construction not queued");
        Global::sel->clear();
        const auto build = game->jm()->getJobAtPos(tile)->id();
        const auto inputs = game->jm()->getJobAtPos(tile)->requiredItems();
        require(!inputs.isEmpty(), "Kitchen has no construction inputs");
        for (const auto& input : inputs) {
            const auto types = DB::select("AllowedMaterialTypes", "Items", input.itemSID).toString().split('|');
            const QString material = types.contains("Wood") ? "Pine" : "Iron";
            for (int i = 0; i < input.count; ++i)
                require(game->inv()->createItem(worker, input.itemSID, material), "Could not supply kitchen");
        }
        for (int i = 0; i < 100 && game->jm()->allJobs().contains(build); ++i) advance(manager, 64);
        require(!game->jm()->allJobs().contains(build), "Kitchen construction timed out");
        auto* kitchen = game->wsm()->workshopAt(tile);
        require(kitchen, "Kitchen was not built");
        // Provide a real stockpile so finished flour can be hauled away from
        // the kitchen output and made available to the next craft job.
        Global::sel->setAction("CreateStockpile");
        Position stockTile;
        bool stockFound = false;
        int stockDistance = 1000000;
        for (int y = 1; y < 63; ++y) for (int x = 1; x < 63; ++x) {
            Position candidate(x, y, worker.z);
            if (candidate.distSquare(tile) >= stockDistance) continue;
            Global::sel->updateSelection(candidate, false, false);
            const auto& selection = Global::sel->getSelection();
            if (!selection.isEmpty() && selection.first().second &&
                !game->w()->plants().contains(candidate.toInt()) &&
                !game->spm()->getStockpileAtPos(candidate)) {
                stockTile = candidate;
                stockDistance = candidate.distSquare(tile);
                stockFound = true;
            }
        }
        require(stockFound, "No valid stockpile location");
        Global::sel->updateSelection(stockTile, false, false);
        require(!Global::sel->leftClick(stockTile, false, false), "Stockpile did not await second corner");
        Global::sel->updateSelection(stockTile, false, false);
        require(Global::sel->leftClick(stockTile, false, false) &&
                game->spm()->getStockpileAtPos(stockTile), "Stockpile creation failed");
        Global::sel->clear();
        config.set("DaysToNextAutoSave", 100000);
        // Grow and harvest the input through the farm before milling it.
        Global::util->ticksPerMinute = 1;
        Global::util->ticksPerDay = Global::util->minutesPerHour * Global::util->hoursPerDay;
        Global::sel->setAction("CreateFarm");
        Position farmTile;
        bool farmFound = false;
        for (int y = 1; y < 63 && !farmFound; ++y) for (int x = 1; x < 63 && !farmFound; ++x) {
            Position candidate(x, y, worker.z);
            Global::sel->updateSelection(candidate, false, false);
            const auto& selection = Global::sel->getSelection();
            if (!selection.isEmpty() && selection.first().second &&
                !game->fm()->getFarmAtPos(candidate) && !game->w()->plants().contains(candidate.toInt()) &&
                game->jm()->getJobAtPos(candidate).isNull()) {
                farmTile = candidate;
                farmFound = true;
            }
        }
        require(farmFound, "No valid farm location");
        require(!Global::sel->leftClick(farmTile, false, false), "Farm did not await second corner");
        Global::sel->updateSelection(farmTile, false, false);
        require(Global::sel->leftClick(farmTile, false, false), "Farm creation failed");
        auto* farm = game->fm()->getFarmAtPos(farmTile);
        require(farm, "Farm not found");
        farm->setPlantType("Wheat");
        Global::sel->clear();
        require(game->inv()->createItem(worker, "Seed", "Wheat"), "Could not supply seed");
        const auto grainBefore = game->inv()->itemCount("Grain", "Wheat");
        bool planted = false;
        for (int i = 0; i < 1000 && game->inv()->itemCount("Grain", "Wheat") <= grainBefore; ++i) {
            advance(manager, 64);
            planted |= game->w()->plants().contains(farmTile.toInt());
        }
        require(planted && game->inv()->itemCount("Grain", "Wheat") > grainBefore,
                "Farm did not grow and harvest wheat");
        farm->setActive(false);
        const auto flourBefore = game->inv()->itemCount("Flour", "Wheat");
        kitchen->addJob("FlourKitchen", int(CraftMode::CraftNumber), 1, {"Wheat"});
        bool worked = false;
        for (int i = 0; i < 12000 && !worked; ++i) {
            advance(manager, 1);
            auto job = game->jm()->getJobAtPos(tile);
            worked = !job.isNull() && job->isWorked();
        }
        require(worked, "Milling never entered active work");
        auto active = game->jm()->getJobAtPos(tile);
        const auto jobId = active->id();
        // Do not retain jobs across reload or completion. Workshops hold weak references.
        active.clear();
        const auto tick = GameState::tick;
        const auto grainCount = game->inv()->itemCount("Grain", "Wheat");
        IO io(game, nullptr);
        const QString slot = io.save();
        require(!slot.isEmpty() && QDir(slot).canonicalPath().startsWith(canonical + "/save/"),
                "Save escaped the disposable root");
        connector->onLoadGame(slot);
        game = manager.game();
        require(game && manager.paused() && GameState::tick == tick &&
                game->inv()->itemCount("Grain", "Wheat") == grainCount, "Active save changed state");
        kitchen = game->wsm()->workshopAt(tile);
        auto restored = game->jm()->getJobAtPos(tile);
        require(kitchen && !restored.isNull() && restored->id() == jobId, "Active milling job did not survive reload");
        restored.clear();
        Global::util->ticksPerMinute = 1;
        Global::util->ticksPerDay = Global::util->minutesPerHour * Global::util->hoursPerDay;
        config.set("DaysToNextAutoSave", 100000);
        for (int i = 0; i < 100 && game->inv()->itemCount("Flour", "Wheat") <= flourBefore; ++i) advance(manager, 64);
        require(game->inv()->itemCount("Flour", "Wheat") > flourBefore, "Kitchen did not finish milling after reload");
        kitchen->addJob("Bread", int(CraftMode::CraftNumber), 1, {"Wheat"});
        bool baking = false;
        for (int i = 0; i < 12000 && !baking; ++i) {
            advance(manager, 1);
            auto job = game->jm()->getJobAtPos(tile);
            baking = !job.isNull() && job->isWorked();
        }
        require(baking, "Baking never entered active work");
        unsigned int bakingId;
        {
            auto job = game->jm()->getJobAtPos(tile);
            bakingId = job->id();
        }
        const auto secondTick = GameState::tick;
        IO secondSave(game, nullptr);
        const QString secondSlot = secondSave.save();
        require(!secondSlot.isEmpty() && QDir(secondSlot).canonicalPath().startsWith(canonical + "/save/"),
                "Second save escaped the disposable root");
        connector->onLoadGame(secondSlot);
        game = manager.game();
        require(game && manager.paused() && GameState::tick == secondTick, "Second reload changed the clock");
        kitchen = game->wsm()->workshopAt(tile);
        {
            auto job = game->jm()->getJobAtPos(tile);
            require(kitchen && !job.isNull() && job->id() == bakingId, "Baking job lost on second reload");
        }
        Global::util->ticksPerMinute = 1;
        Global::util->ticksPerDay = Global::util->minutesPerHour * Global::util->hoursPerDay;
        config.set("DaysToNextAutoSave", 100000);
        // Observe the actual output before a settler can eat it. Total bread
        // counts can fall during this test as the settler satisfies hunger.
        bool baked = false;
        for (int i = 0; i < 20000 && !baked; ++i) {
            advance(manager, 1);
            baked = game->inv()->getItemAtPos(kitchen->outputPos(), true, "Bread", "Wheat") != 0;
        }
        require(baked, "Kitchen did not bake wheat bread");
        qInfo("Farm harvest and kitchen wheat to flour to bread passed");
        connector->onEndGame();
        Global::cfg = nullptr;
        qunsetenv("KNOMIRA_TEST_DATA_ROOT");
        return 0;
    } catch (const std::exception& error) {
        qCritical("Food production failed: %s", error.what());
        Global::cfg = nullptr;
        qunsetenv("KNOMIRA_TEST_DATA_ROOT");
        return 1;
    }
}
