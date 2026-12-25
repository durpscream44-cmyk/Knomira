// Shelter regressions: recall must not starve settlers, and plans persist per colony.
#include <QPointer>
#include "colony_shelter.h"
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
        require(!shelter.active() && !GameState::alarm && shelter.status.startsWith("There is another opening"),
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

        // Plans are stored with the colony. A new colony starts clean.
        ItemLimits limits;
        limits.selected = "Plank";
        for (int i = 0; i < 12; ++i) limits.adjust(1);
        ColonyWorkOrders orders;
        orders.toggle();
        orders.adjust(game, true, 1);
        QVariantMap saved;
        GameState::serialize(saved);
        GameState::colonyPlan.clear();
        GameState::load(saved);
        ColonyShelter shelter2; ItemLimits limits2; ColonyWorkOrders orders2;
        shelter2.restore(); limits2.restore(); orders2.restore();
        require(shelter2.gates == shelter.gates && limits2.minimums == limits.minimums && limits2.minimums.value("Plank") == 30 &&
                orders2.enabled && orders2.needs.foodSetting == orders.needs.foodSetting &&
                orders2.needs.drinkSetting == ColonyNeeds::Automatic, "Plans were not restored");
        require(!GameState::alarm, "Loaded into an alarm that nothing can end");
        saved.remove("colonyPlan");
        GameState::load(saved);
        shelter2.restore(); limits2.restore(); orders2.restore();
        require(shelter2.gates.isEmpty() && limits2.minimums.isEmpty() && !orders2.enabled, "Older save gained plans");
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
