// Disposable distillery construction and brewing regression.
// Construction inputs and grain are supplied explicitly.
#include <QPointer>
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
#error Brewing test requires the isolated data root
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
    if (qEnvironmentVariableIntValue("KNOMIRA_RUN_BREWING") != 1 || content.isEmpty()) {
        qInfo("SKIP: set KNOMIRA_RUN_BREWING=1 and authorized KNOMIRA_TEST_CONTENT_DIR");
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
        auto* distillery = game->wsm()->workshopAt(tile);
        require(distillery, "Distillery was not built");
        config.set("DaysToNextAutoSave", 100000);
        const auto before = game->inv()->itemCount("Beer", "Wheat");
        require(game->inv()->createItem(worker, "Grain", "Wheat"), "Could not supply brewing grain");
        distillery->addJob("Beer", int(CraftMode::Repeat), 1, {"Wheat"});
        bool working = false;
        for (int i = 0; i < 12000 && !working; ++i) {
            advance(manager, 1);
            auto job = game->jm()->getJobAtPos(tile);
            working = !job.isNull() && job->isWorked();
        }
        require(working, "Brewing never entered active work");
        Global::sel->setAction("CreateStockpile");
        Position stockTile;
        bool foundStock = false;
        for (int y = 1; y < 63 && !foundStock; ++y) for (int x = 1; x < 63 && !foundStock; ++x) {
            Position candidate(x, y, worker.z);
            Global::sel->updateSelection(candidate, false, false);
            const auto& selection = Global::sel->getSelection();
            if (!selection.isEmpty() && selection.first().second && !game->spm()->getStockpileAtPos(candidate)) {
                stockTile = candidate;
                foundStock = true;
            }
        }
        require(foundStock, "No stockpile location");
        Global::sel->updateSelection(stockTile, false, false);
        require(!Global::sel->leftClick(stockTile, false, false), "Stockpile did not await second corner");
        Global::sel->updateSelection(stockTile, false, false);
        require(Global::sel->leftClick(stockTile, false, false), "Stockpile creation failed");
        Global::sel->clear();
        auto* stock = game->spm()->getStockpileAtPos(stockTile);
        const auto stored = game->inv()->createItem(stockTile, "Grain", "Wheat");
        require(stock && stored && stock->insertItem(stockTile, stored), "Stockpile insertion failed");
        const auto owner = game->inv()->isInStockpile(stored);
        require(owner != 0, "Stockpile did not own grain");
        const auto jobId = game->jm()->getJobAtPos(tile)->id();
        const auto tick = GameState::tick;
        IO io(game, nullptr);
        const QString slot = io.save();
        require(!slot.isEmpty() && QDir(slot).canonicalPath().startsWith(canonical + "/save/"),
                "Save escaped the disposable root");
        connector->onLoadGame(slot);
        game = manager.game();
        require(game && manager.paused() && GameState::tick == tick, "Reload changed the clock");
        distillery = game->wsm()->workshopAt(tile);
        auto* restoredStock = game->spm()->getStockpileAtPos(stockTile);
        require(restoredStock && game->inv()->isInStockpile(stored) == owner &&
                game->inv()->getItemPos(stored).toInt() == stockTile.toInt() &&
                restoredStock->getFields().contains(stockTile.toInt()) &&
                restoredStock->getFields().value(stockTile.toInt())->items.contains(stored),
                "Stockpile grain ownership or location lost on reload");
        {
            auto restored = game->jm()->getJobAtPos(tile);
            require(distillery && !restored.isNull() && restored->id() == jobId,
                    "Active brewing job was lost on reload");
        }
        config.set("DaysToNextAutoSave", 100000);
        for (int i = 0; i < 200 && game->inv()->itemCount("Beer", "Wheat") <= before; ++i)
            advance(manager, 64);
        require(game->inv()->itemCount("Beer", "Wheat") > before, "Distillery did not produce beer");
        bool cancelled = false;
        for (const auto& job : distillery->jobList()) {
            if (job.craftID == "Beer" && job.mode == CraftMode::Repeat) {
                distillery->cancelJob(job.id);
                cancelled = true;
            }
        }
        require(cancelled, "Brewing repeat was not retained");
        qInfo("Distillery construction, brewing and repeat cancellation passed");
        connector->onEndGame();
        Global::cfg = nullptr;
        qunsetenv("KNOMIRA_TEST_DATA_ROOT");
        return 0;
    } catch (const std::exception& error) {
        qCritical("Brewing failed: %s", error.what());
        Global::cfg = nullptr;
        qunsetenv("KNOMIRA_TEST_DATA_ROOT");
        return 1;
    }
}
