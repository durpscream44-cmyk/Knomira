// Resource screen and adviser: what the history records, how it is folded and saved, and which advice comes of it.
#include <QPointer>
#include "embark_world.h"
#include "resource_board.h"
#include "../../src/base/config.h"
#include "../../src/base/io.h"
#include "../../src/base/io_data_root.h"
#include "../../src/base/util.h"
#include "../../src/game/gamemanager.h"
#include "../../src/game/gnome.h"
#include "../../src/game/gnomemanager.h"
#include "../../src/game/itemhistory.h"
#include "../../src/game/newgamesettings.h"
#include "../../src/game/plant.h"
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
#error Resource test requires the isolated data root
#endif

static void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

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
    if (qEnvironmentVariableIntValue("KNOMIRA_RUN_RESOURCES") != 1 || content.isEmpty()) {
        qInfo("SKIP: set KNOMIRA_RUN_RESOURCES=1 and authorized KNOMIRA_TEST_CONTENT_DIR");
        return 77;
    }
    try {
        require(QDir::isAbsolutePath(content) && QFileInfo::exists(content + "/tilesheet/default.png"), "Invalid authorized content directory");
        QTemporaryDir root;
        require(root.isValid(), "Could not allocate temporary root");
        QFile marker(root.filePath(".knomira-isolated-test-root"));
        require(marker.open(QIODevice::WriteOnly) && marker.write("resources\n") > 0, "Could not mark temporary root");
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
        const auto last = [&](const char* item) { return game->ih()->points({item}).last(); };

        // Counting what is made and used, and not what the colony starts with.
        require(!last("Plank").plus && last("Plank").year == GameState::year && last("Plank").day == GameState::day, "The starting goods count as made");
        const auto make = [&](const char* item, const char* material, int amount) { for (int i = 0; i < amount; ++i) game->inv()->createItem(home, item, material); };
        const auto use = [&](const char* item, int amount) { for (auto id : game->inv()->getClosestItems(home, true, QString(item), QString("any"), amount).mid(0, amount)) game->inv()->destroyObject(id); };
        const int before = last("Plank").total;
        make("Plank", "Pine", 5); make("Plank", "Oak", 3); use("Plank", 2);
        std::printf("Before: planks %d made %d used %d, had %d\n", last("Plank").total, last("Plank").plus, last("Plank").minus, before);
        require(last("Plank").plus == 8 && last("Plank").minus == 2 && last("Plank").total == before + 6, "Wrong counts");

        // Ninety days. Only the last year is kept day by day, the sums stay.
        const auto day = [&] {
            if (++GameState::day > 12) { GameState::day = 1; if (++GameState::season == 4) { GameState::season = 0; ++GameState::year; } }
            game->ih()->onTick(true);
        };
        QElapsedTimer clock;
        clock.start();
        for (int i = 0; i < 90; ++i) { day(); make("Plank", "Pine", 6); use("Plank", 3); make("Rod", "Iron", 1); }
        std::printf("Ninety days took %lld ms, %d records\n", (long long)clock.elapsed(), game->ih()->records());
        const auto check = [&](const char* when) {
            const auto points = game->ih()->points({"Plank"});
            int days = 0, made = 0, used = 0;
            for (const auto& p : points) { days += p.span; made += p.plus; used += p.minus; }
            std::printf("%s: %d records for %d days, %d made, %d used, %d in stock\n", when, int(points.size()), days, made, used, points.last().total);
            require(days == 91 && made == 8 + 90 * 6 && used == 2 + 90 * 3 && points.last().total == before + 6 + 270, "The history lost something");
            require(points.size() <= ItemHistory::DaysKept + 1 + 5 && points.first().span > 1 && points.last().span == 1, "The history was not added up");
            require(int(game->inv()->itemCountWithInJob("Plank", "Pine") + game->inv()->itemCountWithInJob("Plank", "Oak")) == points.last().total, "The stock is not what lies there");
        };
        check("Before saving");

        // The board: rows, chart and choices.
        ItemLimits limits;
        ResourceBoard board;
        clock.restart();
        auto rows = board.rows(game, limits, 100, 80);
        std::printf("Board with %d rows in %lld ms\n", int(rows.size()), (long long)clock.elapsed());
        const auto find = [&](const std::string& key) -> const SquadRows::Row* { for (const auto& row : rows) if (row.key == key) return &row; return nullptr; };
        require(find("good:food") && find("good:Plank") && find("good:Plank")->cells[2].text == "6.0" && find("good:Plank")->cells[3].text == "3.0" && find("good:Plank")->cells[4].text == "Piling up", "Wrong numbers on the board");
        for (const auto& row : rows) { int width = 0; for (const auto& cell : row.cells) width += cell.width; require(width <= SquadRows::Units, "A row is too wide"); }
        board.act(game, limits, "foot", "clear", 1);
        board.act(game, limits, "good:Plank", "show", 1);
        for (int view = 0; view < ResourceBoard::Views; ++view) for (int range = 0; range < ResourceBoard::Ranges; ++range) {
            board.view = view; board.range = range;
            const auto picture = board.picture(game, limits, 100, 80);
            require(picture.data.lines.size() == 1 && picture.data.lines[0].points.size() > 2 && !picture.seasons.isEmpty(), "No line on the chart");
            float x = -1;
            for (const auto& p : picture.data.lines[0].points) { require(p.x > x && p.x <= 1 && p.y >= 0 && p.y <= 1, "A point outside of the chart"); x = p.x; }
        }
        board.view = ResourceBoard::Made;
        require(board.picture(game, limits, 100, 80).top == 8, "Wrong scale");
        board.view = ResourceBoard::Stock;
        limits.minimums["Plank"] = 200;
        require(!board.picture(game, limits, 100, 80).data.bands.empty() && board.picture(game, limits, 100, 80).data.levels.size() == 1, "Days below the target are not marked");
        limits.minimums.clear();
        const QStringList many{"RawWood", "Rod", "food", "drink", "RawStone", "Block", "Bar", "Bread"};
        for (const auto& id : many) board.act(game, limits, "good:" + id.toStdString(), "show", 1);
        require(board.shown.size() == 8 && !board.shown.contains("Bread"), "Too many lines");
        board.act(game, limits, "good:Rod", "show", 1);
        board.act(game, limits, "good:Bread", "show", 1);
        require(board.shown.indexOf("Bread") == 2 && board.shown.indexOf("drink") == 4, "Lines change their color");
        ResourceBoard again;
        again.restore();
        require(again.shown == board.shown && again.view == board.view, "The choices are not saved");

        // Advice: planks pile up and a woodcarver could use them.
        auto* world = game->w();
        const auto shop = [&](const QString& type) -> Workshop* {
            for (int y = 8; y < Global::dimY - 12; y += 4) for (int x = 8; x < Global::dimX - 12; x += 4) {
                Position at(x, y, home.z);
                bool flat = true;
                for (int dy = -1; dy < 5 && flat; ++dy) for (int dx = -1; dx < 5 && flat; ++dx) flat = world->isWalkableGnome(Position(x + dx, y + dy, home.z)) && !game->wsm()->workshopAt(Position(x + dx, y + dy, home.z));
                if (!flat) continue;
                return game->wsm()->addWorkshop(type, at, 0);
            }
            return nullptr;
        };
        const WorkerCoverage::Report workers;
        Adviser adviser;
        adviser.update(game, limits, workers);
        const auto tip = [&](const QString& key) { for (int i = 0; i < adviser.tips.size(); ++i) if (adviser.tips.at(i).key == key) return i; return -1; };
        require(tip("much:Plank") < 0, "Advice for a workshop nobody has");
        auto* carver = shop("Woodcarver");
        require(carver, "No room for a workshop");
        adviser.update(game, limits, workers);
        require(tip("much:Plank") < 0, "Looked twice in one day");
        adviser.update(game, limits, workers, true);
        require(tip("much:Plank") >= 0, "No advice for a surplus");
        std::printf("Tip: %s [%s]\n", qPrintable(adviser.tips.at(tip("much:Plank")).text), qPrintable(adviser.tips.at(tip("much:Plank")).button));
        require(adviser.tips.at(tip("much:Plank")).item == "WoodStatue" && carver->jobList().isEmpty(), "Not the most valuable piece, or ordered without asking");
        std::printf("Answer: %s\n", qPrintable(adviser.press(game, limits, tip("much:Plank"))));
        require(carver->jobList().size() == 1 && carver->jobList().first().craftID == "WoodStatue", "The order was not placed");
        adviser.update(game, limits, workers, true);
        require(tip("much:Plank") < 0, "The advice comes back at once");
        Adviser later;
        later.restore();
        require(later.hidden.contains("much:Plank"), "Hidden advice is not saved");

        // Allowed to order by itself: once a day, only while the workshop is idle.
        carver->cancelJob(carver->jobList().first().id);
        adviser.hidden.clear();
        adviser.orders = true;
        adviser.update(game, limits, workers, true);
        require(carver->jobList().isEmpty(), "Ordered again on the same day");
        day();
        adviser.update(game, limits, workers);
        require(carver->jobList().size() == 1, "The adviser did not order");
        day();
        adviser.update(game, limits, workers);
        require(carver->jobList().size() == 1, "The adviser fills the queue");

        // Something runs out: a target is offered.
        const int left = last("Plank").total;
        for (int i = 0; i < 12; ++i) { day(); use("Plank", (left - 30) / 12); }
        adviser.update(game, limits, workers, true);
        require(tip("much:Plank") < 0 && (tip("empty:Plank") >= 0) == limits.choices(game).contains("Plank"), "Wrong advice for planks that run out");
        require(shop("Sawmill"), "No room for a sawmill");
        adviser.update(game, limits, workers, true);
        require(tip("empty:Plank") >= 0, "No advice for planks that run out");
        std::printf("Tip: %s [%s]\n", qPrintable(adviser.tips.at(tip("empty:Plank")).text), qPrintable(adviser.tips.at(tip("empty:Plank")).button));
        adviser.press(game, limits, tip("empty:Plank"));
        require(limits.minimums.value("Plank") >= 50, "The target was not set");

        // Less than a day's use in stock: the order goes first, before the player's own, which stay.
        {
            for (const auto& job : QList<CraftJob>(carver->jobList())) carver->cancelJob(job.id);
            ItemLimits hurry;
            make("Plank", "Pine", 30);
            require(WorkshopOrder::queue(carver, game->inv(), "WoodStatue", {}, false) == WorkshopOrder::Result::Queued && WorkshopOrder::queue(carver, game->inv(), "PuzzleBox", {}, false) == WorkshopOrder::Result::Queued, "Could not order by hand");
            hurry.minimums["Statuette"] = 5;
            hurry.update(game);
            require(carver->jobList().size() == 2 && hurry.notes.value("Statuette").contains("Waiting"), "An ordinary limit jumped the queue");
            for (int i = 0; i < 2; ++i) { make("Statuette", "Pine", 4); use("Statuette", 4); day(); }
            require(ItemLimits::usedPerDay(game, "Statuette") > 1, "The use was not measured");
            hurry.nextCheck = 0;
            hurry.update(game);
            require(carver->jobList().size() == 3 && carver->jobList().first().craftID == "WoodStatuette" && carver->jobList().first().urgent && !carver->jobList().last().urgent, "The urgent order does not go first");
            int highest = 0;
            for (int i = 0; i < 40 && highest < 8; ++i) { advance(manager, 5); for (const auto& job : game->jm()->allJobs()) if (job->craftJobID() == carver->jobList().first().id) highest = qMax(highest, job->priority()); }
            require(highest == 8, "The urgent work has no priority");
            for (const auto& job : QList<CraftJob>(carver->jobList())) carver->cancelJob(job.id);
            std::puts("Tip: urgent orders go first");
        }

        // One list for all targets: food, drink and goods, in pieces or in days of use.
        {
            ColonyWorkOrders orders;
            ResourceBoard list;
            list.orders = &orders;
            ItemLimits goods;
            const auto number = [&](const char* key, int cell) { const int n = int(game->gm()->gnomes().size()); for (const auto& row : list.rows(game, goods, orders.needs.foodMinimum(n), orders.needs.drinkMinimum(n))) if (row.key == key) return row.cells[size_t(cell)].text; return std::string("-"); };
            require(number("good:food", 6) == "Automatic" && number("good:food", 5) == "48", "Food has no target in the list");
            list.act(game, goods, "good:food", "unit", 1);
            list.act(game, goods, "good:food", "unit", 1);
            require(number("good:food", 6) == "Days" && number("good:food", 5) == "6 days, 48", "Food cannot be counted in days");
            for (int i = 0; i < 4; ++i) list.act(game, goods, "good:food", "limit", 1);
            require(number("good:food", 5) == "10 days, 80" && orders.needs.foodMinimum(4) == 80, "Ten days of food are wrong");
            list.act(game, goods, "top", "food_orders", 1);
            require(orders.enabled, "Food orders were not switched on");
            // Three rods a day for two weeks.
            for (int i = 0; i < 14; ++i) { make("Rod", "Iron", 3); use("Rod", 3); day(); }
            goods.minimums["Rod"] = 12;
            list.act(game, goods, "good:Rod", "unit", 1);
            require(goods.days.value("Rod") == 4 && goods.minimums.value("Rod") == 12 && number("good:Rod", 5) == "4 days, 12", "Days of use are wrong");
            list.act(game, goods, "good:Rod", "limit", 1);
            require(goods.days.value("Rod") == 5 && goods.minimums.value("Rod") == 15, "A day more is not three more");
            // Used twice as much, the number follows by itself.
            for (int i = 0; i < 12; ++i) { make("Rod", "Iron", 6); use("Rod", 6); day(); }
            goods.nextCheck = 0;
            goods.update(game);
            require(goods.minimums.value("Rod") == 30, "The number does not follow the use");
            ItemLimits back;
            back.restore();
            ColonyWorkOrders again2;
            again2.restore();
            require(back.days == goods.days && back.minimums == goods.minimums && again2.needs.foodDays == 10, "Days are not saved");
            list.filter = 7;
            require(list.goods(game, goods, 80, 84).size() == 3, "The list of targets shows something else");
            list.act(game, goods, "good:Rod", "unit", 1);
            require(!goods.days.contains("Rod") && goods.minimums.value("Rod") == 30, "Cannot go back to a number");
            std::puts("Tip: targets in days work");
            list.save(); board.save();
        }

        // What each workshop makes and what holds it up.
        {
            using P = Producers;
            auto* producers = game->producers();
            make("Plank", "Pine", 60);
            const auto item = ItemLimits::outputOf("WoodStatue");
            const int had = last(qPrintable(item)).total;
            for (int i = 0; i < 3; ++i) require(WorkshopOrder::queue(carver, game->inv(), "WoodStatue", {}, false) == WorkshopOrder::Result::Queued, "Could not order statues");
            advance(manager, 3);
            require(producers->look(*carver) == P::NO_WORKER || producers->look(*carver) == P::WORKING, "An order is not seen");
            for (int i = 0; i < 400 && last(qPrintable(item)).total < had + 3; ++i) {
                for (auto* gnome : game->gm()->gnomes()) for (auto need : {"Hunger", "Thirst", "Sleep"}) gnome->addNeed(need, 100);
                advance(manager, 50);
            }
            make(qPrintable(item), "Pine", 2);   // from somewhere else
            auto report = producers->report(carver->id());
            std::printf("Carver: %d made, looks %d, working %d%%, no worker %d%%, idle %d%%\n", report.made.value(item), report.looks, report.percent(P::WORKING), report.percent(P::NO_WORKER), report.percent(P::IDLE));
            require(report.made.value(item) == 3 && report.main() == item && report.seen[P::WORKING] > 0, "The statues are not counted for their workshop");
            advance(manager, 5);
            require(producers->look(*carver) == P::IDLE, "A workshop without orders is not idle");
            auto out = carver->outputPos();
            QList<unsigned int> pile;
            for (int i = 0; i < 20; ++i) pile << game->inv()->createItem(out, "Statuette", "Pine");
            require(producers->look(*carver) == P::FULL, "A full output is not seen");
            for (int i = 0; i < 50; ++i) advance(manager, 100);
            for (auto id : pile) if (game->inv()->itemExists(id)) game->inv()->destroyObject(id);
            while (producers->report(carver->id()).days < .6) advance(manager, 100);
            ResourceBoard screen;
            screen.act(game, limits, "foot", "list_shops", 1);
            const auto all = screen.makers(game);
            require(all.size() == game->wsm()->workshops().size() && all.first().key == "shop:" + std::to_string(carver->id()) && all.first().held && all.first().remark.contains("Output full"), "The workshop in trouble is not on top");
            for (const auto& row : screen.rows(game, limits, 80, 80)) {
                int width = 0;
                for (const auto& cell : row.cells) width += cell.width;
                require(width <= SquadRows::Units, "A row of workshops is too wide");
                if (row.key.rfind("shop:", 0) == 0) std::printf("Shop %s | %s | %s | %s\n", row.cells[0].text.c_str(), row.cells[1].text.c_str(), row.cells[2].text.c_str(), row.cells[3].text.c_str());
            }
            const auto key = "shop:" + std::to_string(carver->id());
            std::printf("%s\n", qPrintable(screen.act(game, limits, key, "remark", 1)));
            require(screen.act(game, limits, key, "goto", 1) == "goto" && ResourceBoard::place(game, key) == carver->outputPos(), "Cannot go there");
            screen.act(game, limits, key, "show_made", 1);
            require(screen.shown.contains(item), "What it makes is not drawn");
            screen.act(game, limits, "foot", "list_fields", 1);
            require(screen.list == ResourceBoard::Fields && screen.rows(game, limits, 80, 80).size() >= 3, "No list of fields");
            // A field: open work, then ripe onions, then onions nobody needs.
            {
                auto at = carver->outputPos();
                for (int r = 2; r < 30; ++r) { const Position any(home.x - 15 + r, home.y + 9, home.z); if (world->isWalkableGnome(any) && !world->plants().contains(any.toInt()) && !game->wsm()->workshopAt(any)) { at = any; break; } }
                game->fm()->addFarm(at, {{at, true}});
                auto* farm = game->fm()->getFarmAtPos(at);
                require(farm, "No field");
                farm->setPlantType("Onion");
                world->addPlant(Plant(at, "Onion", true, game));
                require(producers->look(*farm) == P::NO_WORKER, "A ripe crop does not wait");
                farm->setHarvest(false);
                require(producers->look(*farm) == P::FULL, "A crop nobody needs waits for a farmer");
                QVariantList seen{0, 0, 144, 0, 0, 0, 0};
                auto stored = producers->serialize();
                stored[QString::number(farm->id())] = QVariantList{QVariantMap{{"Made", QVariantMap()}, {"Seen", seen}}, QVariantMap{{"Made", QVariantMap()}, {"Seen", seen}}, QVariantMap{{"Made", QVariantMap()}, {"Seen", seen}}, QVariantMap{{"Made", QVariantMap()}, {"Seen", seen}}};
                GameState::producers = stored;
                producers->init();
                bool found = false;
                for (const auto& maker : Makers::all(game, false)) found |= !maker.held && maker.remark.startsWith("Enough");
                require(found, "Wrong words for a crop nobody needs");
                adviser.update(game, limits, workers, true);
                for (const auto& one : adviser.tips) require(!one.text.contains("farmer"), "Advice about a crop nobody needs");
                game->fm()->removeFarm(farm->id());
            }
            // The adviser speaks up once it has lasted for days.
            const auto waits = [&](int days, P::State state) {
                QVariantList seen;
                for (int i = 0; i < P::STATES; ++i) seen << (i == state ? 60 : i == P::WORKING ? 84 : 0);
                QVariantList list;
                for (int i = 0; i < days; ++i) list << QVariantMap{{"Made", QVariantMap{{item, 2}}}, {"Seen", seen}};
                GameState::producers = {{QString::number(carver->id()), list}};
                producers->init();
                adviser.hidden.clear();
                adviser.update(game, limits, workers, true);
                return tip("slow:shop:" + QString::number(carver->id()));
            };
            GameState::producers = producers->serialize();
            const auto before = GameState::producers;
            require(waits(2, P::NO_WORKER) < 0, "Advice after two days already");
            const int at = waits(5, P::NO_WORKER);
            require(at >= 0 && adviser.tips.at(at).act == Adviser::Jobs && adviser.tips.at(at).text.contains("42%"), "No advice for a workshop without workers");
            std::printf("Tip: %s\n", qPrintable(adviser.tips.at(at).text));
            require(waits(5, P::NO_MATERIAL) >= 0 && waits(5, P::FULL) < 0 && waits(5, P::IDLE) < 0, "Wrong advice for a workshop that is held up");
            GameState::producers = before;
            producers->init();
            // Gives the numbers back exactly.
            GameState::producers = producers->serialize();
            const auto kept = producers->report(carver->id());
            producers->init();
            report = producers->report(carver->id());
            require(report.made == kept.made && report.seen == kept.seen, "The numbers of a workshop are not saved");
            board.save();
        }

        // A target that stays short, with its reason.
        limits.restocking.insert("Plank");
        limits.notes["Plank"] = "Waiting for an idle workshop.";
        for (int i = 0; i < 3; ++i) { day(); use("Plank", 2); }
        adviser.update(game, limits, workers);
        require(tip("below:Plank") >= 0 && adviser.tips.at(tip("below:Plank")).text.contains("second"), "No advice for a target that stays short");
        std::printf("Tip: %s\n", qPrintable(adviser.tips.at(tip("below:Plank")).text));
        for (int i = 0; i < 20; ++i) { auto at = carver->outputPos(); game->inv()->createItem(at, "Statuette", "Pine"); }
        adviser.update(game, limits, workers, true);
        require(tip("full:" + QString::number(carver->id())) >= 0, "No advice for a full workshop");

        // Saved and loaded, the counting goes on. It used to stop.
        const auto kept = game->ih()->points({"Plank", "Rod"});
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
        const auto loaded = game->ih()->points({"Plank", "Rod"});
        require(loaded.size() == kept.size(), "Records were lost");
        for (int i = 0; i < kept.size(); ++i) require(loaded[i].span == kept[i].span && loaded[i].plus == kept[i].plus && loaded[i].minus == kept[i].minus && loaded[i].total == kept[i].total && loaded[i].season == kept[i].season, "A record changed while saving");
        const auto now = last("Plank");
        game->inv()->createItem(home, "Plank", "Pine");
        require(last("Plank").plus == now.plus + 1 && last("Plank").total == now.total + 1, "Nothing is counted after loading");
        advance(manager, 100);
        Global::cfg = nullptr;
        qunsetenv("KNOMIRA_TEST_DATA_ROOT");
        std::puts("PASS: resource history, screen and adviser.");
        return 0;
    } catch (const std::exception& error) {
        std::fflush(stdout);
        std::fprintf(stderr, "Resources: %s\n", error.what());
        std::fflush(stderr);
        std::_Exit(1);
    }
}
