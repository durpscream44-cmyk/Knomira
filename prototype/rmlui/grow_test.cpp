// Farmstead, tree nursery and lumber camp: where they stand, what they give back and what they leave alone.
#include <QPointer>
#include "embark_world.h"
#include "../../src/base/config.h"
#include "../../src/base/selection.h"
#include "../../src/game/stockpilemanager.h"
#include "../../src/game/stockpile.h"
#include "../../src/game/farm.h"
#include "../../src/game/farmingmanager.h"
#include "item_limits.h"
#include "grow_manager.h"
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
#include "../../src/game/forest.h"
#include "../../src/game/overworld.h"
#include "../../src/game/neighbormanager.h"
#include "../../src/game/room.h"
#include "../../src/game/roommanager.h"
#include "../../src/game/game.h"
#include "../../src/game/gamemanager.h"
#include "../../src/game/anatomy.h"
#include "../../src/game/gnome.h"
#include "../../src/game/gnomemanager.h"
#include "../../src/game/inventory.h"
#include "item_limits.h"
#include "grow_manager.h"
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
#error Grow test requires the isolated data root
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
    if (qEnvironmentVariableIntValue("KNOMIRA_RUN_GROWING") != 1 || content.isEmpty()) {
        qInfo("SKIP: set KNOMIRA_RUN_GROWING=1 and authorized KNOMIRA_TEST_CONTENT_DIR");
        return 77;
    }
    try {
        require(QDir::isAbsolutePath(content) && QFileInfo::exists(content + "/tilesheet/default.png"),
                "Invalid authorized content directory");
        QTemporaryDir root;
        require(root.isValid(), "Could not allocate temporary root");
        QFile marker(root.filePath(".knomira-isolated-test-root"));
        require(marker.open(QIODevice::WriteOnly) && marker.write("growing\n") > 0,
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
        configureEmbarkWorld(Global::newGameSettings, 4);
        Global::newGameSettings->setSeed("120531");
        Global::newGameSettings->setPeaceful(true);
        std::srand(120531);
        connector->onStartNewGame();
        auto* game = manager.game();
        require(game && game->gm()->gnomes().size() == 4, "Could not start test colony");
        auto* world = game->w();
        auto* inv = game->inv();
        const auto feed = [&] { for (auto* g : game->gm()->gnomes()) for (auto need : {"Thirst", "Hunger", "Sleep"}) g->addNeed(need, 90); };
        const auto run = [&](int ticks) { for (int i = 0; i < ticks; i += 20) { feed(); advance(manager, 20); } };

        // Sixty percent of the open field, read from the same data.
        const auto open = [](const QString& plant, const QString& item) {
            double sum = 0;
            for (const auto& row : DB::selectRows("Plants_OnHarvest_HarvestedItem", plant)) if (row.value("ItemID").toString() == item && row.value("Chance").toDouble() == 0) ++sum;
            for (const auto& row : DB::selectRows("Plants_OnFell", plant)) if (row.value("ItemID").toString() == item && row.value("Random").toInt() == 0) sum += double(DB::selectRows("TreeLayouts_Layout", plant).size());
            return item == "Fruit" && DB::select("Type", "Plants", plant).toString() == "Tree" ? DB::select("NumFruitsPerSeason", "Plants", plant).toDouble() : sum;
        };
        int recipes = 0;
        for (const QString type : {"Farmstead", "TreeNursery", "LumberCamp"}) {
            require(Workshop::growsThings(type) && DB::workshop(type)->NoAutoGenerate, "Unknown workshop");
            for (const auto& craft : DB::workshop(type)->Crafts) {
                const auto row = DB::selectRow("Crafts", craft);
                const auto in = DB::selectRows("Crafts_Components", craft).first();
                for (const auto& material : in.value("AllowedMaterial").toString().split('|')) {
                    const auto plant = !DB::selectRow("Plants", material).isEmpty() ? material : material + "Tree";
                    const double share = row.value("Amount").toDouble() / (in.value("Amount").toDouble() * open(plant, row.value("ItemID").toString()));
                    if (share < .55 || share > .65) std::printf("%s from %s gives %.2f\n", qPrintable(craft), qPrintable(material), share);
                    require(share >= .55 && share <= .65, "Not sixty percent");
                    ++recipes;
                }
            }
        }
        std::printf("Growing: %d kinds, all between 55 and 65 percent of the open field\n", recipes);

        // Placement: soil under the open sky, nothing laid, no rock.
        const auto home = game->gm()->gnomes().first()->getPos();
        const auto choose = [&](const QString& type, Position at) {
            Global::sel->setAction("BuildWorkshop");
            Global::sel->setItemID(type);
            QStringList materials;
            for (const auto& part : DB::selectRows("Workshops_Components", "ID", type)) if (!part.value("ItemID").toString().isEmpty()) materials << "any";
            Global::sel->setMaterials(materials);
            Global::sel->updateSelection(at, false, false);
            const auto& tiles = Global::sel->getSelection();
            return !tiles.isEmpty() && tiles.first().second;
        };
        const auto place = [&](const QString& type) {
            Position best;
            int cost = 1 << 30;
            for (int y = 6; y < Global::dimY - 6; ++y) for (int x = 6; x < Global::dimX - 6; ++x) {
                const Position at(x, y, home.z);
                if (at.distSquare(home) >= cost || !game->jm()->getJobAtPos(at).isNull() || !choose(type, at)) continue;
                best = at; cost = at.distSquare(home);
            }
            require(!best.isZero(), "No place for a large workshop");
            return best;
        };
        const auto build = [&](const QString& type) {
            const auto at = place(type);
            for (const auto& part : DB::selectRows("Workshops_Components", "ID", type))
                for (int i = 0; i < part.value("Amount").toInt(); ++i) { Position spot = home; inv->createItem(spot, part.value("ItemID").toString(), "Pine"); }
            require(choose(type, at), "The place was lost");
            Position click = at;
            Global::sel->leftClick(click, false, false);
            Global::sel->clear();
            for (int i = 0; i < 300 && !game->wsm()->workshopAt(at); ++i) run(100);
            require(game->wsm()->workshopAt(at), "The large workshop was not built");
            std::printf("Growing: %s stands\n", qPrintable(type));
            return game->wsm()->workshopAt(at);
        };
        {
            const auto at = place("Farmstead");
            require(Workshop::growBed("Farmstead", at, 0, game), "Good soil was refused");
            auto& tile = world->getTile(Position(at.x + 1, at.y + 1, at.z));
            const auto was = tile;
            tile.floorMaterial = DBH::materialUID("Granite");
            require(!Workshop::growBed("Farmstead", at, 0, game), "Grows on rock");
            tile = was;
            tile.flags -= TileFlag::TF_SUNLIGHT;
            require(!Workshop::growBed("Farmstead", at, 0, game), "Grows in the dark");
            tile = was;
            tile.floorType = FloorType(FloorType::FT_SOLIDFLOOR | FloorType::FT_CONSTRUCTION);
            require(!Workshop::growBed("Farmstead", at, 0, game) && !choose("Farmstead", at), "Grows on a laid floor");
            tile = was;
        }
        for (auto* gnome : game->gm()->gnomes()) gnome->setSkillPrios({"Construction", "Carpentry", "Hauling", "Masonry", "Woodcarving"});
        auto* farm = build("Farmstead");
        auto* nursery = build("TreeNursery");
        auto* camp = build("LumberCamp");
        for (auto* gnome : game->gm()->gnomes()) gnome->setSkillPrios({"Farming", "Horticulture"});

        // Only what is left over goes in, and only while there is not plenty of the product.
        const auto count = [&](const char* item, const char* material) { return int(inv->itemCountWithInJob(item, material)); };
        const auto clear = [&](const char* item) { for (auto id : inv->getClosestItems(home, true, QString(item), QString("any"), 5000)) inv->destroyObject(id); };
        const auto give = [&](const char* item, const char* material, int n) { for (int i = 0; i < n; ++i) { Position spot = home; inv->createItem(spot, item, material); } };
        for (auto item : {"Seed", "Vegetable", "Fruit", "Cone", "Oak", "RawWood"}) clear(item);
        GrowManager grow;
        ItemLimits limits;
        // Nobody carries the goods away here, a full output would stop the work.
        const auto carry = [&](const char* item) { for (auto* shop : {farm, nursery, camp}) { auto out = shop->outputPos(); for (auto id : inv->getClosestItems(out, true, QString(item), QString("any"), 100)) if (inv->getItemPos(id) == out && !inv->isInJob(id)) { Position to(out.x + 1 + rand() % 3, out.y + 2, out.z); inv->moveItemToPos(id, to); } } };
        const auto check = [&](bool short_ = false) { grow.nextCheck = 0; grow.update(game, limits, short_, false); };
        give("Seed", "Potato", GrowManager::SeedsKept + 4);
        check();
        require(farm->jobList().isEmpty() && nursery->jobList().isEmpty() && camp->jobList().isEmpty(), "Used seeds that are not spare");
        give("Seed", "Potato", 21);
        give("Seed", "Carrot", 10);
        check();
        require(farm->jobList().size() == 1 && farm->jobList().first().craftID == "GrowRoots" && farm->jobList().first().requiredItems.first().materialSID == "Potato", "The spare seeds were not used");
        const auto start = GameState::tick;
        for (int i = 0; i < 900 && count("Seed", "Potato") >= GrowManager::SeedsKept + 5; ++i) { check(); run(100); for (auto item : {"Vegetable", "RawWood", "Fruit"}) carry(item); }
        for (int i = 0; i < 200 && !farm->jobList().isEmpty(); ++i) run(100);
        std::printf("Growing: 25 potato seeds gave %d potatoes in %d ticks, %d seeds left\n", count("Vegetable", "Potato"), int(GameState::tick - start), count("Seed", "Potato"));
        require(count("Seed", "Potato") == GrowManager::SeedsKept && count("Vegetable", "Potato") == 30 && count("Seed", "Carrot") == 10, "Wrong yield");

        require(GameState::tick - start > 4 * quint64(Workshop::regrowTicks("Farmstead")), "The beds need no rest");

        // Other people's orders: a limit neither uses these workshops nor lists what only they could make.
        limits.minimums["Vegetable"] = 500;
        limits.nextCheck = 0;
        limits.update(game);
        require(farm->jobList().isEmpty(), "A limit ordered at the farmstead");
        limits.minimums["Vegetable"] = 20;
        give("Seed", "Potato", 50);
        require(farm->regrowing(), "The beds need no rest");
        while (farm->regrowing()) run(100);
        check();
        require(farm->jobList().isEmpty(), "Grew more than the limit asks for");
        check(true);
        require(farm->jobList().size() == 1, "Spare seeds do not help while food is short");
        farm->cancelJob(farm->jobList().first().id);
        limits.minimums.clear();

        // Trees.
        give("Cone", "Pine", GrowManager::TreesKept + 2);
        give("Fruit", "Apple", GrowManager::FruitKept + 1);
        grow.enabled = false;
        check();
        require(camp->jobList().isEmpty(), "Works although it is switched off");
        grow.enabled = true;
        for (int i = 0; i < 600 && (count("Cone", "Pine") > GrowManager::TreesKept || count("Fruit", "Apple") < GrowManager::FruitKept + 5); ++i) { check(); run(100); for (auto item : {"Vegetable", "RawWood", "Fruit"}) carry(item); }
        for (int i = 0; i < 100 && !camp->jobList().isEmpty(); ++i) run(100);
        std::printf("Growing: %d logs from two cones, %d apples\n", count("RawWood", "Pine"), count("Fruit", "Apple"));
        require(count("RawWood", "Pine") == 20 && count("Fruit", "Apple") >= GrowManager::FruitKept + 5, "Trees give the wrong amount");

        // Saved with an order in it, then winter: nothing starts, in spring it goes on.
        grow.status.clear();
        for (int i = 0; i < 20 && !farm->jobList().isEmpty(); ++i) run(100);
        GameState::seasonString = "Winter";
        for (auto item : {"Vegetable"}) clear(item);
        check();
        require(grow.status.contains("winter"), "Winter is not explained");
        require(WorkshopOrder::queue(farm, inv, "GrowRoots", {}, false) == WorkshopOrder::Result::Queued, "Could not order by hand");
        const auto shopAt = farm->pos();

        // The colony lies in a world. Its neighbors are the kingdoms of that world, and time passes for them too.
        const auto lands = [&] {
            QStringList names;
            int goblins = 0;
            for (const auto& kingdom : game->nm()->kingdoms()) {
                require(kingdom.realm >= 0 && kingdom.name == game->overworld()->realms().at(kingdom.realm).name && kingdom.distance >= 24, "A neighbor that is not in the world");
                goblins += kingdom.type == KingdomType::GOBLIN;
                require(kingdom.type != KingdomType::GOBLIN || kingdom.nextRaid, "Goblins without plans");
                names << kingdom.name;
            }
            require(!names.isEmpty() && (GameState::peaceful ? !goblins : goblins > 0 && goblins < names.size()), "The wrong neighbors");
            return names;
        };
        require(game->overworld()->settled(), "The colony lies nowhere");
        lands();
        for (const bool peace : {false, true}) { GameState::peaceful = peace; game->nm()->adopt(); lands(); }
        const int before = game->overworld()->year();
        for (int i = 0; i < 40; ++i) game->nm()->onTick(GameState::tick, true, true, true, true);
        require(game->overworld()->year() == before + 10, "The world stands still");
        const auto neighbors = lands();
        const auto known = game->overworld()->events().size();

        // The wild forest: felled to the last tree, it comes back by itself.
        const auto wild = [&](bool grown) {
            int trees = 0;
            for (auto& plant : world->plants()) trees += plant.isTree() && (!grown || plant.matureWood()) && !(world->getTileFlag(plant.getPos()) & TileFlag::TF_GROVE);
            return trees;
        };
        const auto fellAll = [&] {
            QList<Position> trees;
            for (auto& plant : world->plants()) if (plant.isTree()) trees.append(plant.getPos());
            for (const auto& at : trees) { world->plants()[at.toInt()].fell(); world->removePlant(at); }
        };
        auto* forest = game->forest();
        const int full = forest->full();
        std::printf("Forest: %d trees at the start, %d grown\n", full, wild(true));
        require(full > 20 && wild(false) <= full && wild(true) < full, "The forest was not counted, or none of it is young");
        fellAll();
        require(!wild(false), "Some trees still stand");
        forest->onTick(true);
        require(!wild(false), "Trees sprout in winter");
        for (int i = 0; i < 48; ++i) forest->sprout();
        const int year = wild(false);
        for (int i = 0; i < 4000; ++i) forest->sprout();
        std::printf("Forest: %d saplings after 48 days, %d in the long run\n", year, wild(false));
        require(year > full / 10 && year < full * 3 / 4, "The forest comes back too slowly or too fast");
        require(wild(false) <= full && wild(false) > year, "The forest grows without an end");
        for (auto& plant : world->plants()) if (plant.isTree()) {
            require(!plant.matureWood(), "A tree sprouts grown up");
            const auto at = plant.getPos();
            require(!game->wsm()->workshopAt(at), "A tree in a workshop");
            for (int y = -Forest::Clear; y <= Forest::Clear; ++y) for (int x = -Forest::Clear; x <= Forest::Clear; ++x)
                if (const Position by(at.x + x, at.y + y, at.z); by.valid())
                    require(!(world->getTileFlag(by) & (TileFlag::TF_WORKSHOP + TileFlag::TF_STOCKPILE + TileFlag::TF_ROOM + TileFlag::TF_FARM)), "A tree too close to the colony");
        }
        // One whose crown has no room dies.
        {
            Position small;
            for (auto& plant : world->plants()) if (plant.isTree()) { small = plant.getPos(); break; }
            Position over(small.x, small.y, small.z + 1);
            world->setTileFlag(over, TileFlag::TF_OCCUPIED);
            forest->sprout();
            require(!world->plants().contains(small.toInt()), "A crowded sapling lives on");
            world->clearTileFlag(over, TileFlag::TF_OCCUPIED);
        }
        const int young = wild(false);
        run(3000);
        require(!count("Vegetable", "Potato") && farm->jobList().size() == 1, "Grows in winter");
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
        require(game, "Could not load the save");
        world = game->w(); inv = game->inv();
        farm = game->wsm()->workshopAt(shopAt);
        require(game->forest()->full() == full && wild(false) == young, "The save forgets the forest");
        require(lands() == neighbors && game->overworld()->events().size() == known && game->overworld()->year() == before + 10, "The save forgets the world");
        require(farm && farm->growsThings() && farm->jobList().size() == 1, "The farmstead forgot its order");
        GameState::seasonString = "Spring";
        for (int i = 0; i < 200 && !farm->jobList().isEmpty(); ++i) run(100);
        require(count("Vegetable", "Potato") == 6, "It does not go on in spring");
        // They grow up, by daylight, once they know that winter is over.
        for (auto& plant : world->plants()) plant.onTick(GameState::tick, false, true);
        for (int i = 0; i < 900 && wild(true) < young / 2; ++i) { // a whole day, for it may be night
            for (auto& plant : world->plants()) if (plant.isTree() && !plant.matureWood()) plant.speedUpGrowth(1000000);
            run(20);
        }
        std::printf("Forest: %d of %d saplings grew up\n", wild(true), young);
        require(wild(true) >= young / 2, "The saplings stay small");
        // An older save has no world and neighbors that belong to none. It gets a world, and the raids stay when they were.
        {
            GameState::peaceful = false;
            game->nm()->adopt();
            QList<quint64> raids, after;
            for (auto& kingdom : game->nm()->kingdoms()) { kingdom.realm = -1; if (kingdom.type == KingdomType::GOBLIN) raids << kingdom.nextRaid; }
            GameState::overworld.clear();
            require(GameState::tick > 1, "Not an old save");
            game->nm()->init();
            lands();
            for (const auto& kingdom : game->nm()->kingdoms()) if (kingdom.type == KingdomType::GOBLIN) after << kingdom.nextRaid;
            require(game->overworld()->settled() && game->overworld()->homeName() == GameState::kingdomName, "No place in the world for an older save");
            for (int i = 0; i < qMin(raids.size(), after.size()); ++i) require(after[i] == raids[i], "A raid of an older save moved");
            GameState::peaceful = true;
            game->nm()->adopt();
        }
        // An older save of a colony that felled most of its trees still gets some back everywhere.
        GameState::forest.clear();
        game->forest()->init();
        require(game->forest()->full() >= wild(false), "An older save loses its forest");
        Global::cfg = nullptr;
        qunsetenv("KNOMIRA_TEST_DATA_ROOT");
        std::puts("PASS: large workshops for leftovers.");
        return 0;
    } catch (const std::exception& error) {
        std::fflush(stdout);
        std::fprintf(stderr, "Growing: %s\n", error.what());
        std::fflush(stderr);
        std::_Exit(1);
    }
}
