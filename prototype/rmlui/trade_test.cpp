// Merchants, the trade screen, and goods made for the market in free time.
#include <QPointer>
#include "embark_world.h"
#include "colony_alerts.h"
#include "resource_board.h"
#include "../../src/base/config.h"
#include "../../src/base/io.h"
#include "../../src/base/io_data_root.h"
#include "../../src/base/util.h"
#include "../../src/game/legends.h"
#include "../../src/game/overworld.h"
#include "../../src/game/gamemanager.h"
#include "../../src/game/gnome.h"
#include "../../src/game/gnomemanager.h"
#include "../../src/game/itemhistory.h"
#include "../../src/game/newgamesettings.h"
#include "../../src/game/gnometrader.h"
#include "../../src/game/plant.h"
#include "../../src/game/stockpile.h"
#include "../../src/game/stockpilemanager.h"
#include "../../src/game/trade.h"
#include "../../src/game/world.h"
#include "../../src/gui/eventconnector.h"

#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QTimer>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>

#ifndef KNOMIRA_ISOLATED_TEST_DATA_ROOT
#error Trade test requires the isolated data root
#endif

static void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}
static void require(bool condition, const std::string& message) { require(condition, message.c_str()); }

static void advance(GameManager& manager, int ticks) {
    auto* game = manager.game();
    require(game, "No active game");
    manager.setPaused(false);
    for (auto* timer : game->findChildren<QTimer*>(QString(), Qt::FindDirectChildrenOnly)) timer->stop();
    for (int i = 0; i < ticks; ++i) game->loop();
    manager.setPaused(true);
}

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    qputenv("ALSOFT_DRIVERS", "null");
    QApplication app(argc, argv);
    const QString content = qEnvironmentVariable("KNOMIRA_TEST_CONTENT_DIR");
    if (qEnvironmentVariableIntValue("KNOMIRA_RUN_TRADE") != 1 || content.isEmpty()) {
        qInfo("SKIP: set KNOMIRA_RUN_TRADE=1 and authorized KNOMIRA_TEST_CONTENT_DIR");
        return 77;
    }
    try {
        require(QDir::isAbsolutePath(content) && QFileInfo::exists(content + "/tilesheet/default.png"), "Invalid authorized content directory");
        QTemporaryDir root;
        require(root.isValid(), "Could not allocate temporary root");
        QFile marker(root.filePath(".knomira-isolated-test-root"));
        require(marker.open(QIODevice::WriteOnly) && marker.write("trade\n") > 0, "Could not mark temporary root");
        marker.close();
        const QString canonical = QDir(root.path()).canonicalPath();
        qputenv("KNOMIRA_TEST_DATA_ROOT", canonical.toLocal8Bit());
        require(Knomira::DataPaths::validateIsolatedTestRoot(canonical) == canonical && IO::getDataFolder() == canonical, "Unsafe data root");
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
        QObject::connect(connector, &EventConnector::signalHeartbeat, connector, &EventConnector::onHeartbeatResponse);
        configureEmbarkWorld(Global::newGameSettings, 4);
        Global::newGameSettings->setSeed("120531");
        Global::newGameSettings->setPeaceful(true);
        std::srand(120531);
        connector->onStartNewGame();
        auto* game = manager.game();
        require(game && game->gm()->gnomes().size() == 4, "Could not start test colony");
        const Position home = game->gm()->gnomes().first()->getPos();
        auto* world = game->w();
        auto* inv = game->inv();
        const auto run = [&](int ticks) {
            for (int i = 0; i < ticks; i += 50) {
                for (auto* gnome : manager.game()->gm()->gnomes()) for (auto need : {"Hunger", "Thirst", "Sleep"}) gnome->addNeed(need, 100);
                advance(manager, 50);
            }
        };
        const auto until = [&](auto done, int most) { int waited = 0; for (; waited < most && !done(); waited += 50) run(50); return done(); };
        const auto shop = [&](const QString& type) -> Workshop* {
            for (int r = 4; r < 40; ++r) for (int dy = -r; dy <= r; ++dy) for (int dx = -r; dx <= r; ++dx) {
                if (qMax(abs(dx), abs(dy)) != r) continue;
                Position at(home.x + dx, home.y + dy, home.z);
                bool flat = at.x > 6 && at.y > 6 && at.x < Global::dimX - 8 && at.y < Global::dimY - 8;
                for (int y = -2; y < 4 && flat; ++y) for (int x = -2; x < 4 && flat; ++x) {
                    Position tile(at.x + x, at.y + y, at.z);
                    flat = world->isWalkableGnome(tile) && !game->wsm()->workshopAt(tile) && !game->spm()->getStockpileAtPos(tile);
                }
                if (flat) return game->wsm()->addWorkshop(type, at, 0);
            }
            return nullptr;
        };
        ItemLimits limits;
        GatherManager gathering;
        MineManager mines;
        gathering.mines = &mines;
        ResourceBoard screen;
        screen.act(game, limits, "foot", "list_trade", 1);
        require(screen.list == ResourceBoard::Trading && TradeBoard::status(game).startsWith("No market stall") && !game->trade()->arrive(), "A merchant without a stall");

        // A pile with things to sell.
        QList<QPair<Position, bool>> field;
        for (int y = 0; y < 6; ++y) for (int x = 0; x < 6; ++x) if (const Position at(home.x - 3 + x, home.y - 3 + y, home.z); world->isWalkableGnome(at)) field << qMakePair(at, true);
        game->spm()->addStockpile(field.first().first, field);
        auto* pile = game->spm()->getStockpileAtPos(field.first().first);
        require(pile, "No stockpile");
        for (const auto& item : {QString("Statuette"), QString("Statue")}) { const auto row = DB::selectRow("Items", item); pile->setCheckState(true, row.value("Category").toString(), row.value("ItemGroup").toString(), item, "Pine"); }
        QList<unsigned int> made;
        for (int i = 0; i < 8; ++i) { const auto id = inv->createItem(home, "Statuette", "Pine"); inv->setQuality(id, 2); made << id; }
        for (int i = 0; i < 2; ++i) { const auto id = inv->createItem(home, "Statue", "Pine"); inv->setQuality(id, 4); made << id; }
        require(until([&] { for (auto id : made) if (!inv->isInStockpile(id)) return false; return true; }, 20000), "Nobody brought the goods to the pile");

        auto* stall = shop("MarketStall");
        require(stall, "No room for a stall");
        auto* trade = game->trade();
        run(200);
        require(trade->nextVisit() > GameState::tick && TradeBoard::status(game).contains("A caravan from"), "No visit is planned");
        require(trade->arrive("SeedTrader") && !trade->arrive(), "The merchant does not come, or two do");
        require(!trade->merchant() && !trade->sell("Statuette", "Pine", 2, 1), "Traded with someone who is not there yet");
        ColonyAlerts alerts;
        FarmManager fields;
        alerts.update(game, fields);
        require(until([&] { return trade->merchant(); }, 14400), "He never reached the stall");
        GameState::tick += 0;
        auto* merchant = trade->merchant();
        run(50);
        require(!alerts.update(game, fields) && !alerts.list.isEmpty() && alerts.list.first().text.contains("market stall"), "Nobody tells about the merchant, or it stops the game");
        std::printf("%s\n%s\n", qPrintable(alerts.list.first().text), qPrintable(TradeBoard::status(game)));

        // The list, and selling.
        const auto goods = trade->goods();
        require(!goods.isEmpty() && goods.first().trade, "What is made for sale does not come first");
        for (const auto& row : screen.rows(game, limits, 80, 80)) {
            int width = 0;
            for (const auto& cell : row.cells) width += cell.width;
            require(width <= SquadRows::Units, "A row is too wide");
        }
        const int purse = trade->purse();
        const auto one = [&](const char* item, int quality) { for (const auto& good : trade->goods()) if (good.item == item && good.quality == quality) return good; return Trade::Good(); };
        require(one("Statuette", 2).count == 8 && one("Statuette", 2).value == 25 && one("Statue", 4).value == 150, "Wrong value");
        std::printf("%s\n", qPrintable(screen.act(game, limits, "sell:Statuette|Pine|2", "sell_1", 1)));
        require(trade->credit() == 25 && trade->purse() == purse - 25 && one("Statuette", 2).count == 7, "Sold wrong");
        limits.minimums["Statuette"] = 5;
        limits.stops["Statuette"] = 5;
        std::printf("%s\n", qPrintable(screen.act(game, limits, "sell:Statuette|Pine|2", "sell_all", 1)));
        require(one("Statuette", 2).count == 5 && trade->credit() == 75, "The target was sold too");

        // Buying.
        int ware = -1;
        for (int i = 0; i < merchant->inventory().size(); ++i) if (merchant->inventory().at(i).amount >= 3 && trade->price(i) <= 25) ware = i;
        require(ware >= 0, "He has nothing");
        const auto wanted = merchant->inventory().at(ware);
        const int price = trade->price(ware), before = int(inv->itemCount(wanted.itemSID, wanted.materialSID));
        std::printf("%s\n", qPrintable(screen.act(game, limits, "ware:" + std::to_string(ware), "buy_all", 1)));
        const int got = int(inv->itemCount(wanted.itemSID, wanted.materialSID)) - before;
        require(got == qMin(wanted.amount, 75 / price) && trade->credit() == 75 - got * price && merchant->inventory().at(ware).amount == wanted.amount - got, "Bought wrong");
        if (trade->credit() < price) require(screen.act(game, limits, "ware:" + std::to_string(ware), "buy_1", 1).contains("costs") && int(inv->itemCount(wanted.itemSID, wanted.materialSID)) == before + got, "Bought without credit");
        // Every ware costs more than he pays for it himself.
        for (const auto& type : DB::ids("Traders")) for (const auto& row : DB::selectRows("Traders_Items", type))
            if (row.value("Type").toString() != "Animal") {
                merchant->inventory().append(TraderItem{"", row.value("Item").toString(), row.value("Material").toString(), "", 0, row.value("Value_").toInt(), 1, 0});
                const auto& last = merchant->inventory().last();
                require(trade->price(int(merchant->inventory().size()) - 1) > int(inv->getTradeValue(last.itemSID, last.materialSID, 2)), "Goods can be sold back at a profit");
                merchant->inventory().removeLast();
            }

        // Saved and loaded while he is here.
        limits.minimums.clear(); limits.stops.clear();
        screen.act(game, limits, "trade", "trade_sells", 1);
        const int credit = trade->credit(), rest = trade->purse(), kinds = int(merchant->inventory().size());
        const auto next = trade->nextVisit();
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
        trade = game->trade(); inv = game->inv(); world = game->w();
        require(trade->credit() == credit && trade->purse() == rest && trade->nextVisit() == next && trade->visitor() && trade->visitor()->inventory().size() == kinds, "The accounts are not saved");
        screen = {};
        screen.restore();
        require(screen.trade.sells && screen.trade.crafts.active, "The choices are not saved");
        run(200);
        require(trade->merchant(), "He is not at the stall after loading");

        // Selling by itself: all that is made for sale, once for each merchant.
        std::printf("%s\n", qPrintable(screen.trade.update(game, limits, gathering, false)));
        require(trade->credit() == credit + 5 * 25 + 2 * 150 && screen.trade.update(game, limits, gathering, false).isEmpty(), "The trade goods were not sold");

        // He leaves, the stall is free, and the next one comes by himself.
        trade->visitor()->setLeavesOn(GameState::tick);
        require(until([&] { return !trade->visitor(); }, 14400), "He never leaves");
        require(!trade->stall()->assignedGnome(), "The stall is still taken");
        auto plan = trade->serialize();
        plan["Next"] = GameState::tick + 100;
        GameState::trade = plan;
        trade->init();
        run(400);
        require(trade->visitor() && trade->nextVisit() > GameState::tick + 5 * 14400, "Nobody comes on the day");
        // The stall is taken down under his nose.
        require(until([&] { return trade->merchant(); }, 14400), "The second one never arrives");
        const auto counter = trade->stall()->id();
        game->wsm()->workshop(counter)->destroy();
        game->wsm()->deleteWorkshop(counter);
        run(600);
        require(!trade->merchant() && !trade->stall(), "Trading without a stall");
        require(until([&] { return !trade->visitor(); }, 14400), "He is stuck without a stall");

        // Free settlers make goods for the market from what is left over.
        auto* carver = shop("Woodcarver");
        require(carver, "No room for a workshop");
        const auto planks = [&] { return int(inv->itemCount("Plank", "any")); };
        for (int i = 0; i < 46; ++i) inv->createItem(home, "Plank", "Pine");
        run(200);
        auto& crafts = screen.trade.crafts;
        const int start = planks(), sold = Handicraft::unsold(game);
        int lowest = start;
        bool spare = false;
        for (int i = 0; i < 400 && planks() >= Handicraft::reserve(limits, "Plank") + 1; ++i) {
            crafts.update(game, limits, gathering, false);
            for (const auto& job : carver->jobList()) spare |= job.spare;
            if (const auto job = carver->currentJob()) require(job->priority() == Job::Spare, "Work for the market goes before other work");
            run(50);
            lowest = qMin(lowest, planks());
        }
        std::printf("Free time: %d planks became %d, %d pieces for the market\n", start, lowest, Handicraft::unsold(game) - sold);
        require(spare && Handicraft::unsold(game) > sold + 2 && lowest >= Handicraft::reserve(limits, "Plank"), "Nothing was made, or too much was used");

        require(until([&] { const auto all = trade->goods(); return std::any_of(all.begin(), all.end(), [](const Trade::Good& good) { return good.trade; }); }, 3000), "Goods on the bench cannot be sold");

        // Any other work goes first, and a real order pushes it aside.
        for (int i = 0; i < 20; ++i) inv->createItem(home, "Plank", "Pine");
        run(100);
        crafts.nextLook = 0;
        require(until([&] { crafts.nextLook = 0; crafts.update(game, limits, gathering, false); return !carver->jobList().isEmpty(); }, 2000), "No new order");
        const auto own = WorkshopOrder::queue(carver, inv, "PuzzleBox", {}, false);
        require(own == WorkshopOrder::Result::Queued, "Could not order a box");
        crafts.spareOrders.clear(game, false, [](const QString&) { return true; });
        // Only a piece somebody is already at may still be there.
        for (const auto& job : QList<CraftJob>(carver->jobList())) {
            const auto work = carver->currentJob();
            require(!job.spare || (work && work->isWorked() && work->craftJobID() == job.id), "The order for the market stays in the way");
        }
        crafts.active = false;
        require(until([&] { return carver->jobList().isEmpty(); }, 6000), "The box was never made");
        run(600);
        crafts.nextLook = 0;
        crafts.update(game, limits, gathering, false);
        require(carver->jobList().isEmpty(), "Switched off, but still ordering");

        // Free settlers fetch logs, but the forest keeps its trees.
        crafts.active = true;
        crafts.gather(game, limits, gathering, 5);
        require(!crafts.standing, "Without a dorm there is no place to count trees from");
        QList<QPair<Position, bool>> floor;
        for (int y = -1; y <= 1; ++y) for (int x = -1; x <= 1; ++x) if (const Position at(home.x + x, home.y + y, home.z); world->isWalkableGnome(at)) floor.append({at, true});
        require(!floor.isEmpty(), "No floor for a dorm");
        game->rm()->addRoom(floor.first().first, floor, RoomType::Dorm);
        const auto base = ColonyShelter::base(game);
        for (int planted = 0, r = 6; r < 25 && planted < 14; ++r) for (int i = 0; i < 8 * r && planted < 14; i += 3) {
            const int side = i / (2 * r), along = i % (2 * r) - r;
            Position at(base.x + (side == 0 ? along : side == 1 ? r : side == 2 ? -along : -r), base.y + (side == 0 ? -r : side == 1 ? along : side == 2 ? r : -along), base.z);
            if (at.x < 3 || at.y < 3 || at.x > Global::dimX - 4 || at.y > Global::dimY - 4 || !world->isWalkableGnome(at) || world->plants().contains(at.toInt()) || game->wsm()->workshopAt(at) || game->spm()->getStockpileAtPos(at)) continue;
            world->plantTree(at, "PineTree", true);
            ++planted;
        }
        const int forest = GatherManager::forest(game);
        require(forest >= 10, "No forest for the test");
        for (auto id : inv->getClosestItems(base, true, QString("RawWood"), QString("any"), 1000)) inv->destroyObject(id);
        const auto marked = [&](const char* type, int priority) { int count = 0; for (const auto& job : game->jm()->allJobs()) count += job->type() == type && job->priority() == priority; return count; };
        crafts.trees = forest;
        crafts.nextLook = 0;
        crafts.update(game, limits, gathering, false);
        require(!marked("FellTree", Job::Spare), "The last trees are felled");
        // No bench here saws logs, so nobody needs them.
        crafts.trees = forest - 4;
        crafts.gather(game, limits, gathering, 5);
        require(!marked("FellTree", Job::Spare), "Logs for nobody");
        auto* saw = shop("Sawmill");
        require(saw && Handicraft::useful(game, "RawWood"), "Logs are of no use with a sawmill");
        crafts.gather(game, limits, gathering, 5);
        const int first = marked("FellTree", Job::Spare);
        require(first > 0 && first <= 3, "Nobody is sent for logs, or everyone is");
        // Somebody needs wood after all: the same trees become ordinary work.
        QString why;
        gathering.gather(game, "RawWood", 200, false, why);
        require(!marked("FellTree", Job::Spare) && marked("FellTree", 0) >= first, "Wood that is needed waits for idle hands");
        QList<unsigned int> wrong;
        for (const auto& job : game->jm()->allJobs()) if (job->type() == "FellTree") wrong << job->id();
        for (auto id : wrong) game->jm()->deleteJob(id);
        crafts.gather(game, limits, gathering, 5);
        require(marked("FellTree", Job::Spare) > 0, "Nobody is sent again");
        Handicraft::recall(game);
        require(!marked("FellTree", Job::Spare), "Nobody is called back");
        for (int i = 0; i < 400 && GatherManager::forest(game) > crafts.trees; ++i) { crafts.update(game, limits, gathering, false); run(50); }
        for (int i = 0; i < 60; ++i) { crafts.update(game, limits, gathering, false); run(50); }
        std::printf("Forest: %d trees, %d to leave, %d left, %d logs\n", forest, crafts.trees, GatherManager::forest(game), int(inv->itemCount("RawWood", "any")));
        require(GatherManager::forest(game) == crafts.trees, "Too many trees felled, or too few");
        // A bench nobody can clear stops, and the screen says so.
        auto top = saw->outputPos();
        for (int i = 0; i < 20; ++i) inv->createItem(top, "Statue", "Oak");
        for (int i = 0; i < 40; ++i) inv->createItem(base, "RawWood", "Pine");
        for (auto id : inv->getClosestItems(base, true, QString("Plank"), QString("any"), 1000)) inv->destroyObject(id);
        crafts.nextLook = 0;
        crafts.update(game, limits, gathering, false);
        require(crafts.full.contains(saw->name()) && saw->jobList().isEmpty(), "A full bench is not reported");
        // The limits, as buttons.
        require(screen.act(game, limits, "trade", "trade_trees", 1).contains(QString::number(crafts.trees)) && crafts.trees == forest + 6, "The tree limit does not move");
        crafts.extra = Handicraft::MostExtra;
        require(screen.act(game, limits, "trade", "trade_extra", 1).startsWith("Nobody") && !crafts.extra, "Gathering cannot be switched off");
        Handicraft again;
        again.restore();
        require(!again.extra && again.trees == crafts.trees, "The limits are not saved");
        crafts.active = false;

        // A quarry works for them too, and goes back to ordinary work when stone is needed.
        {
            auto* carve = shop("Stonecarver");
            auto* cut = shop("Stonecutter");
            require(carve && cut && Handicraft::useful(game, "RawStone") && !Handicraft::useful(game, "RawSoil"), "Stone is of no use with a stonecarver");
        }

        // Every kind of goods a modifier can name exists, has a price above what he pays himself, and is counted as that kind.
        {
            for (const auto& trait : Trait::table()) for (const auto& good : Trait::words(trait.sells) + Trait::words(trait.needs)) require(!Trade::shelf(good).isEmpty(), "Nothing on the shelf for " + good.toStdString());
            for (const char* good : {"food", "drink", "seeds", "wood", "stone", "ore", "metal", "gems", "cloth", "leather", "weapons", "armor", "tools", "trinkets", "bones"}) for (const auto& row : Trade::shelf(good)) {
                const auto item = row.value("Item").toString(), material = row.value("Material").toString();
                require(Trade::goodOf(item) == good, (item + " is not " + good).toStdString());
                require(!DB::selectRow("Items", item).isEmpty() && !DB::selectRow("Materials", material).isEmpty() && !S::s("$ItemName_" + item).startsWith("$") && !S::s("$MaterialName_" + material).startsWith("$") && inv->getTradeValue(item, material, 2) > 0, ("Bad ware " + item + " " + material).toStdString());
                const auto id = inv->createItem(home, item, material);
                require(id && inv->itemSID(id) == item && inv->materialSID(id) == material, "A ware cannot be made");
                inv->destroyObject(id);
            }
            // A merchant from a town, one from a trade city, and one who passed through it.
            require(shop("MarketStall"), "No room for another stall");
            const auto& world = *game->overworld();
            const auto ways = world.journeys(world.homeX(), world.homeY());
            int visits = 0, mixed = 0, passed = 0;
            for (int t = 0; t < world.towns().size() && visits < 12; ++t) {
                const auto& town = world.towns()[t];
                if (town.ruined >= 0 || world.realms()[town.realm].foe) continue;
                if (visits > 8 && !world.isHub(t) && ways[t].hub < 0) continue;
                if (trade->visitor()) { trade->visitor()->setLeavesOn(GameState::tick); require(until([&] { return !trade->visitor(); }, 20000), "The last merchant does not leave"); }
                if (!trade->arriveFrom(t)) { run(600); require(trade->arriveFrom(t), "No merchant from " + town.name.toStdString()); }
                require(until([&] { return trade->merchant(); }, 20000), "The merchant of a town never arrives");
                ++visits;
                const auto market = world.market(t);
                const auto& stock = trade->merchant()->inventory();
                std::printf("%s\n   %s%s Purse %d, %d wares\n", qPrintable(trade->origin()), qPrintable(Trade::kindOf(*trade->merchant())), trade->via() >= 0 ? qPrintable(", by way of " + world.towns()[trade->via()].name + ".") : ".", trade->purse(), int(stock.size()));
                require(trade->town() == t && trade->via() == ways[t].hub && !stock.isEmpty(), "Wrong merchant");
                require(trade->needs() == market.needs, "He forgot what his town needs");
                QSet<QString> brought;
                for (int i = 0; i < stock.size(); ++i) {
                    const auto& ware = stock[i];
                    const auto good = ware.type == "Animal" ? QString("animals") : Trade::goodOf(ware.itemSID);
                    brought.insert(good);
                    require(!market.needs.contains(good), "He sells what his town needs");
                    require(ware.type == "Animal" || trade->price(i) > trade->value(ware.itemSID, ware.materialSID, ware.quality ? ware.quality : 2), "Goods can be sold back at a profit");
                    mixed += !ware.maker.isEmpty();
                    require(market.sells.contains(good) || (trade->via() >= 0 && !ware.maker.isEmpty()), "He has what his town does not sell");
                }
                for (const auto& good : market.sells) require(brought.contains(good), "He left something at home");
                passed += trade->via() >= 0;
                for (const auto& row : screen.rows(game, limits, 80, 80)) { int width = 0; for (const auto& cell : row.cells) width += cell.width; require(width <= SquadRows::Units, "A row is too wide"); }
                for (const auto& need : market.needs) if (need != "animals") {
                    const auto row = Trade::shelf(need).first();
                    const auto item = row.value("Item").toString(), material = row.value("Material").toString();
                    require(trade->value(item, material, 2) == int(inv->getTradeValue(item, material, 2) * Trade::Wanted + .5), "He does not pay more for what he needs");
                }
                const auto saved = trade->serialize();
                GameState::trade = saved;
                trade->init();
                require(trade->serialize() == saved, "Where he comes from is not saved");
            }
            require(visits > 3 && mixed, "Too few merchants to try");
            std::printf("%d merchants, %d by way of a trade city\n", visits, passed);
            trade->visitor()->setLeavesOn(GameState::tick);
            require(until([&] { return !trade->visitor() && trade->coming() >= 0; }, 40000), "Nobody is planned after him");
        }

        // A caravan of our own: refused without what it needs, then there and back with goods, a yak and a cart.
        {
            auto* roads = game->caravans();
            auto* world_ = game->w();
            auto& board = screen.caravan;
            const auto& world = *game->overworld();
            screen.act(game, limits, "foot", "list_roads", 1);
            const auto wide = [&] { for (const auto& row : screen.rows(game, limits, 80, 80)) { int width = 0; for (const auto& cell : row.cells) width += cell.width; require(width <= SquadRows::Units, "A row is too wide: " + row.key); } };
            const auto act = [&](const char* row, const char* what, int step = 1) { const auto said = screen.act(game, limits, row, what, step); wide(); return said; };
            wide();
            require(board.town >= 0 && roads->towns().first() == board.town, "No town is suggested");
            require(act("sum", "caravan_send") == "Choose who goes.", "Left without anybody");
            // Stores: something to sell, a cart, food and drink.
            field.clear();
            for (int r = 5; r < 16 && field.size() < 120; ++r) for (int dy = -r; dy <= r; ++dy) for (int dx = -r; dx <= r; ++dx) if (const Position at(home.x + dx, home.y + dy, home.z); qMax(abs(dx), abs(dy)) == r && at.x > 2 && at.y > 2 && at.x < Global::dimX - 3 && at.y < Global::dimY - 3 && world_->isWalkableGnome(at) && !game->wsm()->workshopAt(at)) field << qMakePair(at, true);
            game->spm()->addStockpile(field.first().first, field);
            auto* large = game->spm()->getStockpileAtPos(field.first().first);
            require(large, "No second stockpile");
            for (const auto& [item, material] : {std::pair{QString("Bread"), QString("Wheat")}, std::pair{QString("Beer"), QString("Barley")}, std::pair{QString("Statuette"), QString("Pine")}}) { const auto row = DB::selectRow("Items", item); large->setCheckState(true, row.value("Category").toString(), row.value("ItemGroup").toString(), item, material); }
            const auto give = [&](const char* item, const char* material, int count) { for (int i = 0; i < count; ++i) { const auto id = inv->createItem(home, item, material); if (DB::select("HasQuality", "Items", item).toBool()) inv->setQuality(id, 2); } };
            give("Statuette", "Pine", 30);
            give("Cart", "Pine", 1);
            const bool stored = until([&] { return inv->tradeInventory("Statuette", "Pine").size() >= 30 && roads->freeCarts(); }, 40000);
            std::printf("Stored: %d figures, %d carts of %d\n", int(inv->tradeInventory("Statuette", "Pine").size()), roads->freeCarts(), int(inv->itemCount("Cart", "Pine")));
            require(stored, "The goods never reached the pile");
            Position yard = home;
            game->cm()->addCreature(CreatureType::ANIMAL, "Yak", yard, Gender::FEMALE, true, true, 1);
            require(roads->freeBeasts() >= 1, "The yak cannot come");
            const int all = int(game->gm()->gnomes().size());
            act("who", "caravan_pick"); act("who", "caravan_pick");
            require(board.people.size() == 2, "Nobody was picked");
            act("who", "caravan_beasts"); act("who", "caravan_carts");
            require(board.beasts == 1 && board.carts == 1, "No yak or cart was picked");
            require(act("sum", "caravan_send").startsWith("Not enough"), "Left without food");
            const int rations = roads->provisions(board.town, 2);
            give("Bread", "Wheat", rations + 5); give("Beer", "Barley", rations + 5);
            require(until([&] { return roads->stored(true) >= int(inv->itemCount("Bread", "any")) && roads->stored(true) >= rations + 5 && roads->stored(false) >= rations + 5 && inv->tradeInventory("Statuette", "Pine").size() >= inv->itemCount("Statuette", "Pine"); }, 60000), "The food never reached the pile");
            const int bread = roads->stored(true), figures = int(inv->tradeInventory("Statuette", "Pine").size());
            require(act("cargo", "caravan_pack") == "Packed." && Caravans::pieces(board.plan().cargo) >= 30, "Nothing was packed");
            const auto shelf = CaravanBoard::wares(game, board.town);
            QString cheap;
            for (const auto& ware : shelf) if (ware.good != "animals" && (cheap.isEmpty() || ware.price < shelf.at(0).price)) { cheap = ware.key; if (ware.price < 40) break; }
            require(!cheap.isEmpty(), "Nothing to buy");
            for (int i = 0; i < 3; ++i) act(("wish:" + cheap.toStdString()).c_str(), "caravan_want");
            board.people = {};
            for (auto* gnome : game->gm()->gnomes()) board.people << gnome->id();
            require(act("sum", "caravan_send") == "Somebody has to stay at home.", "Everybody left");
            board.people = board.people.mid(0, 2);
            const auto who = board.people;
            const int goal = board.town;
            const double before = world.realms()[world.towns()[goal].realm].toPlayer;
            // Called back at the last moment, nothing has happened.
            std::printf("%s\n", qPrintable(act("sum", "caravan_send")));
            require(roads->all().size() == 1 && !roads->free(*game->gm()->gnome(who[0])), "They do not leave");
            run(50);
            require(act(("way:" + std::to_string(roads->all().first().id)).c_str(), "caravan_back") == "They come back.", "They cannot be called back");
            until([&] { return roads->all().isEmpty() && int(inv->tradeInventory("Statuette", "Pine").size()) == figures && roads->stored(true) >= bread && roads->stored(true) == int(inv->itemCount("Bread", "any")); }, 20000);
            std::printf("Called back: %d on the road, on mission %d, away %d, figures %d of %d (%d in all), bread %d of %d (%d in all)\n", int(roads->all().size()), game->gm()->gnome(who[0])->isOnMission(), game->gm()->gnome(who[0])->goneOffMap(),
                int(inv->tradeInventory("Statuette", "Pine").size()), figures, int(inv->itemCount("Statuette", "Pine")), roads->stored(true), bread, int(inv->itemCount("Bread", "any")));
            require(roads->all().isEmpty() && !game->gm()->gnome(who[0])->isOnMission() && !game->gm()->gnome(who[0])->goneOffMap() && int(inv->tradeInventory("Statuette", "Pine").size()) == figures && roads->stored(true) >= bread && roads->stored(true) == int(inv->itemCount("Bread", "any")), "Calling them back lost something");
            // Now for real, once nobody carries the cart about.
            require(until([&] { return roads->freeCarts() && roads->freeBeasts(); }, 5000), "The cart is never free again");
            board.town = goal; board.people = who; board.beasts = board.carts = 1;
            act("cargo", "caravan_pack");
            act(("wish:" + cheap.toStdString()).c_str(), "caravan_want");
            const int packed = Caravans::pieces(board.plan().cargo), credit = trade->credit();
            const int herd = roads->freeBeasts(), loaves = roads->stored(true);
            act("sum", "caravan_send");
            require(until([&] { return !roads->all().isEmpty() && roads->all().first().state == Caravans::OUTWARD; }, 30000), "They never got off the map");
            const auto& road = roads->all().first();
            std::printf("%s Carrying %d, yaks %d, carts %d, hours %d, danger %.2f\n", qPrintable(CaravanBoard::status(game, road)), Caravans::pieces(road.cargo), int(road.beasts.size()), int(road.carts.size()), road.hours, roads->danger(goal));
            require(Caravans::pieces(road.cargo) == packed && road.beasts.size() == 1 && road.carts.size() == 1 && roads->freeBeasts() == herd - 1 && !game->cm()->animal(road.beasts.first().toMap().value("ID").toUInt()) && !roads->freeCarts() && roads->stored(true) < loaves, "They took the wrong things along");
            for (auto id : who) require(game->gm()->gnome(id)->goneOffMap() && int(game->gm()->gnomes().size()) == all, "Somebody is still here, or gone for good");
            require(roads->places().size() == 1 && roads->progress(road) < .2, "They are nowhere on the map");
            // Raiders do not chase somebody who is not there, and he does not care about them.
            const auto foe = game->cm()->addCreature(CreatureType::MONSTER, "Goblin", home, Gender::MALE, true, false, 1);
            run(300);
            if (game->cm()->monster(foe)) game->cm()->removeCreature(foe);
            for (auto id : who) require(game->gm()->gnome(id)->goneOffMap(), "A goblin at home called him back");
            // Trouble on the way, in its two forms.
            int lost = 0, fought = 0;
            const auto kept = roads->serialize();
            for (int i = 0; i < 40; ++i) {
                auto saved = kept;
                auto list = saved["All"].toList();
                auto one = list[0].toMap();
                one["Trouble"] = QVariant::fromValue(quint64(1));
                list[0] = one;
                saved["All"] = list;
                roads->load(saved);
                roads->onTick(GameState::tick / 50 * 50);
                const int left = Caravans::pieces(roads->all().first().cargo);
                require(!roads->all().first().trouble && left > 0 && left <= packed && roads->all().first().diary.size() == 1, "Robbers took everything, or nothing happened");
                left < packed ? ++lost : ++fought;
            }
            for (auto id : who) require(!game->gm()->gnome(id)->isDead(), "Robbers killed somebody");
            std::printf("Robbers: driven off %d times, took something %d times\n", fought, lost);
            require(lost && fought, "Robbers always win or always lose");
            roads->load(kept);
            // A relic that was lost near the way turns up sooner or later, one far away never.
            {
                auto& lands = *game->overworld();
                const int relic = lands.forge();
                auto away = roads->all().first();
                auto& lost = lands.relic(relic);
                for (int i = 0; i < relic; ++i) if (lands.artifacts()[i].town < 0 && lands.artifacts()[i].beast < 0) lands.relic(i).x = lands.relic(i).y = 1000;
                lost.x = lost.y = 1000;
                for (int i = 0; i < 300; ++i) roads->search(away);
                require(away.relic < 0, "They found something at the end of the world");
                lost.x = lands.towns()[goal].x; lost.y = lands.towns()[goal].y;
                int tries = 0;
                while (away.relic < 0 && ++tries < 300) roads->search(away);
                require(away.relic == relic && away.diary.last().contains(lost.name), "They walked past a relic");
                const auto item = game->legends()->win(relic, home, "The caravan found it.");
                const auto sid = inv->itemSID(item), made = inv->materialSID(item);
                require(game->legends()->isRelic(item) && !trade->pieces(sid, made).contains(item) && game->legends()->keeper(relic) == "kept in your colony", "A relic is for sale");
                std::printf("%s\n", qPrintable(game->legends()->takeNews()));
                inv->destroyObject(item);
                game->legends()->onTick(true);
                require(!game->legends()->owned() && game->legends()->takeNews().contains("gone"), "A relic that is gone is still ours");
            }
            require(roads->serialize() == kept, "A caravan on the road is not saved");
            // The whole game saved and loaded while they are away.
            connector->onSaveGame();
            QString folder = QFileInfo(root.path()).canonicalFilePath() + "/save";
            for (int level = 0; level < 2; ++level) {
                const auto entries = QDir(folder).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Time);
                require(!entries.isEmpty(), "No save was written");
                folder += "/" + entries.first();
            }
            connector->onEndGame();
            connector->onLoadGame(folder);
            game = manager.game();
            require(game && int(game->gm()->gnomes().size()) == all && game->caravans()->all().size() == 1, "The caravan is lost in the save");
            for (auto id : who) require(game->gm()->gnome(id) && game->gm()->gnome(id)->goneOffMap(), "They are home after loading");
            roads = game->caravans(); inv = game->inv(); trade = game->trade();
            advance(manager, 400);
            roads->hurry(1000000);
            advance(manager, 100);
            require(roads->all().first().state == Caravans::HOMEWARD, "They never reach the town");
            const auto bought = roads->all().first().bought;
            const int earned = roads->all().first().earned, spent = roads->all().first().spent;
            std::printf("%s\n", qPrintable(roads->all().first().diary.join(" ")));
            require(earned > 0 && trade->credit() == credit + earned - spent && !bought.isEmpty(), "They did not trade");
            require(game->overworld()->realms()[game->overworld()->towns()[goal].realm].toPlayer > before, "Nobody remembers them");
            roads->hurry(1000000);
            for (int i = 0; i < 1000 && !roads->all().isEmpty(); ++i) { for (auto* gnome : game->gm()->gnomes()) for (auto need : {"Hunger", "Thirst", "Sleep"}) gnome->addNeed(need, 90); advance(manager, 50); }
            require(roads->all().isEmpty() && roads->reports().size() == 1, "They never come home");
            std::printf("%s\n", qPrintable(roads->reports().first()));
            for (auto id : who) require(game->gm()->gnome(id) && !game->gm()->gnome(id)->goneOffMap() && !game->gm()->gnome(id)->isOnMission(), "Somebody did not come back");
            require(roads->freeBeasts() == herd && inv->itemCount("Cart", "Pine") == 1, "The yak or the cart stayed away");
            if (!roads->reports().first().contains("robbers took")) require(until([&] { return int(inv->itemCount(bought.first().item, bought.first().material)) >= bought.first().count; }, 2000), "What they bought is not here");
            const Position spot = game->gm()->gnome(who[0])->getPos();
            bool moved = false;
            for (int i = 0; i < 400; ++i) { for (auto* gnome : game->gm()->gnomes()) for (auto need : {"Hunger", "Thirst", "Sleep"}) gnome->addNeed(need, 90); advance(manager, 10); moved |= game->gm()->gnome(who[0])->getPos() != spot; }
            for (auto id : who) require(game->gm()->gnome(id) && !game->gm()->gnome(id)->isDead(), "Robbers killed somebody");
            require(moved, "He stands where he came in");
        }

        // Every recipe for the market can be ordered somewhere and has a value.
        for (const auto& item : Trade::tradeGoods()) {
            bool possible = false;
            for (const auto& type : DB::ids("Workshops")) for (const auto& recipe : DB::select("Crafts", "Workshops", type).toString().split('|')) possible |= ItemLimits::outputOf(recipe) == item;
            require(possible && DB::select("Value", "Items", item).toInt() > 0 && !S::s("$ItemName_" + item).startsWith("$"), qPrintable("No recipe, value or name for " + item));
        }
        Global::cfg = nullptr;
        qunsetenv("KNOMIRA_TEST_DATA_ROOT");
        std::puts("PASS: merchants, trade screen and goods for the market.");
        return 0;
    } catch (const std::exception& error) {
        std::fflush(stdout);
        std::fprintf(stderr, "Trade: %s\n", error.what());
        std::fflush(stderr);
        std::_Exit(1);
    }
}
