// Disposable colony-level calendar, needs and save/load regression.
// The test uses database season lengths and one tick per in-game minute.
// It supplies food and drink explicitly. It does not establish natural food
// production or survival at the normal simulation tick resolution.
#include "../../src/base/config.h"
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
#error Seasonal test requires the isolated data root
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
    if (qEnvironmentVariableIntValue("KNOMIRA_RUN_SEASONAL_SURVIVAL") != 1 || content.isEmpty()) {
        qInfo("SKIP: set KNOMIRA_RUN_SEASONAL_SURVIVAL=1 and authorized KNOMIRA_TEST_CONTENT_DIR");
        return 77;
    }
    try {
        require(QDir::isAbsolutePath(content) && QFileInfo::exists(content + "/tilesheet/default.png"),
                "Invalid authorized content directory");
        QTemporaryDir root;
        require(root.isValid(), "Could not allocate temporary root");
        QFile marker(root.filePath(".knomira-isolated-test-root"));
        require(marker.open(QIODevice::WriteOnly) && marker.write("seasonal-survival\n") > 0,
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
        // Keep the database's actual season lengths and daylight schedule.
        const int daysPerSeason = DB::select("NumDays", "Seasons", QString("Spring")).toInt();
        require(daysPerSeason > 0, "Invalid season length");
        for (const char* name : {"Summer", "Autumn", "Winter"})
            require(DB::select("NumDays", "Seasons", QString::fromLatin1(name)).toInt() == daysPerSeason,
                    "This test requires equal season lengths");

        GameManager manager;
        auto* connector = manager.eventConnector();
        QObject::connect(connector, &EventConnector::signalHeartbeat,
                         connector, &EventConnector::onHeartbeatResponse);
        auto* settings = Global::newGameSettings;
        settings->setSeed("120531");
        settings->setKingdomName("Season Survival");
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
        Global::util->ticksPerMinute = 1;
        Global::util->ticksPerDay = Global::util->minutesPerHour * Global::util->hoursPerDay;
        const auto settler = game->gm()->gnomes().first()->id();
        const auto position = game->gm()->gnomes().first()->getPos();
        constexpr int supplies = 120;
        for (int i = 0; i < supplies; ++i) {
            require(game->inv()->createItem(position, "Bread", "Wheat") != 0 &&
                    game->inv()->createItem(position, "Beer", "Barley") != 0,
                    "Could not supply food and drink");
        }
        const auto initialBread = game->inv()->itemCount("Bread", "Wheat");
        const auto initialBeer = game->inv()->itemCount("Beer", "Barley");
        require(initialBread >= supplies && initialBeer >= supplies, "Supplies were not indexed");
        require(GameState::seasonString == "Spring", "Unexpected starting season");
        const int initialYear = GameState::year;
        const int dayTicks = Global::util->ticksPerDay;
        require(dayTicks == 1440, "Unexpected accelerated day length");
        const int seasonTicks = dayTicks * daysPerSeason;
        // One full database-length year, including the winter-to-spring transition.
        const QStringList seasons = {"Summer", "Autumn", "Winter", "Spring"};
        for (int season = 0; season < seasons.size(); ++season) {
            advance(manager, seasonTicks);
            game = manager.game();
            require(game && GameState::seasonString == seasons[season],
                    "Calendar failed to enter the expected season");
            require(game->gm()->gnomes().size() == 1 &&
                    game->gm()->gnomes().first()->id() == settler,
                    "Settler did not survive the supplied seasonal run");
            qInfo() << "Seasonal survival:" << GameState::seasonString
                    << "year" << GameState::year << "tick" << GameState::tick
                    << "hunger" << game->gm()->gnomes().first()->need("Hunger")
                    << "thirst" << game->gm()->gnomes().first()->need("Thirst");
            if (season == 1) {
                const auto tick = GameState::tick;
                const auto bread = game->inv()->itemCount("Bread", "Wheat");
                const auto beer = game->inv()->itemCount("Beer", "Barley");
                const auto hunger = game->gm()->gnomes().first()->need("Hunger");
                const auto thirst = game->gm()->gnomes().first()->need("Thirst");
                IO io(game, nullptr);
                const QString slot = io.save();
                require(!slot.isEmpty() && QDir(slot).canonicalPath().startsWith(canonical + "/save/"),
                        "Save escaped the disposable root");
                connector->onLoadGame(slot);
                game = manager.game();
                require(game && manager.paused() && GameState::tick == tick &&
                        GameState::seasonString == "Autumn", "Seasonal reload changed the clock");
                require(game->gm()->gnomes().size() == 1 &&
                        game->gm()->gnomes().first()->id() == settler &&
                        game->gm()->gnomes().first()->need("Hunger") == hunger &&
                        game->gm()->gnomes().first()->need("Thirst") == thirst &&
                        game->inv()->itemCount("Bread", "Wheat") == bread &&
                        game->inv()->itemCount("Beer", "Barley") == beer,
                        "Seasonal reload changed settler needs or supplies");
                // Loading constructs a new Util; restore the test-only clock scale.
                Global::util->ticksPerMinute = 1;
                Global::util->ticksPerDay = dayTicks;
            }
        }
        require(GameState::year == initialYear + 1, "Year did not advance");
        qInfo() << "Supplies:" << initialBread << "->" << game->inv()->itemCount("Bread", "Wheat")
                << "bread," << initialBeer << "->" << game->inv()->itemCount("Beer", "Barley") << "beer";
        require(game->inv()->itemCount("Bread", "Wheat") < initialBread &&
                game->inv()->itemCount("Beer", "Barley") < initialBeer,
                "Settler did not consume both supplied food and drink");
        connector->onEndGame();
        Global::cfg = nullptr;
        qunsetenv("KNOMIRA_TEST_DATA_ROOT");
        qInfo("Accelerated seasonal survival and mid-year reload passed");
        return 0;
    } catch (const std::exception& error) {
        qCritical("Seasonal survival failed: %s", error.what());
        Global::cfg = nullptr;
        qunsetenv("KNOMIRA_TEST_DATA_ROOT");
        return 1;
    }
}
