// Hauling: how long a colony takes to store scattered goods, and that nothing is lost on the way.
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
#include "stockpile_defaults.h"
#include "work_priorities.h"
#include "../../src/game/medicine.h"
#include "../../src/game/combat.h"
#include "../../src/game/creaturemanager.h"
#include "../../src/game/animal.h"
#include "../../src/game/monster.h"
#include "../../src/game/packs.h"
#include "../../src/game/room.h"
#include "../../src/game/roommanager.h"
#include "../../src/game/game.h"
#include "../../src/game/gamemanager.h"
#include "../../src/game/anatomy.h"
#include "../../src/game/gnome.h"
#include "../../src/game/gnomemanager.h"
#include "../../src/game/inventory.h"
#include "../../src/game/plant.h"
#include "../../src/game/workshop.h"
#include "../../src/game/workshopmanager.h"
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
#error Trips test requires the isolated data root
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
    if (qEnvironmentVariableIntValue("KNOMIRA_RUN_TRIPS") != 1 || content.isEmpty()) {
        qInfo("SKIP: set KNOMIRA_RUN_TRIPS=1 and authorized KNOMIRA_TEST_CONTENT_DIR");
        return 77;
    }
    try {
        require(QDir::isAbsolutePath(content) && QFileInfo::exists(content + "/tilesheet/default.png"),
                "Invalid authorized content directory");
        QTemporaryDir root;
        require(root.isValid(), "Could not allocate temporary root");
        QFile marker(root.filePath(".knomira-isolated-test-root"));
        require(marker.open(QIODevice::WriteOnly) && marker.write("trips\n") > 0,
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
        // The same work each time: what a settler can carry at once and take along decides how long it takes.
        enum Kind { Walls, Craft, Errands, CropsAndTrees, CropsAndLogs };
        enum Trouble { None, Canceled, Reloaded, Interrupted };
        struct Scene { const char* name; Kind kind; bool bags = false; Trouble trouble = None; bool apart = false; };
        for (const Scene scene : {Scene{"walls", Walls}, Scene{"walls, backpacks", Walls, true}, Scene{"cart from 12 parts", Craft}, Scene{"cart, backpack", Craft, true},
                                  Scene{"errands", Errands}, Scene{"errands, backpack", Errands, true}, Scene{"walls, canceled", Walls, false, Canceled},
                                  Scene{"walls, saved", Walls, false, Reloaded}, Scene{"errands, saved", Errands, false, Reloaded}, Scene{"errands, thirsty", Errands, false, Interrupted},
                                  Scene{"trees and crops, apart", CropsAndTrees, false, None, true}, Scene{"trees and crops", CropsAndTrees}, Scene{"logs and crops, apart", CropsAndLogs, false, None, true}, Scene{"logs and crops", CropsAndLogs},
                                  Scene{"crops, saved", CropsAndLogs, false, Reloaded}, Scene{"crops, thirsty", CropsAndLogs, false, Interrupted}}) {
            double ticks = 0, along = 0, waited = 0;
            for (const int seed : {120531, 120532, 120533}) {
                const int crew = scene.kind == Walls ? 5 : 1;
                configureEmbarkWorld(Global::newGameSettings, crew);
                Global::newGameSettings->setSeed(QString::number(seed));
                Global::newGameSettings->setPeaceful(true);
                std::srand(seed);
                connector->onStartNewGame();
                auto* game = manager.game();
                require(game && game->gm()->gnomes().size() == crew, "Could not start test colony");
                auto* inv = game->inv();
                game->packs()->automatic = false;
                const auto home = game->gm()->gnomes().first()->getPos();
                const auto skills = [&](QStringList list) { for (auto* gnome : game->gm()->gnomes()) gnome->setSkillPrios(list); };
                const auto feed = [&] { for (auto* g : game->gm()->gnomes()) for (auto need : {"Thirst", "Hunger", "Sleep"}) g->addNeed(need, 90); };
                const auto free = [&](const Position& at) {
                    return game->w()->isWalkableGnome(at) && !game->w()->plants().contains(at.toInt()) && !game->spm()->getStockpileAtPos(const_cast<Position&>(at)) &&
                           game->w()->regionMap().checkConnectedRegions(home, at) && !inv->countItemsAtPos(const_cast<Position&>(at)) && game->jm()->getJobAtPos(at).isNull();
                };
                const auto open = [&](int wide, int high, const Position& ideal) {
                    Position corner;
                    for (int y = 3; y < 61 - high; ++y) for (int x = 3; x < 61 - wide; ++x) {
                        const Position at(x, y, home.z);
                        if (!corner.isZero() && corner.distSquare(ideal) <= at.distSquare(ideal)) continue;
                        bool ok = true;
                        for (int dy = 0; dy < high && ok; ++dy) for (int dx = 0; dx < wide && ok; ++dx) ok = free(Position(x + dx, y + dy, home.z));
                        if (ok) corner = at;
                    }
                    require(!corner.isZero(), "No room");
                    return corner;
                };
                if (scene.bags) {
                    skills({"Hauling"});
                    for (int i = 0; i < crew; ++i) inv->createItem(home, "Backpack", "CowLeather");
                    const auto worn = [&] { int n = 0; for (auto* g : game->gm()->gnomes()) n += g->wearsBackpack(); return n; };
                    for (int i = 0; i < 60 && worn() < crew; ++i) { feed(); advance(manager, 100); }
                    require(worn() == crew, "Nobody put on his backpack");
                }
                QList<Position> sites;
                QList<unsigned int> goods, trees;
                unsigned int shop = 0;
                const int carts = inv->itemCountWithInJob("Cart", "any");
                if (scene.kind == Walls) {
                    skills({"Hauling", "Construction", "Masonry", "Stonecarving", "Woodcarving"});
                    const auto heap = open(3, 3, home);
                    const auto corner = open(8, 7, Position(heap.x + 18, heap.y, heap.z));
                    for (auto id : inv->getClosestItems(home, true, QString("Block"), QString("any"), 1000)) inv->destroyObject(id);
                    for (int i = 0; i < 24; ++i) inv->createItem(heap, "Block", "Granite");
                    for (int y = 0; y < 3; ++y) for (int x = 0; x < 8; ++x) sites.append(Position(corner.x + x, corner.y + 1 + 2 * y, corner.z));
                    for (const auto& at : sites) require(game->jm()->addJob("BuildWall", at, "BlockWall", {"Granite"}, 0), "Could not order a wall");
                } else if (scene.kind == Craft) {
                    const auto corner = open(5, 5, home);
                    Position middle(corner.x + 2, corner.y + 2, corner.z);
                    auto* made = game->wsm()->addWorkshop("Carpenter", middle, 0);
                    require(made, "No carpenter");
                    shop = made->id();
                    skills({DB::select("SkillID", "Crafts", "Cart").toString()});
                    const auto heap = open(3, 3, Position(corner.x + 18, corner.y, corner.z));
                    for (int i = 0; i < 16; ++i) inv->createItem(heap, "Plank", "Pine");
                    for (int i = 0; i < 8; ++i) inv->createItem(Position(heap.x + 2, heap.y, heap.z), "Stick", "Pine");
                    require(inv->getClosestItem(home, true, "Plank", "Pine"), "No planks");
                    made->addJob("Cart", int(CraftMode::CraftNumber), 2, {"Pine", "Pine"});
                } else {
                    const bool crops = scene.kind != Errands;
                    game->jm()->harvestTrips = !scene.apart;
                    skills(crops ? QStringList{"Woodcutting", "Hauling", "Farming"} : QStringList{"Woodcutting", "Hauling"});
                    auto corner = open(9, 9, home);
                    Global::sel->setAction("CreateStockpile");
                    Global::sel->updateSelection(corner, false, false);
                    Global::sel->leftClick(corner, false, false);
                    Position last(corner.x + 8, corner.y + 8, corner.z), first = corner;
                    Global::sel->updateSelection(last, false, false);
                    Global::sel->leftClick(last, false, false);
                    Global::sel->clear();
                    auto* pile = game->spm()->getStockpileAtPos(first);
                    require(pile, "No stockpile");
                    for (const auto& category : inv->categories()) pile->setCheckState(false, category);
                    const auto row = DB::selectRow("Items", "RawWood");
                    pile->setCheckState(true, row.value("Category").toString(), row.value("ItemGroup").toString(), "RawWood", "OrangeWood");
                    for (auto id : inv->getClosestItems(home, true, QString("RawWood"), QString("OrangeWood"), 1000)) inv->destroyObject(id);
                    // The axe stays put, trees all around, loose logs in between.
                    int felled = 0;
                    QList<Position> stems;
                    for (auto& plant : game->w()->plants()) if (plant.isTree() && !plant.plantID().contains("Orange")) stems.append(plant.getPos());
                    std::sort(stems.begin(), stems.end(), [&](const Position& a, const Position& b) { const auto da = home.distSquare(a), db = home.distSquare(b); return da != db ? da < db : a.toInt() < b.toInt(); });
                    if (scene.kind == CropsAndLogs) felled = 8;
                    for (const auto& at : stems) if (felled < 8 && game->jm()->addJob("FellTree", at, 0)) { sites.append(at); ++felled; }
                    require(felled == 8, "Too few trees");
                    if (crops) {
                        // Ripe onions in small groups all around.
                        for (int groups = 0; groups < 8;) {
                            const Position any(home.x - 18 + std::rand() % 37, home.y - 18 + std::rand() % 37, home.z);
                            const QList<Position> group{any, Position(any.x + 2, any.y, any.z), Position(any.x, any.y + 2, any.z)};
                            if (!std::all_of(group.begin(), group.end(), free)) continue;
                            for (auto at : group) {
                                game->w()->addPlant(Plant(at, "Onion", true, game));
                                require(game->jm()->addJob("Harvest", at, 0, true), "Could not order a harvest");
                                sites.append(at);
                            }
                            ++groups;
                        }
                    }
                    while (scene.kind != CropsAndTrees && goods.size() < 24) { const Position any(home.x - 18 + std::rand() % 37, home.y - 18 + std::rand() % 37, home.z); if (free(any)) goods.append(inv->createItem(any, "RawWood", "OrangeWood")); }
                }

                const auto stored = [&] { int n = 0; for (auto id : goods) n += inv->isInStockpile(id) != 0; return n; };
                const auto ordered = [&] { int n = 0; for (const auto& at : sites) n += !game->jm()->getJobAtPos(at).isNull(); return n; };
                const auto done = [&] {
                    if (scene.kind == Craft) return int(inv->itemCountWithInJob("Cart", "any")) >= carts + 2;
                    return !ordered() && stored() == goods.size();
                };
                const auto start = GameState::tick;
                if (scene.trouble == Interrupted) {
                    // Off to drink in the middle of an errand. The tree must not wait for him forever.
                    for (int i = 0; i < 6000 && !game->gm()->gnomes().first()->carriedItems().size(); ++i) { feed(); advance(manager, 1); }
                    for (int i = 0; i < 300; ++i) { game->gm()->gnomes().first()->addNeed("Thirst", 5); advance(manager, 1); }
                } else if (scene.trouble) {
                    int most = 0;
                    for (int i = 0; i < 6000 && most < (scene.kind == Walls ? 2 : 1); ++i) { feed(); advance(manager, 1); for (auto* g : game->gm()->gnomes()) most = std::max(most, int(g->carriedItems().size())); }
                    require(most, "Nobody carried anything");
                }
                if (scene.trouble == Canceled) {
                    for (int i = 0; i < sites.size(); i += 2) game->jm()->cancelJob(sites[i]);
                    for (int i = sites.size() - 2; i >= 0; i -= 2) sites.removeAt(i);
                }
                if (scene.trouble == Reloaded) {
                    connector->onSaveGame();
                    QString folder = canonical + "/save";
                    for (int level = 0; level < 2; ++level) {
                        const auto entries = QDir(folder).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Time);
                        require(!entries.isEmpty(), "No save was written");
                        folder += "/" + entries.first();
                    }
                    if (seed == 120532) {
                        // Saves from before T145 lack the material reserved for a site.
                        int changed = 0;
                        for (const auto& name : QDir(folder).entryList({"*.json"}, QDir::Files)) {
                            QFile file(folder + "/" + name);
                            require(file.open(QIODevice::ReadOnly), "Could not read the save");
                            auto text = file.readAll();
                            file.close();
                            if (!text.contains("ClaimedItemIDs")) continue;
                            text.replace("ClaimedItemIDs", "OldNoSuchField");
                            require(file.open(QIODevice::WriteOnly | QIODevice::Truncate) && file.write(text) == text.size(), "Could not age the save");
                            ++changed;
                        }
                        require(changed || scene.kind != Walls, "The save has no jobs");
                    }
                    connector->onEndGame();
                    connector->onLoadGame(folder);
                    game = manager.game();
                    require(game && game->gm()->gnomes().size() == crew, "Could not load the save");
                    inv = game->inv();
                }
                int before = -1;
                while (!done() && GameState::tick - start < 60000) {
                    feed();
                    advance(manager, 20);
                    if (scene.kind >= CropsAndTrees) waited += 20. * std::count_if(sites.end() - 24, sites.end(), [&](const Position& at) { return !game->jm()->getJobAtPos(at).isNull(); }) / 24 / 3;
                    if (before < 0 && !ordered()) before = stored();
                }
                if (!done()) std::printf("Trips stuck: %s, seed %d, %d orders, %d of %d stored, %d carts\n", scene.name, seed, ordered(), stored(), int(goods.size()), int(inv->itemCountWithInJob("Cart", "any")) - carts);
                if (!done()) {
                    for (auto* g : game->gm()->gnomes()) { QVariantMap m; g->serialize(m); std::printf("Trips settler at %s job %u next %u carries %d, %s\n", qPrintable(g->getPos().toString()), m.value("JobID").toUInt(), m.value("NextJobID").toUInt(), int(g->carriedItems().size()), qPrintable(g->skillPrios().join(","))); }
                    for (const auto& job : game->jm()->allJobs()) std::printf("Trips job %u %s worked %d by %u phase %d at %s, material %d of %d\n", job->id(), qPrintable(job->type()), job->isWorked(), job->workedBy(), int(job->phase()), qPrintable(job->pos().toString()), job->itemsDelivered(), job->itemsRequired());
                    for (auto id : goods) if (!inv->isInStockpile(id)) std::printf("Trips log %u at %s job %u held %u reachable %d\n", id, qPrintable(inv->getItemPos(id).toString()), inv->isInJob(id), inv->isHeldBy(id), game->w()->regionMap().checkConnectedRegions(game->gm()->gnomes().first()->getPos(), inv->getItemPos(id)));
                    if (!goods.isEmpty()) for (auto id : game->spm()->allStockpiles()) { auto* p = game->spm()->getStockpile(id); int full = 0, used = 0, kept = 0; for (auto* f : p->getFields()) { full += f->isFull; used += !f->items.isEmpty(); kept += !f->reservedItems.isEmpty(); } std::printf("Trips pile: %d fields, %d full, %d used, %d reserved, %d kinds, %d slots\n", int(p->getFields().size()), full, used, kept, int(p->filter().getActive().size()), int(p->freeSlots().size())); }
                }
                std::fflush(stdout);
                require(done(), "The work was not finished");
                ticks += double(GameState::tick - start) / 3;
                along += std::max(0, before) / 3.0;
                // Nothing stays claimed, held or half done.
                for (int i = 0; i < 30; ++i) { feed(); advance(manager, 20); }
                for (auto& item : inv->allItems()) {
                    const bool ours = item.itemSID() == "Block" || item.itemSID() == "Plank" || item.itemSID() == "Stick" || goods.contains(item.id());
                    if (ours && item.isInJob()) std::printf("Trips claimed: %s by %u held by %u\n", qPrintable(item.itemSID()), item.isInJob(), item.isHeldBy());
                    if (ours && !item.isUsedBy()) require(!item.isInJob() && !item.isHeldBy(), "Something stayed claimed");
                }
                if (scene.kind == Walls) for (const auto& at : sites) require(bool(game->w()->wallType(at)), "A wall is missing");
                for (const auto& job : game->jm()->allJobs()) require(job->type() != "HaulToSite", "A delivery was left over");
                connector->onEndGame();
            }
            std::printf("Trips %-22s %6.0f ticks%s\n", scene.name, ticks, scene.kind == Errands ? qPrintable(QString(", %1 logs stored on the way").arg(along, 0, 'f', 1)) : scene.kind >= CropsAndTrees ? qPrintable(QString(", a crop waits %1").arg(waited, 0, 'f', 0)) : "");
            std::fflush(stdout);
        }
        Global::cfg = nullptr;
        qunsetenv("KNOMIRA_TEST_DATA_ROOT");
        std::puts("PASS: trips with several loads finished everything.");
        return 0;
    } catch (const std::exception& error) {
        std::fflush(stdout);
        std::fprintf(stderr, "Trips: %s\n", error.what());
        std::fflush(stderr);
        std::_Exit(1);
    }
}
