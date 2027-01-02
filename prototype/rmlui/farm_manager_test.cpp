// Self-running fields and critical alerts, by the rules the player was promised.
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
#include "colony_alerts.h"
#include "../../src/game/creaturemanager.h"
#include "../../src/game/monster.h"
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
#error Field test requires the isolated data root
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
    if (qEnvironmentVariableIntValue("KNOMIRA_RUN_FIELDS") != 1 || content.isEmpty()) {
        qInfo("SKIP: set KNOMIRA_RUN_FIELDS=1 and authorized KNOMIRA_TEST_CONTENT_DIR");
        return 77;
    }
    try {
        require(QDir::isAbsolutePath(content) && QFileInfo::exists(content + "/tilesheet/default.png"),
                "Invalid authorized content directory");
        QTemporaryDir root;
        require(root.isValid(), "Could not allocate temporary root");
        QFile marker(root.filePath(".knomira-isolated-test-root"));
        require(marker.open(QIODevice::WriteOnly) && marker.write("fields\n") > 0,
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
        Global::newGameSettings->setKingdomName("Claims");
        Global::newGameSettings->setPeaceful(true);
        std::srand(120531);
        connector->onStartNewGame();
        auto* game = manager.game();
        require(game && game->gm()->gnomes().size() == 5, "Could not start test colony");

        const int settlers = 5;
        auto* fm = game->fm();
        const auto feed = [&] { for (auto* g : game->gm()->gnomes()) { g->addNeed("Thirst", 60); g->addNeed("Hunger", 60); g->addNeed("Sleep", 60); } };
        const auto plots = [&] { int n = 0; for (auto* farm : fm->allFarms()) n += farm->countTiles(); return n; };

        // The crop chart comes from the database and agrees with the design.
        const auto* strawberry = FarmManager::crop("Strawberry");
        const auto* potato = FarmManager::crop("Potato");
        const auto* wheat = FarmManager::crop("Wheat");
        require(strawberry && potato && wheat && FarmManager::crops().size() > 25, "Crops are missing");
        std::printf("Crops: %d, best %s\n", int(FarmManager::crops().size()), qPrintable(FarmManager::crops().first().id));
        require(std::abs(strawberry->first - 2.2) < 0.01 && std::abs(strawberry->again - 1.2) < 0.01 && std::abs(strawberry->foodPerTile() - 16.67) < 0.1 &&
                strawberry->survivesWinter, "Strawberries are read wrongly");
        require(potato->first == 3 && potato->again == 0 && potato->amount == 2 && std::abs(potato->foodPerTile() - 13.33) < 0.1 && !potato->survivesWinter, "Potatoes are read wrongly");
        require(wheat->grain && wheat->first == 3.5 && wheat->value == 100, "Wheat is read wrongly");

        // Seasons: nothing is planted that winter would kill.
        const auto season = GameState::seasonString;
        const auto day = GameState::day;
        const auto on = [&](const char* name, int d) { GameState::seasonString = name; GameState::day = d; };
        game->inv()->createItem(game->gm()->gnomes().first()->getPos(), "Seed", "Potato");
        using Fit = FarmManager::Fit;
        on("Autumn", 9);  require(FarmManager::fit(game, *potato) == Fit::Good, "Potatoes still ripen from autumn day 9");
        on("Autumn", 11); require(FarmManager::fit(game, *potato) == Fit::TooLate && FarmManager::fit(game, *strawberry) == Fit::Good, "Winter is not considered");
        on("Winter", 2);  require(FarmManager::fit(game, *strawberry) == Fit::OutOfSeason && !FarmManager::best(game), "Something is planted in winter");
        GameState::seasonString = season;
        GameState::day = day;
        require(FarmManager::fit(game, *wheat) == Fit::NeedsKitchen || FarmManager::fit(game, *wheat) == Fit::NoSeeds, "Wheat needs a kitchen and seeds");

        // Short of food, without a zone and without leave to use the home ground: ask, once, and touch nothing.
        ColonyShelter shelter;
        ColonyNeeds needs;
        needs.foodSetting = needs.drinkSetting = ColonyNeeds::Max;
        FarmManager fields;
        ColonyAlerts alerts;
        int asked = 0;
        const auto run = [&](int hours) {
            for (int t = 0; t < hours * 5; ++t) {
                feed();
                advance(manager, 120);
                fields.update(game, true, needs, shelter);
                require(!alerts.update(game, fields), "Advice stopped the game");
                asked = int(std::count_if(alerts.list.begin(), alerts.list.end(), [](const auto& one) { return one.text.contains("Draw"); }));
            }
        };
        run(11);
        require(!fields.needsPlayer && !plots() && fields.status.contains("New fields in"), "Acted before the waiting time was over");
        run(4);
        require(fields.needsPlayer && !plots() && asked == 1 && fields.status.contains("Draw"), "Did not ask for a farm zone exactly once");

        // A zone: plots only there, at most sixteen a day, never more than there are seeds.
        const auto home = game->gm()->gnomes().first()->getPos();
        QList<Position> drawn;
        for (int y = 4; y < 60 && drawn.isEmpty(); ++y) for (int x = 4; x < 48 && drawn.isEmpty(); ++x) {
            QList<Position> tiles;
            for (int dy = 0; dy < 6; ++dy) for (int dx = 0; dx < 12; ++dx) if (const Position at(x + dx, y + dy, home.z); FarmManager::usable(game, at)) tiles.append(at);
            if (tiles.size() == 72) drawn = tiles;
        }
        require(!drawn.isEmpty(), "No ground for a zone");
        fields.addZone(drawn);
        run(1);
        const int first = plots();
        std::printf("First day in the zone: %d plots, %s\n", first, qPrintable(fields.status));
        require(first > 0 && first <= FarmManager::TilesPerDay && !fields.needsPlayer, "The zone was not used, or too much of it");
        run(30);
        for (auto* farm : fm->allFarms()) require(farm->plantType() == "Strawberry" && fields.own.contains(farm->id()), "Wrong crop, or a plot nobody owns");
        for (int y = 0; y < Global::dimY; ++y) for (int x = 0; x < Global::dimX; ++x)
            if (const Position at(x, y, home.z); fm->isFarm(at)) require(fields.zone.contains(at.toInt()), "A plot lies outside the zone");
        require(plots() <= 32 && plots() > first, "More plots than seeds, or no progress");
        int planted = 0;
        for (auto* farm : fm->allFarms()) { int size, tilled, crops, ripe; farm->getInfo(size, tilled, crops, ripe); planted += crops; }
        std::printf("After 30 hours: %d plots, %d planted\n", plots(), planted);
        require(planted > 8, "Nobody works on the plots");

        // Around home: near, connected, and clear of gates, once the player allows it.
        fields.clearZone();
        for (const auto id : fm->allFarms().keys()) fm->removeFarm(id);
        const int before = plots();
        for (int i = 0; i < 40; ++i) game->inv()->createItem(home, "Seed", "Strawberry");
        // A handful of seeds of a better crop must not hold up the rest.
        for (int i = 0; i < 4; ++i) game->inv()->createItem(home, "Seed", "Onion");
        const auto* onion = FarmManager::crop("Onion");
        std::printf("Onion feeds %.1f a day, fit %d, seeds %d, strawberry seeds %d\n", onion->foodPerTile(), int(FarmManager::fit(game, *onion)), FarmManager::seeds(game, *onion), FarmManager::seeds(game, *strawberry));
        fields.toggleHome();
        run(2);
        const auto of = [&](const char* id) { int n = 0; for (auto* farm : fm->allFarms()) if (farm->plantType() == id) n += farm->countTiles(); return n; };
        std::printf("After two hours: %d onion plots, %d strawberry plots\n", of("Onion"), of("Strawberry"));
        require(of("Onion") == 4 && of("Strawberry") >= 8, "A few onion seeds held up the strawberries");
        run(24);
        std::printf("Around home: %d more plots\n", plots() - before);
        require(plots() > before, "Home ground was not used");
        for (int y = 0; y < Global::dimY; ++y) for (int x = 0; x < Global::dimX; ++x)
            if (const Position at(x, y, home.z); fm->isFarm(at)) require(!game->wsm()->workshopAt(at) && !game->rm()->getRoomAtPos(at), "A plot covers a room or workshop");

        // A farm without seeds switches to something that grows. A locked one does not.
        Position spare;
        for (int y = 4; y < 60 && spare.isZero(); ++y) for (int x = 4; x < 60 && spare.isZero(); ++x)
            if (const Position at(x, y, home.z); FarmManager::usable(game, at)) spare = at;
        fm->addFarm(spare, {{spare, true}});
        auto* mine = fm->getFarmAtPos(spare);
        mine->setPlantType("Pumpkin");
        fields.toggleLock(mine->id());
        run(1);
        require(mine->plantType() == "Pumpkin", "A locked farm was changed");
        fields.toggleLock(mine->id());
        run(1);
        require(mine->plantType() != "Pumpkin" && !fields.own.contains(mine->id()), "An idle farm was not reused");
        // Harvest stops when the piles are full.
        for (int i = 0; i < 54 * settlers; ++i) game->inv()->createItem(home, "Fruit", "Strawberry");
        run(1);
        for (auto* farm : fm->allFarms()) if (farm->plantType() == "Strawberry") require(!farm->harvest(), "Harvests go on with full piles");

        // Everything the player chose survives a save.
        fields.save();
        FarmManager again;
        again.restore();
        require(again.useHome && again.enabled && again.own == fields.own && again.locked == fields.locked && again.zone == fields.zone, "Settings were not restored");
        alerts.togglePause();
        ColonyAlerts muted;
        muted.restore();
        require(!muted.pause, "The alert switch was not restored");

        // Enough for a long time: own fields beyond the need go, one at a time, after their harvest. The player's stay.
        {
            for (const auto id : fm->allFarms().keys()) fm->removeFarm(id);
            for (auto* gnome : game->gm()->gnomes()) gnome->setSkillPrios({"Farming", "Horticulture", "Construction", "Carpentry", "Hauling"});
            for (auto kind : {"Seed", "Vegetable"}) for (auto id : game->inv()->getClosestItems(home, true, QString(kind), QString("any"), 5000)) game->inv()->destroyObject(id);
            FarmManager calm;
            calm.zone = QSet<unsigned int>();
            ColonyNeeds none;
            none.foodSetting = none.drinkSetting = 0;
            QList<unsigned int> made;
            for (const auto& at : drawn) if (auto& plants = game->w()->plants(); plants.contains(at.toInt())) game->w()->removePlant(at);
            const auto corner = drawn.first();
            const auto field = [&](int bx, int by, int w = 4, int h = 3) {
                QList<QPair<Position, bool>> tiles;
                for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) tiles.append({Position(corner.x + bx * 4 + x, corner.y + by * 3 + y, corner.z), true});
                fm->addFarm(tiles.first().first, tiles);
                auto* farm = fm->getFarmAtPos(tiles.first().first);
                farm->setPlantType("Potato");
                return farm->id();
            };
            for (int i = 0; i < 5; ++i) { made << field(i % 3, i / 3); calm.own.insert(made.last()); }
            const auto players = field(2, 1);
            fm->getFarm(players)->setPlantType("Strawberry");   // the only thing to brew from
            for (int i = 0; i < 14; ++i) { Position spot = home; game->inv()->createItem(spot, "Seed", "Strawberry"); }
            for (int i = 0; i < 90; ++i) { Position spot = home; game->inv()->createItem(spot, "Seed", "Potato"); }
            GameState::seasonString = "Spring"; GameState::season = 0; GameState::day = 1;
            const auto pass = [&](int hours) { for (int t = 0; t < hours * 5; ++t) { feed(); feed(); advance(manager, 120); calm.update(game, true, none, shelter); GameState::day = 2; } };
            const auto leaving = [&] { int n = 0; for (auto* farm : fm->allFarms()) n += farm->runningOut(); return n; };
            const auto sum = [&] { const auto y = FarmManager::fields(game); const int n = int(game->gm()->gnomes().size()); return qMin(y.drinks / FarmManager::Yield::thirst(n), 1 - y.missingFood(n, 1) / FarmManager::Yield::hunger(n) + (y.enough(n, 1) ? 1 : 0)); };
            const auto enough = [&](double target = 1) { return FarmManager::fields(game).enough(int(game->gm()->gnomes().size()), target); };
            pass(30);
            require(fm->countFarms() == 6 && !leaving(), "Gave a field up too early");
            std::printf("Fields cover %.2f of the need\n", sum());
            GameState::tick += FarmManager::EnoughDays * FarmManager::DayTicks;
            pass(1);
            require(leaving() == 1 && !fm->getFarm(players)->runningOut() && calm.status.contains("given up"), "Nothing was given up, or the wrong field");
            // The only fruit is never given up, not even if it is the weakest or belongs to the manager.
            {
                FarmManager all = calm;
                all.own.insert(players);
                auto without = FarmManager::fields(game, fm->getFarm(players));
                require(without.food > 0 && !without.enough(settlers, .1), "Vegetables count as drinks");
            }
            // Short again: it is planted once more.
            calm.update(game, true, needs, shelter);
            GameState::tick += 120;
            calm.update(game, true, needs, shelter);
            require(!leaving(), "A field that is needed again still runs out");
            pass(1);
            GameState::tick += (FarmManager::EnoughDays + 1) * FarmManager::DayTicks;
            pass(1);
            require(leaving() == 1, "Did not start again");
            Farm* going = nullptr;
            for (auto* farm : fm->allFarms()) if (farm->runningOut()) going = farm;
            require(Farm(going->serialize().toMap(), game).runningOut(), "Running out is not saved");
            const int vegetables = int(game->inv()->itemCount("Vegetable", "Potato"));
            for (int i = 0; i < 12 && fm->countFarms() == 6; ++i) pass(12);
            std::printf("Given up: %d farms left, %d potatoes more, %.2f of the need\n", fm->countFarms(), int(game->inv()->itemCount("Vegetable", "Potato")) - vegetables, sum());
            require(fm->countFarms() == 5, "The field was never cleared");
            for (int i = 0; i < 12; ++i) { GameState::tick += FarmManager::ShrinkDays * FarmManager::DayTicks; pass(12); }
            std::printf("In the end: %d farms, %.2f of the need, %d leaving\n", fm->countFarms(), sum(), leaving());
            require(enough(1 + FarmManager::Reserve) && !enough(1.6) && fm->countFarms() == 4 && fm->getFarm(players), "Gave up too much, too little or the player's field");

            // The player wants more than needed: planted again without a shortage.
            const int less = plots();
            calm.addZone(drawn);
            for (int i = 0; i < 60; ++i) { Position spot = home; game->inv()->createItem(spot, "Seed", i % 3 ? "Potato" : "Strawberry"); }
            calm.adjustSurplus(1); calm.adjustSurplus(1);
            pass(3);
            std::printf("Surplus: %d plots before, %d now, %s\n", less, plots(), qPrintable(calm.status));
            require(plots() > less, "The surplus is not grown");
            calm.adjustSurplus(-1); calm.adjustSurplus(-1);

            // A farmstead takes over.
            calm.useHome = true;
            calm.toggleSwap();
            const int then = plots();
            for (int i = 0; i < 400; ++i) { Position spot = home; game->inv()->createItem(spot, "Seed", "Onion"); }
            for (int i = 0; i < 12; ++i) { Position spot = home; game->inv()->createItem(spot, "Plank", "Pine"); }
            GameState::tick += (FarmManager::EnoughDays + 1) * FarmManager::DayTicks;
            const auto shop = [&]() -> Workshop* { for (auto* one : game->wsm()->workshops()) if (one->type() == "Farmstead") return one; return nullptr; };
            pass(1);
            std::printf("Swap: %s\n", qPrintable(calm.status));
            FarmManager saved;
            saved.restore();
            require(saved.swap && !saved.surplus, "The new switches are not saved");
            for (int i = 0; i < 40 && !shop(); ++i) pass(3);
            require(shop(), "No farmstead was built");
            for (int i = 0; i < 14; ++i) { GameState::tick += FarmManager::ShrinkDays * FarmManager::DayTicks; pass(12); }
            std::printf("Farmstead stands: %d plots before, %d after, fields cover %.2f\n", then, plots(), sum());
            require(plots() < then && !enough() && fm->getFarm(players), "The farmstead replaces nothing");
        }

        // Alerts: a raid, a fight, starvation and a death are each told once.
        const auto collect = [&](int ticks) {
            QStringList told;
            for (int i = 0; i < ticks; i += 10) { advance(manager, 10); shelter.watch(game); const auto was = alerts.list.size() ? alerts.list.first().tick : 0;
                alerts.update(game, fields); for (const auto& a : alerts.list) if (a.tick > was) told << a.text; }
            return told;
        };
        feed();
        collect(200);
        auto* hungry = game->gm()->gnomes()[1];
        hungry->addNeed("Hunger", -60);
        auto told = collect(60);
        require(told.filter("is starving").size() == 1, "Starvation was not reported once");
        feed(); feed();
        auto* raider = game->cm()->monster(game->cm()->addCreature(CreatureType::MONSTER, "Goblin", spare, Gender::MALE, true, false, 1));
        raider->setRaider();
        told = collect(900);
        std::printf("Raid: %s\n", qPrintable(told.join(" | ")));
        require(told.filter("Raid!").size() == 1 && told.filter("under attack").isEmpty(), "One raid must give one alert");
        auto* victim = game->gm()->gnomes()[2];
        const auto name = victim->name();
        while (!victim->isDead()) { victim->attack(DT_SLASH, AH_HIGH, 500, 60, victim->getPos(), 0); advance(manager, 2); }
        told = collect(60);
        require(told.filter(name + " has died").size() == 1, "A death was not reported once");
        connector->onEndGame();
        Global::cfg = nullptr;
        qunsetenv("KNOMIRA_TEST_DATA_ROOT");
        std::puts("PASS: self-running fields and alerts.");
        return 0;
    } catch (const std::exception& error) {
        std::fflush(stdout);
        std::fprintf(stderr, "Fields: %s\n", error.what());
        std::fflush(stderr);
        std::_Exit(1);
    }
}
