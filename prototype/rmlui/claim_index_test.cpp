// Claim index regressions: canceled work releases its materials before and after a reload.
#include <QPointer>
#include "embark_world.h"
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
#error Claim test requires the isolated data root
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
    if (qEnvironmentVariableIntValue("KNOMIRA_RUN_CLAIMS") != 1 || content.isEmpty()) {
        qInfo("SKIP: set KNOMIRA_RUN_CLAIMS=1 and authorized KNOMIRA_TEST_CONTENT_DIR");
        return 77;
    }
    try {
        require(QDir::isAbsolutePath(content) && QFileInfo::exists(content + "/tilesheet/default.png"),
                "Invalid authorized content directory");
        QTemporaryDir root;
        require(root.isValid(), "Could not allocate temporary root");
        QFile marker(root.filePath(".knomira-isolated-test-root"));
        require(marker.open(QIODevice::WriteOnly) && marker.write("claims\n") > 0,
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
        configureEmbarkWorld(Global::newGameSettings, 5);
        Global::newGameSettings->setSeed("120531");
        Global::newGameSettings->setKingdomName("Claims");
        Global::newGameSettings->setPeaceful(true);
        std::srand(120531);
        connector->onStartNewGame();
        auto* game = manager.game();
        require(game && game->gm()->gnomes().size() == 5, "Could not start test colony");

        const auto freeBlocks = [&] { return int(game->inv()->itemCount("Block", "Granite")); };
        const int all = freeBlocks();
        require(all == 64, "Unexpected starting blocks");
        // Order a wall and stop as soon as its block is reserved.
        const auto reserve = [&] {
            const Position from = game->gm()->gnomes().first()->getPos();
            Global::sel->setAction("BuildWall");
            Global::sel->setItemID("BlockWall");
            Global::sel->setMaterials({"Granite"});
            Position tile;
            for (int x = 3; x < 60 && tile.isZero(); ++x) for (int y = 3; y < 60 && tile.isZero(); ++y) {
                Position at(x, y, from.z);
                Global::sel->updateSelection(at, false, false);
                const auto& tiles = Global::sel->getSelection();
                if (!tiles.isEmpty() && tiles.first().second && at.distSquare(from) > 200) tile = at;
            }
            require(!tile.isZero(), "No wall location");
            Global::sel->updateSelection(tile, false, false);
            Global::sel->leftClick(tile, false, false);
            Global::sel->updateSelection(tile, false, false);
            Global::sel->leftClick(tile, false, false);
            Global::sel->clear();
            require(!game->jm()->getJobAtPos(tile).isNull(), "Wall was not ordered");
            for (int i = 0; i < 400 && freeBlocks() == all; ++i) advance(manager, 1);
            require(freeBlocks() < all, "Wall never reserved a block");
            return tile;
        };
        const auto cancel = [&](Position tile) {
            game->jm()->cancelJob(tile);
            for (int i = 0; i < 60 && freeBlocks() < all; ++i) advance(manager, 100);
            return freeBlocks();
        };
        const int before = cancel(reserve());
        std::printf("Canceled without reload: %d of %d blocks free\n", before, all);
        std::fflush(stdout);
        require(before == all, "Cancel leaked a block even without a reload");

        const Position tile = reserve();
        connector->onSaveGame();
        const QString save = root.path() + "/save/Claims";
        const auto slots_ = QDir(save).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Time);
        require(!slots_.isEmpty(), "No save was written");
        connector->onLoadGame(save + "/" + slots_.first());
        game = manager.game();
        require(game && game->gm()->gnomes().size() == 5 && freeBlocks() < all, "Reload lost the reservation");
        {
            // The wall, not its delivery, must own the tile after loading.
            const auto order = game->jm()->getJobAtPos(tile);
            require(!order.isNull() && order->type() == "BuildWall", "Loading replaced the wall order with its delivery");
        }
        const int after = cancel(tile);
        int deliveries = 0;
        for (const auto& job : game->jm()->allJobs()) if (job->type() == "HaulToSite") ++deliveries;
        require(game->jm()->getJobAtPos(tile).isNull() && !deliveries, "Canceled work left an order behind");
        std::printf("Canceled after reload: %d of %d blocks free\n", after, all);
        std::fflush(stdout);
        if (after != all)
            for (const auto& item : game->inv()->allItems())
                if (item.itemSID() == "Block" && !item.isFree()) {
                    const auto job = game->jm()->getJob(item.claimOwner());
                    std::printf("Held block: claim %d owner %u job %s carried by %u\n", int(item.claim()), item.claimOwner(),
                                job.isNull() ? "missing" : qPrintable(job->type()), item.isHeldBy());
                    std::fflush(stdout);
                }
        require(after == all, "A canceled wall kept its block reserved after a reload");

        // A claim that moved on must not be released through its old owner.
        auto* inv = game->inv();
        const auto block = inv->getClosestItem(game->gm()->gnomes().first()->getPos(), true, "Block", "Granite");
        const auto holder = game->gm()->gnomes().first()->id();
        const unsigned int oldJob = 900000001;
        require(block, "No block for the ownership check");
        inv->setInJob(block, oldJob);
        inv->setIsUsedBy(block, holder);
        inv->freeAllClaimedBy(oldJob);
        require(inv->isUsedBy(block) == holder, "An old job released another owner's item");
        inv->freeAllClaimedBy(holder);
        require(!inv->isUsedBy(block) && !inv->isInJob(block), "Owner could not release its item");
        connector->onEndGame();
        Global::cfg = nullptr;
        qunsetenv("KNOMIRA_TEST_DATA_ROOT");
        std::puts("PASS: claim index regressions.");
        return 0;
    } catch (const std::exception& error) {
        std::fprintf(stderr, "Claims: %s\n", error.what());
        std::fflush(stderr);
        std::_Exit(1);
    }
}
