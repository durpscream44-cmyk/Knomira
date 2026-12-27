// Times a squad fighting raiders. Every fallen unit is replaced, so the load stays constant.
// KNOMIRA_BENCH_UNITS (half settlers, half goblins), KNOMIRA_BENCH_TICKS and KNOMIRA_BENCH_MODE:
//   fight  squad against goblins
//   magic  the same with every fourth unit on both sides casting, one settler in ten healing and one guard yak per ten
//   peace  the same settlers next to as many tame yaks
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
#include "../../src/base/logger.h"
#if __has_include("../../src/game/combat.h")
#include "../../src/game/combat.h"
#define KNOMIRA_SHARED_COMBAT 1
#endif
#include "../../src/game/creaturemanager.h"
#include "../../src/game/militarymanager.h"
#include "../../src/base/pathfinder.h"
#include <QElapsedTimer>
#include <QQueue>
#include <algorithm>
#include <ctime>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>

#ifndef KNOMIRA_ISOLATED_TEST_DATA_ROOT
#error Combat benchmark requires the isolated data root
#endif

static void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    qputenv("ALSOFT_DRIVERS", "null");
    QApplication app(argc, argv);
    const QString content = qEnvironmentVariable("KNOMIRA_TEST_CONTENT_DIR");
    if (qEnvironmentVariableIntValue("KNOMIRA_RUN_COMBAT_BENCH") != 1 || content.isEmpty()) {
        qInfo("SKIP: set KNOMIRA_RUN_COMBAT_BENCH=1 and authorized KNOMIRA_TEST_CONTENT_DIR");
        return 77;
    }
    try {
        require(QDir::isAbsolutePath(content) && QFileInfo::exists(content + "/tilesheet/default.png"),
                "Invalid authorized content directory");
        QTemporaryDir root;
        require(root.isValid(), "Could not allocate temporary root");
        QFile marker(root.filePath(".knomira-isolated-test-root"));
        require(marker.open(QIODevice::WriteOnly) && marker.write("combat-bench\n") > 0,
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
        settings->setKingdomName("Combat Bench");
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


        const auto env = [](const char* name, int value) {
            bool ok = false;
            const int set = qEnvironmentVariableIntValue(name, &ok);
            return ok ? set : value;
        };
        const int units = env("KNOMIRA_BENCH_UNITS", 100), ticks = env("KNOMIRA_BENCH_TICKS", 1200);
        const auto mode = qEnvironmentVariable("KNOMIRA_BENCH_MODE");
        const bool fight = mode != "peace", magic = mode == "magic" || mode == "all" || mode == "ruled";
#ifdef KNOMIRA_SHARED_COMBAT
        GameState::magicMissile = GameState::healingMagic = GameState::battleBeasts = GameState::beastGuard = magic;
#ifdef KNOMIRA_EXHAUSTION
        GameState::exhaustion = mode == "all" || mode == "tiring" || mode == "ruled";
        GameState::squadRules = mode == "rules" || mode == "ruled";
#endif
#else
        require(!magic, "This version has no magic");
#endif
        const int side = units / 2;

        // Open ground around the first settler, split into a west and an east half.
        const auto home = game->gm()->gnomes().first()->getPos();
        QList<Position> ground;
        QSet<unsigned int> seen{home.toInt()};
        QQueue<Position> next;
        next.enqueue(home);
        while (!next.isEmpty() && ground.size() < 1600) {
            const auto at = next.dequeue();
            ground.append(at);
            for (const auto& to : game->w()->connectedNeighbors(at))
                if (!seen.contains(to.toInt()) && game->w()->isWalkableGnome(to)) { seen.insert(to.toInt()); next.enqueue(to); }
        }
        QList<Position> west, east;
        for (const auto& at : ground) {
            if (at.x <= home.x - 3) west.append(at);
            if (at.x >= home.x + 3) east.append(at);
        }
        require(west.size() >= side && east.size() >= side, "Not enough open ground");

        std::srand(120531);
        int spawned = 0;
        const auto settler = [&]() {
            game->gm()->addGnome(west[spawned++ % side]);
            auto* gnome = game->gm()->gnomes().last();
            require(game->mil()->moveGnomeDown(gnome->id()), "Could not join the squad");
#ifdef KNOMIRA_SHARED_COMBAT
            if (magic && spawned % 4 == 0) game->combat()->grantMissile(gnome->id(), 50);
            if (magic && spawned % 10 == 5) game->combat()->grantHealing(gnome->id(), 50);
            if (magic && spawned % 10 == 1) {
                const auto id = game->cm()->addCreature(CreatureType::ANIMAL, "Yak", gnome->getPos(), Gender::MALE, true, true, 1);
                if (game->combat()->enlist(id, game->mil()->squads().first().id)) game->combat()->guard(id, gnome->id());
            }
#endif
        };
        const auto other = [&]() {
            const auto at = east[spawned++ % side];
            [[maybe_unused]] const auto id = fight ? game->cm()->addCreature(CreatureType::MONSTER, "Goblin", at, Gender::MALE, true, false, 1)
                  : game->cm()->addCreature(CreatureType::ANIMAL, "Yak", at, Gender::MALE, true, true, 1);
#ifdef KNOMIRA_SHARED_COMBAT
            if (magic && spawned % 4 == 0) game->combat()->grantMissile(id, 50);
#endif
        };
        const auto squad = game->mil()->squads().first().id;
        for (const auto& type : game->cm()->types())
            game->mil()->onSetAttitude(squad, type, type == "Goblin" ? MilAttitude::HUNT : MilAttitude::FLEE);
        require(game->mil()->moveGnomeDown(game->gm()->gnomes().first()->id()), "Could not join the squad");
        while (game->gm()->gnomes().size() < side) settler();
        const QString foe = fight ? "Goblin" : "Yak";
        for (int i = 0; i < side; ++i) other();
        bool goblinsKnown = false;
        for (const auto& prio : game->mil()->squads().first().priorities) goblinsKnown |= prio.type == "Goblin";
        if (!goblinsKnown) std::puts("NOTE: this version cannot order a squad to attack goblins");

        manager.setPaused(false);
        for (auto* timer : game->findChildren<QTimer*>(QString(), Qt::FindDirectChildrenOnly)) timer->stop();
        std::vector<double> times;
        quint64 cursor = 0;
        Global::logger().since(cursor);
        qint64 attacks = 0, hits = 0, fallen = 0;
        double cpu = 0;
        const int warm = 200;
        for (int i = 0; i < warm + ticks; ++i) {
            const auto c = std::clock();
            QElapsedTimer t;
            t.start();
            game->loop();
            const double ms = t.nsecsElapsed() / 1e6;
            if (i >= warm) { times.push_back(ms); cpu += double(std::clock() - c) * 1000 / CLOCKS_PER_SEC; }
            if (i % 64 == 63) QCoreApplication::sendPostedEvents(nullptr, QEvent::MetaCall);
            for (const auto& e : Global::logger().since(cursor)) {
                if (i < warm || e.type != LogType::COMBAT) continue;
                attacks += e.message.contains(" attacks ") || e.message.contains(" punches ") || e.message.contains(" kicks ") || e.message.contains(" casts ");
                hits += e.message.contains(" took ");
            }
            while (game->gm()->gnomes().size() < side) { settler(); ++fallen; }
            for (int have = game->cm()->count(foe); have < side; ++have) { other(); ++fallen; }
            if (i % 200 == 0)
                for (auto* g : game->gm()->gnomes()) { g->addNeed("Thirst", 60); g->addNeed("Hunger", 60); g->addNeed("Sleep", 60); }
        }
        manager.setPaused(true);
        double total = 0;
        for (double ms : times) total += ms;
        std::sort(times.begin(), times.end());
        const auto at = [&](double q) { return times[std::min(times.size() - 1, size_t(q * times.size()))]; };
        std::printf("BENCH %s units %d ticks %d mean %.3f p50 %.3f p95 %.3f p99 %.3f max %.3f ms cpu %.3f ms/tick attacks %lld hits %lld fallen %lld\n",
                    qPrintable(mode.isEmpty() ? "fight" : mode), units, ticks, total / ticks, at(.5), at(.95), at(.99), times.back(), cpu / ticks, attacks, hits, fallen);
#ifdef KNOMIRA_SHARED_COMBAT
        const auto& c = game->combat()->stats;
        std::printf("COUNTS searches %llu paths %llu requests %llu casts %llu heals %llu guarded %llu\n", c.targetSearches, game->pf()->requests(),
                    c.requests, c.casts, c.heals, c.intercepts);
#endif
        std::fflush(stdout);
        std::_Exit(0);
    } catch (const std::exception& error) {
        std::fprintf(stderr, "Combat bench: %s\n", error.what());
        std::fflush(stderr);
        std::_Exit(1);
    }
}
