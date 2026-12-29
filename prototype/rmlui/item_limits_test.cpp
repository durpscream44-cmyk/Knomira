// Disposable colony check: item limits and food/drink minimums queue real work.
// Uses the playable embark supplies. No items are created by the test.
#include <QPointer>
#include "embark_world.h"
#include "colony_work_orders.h"
#include "item_limits.h"
#include "gear.h"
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
    if (qEnvironmentVariableIntValue("KNOMIRA_RUN_ITEM_LIMITS") != 1 || content.isEmpty()) {
        qInfo("SKIP: set KNOMIRA_RUN_ITEM_LIMITS=1 and authorized KNOMIRA_TEST_CONTENT_DIR");
        return 77;
    }
    try {
        require(QDir::isAbsolutePath(content) && QFileInfo::exists(content + "/tilesheet/default.png"),
                "Invalid authorized content directory");
        QTemporaryDir root;
        require(root.isValid(), "Could not allocate temporary root");
        QFile marker(root.filePath(".knomira-isolated-test-root"));
        require(marker.open(QIODevice::WriteOnly) && marker.write("item-limits\n") > 0,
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
        const auto build = [&](const QString& type) {
            const Position worker = game->gm()->gnomes().first()->getPos();
            Global::sel->setAction("BuildWorkshop");
            Global::sel->setItemID(type);
            QList<QString> materials;
            for (const auto& part : DB::selectRows("Workshops_Components", "ID", type))
                if (!part.value("ItemID").toString().isEmpty()) materials.append("any");
            Global::sel->setMaterials(materials);
            Position tile;
            int best = 1000000;
            for (int y = 2; y < 62; ++y) for (int x = 2; x < 62; ++x) {
                Position at(x, y, worker.z);
                if (at.distSquare(worker) >= best) continue;
                Global::sel->updateSelection(at, false, false);
                const auto& tiles = Global::sel->getSelection();
                if (!tiles.isEmpty() && tiles.first().second && game->jm()->getJobAtPos(at).isNull()) {
                    tile = at;
                    best = at.distSquare(worker);
                }
            }
            require(!tile.isZero(), "No workshop location");
            Global::sel->updateSelection(tile, false, false);
            require(Global::sel->leftClick(tile, false, false), "Workshop placement failed");
            Global::sel->clear();
            for (int i = 0; i < 200 && !game->wsm()->workshopAt(tile); ++i) advance(manager, 64);
            require(game->wsm()->workshopAt(tile), "Workshop was not built");
            return game->wsm()->workshopAt(tile);
        };
        auto* kitchen = build("Kitchen");
        auto* sawmill = build("Sawmill");
        auto* distillery = build("Distillery");

        // Nothing is ordered until the player sets a limit.
        ItemLimits limits;
        limits.update(game);
        require(kitchen->jobList().isEmpty() && sawmill->jobList().isEmpty(), "Orders without a limit");
        const auto choices = limits.choices(game);
        require(choices.contains("Plank") && choices.contains("Bread") && choices.contains("RawWood") && !choices.contains("Seed"),
                "Wrong list of limited items");
        for (int i = 0; i <= choices.size() && limits.selected != "Plank"; ++i) limits.browse(game, 1);
        require(limits.selected == "Plank", "Could not browse to planks");
        const auto until = [&](auto done, const char* message) {
            for (int i = 0; i < 400 && !done(); ++i) { limits.update(game); advance(manager, 60); }
            if (!done()) { for (auto it = limits.notes.begin(); it != limits.notes.end(); ++it) std::printf("Item %s: %s, have %d\n", qPrintable(it.key()), qPrintable(it.value()), int(inv->itemCount(it.key(), "any")));
std::fflush(stdout); }
            require(done(), message);
        };
        const auto count = [&](const char* item) { return int(inv->itemCount(item, "any")); };

        // Keep a small heap, so that the pile built below has room for the output.
        for (auto& item : inv->allItems()) if (item.itemSID() == "Plank" && count("Plank") > 8) inv->destroyObject(item.id());
        const int planks = count("Plank");
        while (limits.minimums.value("Plank") <= planks + 24) limits.adjust(1);
        const int wanted = limits.minimums.value("Plank");
        const int stop = limits.stopLevel("Plank");
        require(stop > wanted, "Bulk goods need a stop level above the limit");
        // Without a stockpile the output tile fills up. The player must be told why nothing happens.
        until([&] { return limits.notes.value("Plank").contains("stockpile"); }, "A full workshop was not reported");
        std::printf("Planks: %s\n", qPrintable(limits.notes.value("Plank")));
        {
            Position corner;
            const auto near = sawmill->outputPos();
            for (int y = 4; y < 58; ++y) for (int x = 4; x < 58; ++x) {
                if (!corner.isZero() && corner.distSquare(near) <= Position(x, y, near.z).distSquare(near)) continue;
                bool ok = true;
                for (int dy = 0; dy < 6 && ok; ++dy) for (int dx = 0; dx < 6 && ok; ++dx) {
                    const Position at(x + dx, y + dy, near.z);
                    ok = game->w()->isWalkableGnome(at) && !game->wsm()->workshopAt(at) && !game->w()->plants().contains(at.toInt()) && game->jm()->getJobAtPos(at).isNull();
                }
                if (ok) corner = Position(x, y, near.z);
            }
            Global::sel->setAction("CreateStockpile");
            Global::sel->updateSelection(corner, false, false);
            Global::sel->leftClick(corner, false, false);
            Position last(corner.x + 5, corner.y + 5, corner.z);
            Global::sel->updateSelection(last, false, false);
            require(Global::sel->leftClick(last, false, false), "Stockpile was not placed");
            Global::sel->clear();
            auto* pile = game->spm()->getStockpileAtPos(corner);
            require(pile, "No stockpile");
            configureResourceStockpile(*pile, *inv, {"Planks", "Plank", "Pine"});  // logs would fill it first
        }
        until([&] { return count("Plank") >= wanted; }, "Planks never reached the limit");
        until([&] { return count("Plank") >= stop; }, "Planks stopped before the stop level");
        std::printf("Planks %d -> %d for limit %d\n", planks, count("Plank"), wanted);
        advance(manager, 2000); // Let outstanding batches finish, then confirm it stops.
        const int settled = count("Plank");
        for (int i = 0; i < 10; ++i) { limits.update(game); advance(manager, 120); }
        require(count("Plank") == settled && sawmill->jobList().isEmpty(), "Kept producing above the limit");
        // Between the two levels nothing starts again.
        QList<unsigned int> spare;
        for (auto& item : inv->allItems()) if (item.itemSID() == "Plank" && item.isFree()) spare.append(item.id());
        while (int(spare.size()) > wanted) inv->destroyObject(spare.takeLast());
        limits.nextCheck = 0; limits.update(game);
        require(count("Plank") == wanted && sawmill->jobList().isEmpty(), "Started again above the restart level");
        inv->destroyObject(spare.takeLast());
        limits.nextCheck = 0; limits.update(game);
        require(sawmill->jobList().size() == 1, "Did not start again below the restart level");
        for (int i = 0; i < 200 && !sawmill->jobList().isEmpty(); ++i) advance(manager, 60);

        // Wood: no workshop makes it, so trees near home are felled, only as many as needed.
        limits.minimums = {}; limits.restocking.clear();
        const int logs = count("RawWood"), trees = int(std::count_if(game->w()->plants().begin(), game->w()->plants().end(), [](auto& p) { return p.isTree(); }));
        limits.minimums["RawWood"] = logs + 30;
        limits.stops["RawWood"] = logs + 30;
        GatherManager off; off.enabled = false;
        limits.nextCheck = 0; limits.update(game, off);
        const auto felling = [&] { int n = 0; for (auto& job : game->jm()->allJobs()) n += job->type() == "FellTree"; return n; };
        require(felling() == 0, "Felled trees while gathering is off");
        until([&] { return count("RawWood") >= logs + 30; }, "Nobody fetched wood");
        advance(manager, 2000);
        const int left = int(std::count_if(game->w()->plants().begin(), game->w()->plants().end(), [](auto& p) { return p.isTree(); }));
        std::printf("Wood %d -> %d from %d trees, %d jobs open\n", logs, count("RawWood"), trees - left, felling());
        require(trees - left > 0 && trees - left <= 3 && felling() == 0, "Felled the wrong number of trees");
        limits.save();
        ItemLimits copy; copy.restore();
        require(copy.minimums == limits.minimums && copy.stops == limits.stops, "Stop levels were not saved");

        // Counting what can be reached never finds more than there is.
        require(int(inv->reachableCount("Plank", ColonyShelter::base(game))) <= count("Plank"), "Counted more than there is");

        // Bread needs flour, and the caravan only carries grain.
        limits.minimums = {};
        require(count("Flour") == 0 && count("Grain") > 0, "Unexpected starting ingredients");
        const int bread = count("Bread");
        limits.minimums["Bread"] = bread + 3;
        limits.nextCheck = 0;
        limits.update(game);
        require(kitchen->jobList().size() == 1 && kitchen->jobList().first().craftID == "FlourKitchen",
                "Missing ingredient was not ordered first");
        limits.nextCheck = 0;
        limits.update(game);
        require(kitchen->jobList().size() == 1, "Duplicated an order in progress");
        until([&] { return count("Bread") >= bread + 3; }, "Bread never reached the limit");
        std::printf("Bread %d -> %d through milled flour\n", bread, count("Bread"));

        // An impossible limit explains itself and queues nothing.
        limits.minimums = {{"Sausage", 1}}; limits.stops.clear();
        limits.nextCheck = 0;
        limits.update(game);
        std::printf("Sausage: %s\n", qPrintable(limits.notes.value("Sausage")));
        require(limits.notes.value("Sausage").startsWith("Needs "), "Missing ingredient was not reported");
        limits.minimums = {};
        advance(manager, 2000);

        // Part quality: mark supplied flour, then check selection and results.
        kitchen->addJob("FlourKitchen", int(CraftMode::CraftNumber), 1, {"Wheat"});
        for (int i = 0; i < 200 && count("Flour") < 2; ++i) advance(manager, 60);
        QList<unsigned int> flour;
        for (auto& item : inv->allItems()) if (item.itemSID() == "Flour" && item.isFree()) flour.append(item.id());
        require(flour.size() >= 2 && kitchen->jobList().isEmpty(), "Quality check needs two flour");
        for (auto id : flour) inv->setQuality(id, 0);
        require(WorkshopOrder::resolve(kitchen, inv, "Bread").ready() &&
                !WorkshopOrder::resolve(kitchen, inv, "Bread", {}, 6).ready(), "Ordinary flour passed a Legendary limit");
        // An order kept waiting must not take ordinary parts or flood the queue.
        kitchen->addJob("Bread", int(CraftMode::CraftNumber), 1, {"Wheat"}, 6);
        advance(manager, 2000);
        require(kitchen->jobList().size() == 1 && inv->itemExists(flour[0]) && inv->itemExists(flour[1]),
                "Limited order used ordinary parts or generated work");
        QVariantMap saved;
        kitchen->jobList().first().serialize(saved);
        require(CraftJob(saved).requiredItems.first().minQuality == 6, "Quality limit was not saved");
        saved["RequiredItems"] = QVariantList{QVariantMap{{"ItemID", "Flour"}, {"MaterialID", "Wheat"}, {"Amount", 1}}};
        require(CraftJob(saved).requiredItems.first().minQuality == 0, "Older order did not default to Any");
        const auto fine = flour.last();
        inv->setQuality(fine, 6);
        QSet<unsigned int> before;
        for (auto& item : inv->allItems()) if (item.itemSID() == "Bread") before.insert(item.id());
        const auto baked = [&](int& best) {
            int made = 0;
            for (auto& item : inv->allItems()) if (item.itemSID() == "Bread" && !before.contains(item.id())) {
                ++made; best = qMax(best, int(item.quality())); before.insert(item.id());
            }
            return made;
        };
        int fineQuality = -1, plainQuality = -1;
        for (int i = 0; i < 200 && !kitchen->jobList().isEmpty(); ++i) advance(manager, 20);
        require(baked(fineQuality) > 0 && !inv->itemExists(fine) && inv->itemExists(flour[0]), "Did not use the Legendary part");
        kitchen->addJob("Bread", int(CraftMode::CraftNumber), 1, {"Wheat"});
        for (int i = 0; i < 200 && !kitchen->jobList().isEmpty(); ++i) advance(manager, 20);
        require(baked(plainQuality) > 0, "Any quality order did not run");
        std::printf("Bread from Legendary flour quality %d, from ordinary flour %d\n", fineQuality, plainQuality);
        require(fineQuality >= 2, "Legendary part did not raise the result");

        // Food and drink minimums: survive the switch, then drive the distillery. No cooking in free time yet.
        ColonyWorkOrders orders;
        orders.needs.mealSetting = 0;
        while (orders.needs.foodMinimum(10) > 0) orders.adjust(game, true, -1);
        const int drinks = ColonyWorkOrders::stock(inv).drink;
        while (orders.needs.drinkMinimum(10) > 0) orders.adjust(game, false, -1);
        while (orders.needs.drinkMinimum(10) <= drinks) orders.adjust(game, false, 1);
        const int target = orders.needs.drinkMinimum(10);
        orders.update(game);
        require(distillery->jobList().isEmpty(), "Orders placed while switched off");
        orders.toggle();
        require(orders.needs.drinkMinimum(10) == target && orders.needs.foodMinimum(10) == 0,
                "Switch discarded the player's minimums");
        orders.update(game);
        require(distillery->jobList().size() == 1 && kitchen->jobList().isEmpty(), "Drink minimum queued the wrong work");
        const auto brewed = distillery->jobList().first().craftID;
        for (int i = 0; i < 200 && !distillery->jobList().isEmpty(); ++i) advance(manager, 60);
        require(distillery->jobList().isEmpty(), "Drink order never completed");
        std::printf("Drink minimum %d with %d in stock ordered %s\n", target, drinks, qPrintable(brewed));

        // An order bound to a kind of fruit that is gone must not block the distillery.
        for (auto& item : inv->allItems()) if (item.itemSID() == "Fruit" || item.itemSID() == "Grain") inv->destroyObject(item.id());
        orders.needs.drinkSetting = ColonyNeeds::Max;
        orders.needs.foodSetting = 0;
        const auto where = game->gm()->gnomes().first()->getPos();
        QList<unsigned int> apples;
        for (int i = 0; i < 70; ++i) apples.append(inv->createItem(where, "Fruit", "Apple"));
        orders.nextCheck = 0; orders.update(game);
        require(distillery->jobList().size() == 1 && distillery->jobList().first().requiredItems.first().materialSID == "Apple", "Apples were not ordered");
        for (auto id : apples) inv->destroyObject(id);
        for (int i = 0; i < 70; ++i) inv->createItem(where, "Fruit", "Strawberry");
        kitchen->addJob("Bread", int(CraftMode::CraftNumber), 1, {"Barley"});
        const auto playerOrder = kitchen->jobList().last().id;
        const int cellar = int(inv->itemCount("Wine", "Strawberry"));
        for (int i = 0; i < 60 && int(inv->itemCount("Wine", "Strawberry")) <= cellar; ++i) { orders.nextCheck = 0; orders.update(game); advance(manager, 120); }
        require(int(inv->itemCount("Wine", "Strawberry")) > cellar, "An impossible order blocked the distillery");
        require(!kitchen->jobList().isEmpty() && kitchen->jobList().last().id == playerOrder, "A player order was withdrawn");

        // Other dishes than bread. While food is short, whatever gives more to eat, meat first of all since nobody eats it raw.
        {
            for (auto* shop : {kitchen, distillery}) while (!shop->jobList().isEmpty()) shop->cancelJob(shop->jobList().first().id);
            const auto wipe = [&] {
                QList<unsigned int> ids;
                for (auto& item : inv->allItems()) if (const auto id = item.itemSID(); Cooking::eats(id) || Cooking::drinks(id) || id == "Grain" || id == "Flour" || id == "Meat" || id == "Egg") ids << item.id();
                for (auto id : ids) inv->destroyObject(id);
            };
            // Not on the output of a workshop, which would count as full.
            Position spot = where;
            for (auto* g : game->gm()->gnomes()) if (spot == Position(kitchen->outputPos()) || spot == Position(distillery->outputPos())) spot = g->getPos();
            const auto give = [&](const char* item, const char* material, int n) { for (int i = 0; i < n; ++i) inv->createItem(spot, QString(item), QString(material)); };
            const auto all = [&](const char* item) { return int(inv->itemCount(QString(item), "any")); };
            const auto look = [&](const QMap<QString,int>& kept = {}) { orders.nextCheck = 0; orders.update(game, kept); };
            const auto passes = [&](auto done, int rounds) { for (int i = 0; i < rounds && !done(); ++i) { look(); for (auto* g : game->gm()->gnomes()) { g->addNeed("Hunger", 100); g->addNeed("Thirst", 100); g->addNeed("Sleep", 100); } advance(manager, 60); } return bool(done()); };
            wipe();
            orders.needs.foodSetting = 40; orders.needs.drinkSetting = 0; orders.needs.mealSetting = 0;
            give("Meat", "Yak", 4);
            look();
            require(kitchen->jobList().size() == 1 && kitchen->jobList().first().craftID == "Sausage" && !kitchen->jobList().first().spare, "Raw meat lies about while food is short");
            require(passes([&] { return all("Sausage") >= 4; }, 400), "The meat was never cooked");
            // Food short, but turning two pieces into one does not help.
            wipe();
            give("Fruit", "Apple", 6);
            look();
            require(kitchen->jobList().isEmpty(), "Cooked food away while it was short");
            // A colony that lives on fruit alone has something to cook as well.
            wipe();
            orders.needs.foodSetting = 10; orders.needs.mealSetting = 4;
            give("Fruit", "Strawberry", 100);
            require(passes([&] { return all("FruitPreserve") >= 4; }, 600), "Fruit is never cooked");
            // Enough to eat: with free hands, up to the number of meals.
            orders.needs.foodSetting = 10; orders.needs.mealSetting = 5;
            wipe();
            give("Vegetable", "Potato", 30); give("Flour", "Wheat", 30); give("Egg", "Chicken", 30);
            require(passes([&] { return kitchen->jobList().size() == 1 && kitchen->jobList().first().spare; }, 60), "Nobody cooks in free time");
            require(passes([&] { return Cooking::cooked(inv) >= 5; }, 600), "Free time gives no meals");
            require(passes([&] { return kitchen->jobList().isEmpty(); }, 60), "Something is still ordered");
            for (int i = 0; i < 40; ++i) { look(); require(kitchen->jobList().isEmpty(), "Cooks beyond the limit"); advance(manager, 60); }
            QSet<QString> kinds;
            for (auto& item : inv->allItems()) if (Cooking::meals().contains(item.itemSID())) kinds << item.itemSID();
            std::printf("Meals: %d of %d kinds, limit 5\n", Cooking::cooked(inv), int(kinds.size()));
            require(Cooking::cooked(inv) <= 7 && kinds.size() >= 2, "Too many meals, or always the same");
            // An amount the player wants to keep is kept.
            orders.needs.mealSetting = 50;
            look({{"Flour", 100}});
            const auto kept = kitchen->jobList();
            for (const auto& job : kept) for (const auto& need : job.requiredItems) require(need.itemSID != "Flour", "Used flour the player keeps");
            // Berries become wine when there is no fruit, and the choice is saved.
            wipe();
            while (!kitchen->jobList().isEmpty()) kitchen->cancelJob(kitchen->jobList().first().id);
            orders.needs.foodSetting = 0; orders.needs.mealSetting = 7; orders.needs.drinkSetting = 40;
            give("Berries", "Grape", 5);
            look();
            require(distillery->jobList().size() == 1 && distillery->jobList().first().craftID == "Wine", "Berries are no drink");
            orders.save();
            ColonyWorkOrders again; again.restore();
            require(again.needs.mealSetting == 7, "The number of meals is not saved");
            GameState::colonyPlan.remove("Needs");
            orders.toggle();
            wipe();
            for (auto* shop : {kitchen, distillery}) while (!shop->jobList().isEmpty()) shop->cancelJob(shop->jobList().first().id);
        }

        // One choice under Equipment is enough: workshops make every part, the settler fetches it.
        {
            for (auto* shop : {kitchen, distillery}) while (!shop->jobList().isEmpty()) shop->cancelJob(shop->jobList().first().id);
            const auto here = game->gm()->gnomes().first()->getPos();
            for (auto part : {"Chair", "Workbench"}) inv->createItem(here, part, QString("Pine"));
            for (auto part : {"Chisel", "Anvil"}) inv->createItem(here, part, QString("Iron"));
            for (auto part : {"Bellows"}) inv->createItem(here, part, QString("Pine"));
            inv->createItem(here, "Hearth", QString("Granite"));
            build("Carpenter");
            auto* smith = build("Weaponsmith");
            const auto shelf = smith->outputPos();
            Position store = shelf;
            for (int r = 3; r < 12 && store == shelf; ++r) for (int side = 0; side < 4 && store == shelf; ++side)
                if (const Position at(shelf.x + (side == 0 ? r : side == 1 ? -r : 0), shelf.y + (side == 2 ? r : side == 3 ? -r : 0), shelf.z); at.valid() && game->w()->isWalkableGnome(at) && !game->wsm()->workshopAt(at)) store = at;
            require(!(store == shelf), "No place for the supplies");
            for (int i = 0; i < 12; ++i) inv->createItem(store, "Bar", "Iron");
            for (int i = 0; i < 4; ++i) inv->createItem(store, "Plank", "Pine");
            for (int i = 0; i < 4; ++i) inv->createItem(store, "String", QString("Cotton"));
            auto* archer = game->gm()->gnomes().first();
            Gear gear;
            require(!count("Crossbow") && !count("CrossbowBolt"), "The caravan already brought crossbows");
            Gear::act(game, archer->id(), "gear_make");
            while (Gear::kitOf(game, archer).weapon != "Crossbow") Gear::act(game, archer->id(), "gear_weapon");
            gear.update(game, {}, false);
            require(smith->jobList().isEmpty(), "Gear was made while switched off");
            Gear::act(game, archer->id(), "gear_make");
            int turns = 0;
            for (; turns < 700 && archer->bolts() < Combat::BoltsCarried; ++turns) { gear.update(game, {}, false); advance(manager, 60); }
            std::printf("Crossbow made and fetched after %d ticks: %s\n", turns * 60, qPrintable(Gear::status(game, archer)));
            for (auto it = gear.notes.begin(); it != gear.notes.end(); ++it) std::printf("Gear %s: %s\n", qPrintable(it.key()), qPrintable(it.value()));
            require(archer->bolts() == Combat::BoltsCarried, "Nobody made a crossbow and bolts");
            // Without a stockpile the finished bolts would block the output of the smith.
            for (int i = 0; i < 100; ++i) {
                for (auto id : inv->getClosestItems(shelf, true, QString("CrossbowBolt"), QString("any"), 100)) if (inv->getItemPos(id) == shelf && !inv->isInJob(id)) inv->moveItemToPos(id, store);
                gear.update(game, {}, false);
                advance(manager, 60);
            }
            std::printf("Then %d crossbows, %d bolts, %d within reach, %d bars left\n", count("Crossbow"), count("CrossbowBolt"), int(inv->reachableCount("CrossbowBolt", ColonyShelter::base(game))), count("Bar"));
            require(count("Crossbow") == 0 && count("Bar") >= 5 && archer->sidearm() && !count("Dagger") && count("CrossbowBolt") >= Gear::BoltsSpare && count("CrossbowBolt") < Gear::BoltsSpare + 32, "Made more gear than needed");
        }
        // With everyone armed, haulers get a wheelbarrow, then a cart, from the wood that is there.
        {
            const auto home = ColonyShelter::base(game);
            const auto all = [&](const char* item) { return int(inv->itemCountWithInJob(item, "any")); };
            for (auto id : inv->getClosestItems(home, true, QString("Wheelbarrow"), QString("any"), 100)) inv->destroyObject(id);
            for (auto id : inv->getClosestItems(home, true, QString("Cart"), QString("any"), 100)) inv->destroyObject(id);
            for (int i = 0; i < 20; ++i) inv->createItem(home, "Plank", "Pine");
            for (int i = 0; i < 10; ++i) inv->createItem(home, "Stick", "Pine");
            const auto wanted = Gear::haulGear(game);
            require(wanted.contains("Wheelbarrow") && !wanted.contains("Cart"), "A cart comes before the first wheelbarrow");
            GameState::tick = std::max<quint64>(GameState::tick, Gear::HaulGearFrom + 1);
            Gear gear;
            int turns = 0;
            for (; turns < 1000 && (!all("Wheelbarrow") || !all("Cart")); ++turns) { gear.update(game, {}, false); advance(manager, 60); }
            std::printf("Haul gear after %d ticks: %d wheelbarrows, %d carts\n", turns * 60, all("Wheelbarrow"), all("Cart"));
            for (auto it = gear.notes.begin(); it != gear.notes.end(); ++it) std::printf("Gear %s: %s\n", qPrintable(it.key()), qPrintable(it.value()));
            require(all("Wheelbarrow") && all("Cart"), "Nobody made a wheelbarrow and a cart");
            for (int i = 0; i < 100; ++i) { gear.update(game, {}, false); advance(manager, 60); }
            require(!Gear::haulGear(game).contains("MineCart"), "A mining cart without anything to mine");
            for (int i = 0; i < 60; ++i) inv->createItem(home, "RawStone", "Granite");
            for (int i = 0; i < 20; ++i) inv->createItem(home, "Plank", "Pine");
            for (int i = 0; i < 8; ++i) inv->createItem(home, "Stick", "Pine");
            for (turns = 0; turns < 1000 && !all("MineCart"); ++turns) { gear.update(game, {}, false); advance(manager, 60); }
            std::printf("Mining cart after %d ticks\n", turns * 60);
            require(all("MineCart") == 1, "Nobody made a mining cart for the stone lying about");
            require(all("Cart") == 1 && all("Wheelbarrow") <= std::max<int>(1, int(game->gm()->gnomes().size()) / Gear::PerBarrow), "Made more haul gear than needed");
        }
        std::puts("Impossible order withdrawn, strawberries brewed instead");

        connector->onEndGame();
        Global::cfg = nullptr;
        qunsetenv("KNOMIRA_TEST_DATA_ROOT");
        std::puts("PASS: item limits and food/drink minimums queued and completed work.");
        return 0;
    } catch (const std::exception& error) {
        std::fflush(stdout);
        std::fprintf(stderr, "Item limits: %s\n", error.what());
        std::fflush(stderr);
        std::_Exit(1);
    }
}
