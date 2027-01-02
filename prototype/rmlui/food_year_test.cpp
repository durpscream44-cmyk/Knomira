// Disposable accelerated multi-year food/drink test. Supports one, four or ten
// settlers in prepared colonies. Default caravan runs retain bundled supplies.
#include "embark_world.h"
#include <QPointer>
#include "first_steps.h"
#include "stockpile_defaults.h"
#include "../../src/base/config.h"
#include "../../src/base/selection.h"
#include "../../src/game/stockpilemanager.h"
#include "../../src/game/farm.h"
#include "../../src/game/room.h"
#include "../../src/game/roommanager.h"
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
#include <QSet>
#include <QMap>
#include <QRect>
#include <QJsonDocument>
#include <QJsonObject>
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

#include "workshop_recipes_test.h"
#include "managed_caravan_test.h"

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
        const int requestedSettlers = qEnvironmentVariableIsEmpty("KNOMIRA_FOOD_SETTLERS")
            ? 1 : qEnvironmentVariableIntValue("KNOMIRA_FOOD_SETTLERS");
        require(requestedSettlers == 1 || requestedSettlers == 4 || requestedSettlers == 10,
                "Use one, four or ten test settlers");
        const int years = qEnvironmentVariableIsEmpty("KNOMIRA_FOOD_YEARS")
            ? 3 : qEnvironmentVariableIntValue("KNOMIRA_FOOD_YEARS");
        require(years == 1 || years == 3 || years == 5 || years == 10, "Use one, three, five or ten test years");
        const bool requireSustainability = qEnvironmentVariableIntValue("KNOMIRA_FOOD_REQUIRE_SUSTAINABLE") == 1;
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
        // Stage the bundled caravan before constructing the game manager.
        const bool defaultCaravan = qEnvironmentVariableIntValue("KNOMIRA_DEFAULT_CARAVAN") == 1;
        if (defaultCaravan) {
            const QString bundled = qEnvironmentVariable("KNOMIRA_DEFAULT_NEWGAME_FILE");
            QFile input(bundled);
            require(QDir::isAbsolutePath(bundled) && input.open(QIODevice::ReadOnly), "Bundled settings unavailable");
            const auto bytes = input.readAll();
            const auto doc = QJsonDocument::fromJson(bytes);
            require(doc.isObject() && doc.object().value("numGnomes").toInt() == 10,
                    "Bundled caravan must contain ten gnomes");
            require(QDir().mkpath(root.filePath("settings")), "Could not create isolated settings directory");
            QFile staged(root.filePath("settings/newgame.json"));
            require(staged.open(QIODevice::WriteOnly | QIODevice::Truncate) && staged.write(bytes) == bytes.size(),
                    "Could not stage bundled defaults in isolated root");
            staged.close();
        }
        GameManager manager;
        auto* connector = manager.eventConnector();
        QObject::connect(connector, &EventConnector::signalHeartbeat,
                         connector, &EventConnector::onHeartbeatResponse);
        // Newcomers ask at the start of a season. Without an answer nobody ever joins.
        if (qEnvironmentVariableIntValue("KNOMIRA_NEWCOMERS") == 1)
            QObject::connect(connector, &EventConnector::signalEvent, connector,
                             [connector](unsigned int id, const QString&, const QString& text, bool, bool yesno) {
                                 // As the question says: nobody more than the fields can feed.
                                 if (!yesno) return;
                                 const int more = text.section(": ", 1).section('.', 0, 0).toInt();
                                 const bool room = FirstSteps::feeds(connector->game()) >= int(connector->game()->gm()->gnomes().size()) + more;
                                 static unsigned int told = 0; // the question is put every tick until the answer arrives
                                 if (told != id) std::printf("Newcomers %d %s | %s\n", more, room ? "welcome" : "sent on", qPrintable(FirstSteps::supplies(connector->game())));
                                 told = id;
                                 connector->onAnswer(id, room);
                             }, Qt::QueuedConnection);
        auto* settings = Global::newGameSettings;
        // Fix the map seed for comparisons. Preserve supplies and world parameters.
        const bool managed = qEnvironmentVariableIntValue("KNOMIRA_MANAGED_CARAVAN") == 1;
        const int mapSeed = managed ? qEnvironmentVariableIntValue("KNOMIRA_MANAGED_SEED") : 120531;
        if (managed) require(defaultCaravan && mapSeed > 0 && years == 10 &&
            qEnvironmentVariableIntValue("KNOMIRA_PLAYABLE_WORLD") == 1 &&
            !qEnvironmentVariableIntValue("KNOMIRA_TEST_RECIPES") &&
            !qEnvironmentVariableIntValue("KNOMIRA_REGROWTH_CHECK"), "Managed run configuration invalid");
        settings->setSeed(QString::number(mapSeed));
        if (defaultCaravan && qEnvironmentVariableIntValue("KNOMIRA_PLAYABLE_WORLD") == 1)
            configureEmbarkWorld(settings, settings->numGnomes());
        const bool recipes = qEnvironmentVariableIntValue("KNOMIRA_TEST_RECIPES") == 1;
        if (recipes) {
            require(defaultCaravan && qEnvironmentVariableIntValue("KNOMIRA_PLAYABLE_WORLD") == 1,
                    "Recipes require the isolated playable caravan");
            for (const auto& item : settings->startingItems())
                if (QStringList{"Bread", "Wine", "Fruit", "Grain", "Plank", "RawWood"}.contains(item.itemSID))
                    settings->removeStartingItem(item.itemSID + "_" + item.mat1 + "_" + item.mat2);
        }
        if (!defaultCaravan) {
            settings->setKingdomName("Food Production");
            settings->setWorldSize(64);
            settings->setZLevels(130);
            settings->setGround(100);
            settings->setNumGnomes(requestedSettlers);
            settings->setPeaceful(true);
            settings->setOceanSize(0);
            settings->setRivers(0);
            for (const auto& item : settings->startingItems())
                if (DB::select("DrinkValue", "Items", item.itemSID).toInt() > 0)
                    settings->removeStartingItem(item.itemSID + "_" + item.mat1 + "_" + item.mat2);
            // The default embark supplies fixed bread and grain reserves. Scale
            // these inputs for the capacity experiment. No drinks are supplied.
            if (requestedSettlers > 1) {
                settings->addStartingItem("Bread", "Wheat", {}, 32 * (requestedSettlers - 1));
                settings->addStartingItem("Grain", "Wheat", {}, 32 * (requestedSettlers - 1));
            }
        }
        std::srand(mapSeed);
        connector->onStartNewGame();
        auto* game = manager.game();
        const auto buildWorkshop = [&](const QString& type) -> Workshop* {
            const Position worker = game->gm()->gnomes().first()->getPos();
            Global::sel->setAction("BuildWorkshop");
            Global::sel->setItemID(type);
            QList<QString> materials;
            for (const auto& component : DB::selectRows("Workshops_Components", "ID", type))
                if (!component.value("ItemID").toString().isEmpty()) materials.append("any");
            require(!materials.isEmpty(), "Workshop has no construction components");
            Global::sel->setMaterials(materials);
            Position tile;
            bool found = false;
            int distance = 1000000;
            for (int y = 2; y < Global::dimY - 2; ++y) for (int x = 2; x < Global::dimX - 2; ++x) {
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
            require(found, "No valid workshop location");
            Global::sel->updateSelection(tile, false, false);
            require(Global::sel->leftClick(tile, false, false) &&
                    !game->jm()->getJobAtPos(tile).isNull(), "Workshop construction not queued");
            Global::sel->clear();
            const auto build = game->jm()->getJobAtPos(tile)->id();
            const auto inputs = game->jm()->getJobAtPos(tile)->requiredItems();
            require(!inputs.isEmpty(), "Workshop has no construction inputs");
            for (const auto& input : inputs) {
                if (defaultCaravan) continue;
                const auto types = DB::select("AllowedMaterialTypes", "Items", input.itemSID).toString().split('|');
                const QString material = types.contains("Wood") ? "Pine" : "Iron";
                for (int i = 0; i < input.count; ++i)
                    require(game->inv()->createItem(worker, input.itemSID, material), "Could not supply workshop");
            }
            for (int i = 0; i < 100 && game->jm()->allJobs().contains(build); ++i) advance(manager, 64);
            require(!game->jm()->allJobs().contains(build), "Workshop construction timed out");
            auto* workshop = game->wsm()->workshopAt(tile);
            require(workshop && workshop->type() == type, "Workshop was not built");
            return workshop;
        };
        if (defaultCaravan) {
            require(game && game->gm()->gnomes().size() == 10, "Default caravan did not spawn ten gnomes");
            if (recipes) {
                auto* kitchen = buildWorkshop("Kitchen");
                auto* distillery = buildWorkshop("Distillery");
                auto* sawmill = buildWorkshop("Sawmill");
                const bool passed = testWorkshopRecipes(manager, {kitchen, distillery, sawmill});
                connector->onEndGame();
                Global::cfg = nullptr;
                qunsetenv("KNOMIRA_TEST_DATA_ROOT");
                return passed ? 0 : 1;
            }
            const auto plantStrawberries = [&](int limit) {
                Position firstPlot;
                // Issue ordinary farm commands using only the caravan's seeds.
                const Position worker = game->gm()->gnomes().first()->getPos();
                const int seeds = qMin(limit, int(game->inv()->itemCount("Seed", "Strawberry")));
                require(seeds > 0, "Default caravan has no strawberry seeds");
                for (int n = 0; n < seeds; ++n) {
                    Global::sel->setAction("CreateFarm");
                    Position tile;
                    int best = 1000000;
                    bool found = false;
                    for (int y = 1; y < Global::dimY - 1; ++y)
                        for (int x = 1; x < Global::dimX - 1; ++x) {
                            Position candidate(x, y, worker.z);
                            if (candidate.distSquare(worker) >= best || game->fm()->getFarmAtPos(candidate) ||
                                game->rm()->getRoomAtPos(candidate) || game->wsm()->workshopAt(candidate) ||
                                game->w()->plants().contains(candidate.toInt())) continue;
                            Global::sel->updateSelection(candidate, false, false);
                            const auto& selection = Global::sel->getSelection();
                            if (!selection.isEmpty() && selection.first().second) {
                                tile = candidate;
                                best = candidate.distSquare(worker);
                                found = true;
                            }
                        }
                    require(found, "No valid default farm tile");
                    Global::sel->updateSelection(tile, false, false);
                    require(!Global::sel->leftClick(tile, false, false), "Farm first corner failed");
                    Global::sel->updateSelection(tile, false, false);
                    require(Global::sel->leftClick(tile, false, false), "Farm second corner failed");
                    auto* farm = game->fm()->getFarmAtPos(tile);
                    require(farm, "Default farm missing");
                    farm->setPlantType("Strawberry");
                    if (!n) firstPlot = tile;
                    Global::sel->clear();
                }
                std::printf("Default caravan queued %d strawberry farm tiles\n", seeds);
                std::fflush(stdout);
                return firstPlot;
            };
            if (qEnvironmentVariableIntValue("KNOMIRA_REGROWTH_CHECK") == 1) {
                Global::util->ticksPerMinute = 1;
                Global::util->ticksPerDay = Global::util->minutesPerHour * Global::util->hoursPerDay;
                const auto origin = plantStrawberries(1);
                bool harvested = false, ready = false;
                for (int batch = 0; batch < 500; ++batch) {
                    advance(manager, 32);
                    auto it = game->w()->plants().find(origin.toInt());
                    if (it == game->w()->plants().end()) continue;
                    if (it.value().harvestable()) {
                        if (harvested) break;
                        ready = true;
                    } else if (ready) {
                        harvested = true;
                        const auto data = it.value().serialize().toMap();
                        require(!data.value("FullyGrown").toBool(), "Harvested strawberry still marked fully grown");
                    }
                }
                require(harvested && game->w()->plants().find(origin.toInt()) != game->w()->plants().end() && game->w()->plants().find(origin.toInt()).value().harvestable(), "No second strawberry crop");
                std::printf("Strawberry regrew after normal harvest\n");
                connector->onEndGame();
                Global::cfg = nullptr;
                qunsetenv("KNOMIRA_TEST_DATA_ROOT");
                return 0;
            }
            if (managed || qEnvironmentVariableIntValue("KNOMIRA_WORKSHOP_KITS") == 1) {
                require(qEnvironmentVariableIntValue("KNOMIRA_PLAYABLE_WORLD") == 1, "Kits require playable settings");
                QSet<unsigned int> crew;
                for (const auto& g : game->gm()->gnomes()) crew.insert(g->id());
                const auto embarkTick = GameState::tick;
                const int embarkYear = GameState::year;
                if (managed) {
                    config.set("DaysToNextAutoSave", 100000);
                    std::printf("Managed seed %d ten gnomes tick %llu year %d ticksPerMinute %d\n",
                        mapSeed, quint64(embarkTick), embarkYear, Global::util->ticksPerMinute);
                    std::fflush(stdout);
                }
                auto* kitchen = buildWorkshop("Kitchen");
                auto* distillery = buildWorkshop("Distillery");
                auto* sawmill = managed ? nullptr : buildWorkshop("Sawmill");
                std::printf("Workshop kits assembled tick %llu\n", static_cast<unsigned long long>(GameState::tick));
                std::fflush(stdout);
                require(game->inv()->itemCount("Bed", "Pine") == 10 &&
                        game->inv()->itemCount("RawWood", "Pine") == 64 &&
                        game->inv()->itemCount("Plank", "Pine") == 128 &&
                        game->inv()->itemCount("Block", "Granite") == 64, "Wrong starting building supplies");
                const auto worker = game->gm()->gnomes().first()->getPos();
                // Find a clear 5 by 2 dorm near the workshops.
                Position corner;
                int best = 1000000;
                Global::sel->setAction("CreateDorm");
                for (int y = 1; y < Global::dimY - 3; ++y)
                    for (int x = 1; x < Global::dimX - 6; ++x) {
                        Position candidate(x, y, worker.z);
                        if (candidate.distSquare(worker) >= best) continue;
                        bool clear = true;
                        for (int n = 0; n < 10 && clear; ++n) {
                            Position tile(x + n % 5, y + n / 5, worker.z);
                            Global::sel->updateSelection(tile, false, false);
                            const auto& tiles = Global::sel->getSelection();
                            clear = !tiles.isEmpty() && tiles.first().second && !game->wsm()->workshopAt(tile);
                        }
                        if (clear) {
                            best = candidate.distSquare(worker);
                            corner = candidate;
                        }
                    }
                require(!corner.isZero(), "No dorm space");
                Position end(corner.x + 4, corner.y + 1, corner.z);
                Global::sel->updateSelection(corner, false, false);
                require(!Global::sel->leftClick(corner, false, false), "Dorm first corner failed");
                Global::sel->updateSelection(end, false, false);
                require(Global::sel->leftClick(end, false, false), "Dorm second corner failed");
                Global::sel->clear();
                auto* dorm = game->rm()->getRoomAtPos(corner);
                require(dorm && dorm->type() == RoomType::Dorm, "Dorm missing");
                for (int n = 0; n < 10; ++n) {
                    Position tile(corner.x + n % 5, corner.y + n / 5, corner.z);
                    Global::sel->setAction("BuildItem");
                    Global::sel->setItemID("Bed");
                    Global::sel->setMaterials({"Pine"});
                    Global::sel->updateSelection(tile, false, false);
                    require(Global::sel->leftClick(tile, false, false) &&
                            !game->jm()->getJobAtPos(tile).isNull(), "Bed placement failed");
                    Global::sel->clear();
                }
                if (managed) {
                    const bool success = runManagedCaravan(manager, crew, kitchen, distillery, dorm,
                                                           worker, embarkTick, embarkYear);
                    connector->onEndGame();
                    Global::cfg = nullptr;
                    qunsetenv("KNOMIRA_TEST_DATA_ROOT");
                    return success ? 0 : 1;
                }
                plantStrawberries(8);
                // Build a short demonstration wall clear of beds, crops and workshop entrances.
                Global::sel->setAction("BuildWall");
                Global::sel->setItemID("BlockWall");
                Global::sel->setMaterials({"Granite"});
                Position wall;
                for (int y = worker.y - 8; y <= worker.y + 8 && wall.isZero(); ++y)
                    for (int x = worker.x - 8; x <= worker.x + 8 && wall.isZero(); ++x) {
                        if (x < 1 || y < 1 || x >= Global::dimX-1 || y >= Global::dimY-1) continue;
                        Position tile(x, y, worker.z);
                        if (tile.distSquare(worker) < 36 || game->rm()->getRoomAtPos(tile) ||
                            game->fm()->getFarmAtPos(tile) || game->wsm()->workshopAt(tile)) continue;
                        Global::sel->updateSelection(tile, false, false);
                        const auto& tiles = Global::sel->getSelection();
                        if (!tiles.isEmpty() && tiles.first().second && game->w()->isWalkable(tile)) wall = tile;
                    }
                require(!wall.isZero() && !Global::sel->leftClick(wall, false, false), "Wall first corner failed");
                Global::sel->updateSelection(wall, false, false);
                require(Global::sel->leftClick(wall, false, false), "Wall second corner failed");
                Global::sel->clear();
                for (int i = 0; i < 150 && dorm->numBeds() < 10; ++i) advance(manager, 64);
                std::printf("Dorm beds %d\n", dorm->numBeds());
                require(dorm->numBeds() == 10, "Dorm did not receive all beds");
                QSet<unsigned int> beds;
                for (auto id : crew) {
                    const auto pos = game->rm()->findFreeDormBed(id);
                    require(!pos.isZero() && game->rm()->claimBed(pos, id), "Bed not available");
                    beds.insert(pos.toInt());
                }
                for (auto id : crew) game->rm()->releaseBed(id);
                require(beds.size() == 10, "Bed assigned twice");
                const auto craft = [&](Workshop* shop, QString recipe, QString input, QString output) {
                    for (int i = 0; i < 100 && game->inv()->materialsForItem(input, 1).isEmpty(); ++i)
                        advance(manager, 64);
                    const auto materials = game->inv()->materialsForItem(input, 1);
                    require(!materials.isEmpty() && shop->crafts().contains(recipe), "Missing recipe or input");
                    const auto before = game->inv()->itemCount(output, materials.first());
                    shop->addJob(recipe, int(CraftMode::CraftNumber), 1, {materials.first()});
                    for (int i = 0; i < 100 && game->inv()->itemCount(output, materials.first()) <= before; ++i)
                        advance(manager, 16);
                    const auto after = game->inv()->itemCount(output, materials.first());
                    std::printf("Workshop %s recipe %s tick %llu free %lld -> %lld\n",
                                qPrintable(shop->type()), qPrintable(recipe), static_cast<unsigned long long>(GameState::tick),
                                static_cast<long long>(before), static_cast<long long>(after));
                    std::fflush(stdout);
                    require(after > before, "Workshop failed to deliver output");
                };
                craft(kitchen, "FlourKitchen", "Grain", "Flour");
                craft(kitchen, "Bread", "Flour", "Bread");
                craft(distillery, "Beer", "Grain", "Beer");
                craft(sawmill, "Plank", "RawWood", "Plank");
                int planted = 0;
                for (int i = 0; i < 100 && planted < 8; ++i) {
                    planted = 0;
                    for (auto* farm : game->fm()->allFarms()) {
                        int plots, tilled, count, ready;
                        farm->getInfo(plots, tilled, count, ready);
                        planted += count;
                    }
                    if (planted < 8) advance(manager, 64);
                }
                std::printf("Strawberries planted %d\n", planted);
                require(planted == 8, "Farm jobs incomplete");
                for (int i = 0; i < 100 && game->w()->isWalkable(wall); ++i) advance(manager, 64);
                require(!game->w()->isWalkable(wall) && game->jm()->getJobAtPos(wall).isNull() &&
                        game->inv()->itemCount("Block", "Granite") == 63, "Granite wall incomplete");
                std::printf("Granite wall complete\n");
                for (const auto& g : game->gm()->gnomes()) crew.remove(g->id());
                require(crew.isEmpty(), "Lost a starting gnome during assembly");
                connector->onEndGame();
                Global::cfg = nullptr;
                qunsetenv("KNOMIRA_TEST_DATA_ROOT");
                return 0;
            }
            if (qEnvironmentVariableIntValue("KNOMIRA_DEFAULT_FORAGE") == 1) {
                const Position worker = game->gm()->gnomes().first()->getPos();
                const int x0 = qMax(1, worker.x - 20), y0 = qMax(1, worker.y - 20);
                const int x1 = qMin(Global::dimX - 2, worker.x + 20);
                const int y1 = qMin(Global::dimY - 2, worker.y + 20);
                Position first(x0, y0, worker.z), last(x1, y1, worker.z);
                Global::sel->setAction("Forage");
                Global::sel->updateSelection(first, false, false);
                require(!Global::sel->leftClick(first, false, false), "Forage first corner failed");
                Global::sel->updateSelection(last, false, false);
                require(Global::sel->leftClick(last, false, false), "Forage selection failed");
                Global::sel->clear();
                std::printf("Default caravan requested forage within 20 tiles of spawn\n");
                std::fflush(stdout);
            }
            if (qEnvironmentVariableIntValue("KNOMIRA_DEFAULT_FARM_SETUP") == 1)
                plantStrawberries(Global::dimX * Global::dimY);
            const auto printSupplies = [&]() {
                std::printf("Default supplies tick %llu living %lld bread %lld fruit %lld wine %lld grain %lld seeds %lld\n",
                            static_cast<unsigned long long>(GameState::tick),
                            static_cast<long long>(game->gm()->gnomes().size()),
                            static_cast<long long>(game->inv()->itemCount("Bread", "Wheat")),
                            static_cast<long long>(game->inv()->itemCount("Fruit", "Strawberry")),
                            static_cast<long long>(game->inv()->itemCount("Wine", "Apple")),
                            static_cast<long long>(game->inv()->itemCount("Grain", "Wheat")),
                            static_cast<long long>(game->inv()->itemCount("Seed", "Strawberry")));
                std::fflush(stdout);
            };
            printSupplies();
            QSet<unsigned int> original;
            QMap<unsigned int, QPair<float, float>> lastNeeds;
            for (const auto& gnome : game->gm()->gnomes()) original.insert(gnome->id());
            Global::util->ticksPerMinute = 1;
            Global::util->ticksPerDay = Global::util->minutesPerHour * Global::util->hoursPerDay;
            const int startYear = GameState::year;
            const int yearTicks = 4 * DB::select("NumDays", "Seasons", QString("Spring")).toInt() * Global::util->ticksPerDay;
            require(yearTicks > 0, "Invalid year length");
            const auto startTick = GameState::tick;
            auto nextReport = startTick + Global::util->ticksPerDay;
            while (GameState::tick - startTick < quint64(yearTicks) * years) {
                for (const auto& gnome : game->gm()->gnomes())
                    lastNeeds[gnome->id()] = {gnome->need("Hunger"), gnome->need("Thirst")};
                advance(manager, 64);
                QSet<unsigned int> living;
                for (const auto& gnome : game->gm()->gnomes()) living.insert(gnome->id());
                if (!living.contains(original)) {
                    for (auto id : original) if (!living.contains(id)) {
                        const auto needs = lastNeeds.value(id);
                        std::printf("Default caravan loss tick %llu year %d gnome %u last hunger %.1f thirst %.1f\n",
                                    static_cast<unsigned long long>(GameState::tick), int(GameState::year),
                                    id, double(needs.first), double(needs.second));
                    }
                    std::fflush(stdout);
                    printSupplies();
                    throw std::runtime_error("Default caravan lost a gnome during simulation");
                }
                if (GameState::tick >= nextReport) {
                    printSupplies();
                    nextReport += Global::util->ticksPerDay;
                }
            }
            require(GameState::year >= startYear + years, "Calendar did not advance");
            connector->onEndGame();
            Global::cfg = nullptr;
            qunsetenv("KNOMIRA_TEST_DATA_ROOT");
            return 0;
        }
        require(game && game->gm()->gnomes().size() == requestedSettlers, "Could not start test colony");
        const bool assignFoodRoles = qEnvironmentVariableIntValue("KNOMIRA_FOOD_ASSIGN_ROLES") == 1;
        if (assignFoodRoles && requestedSettlers >= 4) {
            int index = 0;
            const int cookCount = requestedSettlers == 10
                ? qBound(1, qEnvironmentVariableIntValue("KNOMIRA_FOOD_COOKS") > 0
                    ? qEnvironmentVariableIntValue("KNOMIRA_FOOD_COOKS") : 2, 8) : 1;
            for (const auto& gnome : game->gm()->gnomes()) {
                QStringList priorities = gnome->skillPrios();
                const int role = index++;
                const int specialists = requestedSettlers == 10 ? 2 : 1;
                const QStringList lead = role < cookCount
                    ? QStringList{"Cooking", "Hauling"}
                    : role < cookCount + specialists ? QStringList{"Brewing", "Hauling"}
                    : QStringList{"Farming", "Horticulture", "Hauling"};
                for (const auto& skill : lead) priorities.removeAll(skill);
                priorities = lead + priorities;
                gnome->setSkillPrios(priorities);
            }
        }
        const int haulFirstCount = qBound(0, qEnvironmentVariableIntValue("KNOMIRA_FOOD_HAUL_FIRST_COUNT"), requestedSettlers);
        if (haulFirstCount > 0) {
            int index = 0;
            for (const auto& gnome : game->gm()->gnomes()) {
                if (index++ < requestedSettlers - haulFirstCount) continue;
                QStringList priorities = gnome->skillPrios();
                priorities.removeAll("Hauling");
                priorities.prepend("Hauling");
                gnome->setSkillPrios(priorities);
            }
        }
        QSet<unsigned int> settlers;
        for (const auto& gnome : game->gm()->gnomes()) settlers.insert(gnome->id());
        const Position worker = game->gm()->gnomes().first()->getPos();
        QList<Workshop*> kitchens, distilleries;
        const bool earlyOrders = qEnvironmentVariableIntValue("KNOMIRA_FOOD_EARLY_ORDERS") == 1;
        for (int i = 0; i < requestedSettlers; ++i) {
            kitchens.append(buildWorkshop("Kitchen"));
            if (earlyOrders) {
                kitchens.last()->addJob("Bread", int(CraftMode::Repeat), 1, {"Wheat"});
                kitchens.last()->addJob("FlourKitchen", int(CraftMode::Repeat), 1, {"Wheat"});
            }
            distilleries.append(buildWorkshop("Distillery"));
            if (earlyOrders)
                distilleries.last()->addJob("Beer", int(CraftMode::Repeat), 1, {"Wheat"});
        }
        QMap<unsigned int, QString> resourcePiles;
        // Optional resource-specific storage for the long-running test.
        if (qEnvironmentVariableIntValue("KNOMIRA_FOOD_SEPARATE_STOCKPILES") == 1) {
            struct StorageSpec { const char* item; const char* category; const char* group; int size; };
            const StorageSpec specs[] = {
                {"Bread", "Food", "Cooked", 38}, {"Beer", "Drinks", "Alcoholic", 24},
                {"Grain", "Grown", "Plant", 16}, {"Flour", "Food", "Other", 16}
            };
            QList<QRect> areas;
            for (const auto& spec : specs) {
                Global::sel->setAction("CreateStockpile");
                Position origin;
                const int index = areas.size();
                const QPoint corner = index == 0 ? QPoint(25, 25) :
                                      index == 1 ? QPoint(1, 1) :
                                      index == 2 ? QPoint(25, 1) : QPoint(1, 25);
                bool found = false;
                for (int dy = 0; dy < 4 && !found; ++dy)
                    for (int dx = 0; dx < 4 && !found; ++dx) {
                        Position candidate(corner.x() + dx, corner.y() + dy, worker.z);
                        Global::sel->updateSelection(candidate, false, false);
                        const auto& selection = Global::sel->getSelection();
                        if (!selection.isEmpty() && selection.first().second &&
                            !game->w()->plants().contains(candidate.toInt())) {
                            origin = candidate;
                            found = true;
                        }
                    }
                require(found, "No room for separate resource stockpile");
                Global::sel->updateSelection(origin, false, false);
                require(!Global::sel->leftClick(origin, false, false), "Stockpile first corner failed");
                Position end(corner.x() + spec.size - 1, corner.y() + spec.size - 1, origin.z);
                Global::sel->updateSelection(end, false, false);
                require(Global::sel->leftClick(end, false, false), "Stockpile second corner failed");
                auto* pile = game->spm()->getStockpileAtPos(origin);
                require(pile, "Resource stockpile missing");
                for (const auto& category : game->inv()->categories()) pile->setCheckState(false, category);
                pile->setCheckState(true, spec.category, spec.group, spec.item);
                const auto active = pile->filter().getActive();
                require(!active.isEmpty(), "Resource filter is empty");
                for (const auto& entry : active)
                    require(entry.first == QString::fromLatin1(spec.item), "Resource filter is not exclusive");
                resourcePiles.insert(pile->id(), QString::fromLatin1(spec.item));
                areas.append(QRect(origin.x, origin.y, spec.size, spec.size));
                std::printf("Resource stockpile %s at %d %d fields %d\n", spec.item, origin.x, origin.y, pile->countFields());
                Global::sel->clear();
            }
            std::fflush(stdout);
        } else {
        // The default remains one 20-by-20 area. Larger test areas isolate
        // workshop throughput from a full stockpile.
        {
            const int requestedSize = qEnvironmentVariableIntValue("KNOMIRA_FOOD_STORAGE_SIZE");
            const int size = requestedSize > 0 ? qBound(20, requestedSize, 50) : 20;
            Global::sel->setAction("CreateStockpile");
            Position stockTile;
            bool stockFound = false;
            int stockDistance = 1000000;
            for (int y = 1; y + size <= 63; ++y) for (int x = 1; x + size <= 63; ++x) {
                Position candidate(x, y, worker.z);
                if (candidate.distSquare(worker) >= stockDistance) continue;
                Global::sel->updateSelection(candidate, false, false);
                const auto& selection = Global::sel->getSelection();
                if (!selection.isEmpty() && selection.first().second &&
                    !game->w()->plants().contains(candidate.toInt()) &&
                    !game->spm()->getStockpileAtPos(candidate)) {
                    stockTile = candidate;
                    stockDistance = candidate.distSquare(worker);
                    stockFound = true;
                }
            }
            require(stockFound, "No valid stockpile location");
            Global::sel->updateSelection(stockTile, false, false);
            require(!Global::sel->leftClick(stockTile, false, false), "Stockpile did not await second corner");
            Position farCorner(stockTile.x + size - 1, stockTile.y + size - 1, stockTile.z);
            Global::sel->updateSelection(farCorner, false, false);
            require(Global::sel->leftClick(farCorner, false, false) &&
                    game->spm()->getStockpileAtPos(stockTile), "Stockpile creation failed");
            auto* testStockpile = game->spm()->getStockpileAtPos(stockTile);
            configureNewShellStockpile(*testStockpile, *game->inv(), {"Food", "Drinks"});
            std::printf("Stockpile active item filters %lld size %d\n",
                        static_cast<long long>(testStockpile->filter().getActiveSimple().size()), size);
            for (const auto& gnome : game->gm()->gnomes())
                std::printf("Settler %u cooking skill %d hauling enabled %d\n", gnome->id(),
                            gnome->getSkillLevel("Cooking"), gnome->skillPrios().contains("Hauling"));
            std::fflush(stdout);
            Global::sel->clear();
        }

        }
        config.set("DaysToNextAutoSave", 100000);

        Global::util->ticksPerMinute = 1;
        Global::util->ticksPerDay = Global::util->minutesPerHour * Global::util->hoursPerDay;
        for (int n = 0; n < 16 * requestedSettlers; ++n) {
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
        if (!earlyOrders) {
            for (auto* distillery : distilleries)
                distillery->addJob("Beer", int(CraftMode::Repeat), 1, {"Wheat"});
            for (auto* kitchen : kitchens) {
                kitchen->addJob("Bread", int(CraftMode::Repeat), 1, {"Wheat"});
                kitchen->addJob("FlourKitchen", int(CraftMode::Repeat), 1, {"Wheat"});
            }
        }
        const auto initialBread = game->inv()->itemCount("Bread", "Wheat");
        std::printf("Setup complete tick %llu beer %lld\n", static_cast<unsigned long long>(GameState::tick),
                    static_cast<long long>(game->inv()->itemCount("Beer", "Wheat")));
        for (const auto& gnome : game->gm()->gnomes())
            std::printf("Setup settler %u hunger %.1f thirst %.1f\n", gnome->id(),
                        double(gnome->need("Hunger")), double(gnome->need("Thirst")));
        std::fflush(stdout);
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
            for (auto* kitchen : kitchens) for (const auto& job : kitchen->jobList()) {
                if (job.craftID == "Bread") s.baked += job.alreadyCrafted;
                if (job.craftID == "FlourKitchen") s.milled += job.alreadyCrafted;
            }
            for (auto* distillery : distilleries) for (const auto& job : distillery->jobList())
                if (job.craftID == "Beer") s.brewed += job.alreadyCrafted;
            return s;
        };
        FoodSample previous = sample();
        FoodSample afterStartup = previous;
        const bool profileWork = qEnvironmentVariableIntValue("KNOMIRA_FOOD_PROFILE_WORK") == 1;
        QMap<QString, int> workSamples;
        QMap<QString, int> workshopSamples;
        // Observe the stockpile completion path directly. Dispatch-to-end time
        // includes waiting and work as well as travel.
        struct HaulTrace {
            quint64 dispatched;
            QList<QPair<unsigned int, QString>> items;
        };
        QMap<unsigned int, HaulTrace> haulTraces;
        QMap<QString, int> haulTotals;
        quint64 haulTicks = 0;
        int timedHauls = 0;
        QSet<unsigned int> workshopOutputs;
        for (auto* workshop : kitchens) workshopOutputs.insert(workshop->outputPos().toInt());
        for (auto* workshop : distilleries) workshopOutputs.insert(workshop->outputPos().toInt());
        QObject haulObserver;
        if (profileWork) {
            QObject::connect(game->spm(), &StockpileManager::signalHaulDispatched, &haulObserver,
                [&](unsigned int id) {
                    const auto job = game->spm()->getJob(id);
                    if (!job) return;
                    HaulTrace trace{GameState::tick, {}};
                    for (auto item : job->itemsToHaul()) {
                        const bool fromWorkshop = workshopOutputs.contains(game->inv()->getItemPos(item).toInt());
                        trace.items.append({item, game->inv()->itemSID(item) +
                            (fromWorkshop ? " from workshop" : " from elsewhere")});
                    }
                    haulTraces.insert(id, trace);
                    ++haulTotals["dispatched"];
                }, Qt::DirectConnection);
            QObject::connect(game->spm(), &StockpileManager::signalHaulEnded, &haulObserver,
                [&](unsigned int id, bool completed) {
                    if (!haulTraces.contains(id)) {
                        ++haulTotals["ended without observed dispatch"];
                        return;
                    }
                    const auto trace = haulTraces.take(id);
                    if (!completed) { ++haulTotals["canceled"]; return; }
                    ++haulTotals["completed"];
                    ++timedHauls;
                    haulTicks += GameState::tick - trace.dispatched;
                    for (const auto& item : trace.items) {
                        ++haulTotals["assigned " + item.second];
                        if (game->inv()->itemExists(item.first) && game->inv()->isInStockpile(item.first))
                            ++haulTotals["stored " + item.second];
                    }
                }, Qt::DirectConnection);
        }
        const bool diagnostics = qEnvironmentVariableIntValue("KNOMIRA_FOOD_DIAGNOSTICS") == 1;
        QMap<unsigned int, float> previousThirst;
        QMap<unsigned int, float> previousHunger;
        QMap<unsigned int, quint64> lastDrink;
        QMap<QString, int> diagnosticCounts;
        float minimumThirst = 150.f;
        if (diagnostics) {
            for (const auto& gnome : game->gm()->gnomes()) {
                previousThirst[gnome->id()] = gnome->need("Thirst");
                previousHunger[gnome->id()] = gnome->need("Hunger");
            }
        }
        const auto sampleDiagnostics = [&](int step) {
            for (const auto& gnome : game->gm()->gnomes()) {
                const auto id = gnome->id();
                const float thirst = gnome->need("Thirst");
                const float hunger = gnome->need("Hunger");
                minimumThirst = qMin(minimumThirst, thirst);
                // A rise between samples indicates a need was replenished.
                if (thirst > previousThirst.value(id) + 0.1f) {
                    ++diagnosticCounts["drink replenishments observed"];
                    lastDrink[id] = GameState::tick;
                }
                if (hunger > previousHunger.value(id) + 0.1f)
                    ++diagnosticCounts["food replenishments observed"];
                previousThirst[id] = thirst;
                previousHunger[id] = hunger;
                if (step % 16 == 0 && thirst < 30.f) {
                    Position pos = gnome->getPos();
                    const bool available = game->inv()->getDrinkItem(pos) != 0;
                    ++diagnosticCounts[available ? "thirsty with reachable drink" : "thirsty without reachable drink"];
                    if (thirst < 0.f)
                        ++diagnosticCounts[available ? "critical with reachable drink" : "critical without reachable drink"];
                }
            }
            if (step % 64 != 0) return;
            const auto inspect = [&](Workshop* workshop, const QString& label) {
                const auto job = game->jm()->getJobAtPos(workshop->pos());
                Position output = workshop->outputPos();
                QString state;
                if (game->inv()->countItemsAtPos(output) >= 20) state = "output full";
                else if (job) state = job->activeWorkers().isEmpty() ? "queued" : "worked";
                else if (game->inv()->checkReachableItems(workshop->inputPos(), true, 1, "Grain", "Wheat") ||
                         game->inv()->checkReachableItems(workshop->inputPos(), true, 1, "Flour", "Wheat"))
                    state = "idle with input";
                else state = "idle without input";
                ++diagnosticCounts[label + " " + state];
            };
            for (auto* kitchen : kitchens) inspect(kitchen, "kitchen");
            for (auto* distillery : distilleries) inspect(distillery, "distillery");
        };
        const auto printDiagnostics = [&]() {
            if (!diagnostics) return;
            std::printf("Food diagnostics minimum sampled thirst %.1f\n", double(minimumThirst));
            std::printf("Food diagnostic free stockpiled bread %lld beer %lld\n",
                        static_cast<long long>(game->inv()->tradeInventory("Bread", "Wheat").size()),
                        static_cast<long long>(game->inv()->tradeInventory("Beer", "Wheat").size()));
            const auto printOutputContents = [&](const QList<Workshop*>& workshops, const char* label) {
                QMap<QString, int> contents;
                for (auto* workshop : workshops) {
                    Position output = workshop->outputPos();
                    PositionEntry items;
                    if (game->inv()->getObjectsAtPosition(output, items))
                        for (auto id : items) ++contents[game->inv()->itemSID(id)];
                }
                for (auto it = contents.cbegin(); it != contents.cend(); ++it)
                    std::printf("Food diagnostic %s output contains %s %d\n", label,
                                it.key().toUtf8().constData(), it.value());
            };
            printOutputContents(kitchens, "kitchen");
            printOutputContents(distilleries, "distillery");
            for (auto it = diagnosticCounts.cbegin(); it != diagnosticCounts.cend(); ++it)
                std::printf("Food diagnostic %s %d\n", it.key().toUtf8().constData(), it.value());
            std::fflush(stdout);
        };
        const auto sampleAssignments = [&]() {
            QSet<unsigned int> assigned;
            for (const auto& job : game->jm()->allJobs()) {
                if (!job) continue;
                auto workers = job->activeWorkers();
                // Older job paths use workedBy without the multi-worker set.
                if (workers.isEmpty() && job->workedBy()) workers.insert(job->workedBy());
                for (const auto id : workers) {
                    if (!settlers.contains(id) || assigned.contains(id)) continue;
                    assigned.insert(id);
                    ++workSamples[job->type()];
                }
            }
            workSamples[QStringLiteral("Unassigned")] += settlers.size() - assigned.size();
            for (const auto& job : game->jm()->allJobs()) {
                if (!job || (job->type() != "HauleItem" && job->type() != "HauleMultipleItems")) continue;
                ++workSamples[QStringLiteral("Hauling jobs queued")];
                if (!job->activeWorkers().isEmpty())
                    ++workSamples[QStringLiteral("Hauling jobs active")];
            }
            for (auto* kitchen : kitchens) {
                Position output = kitchen->outputPos();
                const QString state = game->inv()->countItemsAtPos(output) >= 20
                    ? QStringLiteral("output full")
                    : !game->jm()->getJobAtPos(kitchen->pos()).isNull() ? QStringLiteral("job pending")
                    : !game->inv()->getClosestItems(kitchen->inputPos(), true, "Flour", "Wheat", 1).isEmpty()
                        ? QStringLiteral("flour available")
                    : !game->inv()->getClosestItems(kitchen->inputPos(), true, "Grain", "Wheat", 1).isEmpty()
                        ? QStringLiteral("grain available") : QStringLiteral("no reachable input");
                ++workshopSamples[state];
            }
        };
        for (int i = 0; i < years * yearTicks / 64; ++i) {
            const int previousYear = GameState::year;
            advance(manager, 64);
            if (diagnostics) sampleDiagnostics(i);
            if (qEnvironmentVariableIntValue("KNOMIRA_FOOD_PROGRESS") == 1 && i % 128 == 0) {
                std::printf("Food progress year %d tick %llu living %lld bread %lld beer %lld\n",
                            int(GameState::year), static_cast<unsigned long long>(GameState::tick),
                            static_cast<long long>(game->gm()->gnomes().size()),
                            static_cast<long long>(game->inv()->itemCount("Bread", "Wheat")),
                            static_cast<long long>(game->inv()->itemCount("Beer", "Wheat")));
                std::fflush(stdout);
            }
            if (profileWork && i % 16 == 0) sampleAssignments();
            if (GameState::year != previousYear) {
                printDiagnostics();
                const FoodSample current = sample();
                if (GameState::year == year + 1) afterStartup = current;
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
                std::printf("Beer accounting year %d produced %d inventory change %d inferred removals %d\n",
                            int(GameState::year), current.brewed - previous.brewed,
                            current.beer - previous.beer,
                            current.brewed - previous.brewed - (current.beer - previous.beer));
                if (profileWork) {
                    for (auto it = haulTotals.cbegin(); it != haulTotals.cend(); ++it)
                        std::printf("Haul events year %d %s %d\n", int(GameState::year),
                                    it.key().toUtf8().constData(), it.value());
                    std::printf("Haul timing year %d completed %d dispatch-to-end ticks %llu\n",
                                int(GameState::year), timedHauls, static_cast<unsigned long long>(haulTicks));
                    haulTotals.clear();
                    timedHauls = 0;
                    haulTicks = 0;
                    int stockpileFields = 0, storedItems = 0, pendingHaulStockpiles = 0;
                    for (const auto id : game->spm()->allStockpiles()) {
                        auto* stockpile = game->spm()->getStockpile(id);
                        if (!stockpile) continue;
                        if (stockpile->stillHasJobs()) ++pendingHaulStockpiles;
                        if (resourcePiles.contains(id)) {
                            const auto item = resourcePiles.value(id);
                            std::printf("Resource stock year %d %s %d pending %d\n",
                                        int(GameState::year), item.toUtf8().constData(),
                                        stockpile->count(item, "Wheat"), stockpile->stillHasJobs());
                        }
                        for (int y = 0; y < 64; ++y) for (int x = 0; x < 64; ++x) {
                            Position tile(x, y, worker.z);
                            if (game->spm()->getStockpileAtPos(tile) != stockpile) continue;
                            ++stockpileFields;
                            storedItems += stockpile->itemCount(tile.toInt());
                        }
                    }
                    std::printf("Storage sample year %d fields %d stored items %d stockpiles with haul jobs %d\n",
                                int(GameState::year), stockpileFields, storedItems, pendingHaulStockpiles);
                    for (auto it = workSamples.cbegin(); it != workSamples.cend(); ++it)
                        std::printf("Work sample year %d %s %d\n", int(GameState::year),
                                    it.key().toUtf8().constData(), it.value());
                    for (auto it = workshopSamples.cbegin(); it != workshopSamples.cend(); ++it)
                        std::printf("Kitchen sample year %d %s %d\n", int(GameState::year),
                                    it.key().toUtf8().constData(), it.value());
                    std::fflush(stdout);
                    workSamples.clear();
                    workshopSamples.clear();
                }
                previous = current;
                diagnosticCounts.clear();
                minimumThirst = 150.f;
            }
            QSet<unsigned int> living;
            for (const auto& gnome : game->gm()->gnomes()) living.insert(gnome->id());
            if (living != settlers) {
                printDiagnostics();
                if (diagnostics) for (auto id : settlers) if (!living.contains(id))
                    std::printf("Missing settler %u last sampled thirst %.1f hunger %.1f last drink tick %llu\n",
                                id, double(previousThirst.value(id)), double(previousHunger.value(id)),
                                static_cast<unsigned long long>(lastDrink.value(id)));
                std::printf("Settler survival failed year %d tick %llu living %lld expected %lld bread %lld beer %lld\n",
                            int(GameState::year), static_cast<unsigned long long>(GameState::tick),
                            static_cast<long long>(living.size()), static_cast<long long>(settlers.size()),
                            static_cast<long long>(game->inv()->itemCount("Bread", "Wheat")),
                            static_cast<long long>(game->inv()->itemCount("Beer", "Wheat")));
                int brewedSoFar = 0;
                for (auto* distillery : distilleries) for (const auto& job : distillery->jobList())
                    if (job.craftID == "Beer") brewedSoFar += job.alreadyCrafted;
                std::printf("Failure stock grain %lld flour %lld brewed %d\n",
                            static_cast<long long>(game->inv()->itemCount("Grain", "Wheat")),
                            static_cast<long long>(game->inv()->itemCount("Flour", "Wheat")), brewedSoFar);
                for (const auto& gnome : game->gm()->gnomes())
                    std::printf("Survivor %u hunger %.1f thirst %.1f activity %s\n", gnome->id(),
                                double(gnome->need("Hunger")), double(gnome->need("Thirst")),
                                gnome->getActivity().toUtf8().constData());
                std::fflush(stdout);
            }
            require(living == settlers, "A test settler did not survive");
        }
        int brewed = 0;
        for (auto* distillery : distilleries) for (const auto& job : distillery->jobList())
            if (job.craftID == "Beer") brewed += job.alreadyCrafted;
        const auto remainingBeer = game->inv()->itemCount("Beer", "Wheat");
        qInfo() << "Brewed" << brewed << "remaining" << remainingBeer
                << "thirst" << game->gm()->gnomes().first()->need("Thirst");
        require(brewed > 0 && brewed > int(remainingBeer), "Brewed drinks were not consumed");
        int flour = 0, bread = 0;
        for (auto* kitchen : kitchens) for (const auto& job : kitchen->jobList()) {
            if (job.craftID == "FlourKitchen") flour += job.alreadyCrafted;
            if (job.craftID == "Bread") bread += job.alreadyCrafted;
        }
        qInfo() << "Year production" << GameState::year << "flour" << flour << "bread" << bread
                << "hunger" << game->gm()->gnomes().first()->need("Hunger");
        const auto finalBread = game->inv()->itemCount("Bread", "Wheat");
        qInfo() << "Final bread" << finalBread << "grain" << game->inv()->itemCount("Grain", "Wheat") << "seeds" << game->inv()->itemCount("Seed", "Wheat");
        require(GameState::year == year + years && GameState::seasonString == "Spring" &&
                flour > 1 && bread > int(initialBread) && finalBread > 0 &&
                initialBread + bread > finalBread, "Yearly production or consumption failed");
        if (requireSustainability) {
            const FoodSample final = sample();
            std::printf("Post-startup reserve change bread %d beer %d over %d years\n",
                        final.bread - afterStartup.bread, final.beer - afterStartup.beer, years - 1);
            std::fflush(stdout);
            // A bottle can be in transit at the sampled boundary.
            require(final.bread >= afterStartup.bread && final.beer >= afterStartup.beer - 2,
                    "Food or drink reserves declined after startup");
        }
        qInfo() << "Bread inventory" << initialBread << "->" << finalBread;
        for (auto* kitchen : kitchens) {
            for (const auto& job : kitchen->jobList())
                if (job.mode == CraftMode::Repeat) kitchen->cancelJob(job.id);
            require(kitchen->jobList().isEmpty(), "Repeat orders were not cancelled");
        }
        connector->onEndGame();
        Global::cfg = nullptr;
        qunsetenv("KNOMIRA_TEST_DATA_ROOT");
        return 0;
    } catch (const std::exception& error) {
        std::printf("Food year failed: %s\n", error.what());
        std::fflush(stdout);
        qCritical("Food year failed: %s", error.what());
        Global::cfg = nullptr;
        qunsetenv("KNOMIRA_TEST_DATA_ROOT");
        return 1;
    }
}
