// Disposable wheat harvest yield regression.
// Exercises guaranteed and probabilistic database harvest outputs.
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
#error Harvest test requires the isolated data root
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
    if (qEnvironmentVariableIntValue("KNOMIRA_RUN_HARVEST") != 1 || content.isEmpty()) {
        qInfo("SKIP: set KNOMIRA_RUN_HARVEST=1 and authorized KNOMIRA_TEST_CONTENT_DIR");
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

        Position tile = game->gm()->gnomes().first()->getPos();
        Plant wheat(tile, "Wheat", true, game);
        const auto grain = game->inv()->itemCount("Grain", "Wheat");
        const auto straw = game->inv()->itemCount("Straw", "Wheat");
        const auto seed = game->inv()->itemCount("Seed", "Wheat");
        std::srand(120531);
        constexpr int harvests = 32;
        for (int i = 0; i < harvests; ++i) {
            require(wheat.harvest(tile), "Wheat harvest did not destroy the plant");
        }
        const auto grainYield = game->inv()->itemCount("Grain", "Wheat") - grain;
        const auto strawYield = game->inv()->itemCount("Straw", "Wheat") - straw;
        const auto seedYield = game->inv()->itemCount("Seed", "Wheat") - seed;
        qInfo() << "Wheat harvest yields" << grainYield << strawYield << seedYield;
        require(grainYield == harvests && strawYield == harvests &&
                seedYield >= harvests && seedYield < 2 * harvests,
                "Guaranteed or bonus wheat yields incorrect");
        connector->onEndGame();
        Global::cfg = nullptr;
        qunsetenv("KNOMIRA_TEST_DATA_ROOT");
        return 0;
    } catch (const std::exception& error) {
        qCritical("Harvest failed: %s", error.what());
        Global::cfg = nullptr;
        qunsetenv("KNOMIRA_TEST_DATA_ROOT");
        return 1;
    }
}