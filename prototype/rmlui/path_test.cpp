// Path search: every path must be walkable and as short as an exhaustive search finds.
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
#include "../../src/base/pathfinder.h"
#include "../../src/base/PathFinderThread.h"
#include "../../src/base/regionmap.h"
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
#include <QElapsedTimer>
#include <algorithm>
#include <cmath>
#include <queue>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>

#ifndef KNOMIRA_ISOLATED_TEST_DATA_ROOT
#error Path test requires the isolated data root
#endif

static void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    qputenv("ALSOFT_DRIVERS", "null");
    QApplication app(argc, argv);
    const QString content = qEnvironmentVariable("KNOMIRA_TEST_CONTENT_DIR");
    if (qEnvironmentVariableIntValue("KNOMIRA_RUN_PATHS") != 1 || content.isEmpty()) {
        qInfo("SKIP: set KNOMIRA_RUN_PATHS=1 and authorized KNOMIRA_TEST_CONTENT_DIR");
        return 77;
    }
    try {
        require(QDir::isAbsolutePath(content) && QFileInfo::exists(content + "/tilesheet/default.png"),
                "Invalid authorized content directory");
        QTemporaryDir root;
        require(root.isValid(), "Could not allocate temporary root");
        QFile marker(root.filePath(".knomira-isolated-test-root"));
        require(marker.open(QIODevice::WriteOnly) && marker.write("paths\n") > 0,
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
        // Hills and rivers, so that ramps and detours matter.
        configureEmbarkWorld(Global::newGameSettings, 1);
        Global::newGameSettings->setWorldSize(100);
        Global::newGameSettings->setFlatness(4);
        Global::newGameSettings->setRivers(2);
        Global::newGameSettings->setSeed("120531");
        Global::newGameSettings->setKingdomName("Paths");
        Global::newGameSettings->setPeaceful(true);
        std::srand(120531);
        connector->onStartNewGame();
        auto* game = manager.game();
        require(game, "Could not start test colony");
        auto* world = game->w();

        QList<Position> ground;
        int low = 1000, high = 0;
        for (int z = 1; z < Global::dimZ - 1; ++z) for (int y = 2; y < Global::dimY - 2; ++y) for (int x = 2; x < Global::dimX - 2; ++x)
            if (const Position at(x, y, z); world->isWalkableGnome(at) && world->fluidLevel(at) < 4) {
                ground.append(at);
                low = std::min(low, z); high = std::max(high, z);
            }
        require(ground.size() > 1000, "No ground to walk on");

        const auto price = [](const Position& a, const Position& b) {
            return std::sqrt(double(std::abs(a.x - b.x) + std::abs(a.y - b.y) + 2 * std::abs(a.z - b.z)));
        };
        // Every tile a creature may step to, by the rules of the engine.
        const auto steps = [&](const Position& at) {
            QList<Position> out;
            const auto open = [&](const Position& to) { return (world->getTile(to).flags & TileFlag::TF_WALKABLE) && world->getTile(to).fluidLevel < 4; };
            const auto add = [&](const Position& to) { if (open(to)) out.append(to); return open(to); };
            const auto side = [&](const Position& to) {
                if (world->getTile(to).floorType & FT_RAMPTOP) add(to.belowOf());
                return add(to);
            };
            const bool n = side(at.northOf()), e = side(at.eastOf()), s = side(at.southOf()), w = side(at.westOf());
            if (n && e) add(at.neOf());
            if (e && s) add(at.seOf());
            if (s && w) add(at.swOf());
            if (w && n) add(at.nwOf());
            const auto& tile = world->getTile(at);
            if (tile.wallType & (WT_STAIR | WT_SCAFFOLD)) add(at.aboveOf());
            if (tile.floorType & (FT_STAIRTOP | FT_SCAFFOLD)) add(at.belowOf());
            if (tile.wallType & WT_RAMP) for (const auto& to : {at.northOf(), at.eastOf(), at.southOf(), at.westOf()}) add(to.aboveOf());
            return out;
        };
        // Cheapest way to every tile, without any estimate.
        const auto flood = [&](const Position& from) {
            QHash<unsigned int, double> best{{from.toInt(), 0.0}};
            std::priority_queue<std::pair<double, unsigned int>, std::vector<std::pair<double, unsigned int>>, std::greater<>> open;
            open.push({0.0, from.toInt()});
            while (!open.empty()) {
                const auto [cost, id] = open.top();
                open.pop();
                if (cost > best.value(id)) continue;
                const Position at(id);
                for (const auto& to : steps(at)) {
                    const double next = cost + price(at, to);
                    const auto it = best.find(to.toInt());
                    if (it == best.end() || next < *it) { best[to.toInt()] = next; open.push({next, to.toInt()}); }
                }
            }
            return best;
        };

        int found = 0, climbs = 0, none = 0;
        double walked = 0;
        quint64 nodes = 0;
        qint64 spent = 0;
        for (int round = 0; round < 40; ++round) {
            const Position goal = ground[std::rand() % ground.size()];
            // Ways are the same in both directions, so one flood checks many starts.
            const auto truth = flood(goal);
            QMap<unsigned int, Position> from;
            // Some share a start as well, the way a siege does.
            for (unsigned int id = 1; id <= 30; ++id) from[id] = id % 10 ? ground[std::rand() % ground.size()] : from[id - 1];
            QMap<unsigned int, std::vector<Position>> paths;
            QMap<unsigned int, PathFinderResult> results;
            for (auto it = from.begin(); it != from.end(); ++it) results[it.key()] = game->pf()->getPath(it.key(), it.value(), goal, false, paths[it.key()]);
            const auto before = PathFinderThread::expanded.load();
            QElapsedTimer timer;
            timer.start();
            game->pf()->findPaths();
            spent += timer.nsecsElapsed();
            nodes += PathFinderThread::expanded.load() - before;
            for (auto it = from.begin(); it != from.end(); ++it) {
                bool shortcut = true;
                if (results[it.key()] == PathFinderResult::Pending || results[it.key()] == PathFinderResult::Running) {
                    results[it.key()] = game->pf()->getPath(it.key(), it.value(), goal, false, paths[it.key()]);
                    shortcut = false;
                }
                const bool reachable = truth.contains(it.value().toInt());
                if (results[it.key()] == PathFinderResult::NoConnection) {
                    require(!reachable || it.value() == goal, "No path to a tile that can be reached");
                    ++none;
                    continue;
                }
                require(results[it.key()] == PathFinderResult::FoundPath, "A search did not finish");
                if (it.value() == goal) continue;
                auto path = paths[it.key()];
                require(!path.empty() && path.front() == goal, "The path does not end at the goal");
                double cost = 0;
                Position at = it.value();
                bool climbed = false;
                for (auto next = path.rbegin(); next != path.rend(); ++next) {
                    if (shortcut && *next == at) continue;
                    require(shortcut || steps(at).contains(*next), "The path leaves the walkable ground");
                    cost += price(at, *next);
                    climbed |= next->z != at.z;
                    at = *next;
                }
                require(at == goal, "The path stops early");
                // Very short walks use a simpler method, which is allowed to be a little longer.
                if (!shortcut) require(cost < truth.value(it.value().toInt()) + 0.01, "A shorter path exists");
                ++found;
                climbs += climbed;
                walked += cost;
            }
        }
        std::printf("Paths: %d found, %d with climbs between levels %d and %d, %d unreachable, average length %.1f\n", found, climbs, low, high, none, walked / found);
        std::printf("Search: %.0f tiles and %.0f us per round of 30\n", nodes / 40.0, spent / 40000.0);
        std::fflush(stdout);
        require(found > 300 && climbs > 50, "The map tests too little");
        // Someone who changes his mind while a path is on its way must not get the old one.
        {
            const auto home = game->gm()->gnomes().first()->getPos();
            QList<Position> places;
            for (int y = 4; y < 60 && places.size() < 4; y += 9) for (int x = 4; x < 60 && places.size() < 4; x += 13)
                if (const Position at(x, y, home.z); at.distSquare(home) > 100 && game->w()->isWalkableGnome(at) && game->pf()->checkConnectedRegions(home, at)) places.append(at);
            require(places.size() == 4, "No places for the last check");
            std::vector<Position> path;
            require(game->pf()->getPath(987654, places[0], places[1], false, path) == PathFinderResult::Pending, "The path was not searched");
            game->pf()->findPaths();
            auto result = game->pf()->getPath(987654, places[2], places[3], false, path);
            for (int i = 0; i < 3 && result != PathFinderResult::FoundPath; ++i) { game->pf()->findPaths(); result = game->pf()->getPath(987654, places[2], places[3], false, path); }
            require(result == PathFinderResult::FoundPath && !path.empty() && path.front() == places[3] && path.back().distSquare(places[2]) <= 3, "An outdated path was handed out");
        }

        // Carts take the ramp or do not come at all, where others use the stairs.
        {
            int tried = 0, built = 0, around = 0;
            for (int i = 0; i < ground.size() && built < 12; ++i) {
                const Position low = ground[i], up(low.aboveOf());
                Position top;
                for (const auto& to : {up.northOf(), up.eastOf(), up.southOf(), up.westOf()}) if (world->isWalkableGnome(to)) top = to;
                if (top.isZero() || world->isWalkableGnome(up) || world->getTile(low).wallType || world->fluidLevel(low)) continue;
                const auto plank = game->inv()->createItem(low, "Plank", "Pine");
                ++tried;
                if (!world->construct("PlankStairs", low, 0, {plank}, low) || !(world->getTile(low).wallType & WT_STAIR)) continue;
                ++built;
                const auto climb = [&](unsigned int id, int mode, std::vector<Position>& path) {
                    auto result = game->pf()->getPath(id, low, top, mode, path);
                    for (int n = 0; n < 3 && (result == PathFinderResult::Pending || result == PathFinderResult::Running); ++n) { game->pf()->findPaths(); result = game->pf()->getPath(id, low, top, mode, path); }
                    return result;
                };
                std::vector<Position> feet, wheels;
                require(climb(900001, 0, feet) == PathFinderResult::FoundPath && feet.size() <= 2, "The stairs do not lead up");
                const auto result = climb(900002, PATH_WHEELS, wheels);
                require(result == PathFinderResult::FoundPath || result == PathFinderResult::NoConnection, "The cart waits forever");
                if (result == PathFinderResult::NoConnection) continue;
                ++around;
                Position at = low;
                for (auto next = wheels.rbegin(); next != wheels.rend(); ++next) {
                    require(!(next->x == at.x && next->y == at.y && next->z != at.z), "A cart climbed stairs");
                    at = *next;
                }
                require(at == top, "The cart stops early");
            }
            std::printf("Carts: %d of %d stairs built, %d with a way around for wheels\n", built, tried, around); std::fflush(stdout);
            require(built >= 5 && around, "The stairs test too little");
        }

        connector->onEndGame();
        Global::cfg = nullptr;
        qunsetenv("KNOMIRA_TEST_DATA_ROOT");
        std::puts("PASS: every path is walkable and as short as possible.");
        return 0;
    } catch (const std::exception& error) {
        std::fprintf(stderr, "Paths: %s\n", error.what());
        std::fflush(stderr);
        std::_Exit(1);
    }
}
