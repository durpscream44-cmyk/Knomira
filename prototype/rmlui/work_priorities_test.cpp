// Work importance regressions: numbers decide what a settler does first, last and never.
#include <QPointer>
#include "embark_world.h"
#include "work_priorities.h"
#include "worker_coverage.h"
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
#error Work test requires the isolated data root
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
    if (qEnvironmentVariableIntValue("KNOMIRA_RUN_WORK") != 1 || content.isEmpty()) {
        qInfo("SKIP: set KNOMIRA_RUN_WORK=1 and authorized KNOMIRA_TEST_CONTENT_DIR");
        return 77;
    }
    try {
        require(QDir::isAbsolutePath(content) && QFileInfo::exists(content + "/tilesheet/default.png"),
                "Invalid authorized content directory");
        QTemporaryDir root;
        require(root.isValid(), "Could not allocate temporary root");
        QFile marker(root.filePath(".knomira-isolated-test-root"));
        require(marker.open(QIODevice::WriteOnly) && marker.write("work\n") > 0,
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
        Global::newGameSettings->setKingdomName("Work");
        Global::newGameSettings->setPeaceful(true);
        std::srand(120531);
        connector->onStartNewGame();
        auto* game = manager.game();
        require(game && game->gm()->gnomes().size() == 5, "Could not start test colony");

        const auto& crew = game->gm()->gnomes();
        WorkPriorities work;
        auto* worker = crew.first();
        const auto original = worker->skillPrios();
        require(work.planFor(worker).job == "Default", "Unexpected starting plan");
        // Equal numbers must keep the engine's own default order.
        work.changeJob(game, worker, 1);
        QStringList expected;
        for (const auto& id : original) if (WorkPriorities::skills().contains(id)) expected.append(id);
        QStringList kept;
        for (const auto& id : worker->skillPrios()) if (expected.contains(id)) kept.append(id);
        if (kept != expected) std::printf("Kept %s\nExpected %s\n", qPrintable(kept.join(" ")), qPrintable(expected.join(" ")));
        std::fflush(stdout);
        require(work.planFor(worker).job == "General" && kept == expected, "Equal numbers changed the default order");
        work.changeJob(game, worker, 1);
        require(work.planFor(worker).job == "Farmer" && worker->skillPrios().mid(0, 2) == QStringList({"Farming", "Horticulture"}) &&
                worker->skillPrios().contains("Construction"), "Farmer does not lead with farming");
        // Never removes the work, and numbers stay in range.
        work.setLevel(game, worker, "Mining", -5);
        require(!worker->skillPrios().contains("Mining") && work.planFor(worker).job == "Personal", "Never still allows mining");
        work.setLevel(game, worker, "Mining", 50);
        require(work.planFor(worker).levels.value("Mining") == 10 && worker->skillPrios().first() == "Mining", "Importance left its range");
        // Custom jobs can be shared, are limited, and can be deleted without losing numbers.
        work.saveJob(game, worker);
        for (int i = 0; i < 20 && work.planFor(crew[1]).job != "Custom 1"; ++i) work.changeJob(game, crew[1], 1);
        require(work.planFor(crew[1]).levels == work.planFor(worker).levels, "Custom job was not shared");
        for (int i = 0; i < 6; ++i) work.saveJob(game, crew[1]);
        require(work.custom.size() == WorkPriorities::MaxCustom, "Custom job limit is wrong");
        const auto numbers = work.planFor(worker).levels;
        while (work.custom.size() > 1) work.forgetJob(game, crew[1]), work.changeJob(game, crew[1], -1);
        require(work.planFor(worker).levels == numbers, "Deleting a job changed someone's numbers");

        // Real work: offer the same settler a wall and a tree and see which it takes.
        const auto only = [&](Gnome* gnome, WorkPriorities::Levels levels) {
            for (const auto& id : WorkPriorities::skills()) if (!levels.contains(id)) levels[id] = 0;
            work.assign(gnome, {"Personal", levels});
        };
        const auto offer = [&](const QString& action) {
            const Position from = worker->getPos();
            Global::sel->setAction(action);
            if (action == "BuildWall") { Global::sel->setItemID("BlockWall"); Global::sel->setMaterials({"Granite"}); }
            Position tile;
            int best = 1000000;
            for (int x = 3; x < 60; ++x) for (int y = 3; y < 60; ++y) {
                Position at(x, y, from.z);
                if (at.distSquare(from) >= best || at.distSquare(from) < 9 || !game->jm()->getJobAtPos(at).isNull()) continue;
                Global::sel->updateSelection(at, false, false);
                const auto& tiles = Global::sel->getSelection();
                if (!tiles.isEmpty() && tiles.first().second) { tile = at; best = at.distSquare(from); }
            }
            require(!tile.isZero(), "Nowhere to place an order");
            Global::sel->updateSelection(tile, false, false);
            if (!Global::sel->leftClick(tile, false, false)) Global::sel->leftClick(tile, false, false);
            Global::sel->clear();
            const auto job = game->jm()->getJobAtPos(tile);
            require(!job.isNull(), "Order was not placed");
            return job->id();
        };
        const auto exists = [&](unsigned int id) { return !game->jm()->getJob(id).isNull(); };
        for (auto* gnome : crew) only(gnome, {});
        // Nobody may work, so nothing happens.
        auto tree = offer("FellTree"), wall = offer("BuildWall");
        advance(manager, 3000);
        require(exists(tree) && exists(wall), "Work was done by settlers set to never");
        // Hauling carries the block. The two orders are only separated by importance.
        const auto first = [&](const QString& lead) {
            only(worker, {{"Woodcutting", lead == "Woodcutting" ? 10 : 2}, {"Construction", lead == "Construction" ? 10 : 3},
                          {"Hauling", lead == "Construction" ? 9 : 1}});
            for (int i = 0; i < 400 && exists(tree) && exists(wall); ++i) advance(manager, 50);
            const QString done = exists(tree) && exists(wall) ? "nothing" : exists(wall) ? "tree" : "wall";
            for (int i = 0; i < 400 && (exists(tree) || exists(wall)); ++i) advance(manager, 50);
            require(!exists(tree) && !exists(wall), "Less important work was never done");
            return done;
        };
        const auto a = first("Woodcutting");
        tree = offer("FellTree"); wall = offer("BuildWall");
        const auto b = first("Construction");
        std::printf("Woodcutting 10 finished the %s first, Construction 10 the %s first\n", qPrintable(a), qPrintable(b));
        std::fflush(stdout);
        require(a == "tree" && b == "wall", "Importance did not decide the order");

        // Reload through a real save: the numbers and the engine order both return.
        work.save(game);
        // The highest priority beats everyone's own order, and the material for it comes along.
        {
            for (auto* gnome : crew) only(gnome, {});
            advance(manager, 200);
            QList<unsigned int> trees;
            for (int i = 0; i < 4; ++i) trees << offer("FellTree");
            const auto gate = offer("BuildWall");
            auto spot = game->jm()->getJob(gate)->pos();
            advance(manager, 5);
            for (int i = 0; i < 9; ++i) game->jm()->raisePrio(spot);
            const auto job = game->jm()->getJob(gate);
            require(job->priority() == 9 && !job->haulSubJobs().isEmpty(), "The urgent order has no material on the way");
            for (auto id : job->haulSubJobs()) require(game->jm()->getJob(id)->priority() == 9, "The material of an urgent order is not urgent");
            only(worker, {{"Woodcutting", 10}, {"Construction", 1}, {"Hauling", 1}});
            for (int i = 0; i < 400 && exists(gate) && std::all_of(trees.begin(), trees.end(), exists); ++i) advance(manager, 25);
            require(!exists(gate) && std::all_of(trees.begin(), trees.end(), exists), "An urgent order had to wait");
            for (int i = 0; i < 800 && std::any_of(trees.begin(), trees.end(), exists); ++i) advance(manager, 50);
            require(std::none_of(trees.begin(), trees.end(), exists), "Ordinary work did not go on afterwards");
            std::puts("Urgent wall first, then the trees");
        }

        // Work that nobody may do is reported, and only while it is waiting.
        {
            const auto before = work;
            work.keepAll(game);
            for (auto* g : crew) only(g, {{"Farming", 5}});
            offer("FellTree");
            auto report = WorkerCoverage::check(game, work);
            std::printf("Coverage: %s\n", qPrintable(report.text()));
            require(report.nobody.contains("woodcutting") && !report.nobody.contains("farming") && !report.nobody.contains("brewing"), "Work without a worker was not reported");
            only(crew[1], {{"Woodcutting", 3}});
            report = WorkerCoverage::check(game, work);
            require(!report.nobody.contains("woodcutting") && report.weak.contains("woodcutting"), "Work done only on the side was not reported");
            for (auto* g : crew) only(g, {{"Hauling", 10}, {"Woodcutting", 5}});
            report = WorkerCoverage::check(game, work);
            require(report.haulersFirst == 5 && report.text().contains("hauling first") && report.weak.isEmpty(), "Too many haulers were not reported");
            work.bringBack(game);
            for (auto* g : crew) require(work.planFor(g).levels == before.planFor(g).levels, "The saved numbers did not come back");
        }
        const auto plan = work.planFor(worker).levels;
        const auto order = worker->skillPrios();
        const auto id = worker->id();
        connector->onSaveGame();
        const QString save = root.path() + "/save/Work";
        const auto found = QDir(save).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Time);
        require(!found.isEmpty(), "No save was written");
        GameState::colonyPlan.clear();
        connector->onLoadGame(save + "/" + found.first());
        game = manager.game();
        WorkPriorities again;
        again.restore();
        auto* back = game->gm()->gnome(id);
        require(back && back->skillPrios() == order && again.planFor(back).levels == plan && again.custom.size() == 1,
                "Work importance did not survive a reload");
        connector->onEndGame();
        Global::cfg = nullptr;
        qunsetenv("KNOMIRA_TEST_DATA_ROOT");
        std::puts("PASS: work importance regressions.");
        return 0;
    } catch (const std::exception& error) {
        std::fprintf(stderr, "Work: %s\n", error.what());
        std::fflush(stderr);
        std::_Exit(1);
    }
}
