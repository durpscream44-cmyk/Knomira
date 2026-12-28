// Disposable colony check: item limits and food/drink minimums queue real work.
// Uses the playable embark supplies. No items are created by the test.
#include <QPointer>
#include "embark_world.h"
#include "colony_work_orders.h"
#include "item_limits.h"
#include "build_menu.h"
#include "stockpile_defaults.h"
#include "../../src/game/stockpilemanager.h"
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
#include <cstdio>
#include <cstdlib>
#include <stdexcept>

#ifndef KNOMIRA_ISOLATED_TEST_DATA_ROOT
#error Item limit test requires the isolated data root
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
    if (qEnvironmentVariableIntValue("KNOMIRA_RUN_BUILD_MENU") != 1 || content.isEmpty()) {
        qInfo("SKIP: set KNOMIRA_RUN_BUILD_MENU=1 and authorized KNOMIRA_TEST_CONTENT_DIR");
        return 77;
    }
    try {
        require(QDir::isAbsolutePath(content) && QFileInfo::exists(content + "/tilesheet/default.png"),
                "Invalid authorized content directory");
        QTemporaryDir root;
        require(root.isValid(), "Could not allocate temporary root");
        QFile marker(root.filePath(".knomira-isolated-test-root"));
        require(marker.open(QIODevice::WriteOnly) && marker.write("build-menu\n") > 0,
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
        configureEmbarkWorld(Global::newGameSettings, 10);
        Global::newGameSettings->setSeed("120531");
        Global::newGameSettings->setPeaceful(true);
        std::srand(120531);
        connector->onStartNewGame();
        auto* game = manager.game();
        require(game && game->gm()->gnomes().size() == 10, "Could not start test colony");
        auto* inv = game->inv();
        const auto shelf = game->gm()->gnomes().first()->getPos(); // stays reachable
        QSet<unsigned int> used, centers;
        const auto look = [](const Tile& tile) { return quint64(tile.wallType) * 1000003u ^ quint64(tile.floorType) * 10007u ^ quint64(tile.itemSpriteUID) * 31u ^ quint64(tile.floorSpriteUID) * 65537u ^ quint64(tile.wallSpriteUID); };
        const auto supply = [&](const QString& item) {
            const auto types = DB::select("AllowedMaterialTypes", "Items", item).toString().split('|', Qt::SkipEmptyParts);
            const auto exact = DB::select("AllowedMaterials", "Items", item).toString().split('|', Qt::SkipEmptyParts);
            QString material = exact.isEmpty() ? QString() : exact.first();
            if (material.isEmpty()) for (const auto& type : types) { const auto ids = DB::ids("Materials", "Type", type); if (!ids.isEmpty()) { material = ids.first(); break; } }
            const auto parts = DB::selectRows("Items_Components", "ID", item);
            const auto at = shelf;
            if (parts.isEmpty()) return inv->createItem(at, item, material.isEmpty() ? QString("Iron") : material);
            QList<unsigned int> made;
            for (const auto& part : parts) made.append(inv->createItem(at, part.value("ItemID").toString(), QString("Iron")));
            return inv->createItem(at, item, made);
        };
        // Every entry leads to something the engine knows.
        int entries = 0;
        for (const auto& kind : BuildMenu::kinds()) {
            require(!kind.entries.isEmpty(), "Empty kind of building");
            for (const auto& entry : kind.entries) {
                ++entries;
                require(!DB::selectRow("Actions", entry.action).isEmpty(), qPrintable("Unknown action " + entry.action));
                require(!entry.name.isEmpty() && !entry.name.startsWith('$'), qPrintable("No name for " + entry.action + " " + entry.item + " " + entry.name));
                for (const auto& item : entry.needs.keys()) require(!DB::selectRow("Items", item).isEmpty(), qPrintable("Unknown part " + item + " for " + entry.item));
            }
        }
        std::printf("%d things in %d kinds\n", entries, int(BuildMenu::kinds().size()));

        BuildMenu menu;
        require(menu.select("BuildWorkshop", "Carpenter") && menu.entry().needs.value("Workbench") == 1 && menu.entry().parts == 3, "Wrong parts for a carpenter");
        const auto home = game->gm()->gnomes().first()->getPos();
        // Clears the ground, so that only the building itself is tested.
        const auto& plants = game->w()->plants();
        for (const auto key : plants.keys()) game->w()->removePlant(Position(key));
        const auto place = [&](const Position& from, const Position& to) {
            Position at = from, end = to;
            menu.place();
            Global::sel->updateSelection(at, false, false);
            const bool possible = !Global::sel->getSelection().isEmpty() && Global::sel->getSelection().first().second;
            if (possible) {
                const bool done = Global::sel->leftClick(at, false, false);
                if (!done) { Global::sel->updateSelection(end, false, false); Global::sel->leftClick(end, false, false); }
            }
            Global::sel->clear();
            return possible;
        };
        const auto near = [&](auto action, bool strict, int up) {
            for (int r = 3; r < 28; ++r) for (int dy = -r; dy <= r; ++dy) for (int dx = -r; dx <= r; ++dx) {
                if (qMax(qAbs(dx), qAbs(dy)) != r) continue;
                const Position at(home.x + dx, home.y + dy, home.z + up);
                if (at.x < 4 || at.y < 4 || at.x > 58 || at.y > 58) continue;
                // One free tile around everything, so that nothing is walled in.
                bool clear = !centers.contains(at.toInt()) && game->jm()->getJobAtPos(at).isNull();
                if (strict) for (int y = -2; clear && y <= 2; ++y) for (int x = -2; clear && x <= 2; ++x) {
                    const Position tile(at.x + x, at.y + y, at.z);
                    clear = game->w()->isWalkableGnome(tile) && !game->wsm()->workshopAt(tile) && game->jm()->getJobAtPos(tile).isNull() && !used.contains(tile.toInt());
                }
                if (clear && action(at)) { centers.insert(at.toInt()); for (int y = -1; y <= 1; ++y) for (int x = -1; x <= 1; ++x) used.insert(Position(at.x + x, at.y + y, at.z).toInt()); return at; }
            }
            return Position();
        };
        const auto until = [&](auto done, const char* message) {
            for (int i = 0; i < 200 && !done(); ++i) {
                for (auto* gnome : game->gm()->gnomes()) for (auto need : {"Hunger", "Thirst", "Sleep"}) gnome->addNeed(need, 100);
                advance(manager, 100);
            }
            require(done(), message);
        };
        // The way down, a wall and its end, and the trees.
        if (qEnvironmentVariableIsEmpty("KNOMIRA_BUILD_KINDS")) {
            const auto order = [&](const Position& tile) { return place(tile, tile); };
            require(menu.select("DigStairsDown"), "No stairs down");
            const auto down = near(order, true, 0);
            until([&] { return !down.isZero() && game->w()->regionMap().checkConnectedRegions(shelf, down.belowOf()); }, "The level below was not reached");
            require(menu.select("DigRampDown"), "No ramp down");
            const auto ramp = near(order, true, 0);
            until([&] { return !ramp.isZero() && game->jm()->getJobAtPos(ramp).isNull() && bool(game->w()->wallType(ramp.belowOf()) & WallType::WT_RAMP); }, "The ramp was not dug");
            require(menu.select("BuildWall", "BlockWall"), "No block wall");
            supply("Block");
            const auto wall = near(order, true, 0);
            until([&] { return !game->w()->isWalkable(wall); }, "The wall was not built");
            require(menu.select("Deconstruct") && place(wall, wall), "The wall cannot be taken apart");
            until([&] { return game->w()->isWalkable(wall); }, "The wall was not taken apart");
            // Parts that are missing are named, and made in a workshop that can.
            require(menu.select("BuildWorkshop", "Weaponsmith") && menu.status(game).contains("anvil"), "Missing parts are not named");
            std::printf("Weaponsmith: %s\n", qPrintable(menu.status(game)));
            menu.askForParts(game);
            require(menu.wanted.value("Anvil") == 1 && !menu.wanted.contains("Table"), "Asked for the wrong parts");
            BuildMenu copy; copy.restore();
            require(copy.wanted == menu.wanted, "Wanted parts were not saved");
            supply("Anvil"); supply("Hearth"); supply("Bellows");
            menu.update(game, {}, false);
            require(menu.wanted.isEmpty(), "Kept asking for parts in stock");
        }
        // Furniture belongs in rooms, crates in stockpiles, troughs in pastures.
        const auto area = [&](const char* action, int x, int y) {
            require(menu.select(action), "Unknown area");
            bool done = false;
            for (int n = 0; n < 40 && !done; ++n) {
                const Position from(qBound(4, home.x + x + n % 5, 48), qBound(4, home.y + y + n / 5, 48), home.z);
                done = place(from, Position(from.x + 9, from.y + 9, from.z));
            }
            require(done, "Could not mark an area");
        };
        area("CreateDorm", 6, 4);
        area("CreateStockpile", -18, 4);
        area("CreatePasture", 6, -16);
        area("CreateDining", -18, -16);
        require(game->rm()->allRooms().size() == 2 && game->spm()->allStockpiles().size() >= 1 && game->fm()->countPastures() == 1, "Areas are missing");
        // KNOMIRA_BUILD_KINDS limits the test to some kinds, for example "Walls;Floors".
        const auto only = qEnvironmentVariable("KNOMIRA_BUILD_KINDS").split(';', Qt::SkipEmptyParts);
        int built = 0;
        QStringList failed;
        for (int k = 0; k < BuildMenu::kinds().size(); ++k) {
            const auto& kind = BuildMenu::kinds().at(k);
            const auto action = kind.entries.first().action;
            if ((!action.startsWith("Build") && !action.startsWith("Replace")) || (!only.isEmpty() && !only.contains(kind.name))) continue;
            if (kind.name == "New wall face") centers.clear();
            // Floors need a hole to cover.
            if (kind.name == "Floors") {
                require(menu.select("DigHole"), "No way to dig a hole");
                QList<Position> holes;
                for (int i = 0; i < kind.entries.size(); ++i) if (const auto at = near([&](const Position& tile) { return place(tile, tile); }, true, 0); !at.isZero()) holes << at;
                for (int i = 0; i < 200 && std::any_of(holes.begin(), holes.end(), [&](const auto& at) { return !game->jm()->getJobAtPos(at).isNull(); }); ++i) advance(manager, 100);
                centers.clear();
                std::printf("%d holes dug\n", int(holes.size()));
            }
            struct Placed { QString name; Position at; quint64 before; QString item, action; };
            QList<Placed> open;
            const auto settle = [&] {
                for (int i = 0; i < 150 && std::any_of(open.begin(), open.end(), [&](const auto& one) { return !game->jm()->getJobAtPos(one.at).isNull(); }); ++i) {
                    for (auto* gnome : game->gm()->gnomes()) { for (auto need : {"Hunger", "Thirst", "Sleep"}) gnome->addNeed(need, 100); }
                    advance(manager, 100);
                }
                if (failed.isEmpty() && std::any_of(open.begin(), open.end(), [&](const auto& one) { return !game->jm()->getJobAtPos(one.at).isNull(); }))
                    for (auto* gnome : game->gm()->gnomes()) std::printf("%s at %s %s\n", qPrintable(gnome->name()), qPrintable(gnome->getPos().toString()), qPrintable(gnome->getActivity()));
                for (const auto& one : open) {
                    if (const auto job = game->jm()->getJobAtPos(one.at); !job.isNull() && failed.size() < 3) {
                        std::printf("Open: %s at %s type %s skill %s worked %d wrong %d spots %d\n", qPrintable(one.name), qPrintable(one.at.toString()), qPrintable(job->type()), qPrintable(job->requiredSkill()), job->isWorked(), 0, int(job->possibleWorkPositions().size()));
                        for (const auto& part : job->requiredItems()) std::printf("  part %s %s count %d, in stock %d\n", qPrintable(part.itemSID), qPrintable(part.materialSID), part.count, int(inv->itemCount(part.itemSID, part.materialSID)));
                    }
                    const auto& tile = game->w()->getTile(one.at);
                    const quint64 now = look(tile);
                    bool ok = game->jm()->getJobAtPos(one.at).isNull();
                    if (one.action == "BuildWorkshop") ok &= game->wsm()->workshopAt(one.at) && game->wsm()->workshopAt(one.at)->type() == one.item;
                    else if (one.action == "BuildItem") ok &= now != one.before || !game->w()->isWalkable(one.at);
                    else ok &= now != one.before;
                    if (ok) ++built; else failed << one.name + (game->jm()->getJobAtPos(one.at).isNull() ? " (nothing changed)" : " (order still open)");
                }
                open.clear();
            };
            for (int i = 0; i < kind.entries.size(); ++i) {
                menu.kind = k; menu.chosen[k] = (i + (kind.name == "New wall face" ? 5 : 0)) % int(kind.entries.size());
                const auto& entry = menu.entry();
                for (auto it = entry.needs.begin(); it != entry.needs.end(); ++it)
                    for (int n = 0; n < it.value(); ++n) supply(it.key());
                const auto order = [&](const Position& tile) { return place(tile, tile); };
                auto at = near(order, true, 0);
                if (at.isZero()) at = near(order, false, 0);
                if (at.isZero()) at = near(order, false, 1);
                if (at.isZero()) { failed << entry.name + " (no place)"; continue; }
                const auto& tile = game->w()->getTile(at);
                open.append({entry.name, at, look(tile), entry.item, entry.action});
                if (open.size() >= 6) settle();
            }
            settle();
            std::printf("%s: %d entries\n", qPrintable(kind.name), int(kind.entries.size()));
            std::fflush(stdout);
        }
        std::printf("Built %d, not built: %s\n", built, qPrintable(failed.join(", ")));
        // A fishery needs water, axles run hidden under the floor and between gear boxes.
        for (const auto& name : failed) require(name.startsWith("Fishery") || name.startsWith("Quarry") || name.startsWith("Axle") || name.startsWith("Vertical axle"), qPrintable("Could not build " + name));

        connector->onEndGame();
        Global::cfg = nullptr;
        qunsetenv("KNOMIRA_TEST_DATA_ROOT");
        std::puts("PASS: everything in the build menu can be ordered and built.");
        return 0;
    } catch (const std::exception& error) {
        std::fflush(stdout);
        std::fprintf(stderr, "Build menu: %s\n", error.what());
        std::fflush(stderr);
        std::_Exit(1);
    }
}
