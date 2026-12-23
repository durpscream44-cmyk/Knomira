// Disposable accelerated year with recurring farm-to-bread production.
// Construction inputs and starting seeds are supplied. The settler
// grows wheat and makes bread through the real game loop.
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
#include <cstdio>
#include <stdexcept>

#ifndef KNOMIRA_ISOLATED_TEST_DATA_ROOT
#error Food year test requires the isolated data root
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
    if (qEnvironmentVariableIntValue("KNOMIRA_RUN_FOOD_YEAR") != 1 || content.isEmpty()) {
        qInfo("SKIP: set KNOMIRA_RUN_FOOD_YEAR=1 and authorized KNOMIRA_TEST_CONTENT_DIR");
        return 77;
    }
    try {
        require(QDir::isAbsolutePath(content) && QFileInfo::exists(content + "/tilesheet/default.png"),
                "Invalid authorized content directory");
        QTemporaryDir root;
        require(root.isValid(), "Could not allocate temporary root");
        QFile marker(root.filePath(".knomira-isolated-test-root"));
        require(marker.open(QIODevice::WriteOnly) && marker.write("food-year\n") > 0,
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
        for (const auto& item : settings->startingItems())
            if (DB::select("DrinkValue", "Items", item.itemSID).toInt() > 0)
                settings->removeStartingItem(item.itemSID + "_" + item.mat1 + "_" + item.mat2);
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
        Workshop* distillery = nullptr;
        {
        Global::sel->setAction("BuildWorkshop");
        Global::sel->setItemID("Distillery");
        QList<QString> materials;
        for (const auto& component : DB::selectRows("Workshops_Components", "ID", "Distillery"))
            if (!component.value("ItemID").toString().isEmpty()) materials.append("any");
        require(!materials.isEmpty(), "Distillery has no construction components");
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
        require(found, "No valid distillery location");
        Global::sel->updateSelection(tile, false, false);
        require(Global::sel->leftClick(tile, false, false) &&
                !game->jm()->getJobAtPos(tile).isNull(), "Distillery construction not queued");
        Global::sel->clear();
        const auto build = game->jm()->getJobAtPos(tile)->id();
        const auto inputs = game->jm()->getJobAtPos(tile)->requiredItems();
        require(!inputs.isEmpty(), "Distillery has no construction inputs");
        for (const auto& input : inputs) {
            const auto types = DB::select("AllowedMaterialTypes", "Items", input.itemSID).toString().split('|');
            const QString material = types.contains("Wood") ? "Pine" : "Iron";
            for (int i = 0; i < input.count; ++i)
                require(game->inv()->createItem(worker, input.itemSID, material), "Could not supply distillery");
        }
        for (int i = 0; i < 100 && game->jm()->allJobs().contains(build); ++i) advance(manager, 64);
        require(!game->jm()->allJobs().contains(build), "Distillery construction timed out");
        distillery = game->wsm()->workshopAt(tile);
        require(distillery, "Distillery was not built");
        }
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

        Global::util->ticksPerMinute = 1;
        Global::util->ticksPerDay = Global::util->minutesPerHour * Global::util->hoursPerDay;
        for (int n = 0; n < 16; ++n) {
            Global::sel->setAction("CreateFarm");
            Position farmTile;
            int best = 1000000;
            bool found = false;
            for (int y = 1; y < 63; ++y) for (int x = 1; x < 63; ++x) {
                Position candidate(x, y, worker.z);
                if (candidate.distSquare(worker) >= best || game->spm()->getStockpileAtPos(candidate) ||
                    game->fm()->getFarmAtPos(candidate) || game->w()->plants().contains(candidate.toInt())) continue;
                Global::sel->updateSelection(candidate, false, false);
                const auto& selection = Global::sel->getSelection();
                if (!selection.isEmpty() && selection.first().second) {
                    farmTile = candidate;
                    best = candidate.distSquare(worker);
                    found = true;
                }
            }
            require(found, "No farm tile");
            Global::sel->updateSelection(farmTile, false, false);
            require(!Global::sel->leftClick(farmTile, false, false), "Farm first corner failed");
            Global::sel->updateSelection(farmTile, false, false);
            require(Global::sel->leftClick(farmTile, false, false), "Farm second corner failed");
            auto* farm = game->fm()->getFarmAtPos(farmTile);
            require(farm, "Farm missing");
            farm->setPlantType("Wheat");
            Global::sel->clear();
            require(game->inv()->createItem(worker, "Seed", "Wheat"), "Seed unavailable");
        }
        distillery->addJob("Beer", int(CraftMode::Repeat), 1, {"Wheat"});
        // Prioritize baking when flour is available to avoid filling the output tile.
        kitchen->addJob("Bread", int(CraftMode::Repeat), 1, {"Wheat"});
        kitchen->addJob("FlourKitchen", int(CraftMode::Repeat), 1, {"Wheat"});
        const auto initialBread = game->inv()->itemCount("Bread", "Wheat");
        const auto settler = game->gm()->gnomes().first()->id();
        const int year = GameState::year;
        const int yearTicks = 4 * DB::select("NumDays", "Seasons", QString("Spring")).toInt() * Global::util->ticksPerDay;
        // Measure each year's production and stock changes independently.
        // Inventory disappearance can include items in transit, so it is not
        // treated as an exact consumption counter.
        struct FoodSample { int bread; int flour; int grain; int beer; int baked; int milled; int brewed; };
        const auto sample = [&]() {
            FoodSample s{int(game->inv()->itemCount("Bread", "Wheat")),
                         int(game->inv()->itemCount("Flour", "Wheat")),
                         int(game->inv()->itemCount("Grain", "Wheat")),
                         int(game->inv()->itemCount("Beer", "Wheat")), 0, 0, 0};
            for (const auto& job : kitchen->jobList()) {
                if (job.craftID == "Bread") s.baked = job.alreadyCrafted;
                if (job.craftID == "FlourKitchen") s.milled = job.alreadyCrafted;
            }
            for (const auto& job : distillery->jobList())
                if (job.craftID == "Beer") s.brewed = job.alreadyCrafted;
            return s;
        };
        FoodSample previous = sample();
        for (int i = 0; i < 3 * yearTicks / 64; ++i) {
            const int previousYear = GameState::year;
            advance(manager, 64);
            if (GameState::year != previousYear) {
                const FoodSample current = sample();
                qInfo() << "Annual inventory" << GameState::year
                        << "bread" << game->inv()->itemCount("Bread", "Wheat")
                        << "flour" << game->inv()->itemCount("Flour", "Wheat")
                        << "grain" << game->inv()->itemCount("Grain", "Wheat")
                        << "beer" << game->inv()->itemCount("Beer", "Wheat");
                // stdout is captured by Windows CI and shells without a debugger.
                std::printf("Annual flow year %d baked %d milled %d brewed %d stock change bread/flour/grain/beer %d %d %d %d\n",
                            int(GameState::year), current.baked - previous.baked,
                            current.milled - previous.milled, current.brewed - previous.brewed,
                            current.bread - previous.bread, current.flour - previous.flour,
                            current.grain - previous.grain, current.beer - previous.beer);
                std::fflush(stdout);
                previous = current;
            }
            require(game->gm()->gnomes().size() == 1 && game->gm()->gnomes().first()->id() == settler,
                    "Settler did not survive");
        }
        int brewed = 0;
        for (const auto& job : distillery->jobList())
            if (job.craftID == "Beer") brewed = job.alreadyCrafted;
        const auto remainingBeer = game->inv()->itemCount("Beer", "Wheat");
        qInfo() << "Brewed" << brewed << "remaining" << remainingBeer
                << "thirst" << game->gm()->gnomes().first()->need("Thirst");
        require(brewed > 0 && brewed > int(remainingBeer), "Brewed drinks were not consumed");
        int flour = 0, bread = 0;
        for (const auto& job : kitchen->jobList()) {
            if (job.craftID == "FlourKitchen") flour = job.alreadyCrafted;
            if (job.craftID == "Bread") bread = job.alreadyCrafted;
        }
        qInfo() << "Year production" << GameState::year << "flour" << flour << "bread" << bread
                << "hunger" << game->gm()->gnomes().first()->need("Hunger");
        const auto finalBread = game->inv()->itemCount("Bread", "Wheat");
        qInfo() << "Final bread" << finalBread << "grain" << game->inv()->itemCount("Grain", "Wheat") << "seeds" << game->inv()->itemCount("Seed", "Wheat");
        require(GameState::year == year + 3 && GameState::seasonString == "Spring" &&
                flour > 1 && bread > int(initialBread) && finalBread > 0 &&
                initialBread + bread > finalBread, "Yearly production or consumption failed");
        qInfo() << "Bread inventory" << initialBread << "->" << finalBread;
        for (const auto& job : kitchen->jobList())
            if (job.mode == CraftMode::Repeat) kitchen->cancelJob(job.id);
        require(kitchen->jobList().isEmpty(), "Repeat orders were not cancelled");
        connector->onEndGame();
        Global::cfg = nullptr;
        qunsetenv("KNOMIRA_TEST_DATA_ROOT");
        return 0;
    } catch (const std::exception& error) {
        qCritical("Food year failed: %s", error.what());
        Global::cfg = nullptr;
        qunsetenv("KNOMIRA_TEST_DATA_ROOT");
        return 1;
    }
}
