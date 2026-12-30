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
#error Hauling test requires the isolated data root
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
    if (qEnvironmentVariableIntValue("KNOMIRA_RUN_HAULING") != 1 || content.isEmpty()) {
        qInfo("SKIP: set KNOMIRA_RUN_HAULING=1 and authorized KNOMIRA_TEST_CONTENT_DIR");
        return 77;
    }
    try {
        require(QDir::isAbsolutePath(content) && QFileInfo::exists(content + "/tilesheet/default.png"),
                "Invalid authorized content directory");
        QTemporaryDir root;
        require(root.isValid(), "Could not allocate temporary root");
        QFile marker(root.filePath(".knomira-isolated-test-root"));
        require(marker.open(QIODevice::WriteOnly) && marker.write("hauling\n") > 0,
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
        // One colony per scene: goods scattered over the map or in one heap, one or two piles, with or without gear.
        enum Trouble { None, FieldsRemoved, Reloaded };
        enum Extra { Plain, Bags = 1, Cart = 2, Beast = 4, Mixed = 8, Stone = 16, MineCart = 32 };
        struct Scene { const char* name; int goods; bool heap, twoPiles, wheelbarrow; Trouble trouble = None; int extra = Plain; };
        for (const Scene scene : {Scene{"scattered", 60, false, false, false}, Scene{"two piles", 60, false, true, false},
                                  Scene{"heap", 60, true, false, false}, Scene{"heap, wheelbarrow", 60, true, false, true}, Scene{"scattered, backpacks", 60, false, false, false, None, Bags}, Scene{"heap, cart", 60, true, false, false, None, Cart},
                                  Scene{"heap, cart, yak", 60, true, false, false, None, Cart | Beast}, Scene{"mixed heap", 60, true, false, false, None, Mixed}, Scene{"mixed heap, cart", 60, true, false, false, None, Mixed | Cart},
                                  Scene{"stone, cart", 120, true, false, false, None, Stone | Cart}, Scene{"stone, mining cart", 120, true, false, false, None, Stone | MineCart}, Scene{"stone, mining cart, yak", 120, true, false, false, None, Stone | MineCart | Beast},
                                  Scene{"logs, mining cart", 60, true, false, false, None, MineCart}, Scene{"cart, saved", 40, true, false, false, Reloaded, Cart | Beast}, Scene{"fields removed", 30, true, false, true, FieldsRemoved}, Scene{"saved and loaded", 40, true, false, true, Reloaded}}) {
            // KNOMIRA_HAUL_SCENE=name runs one scene, KNOMIRA_HAUL_ROUNDS times.
            if (const auto only = qEnvironmentVariable("KNOMIRA_HAUL_SCENE"); !only.isEmpty() && only != scene.name) continue;
            double ticks = 0, trips = 0, moved = 0;
            QList<int> seeds{120531, 120532, 120533};
            for (int i = 1; i < qEnvironmentVariableIntValue("KNOMIRA_HAUL_ROUNDS"); ++i) seeds << seeds.mid(0, 3);
            for (const int seed : seeds) {
                configureEmbarkWorld(Global::newGameSettings, 5);
                Global::newGameSettings->setSeed(QString::number(seed));
                Global::newGameSettings->setPeaceful(true);
                std::srand(seed);
                connector->onStartNewGame();
                auto* game = manager.game();
                require(game && game->gm()->gnomes().size() == 5, "Could not start test colony");
                auto* inv = game->inv();
                const auto home = game->gm()->gnomes().first()->getPos();
                for (auto* gnome : game->gm()->gnomes()) gnome->setSkillPrios({"Hauling"});
                const auto free = [&](const Position& at) {
                    return game->w()->isWalkableGnome(at) && !game->w()->plants().contains(at.toInt()) && !game->spm()->getStockpileAtPos(const_cast<Position&>(at)) &&
                           game->w()->regionMap().checkConnectedRegions(home, at) && !inv->countItemsAtPos(const_cast<Position&>(at));
                };
                QMap<QString, unsigned int> piles;
                const auto pile = [&](const QString& material, int side) {
                    Position corner;
                    for (int y = 3; y < 53; ++y) for (int x = 3; x < 53; ++x) {
                        const Position at(x, y, home.z), ideal(home.x + side, home.y, home.z);
                        if (!corner.isZero() && corner.distSquare(ideal) <= at.distSquare(ideal)) continue;
                        bool ok = true;
                        for (int dy = 0; dy < 8 && ok; ++dy) for (int dx = 0; dx < 8 && ok; ++dx) ok = free(Position(x + dx, y + dy, home.z));
                        if (ok) corner = at;
                    }
                    require(!corner.isZero(), "No room for a stockpile");
                    Global::sel->setAction("CreateStockpile");
                    Global::sel->updateSelection(corner, false, false);
                    Global::sel->leftClick(corner, false, false);
                    Position last(corner.x + 7, corner.y + 7, corner.z);
                    Global::sel->updateSelection(last, false, false);
                    Global::sel->leftClick(last, false, false);
                    Global::sel->clear();
                    auto* made = game->spm()->getStockpileAtPos(corner);
                    require(made, "No stockpile");
                    for (const auto& category : inv->categories()) made->setCheckState(false, category);
                    const auto row = DB::selectRow("Items", "RawWood");
                    for (const auto& kind : scene.extra & Mixed ? QStringList{"Oak", "Birch", "Pine", "AppleWood", "Willow", "OrangeWood"} : QStringList{material})
                        made->setCheckState(true, row.value("Category").toString(), row.value("ItemGroup").toString(), "RawWood", kind);
                    // Two kinds of stone and an ore on one pile.
                    if (scene.extra & Stone) for (const auto& kind : {QStringList{"RawStone", "Granite"}, QStringList{"RawStone", "Marble"}, QStringList{"RawOre", "Iron"}}) {
                        const auto rock = DB::selectRow("Items", kind[0]);
                        made->setCheckState(true, rock.value("Category").toString(), rock.value("ItemGroup").toString(), kind[0], kind[1]);
                    }
                    piles.insert(material, made->id());
                };
                pile("Oak", scene.twoPiles ? -14 : 0);
                if (scene.twoPiles) pile("Birch", 14);
                if (scene.wheelbarrow) for (int i = 0; i < 2; ++i) inv->createItem(home, "Wheelbarrow", "Pine");
                game->packs()->automatic = false;
                if (scene.extra & Cart) inv->createItem(home, "Cart", "Pine");
                if (scene.extra & MineCart) inv->createItem(home, "MineCart", "Pine");
                if (scene.extra & Bags) {
                    for (int i = 0; i < 5; ++i) inv->createItem(home, "Backpack", "CowLeather");
                    const auto worn = [&] { int n = 0; for (auto* g : game->gm()->gnomes()) n += g->wearsBackpack(); return n; };
                    for (int i = 0; i < 40 && worn() < 5; ++i) advance(manager, 100);
                    if (worn() < 5) std::printf("Haul backpacks worn: %d\n", worn());
                    require(worn() == 5, "Haulers did not put on their backpacks");
                }
                if (scene.extra & Beast) {
                    const auto id = game->cm()->addCreature(CreatureType::ANIMAL, "Yak", home, Gender::MALE, true, true, 1);
                    require(game->packs()->take(id, 0) && game->packs()->carters() == 1, "No carter");
                    advance(manager, 200); // until it stands at the cart
                }
                // The colony's own logs would fill the pile.
                if (scene.extra & (Mixed | Stone)) for (auto id : inv->getClosestItems(home, true, QString("RawWood"), QString("any"), 10000)) inv->destroyObject(id);
                int pulled = 0, mining = 0;
                QList<unsigned int> goods;
                Position heap;
                for (int i = 0; i < scene.goods; ++i) {
                    Position at = heap;
                    while (at.isZero()) { const Position any(4 + std::rand() % 56, 4 + std::rand() % 56, home.z); if (free(any)) at = any; }
                    if (scene.heap) heap = at;
                    if (scene.extra & Stone) { goods.append(inv->createItem(at, i % 3 == 2 ? "RawOre" : "RawStone", QStringList{"Granite", "Marble", "Iron"}.at(i % 3))); continue; }
                    goods.append(inv->createItem(at, "RawWood", scene.extra & Mixed ? QStringList{"Oak", "Birch", "Pine", "AppleWood", "Willow", "OrangeWood"}.at(i % 6) : scene.twoPiles && i % 2 ? "Birch" : "Oak"));
                }
                int sent = 0;
                QObject watcher;
                QObject::connect(game->spm(), &StockpileManager::signalHaulDispatched, &watcher, [&](unsigned int) { ++sent; }, Qt::DirectConnection);
                const auto stored = [&] { int n = 0; for (auto id : goods) n += inv->isInStockpile(id) == (scene.twoPiles ? piles.value(inv->materialSID(id)) : piles.first()); return n; };
                const auto who = [&](int rounds) {
                    for (int round = 0; round < rounds; ++round) {
                        for (auto* g : game->gm()->gnomes()) {
                            QVariantMap what; g->serialize(what);
                            std::printf("Haul who %s at %s job %u %s to %s carries %d hand %s %u cart %d\n", qPrintable(g->name()), qPrintable(g->getPos().toString()), what.value("JobID", what.value("Job")).toUInt(), qPrintable(what.value("CurrentAction").toString()), qPrintable(what.value("CurrentTargetPos").toString()), int(g->carriedItems().size()), qPrintable(g->equipment().rightHandHeld.item), g->equipment().rightHandHeld.itemID, g->pullsCart());
                        }
                        std::printf("Haul sent %d\n", sent);
                        advance(manager, 5);
                    }
                };
                const auto start = GameState::tick;
                if (scene.trouble) {
                    // Wait until someone carries a load for several fields.
                    int most = 0;
                    for (int i = 0; i < 4000 && most < 3; ++i) { advance(manager, 1); for (auto* g : game->gm()->gnomes()) { most = std::max(most, int(g->carriedItems().size())); pulled += g->pullsCart() && game->packs()->pulled(g->id()); } }
                    require(most >= 3, "Nobody carried a load");
                }
                if (scene.trouble == FieldsRemoved) {
                    // Keep every second row, enough for all goods.
                    auto fields = game->spm()->getStockpile(piles.first())->getFields();
                    for (auto* field : fields) if (Position at = field->pos; at.y % 2) game->spm()->removeTile(at);
                }
                if (scene.trouble == Reloaded) {
                    connector->onSaveGame();
                    QString folder = canonical + "/save";
                    for (int level = 0; level < 2; ++level) {
                        const auto entries = QDir(folder).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Time);
                        require(!entries.isEmpty(), "No save was written");
                        folder += "/" + entries.first();
                    }
                    connector->onEndGame();
                    connector->onLoadGame(folder);
                    game = manager.game();
                    require(game && game->gm()->gnomes().size() == 5, "Could not load the save");
                    inv = game->inv();
                }
                while (stored() < scene.goods && GameState::tick - start < 40000) {
                    for (auto* g : game->gm()->gnomes()) { g->addNeed("Thirst", 90); g->addNeed("Hunger", 90); g->addNeed("Sleep", 90); }
                    advance(manager, 20);
                    for (auto* g : game->gm()->gnomes()) { pulled += g->pullsCart() && game->packs()->pulled(g->id()); mining += g->pullsCart() && g->equipment().rightHandHeld.item == "MineCart"; }
                }
                if (scene.extra & MineCart) require(bool(mining) == bool(scene.extra & Stone), "A mining cart is for stone and ore only, and for that it must be used");
                require(!(scene.extra & Beast) || pulled, "The yak never pulled the cart");
                for (auto id : goods) require(inv->itemExists(id), "Goods were lost");
                if (stored() < scene.goods) { std::printf("Haul stuck: %d of %d\n", stored(), scene.goods); for (auto id : goods) if (inv->isInStockpile(id) != piles.first()) std::printf("Haul left %u at %s job %u held %u\n", id, qPrintable(inv->getItemPos(id).toString()), inv->isInJob(id), inv->isHeldBy(id));
                    who(4);
                    int empty = 0, partial = 0, reserved = 0, blocked = 0;
                    QStringList stacks;
                    for (auto* field : game->spm()->getStockpile(piles.first())->getFields()) {
                        empty += field->items.isEmpty(); reserved += int(field->reservedItems.size()); blocked += field->isFull && field->items.isEmpty();
                        if (!field->items.isEmpty()) { const auto first = *field->items.begin(); partial += field->items.size() < inv->stackSize(first); stacks << QString("%1:%2/%3").arg(inv->materialSID(first).left(3)).arg(field->items.size()).arg(inv->stackSize(first)); }
                    }
                    std::printf("Haul pile: %d empty, %d partial, %d reserved, %d empty but called full | %s\n", empty, partial, reserved, blocked, qPrintable(stacks.join(' ')));
                }
                std::fflush(stdout);
                require(stored() == scene.goods, "Goods were not stored");
                auto finished = game->spm()->getStockpile(piles.first())->getFields();
                for (auto* field : finished) require(scene.extra & Stone || field->hasContainer() || field->items.size() <= 1, "Two logs on one field");
                // Dropped on the pile itself, by somebody who was called away: it counts as stored and nobody is sent for it.
                if (!scene.trouble && !(scene.extra & Stone)) for (auto* field : finished) if (field->items.isEmpty() && field->reservedItems.isEmpty() && !field->hasContainer()) {
                    const auto id = inv->createItem(field->pos, "RawWood", piles.firstKey());
                    for (int i = 0; i < 40 && !inv->isInStockpile(id); ++i) advance(manager, 20);
                    require(inv->isInStockpile(id) == piles.first() && inv->getItemPos(id) == field->pos, "A log on the pile is not stored");
                    break;
                }
                // Nothing stays claimed or in someone's hands, once the stacks are tidy.
                advance(manager, 200);
                for (int i = 0; i < 40 && std::any_of(goods.begin(), goods.end(), [&](unsigned int id) { return inv->isInJob(id) || inv->isHeldBy(id); }); ++i) advance(manager, 50);
                for (auto id : goods) if (inv->isInJob(id) || inv->isHeldBy(id)) { std::printf("Haul claimed %u at %s job %u held %u pile %u\n", id, qPrintable(inv->getItemPos(id).toString()), inv->isInJob(id), inv->isHeldBy(id), inv->isInStockpile(id)); who(8); break; }
                std::fflush(stdout);
                for (auto id : goods) require(!inv->isInJob(id) && !inv->isHeldBy(id), "Goods stayed claimed");
                ticks += double(GameState::tick - 200 - start) / 3; trips += sent / 3.0; moved += scene.goods / 3.0;
                connector->onEndGame();
            }
            std::printf("Haul %-22s %6.0f ticks, %5.1f trips, %.2f items a trip\n", scene.name, ticks, trips, moved / trips);
            std::fflush(stdout);
        }
        Global::cfg = nullptr;
        qunsetenv("KNOMIRA_TEST_DATA_ROOT");
        std::puts("PASS: hauling stored everything.");
        return 0;
    } catch (const std::exception& error) {
        std::fflush(stdout);
        std::fprintf(stderr, "Hauling: %s\n", error.what());
        std::fflush(stderr);
        std::_Exit(1);
    }
}
