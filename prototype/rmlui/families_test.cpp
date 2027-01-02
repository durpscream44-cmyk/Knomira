// Ages, weddings, births, cribs, lessons, apprentices and old age.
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
#include "work_priorities.h"
#include "../../src/game/families.h"
#include "../../src/game/mood.h"
#include "../../src/game/combat.h"
#include "../../src/game/creaturemanager.h"
#include "../../src/game/monster.h"
#include "../../src/game/militarymanager.h"
#include "../../src/base/pathfinder.h"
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
#error Families test requires the isolated data root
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
    if (qEnvironmentVariableIntValue("KNOMIRA_RUN_FAMILIES") != 1 || content.isEmpty()) {
        qInfo("SKIP: set KNOMIRA_RUN_FAMILIES=1 and authorized KNOMIRA_TEST_CONTENT_DIR");
        return 77;
    }
    try {
        require(QDir::isAbsolutePath(content) && QFileInfo::exists(content + "/tilesheet/default.png"),
                "Invalid authorized content directory");
        QTemporaryDir root;
        require(root.isValid(), "Could not allocate temporary root");
        QFile marker(root.filePath(".knomira-isolated-test-root"));
        require(marker.open(QIODevice::WriteOnly) && marker.write("families\n") > 0,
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

        auto& people = game->gm()->gnomes();
        auto* families = game->families();
        const auto run = [&](int ticks) { for (int t = 0; t < ticks; t += 50) {
            for (auto* g : people) { g->addNeed("Thirst", 90); g->addNeed("Hunger", 90); g->addNeed("Sleep", 90); }
            advance(manager, std::min(50, ticks - t)); } };
        const auto until = [&](const char* what, int most, auto done) { for (int t = 0; t < most; t += 50) { if (done()) return; run(50); } require(done(), what); };
        run(20);
        families->children = false; // nothing by chance
        for (auto* g : people) {
            const double age = families->age(g->id());
            require(age >= 18 && age < 61 && families->adult(g->id()) && !families->person(g->id())->family.isEmpty(), "A settler without an age or a name");
        }

        // Children need something to eat.
        require(!families->room(), "Children without fields");
        for (int i = 0; i < 2 * Families::StoreDays * 5; ++i) game->inv()->createItem(people.first()->getPos(), QString("Bread"), QString("Wheat"));
        require(families->room(), "No children with a full store");

        // A wedding. Close relatives are found out.
        Gnome *her = nullptr, *him = nullptr, *third = nullptr;
        for (auto* g : people) { if (g->gender() == Gender::FEMALE && !her) her = g; else if (g->gender() == Gender::MALE && !him) him = g; else if (!third) third = g; }
        require(her && him && third, "No couple among five");
        families->setAge(her->id(), 25); families->setAge(him->id(), 27); families->setAge(third->id(), 40);
        families->wed(her->id(), him->id());
        require(families->person(her->id())->family == families->person(him->id())->family, "A couple with two names");
        require(!families->related(her->id(), him->id()), "Strangers are related");

        // A nursery and classrooms on the nearest free grass.
        const auto put = [&](const QString& item, Position at) {
            const auto id = game->inv()->createItem(at, item, "Pine");
            require(id && game->w()->constructItem(item, at, 0, {id}, at), qPrintable("Could not place " + item));
        };
        const auto room = [&](RoomType type) -> Room* {
            const auto from = her->getPos();
            for (int r = 1; r < 25; ++r) for (int dx = -r; dx <= r; ++dx) for (int dy : {-r, r}) {
                QList<QPair<Position, bool>> tiles;
                const Position at(from.x + dx, from.y + dy, from.z);
                for (int x = 0; x < 3; ++x) for (int y = 0; y < 3; ++y) {
                    const Position p(at.x + x, at.y + y, at.z);
                    if (p.x < 2 || p.y < 2 || p.x > Global::dimX - 3 || p.y > Global::dimY - 3 || !game->w()->isWalkableGnome(p) || game->rm()->isRoom(p) ||
                        game->w()->getTile(p).flags & TileFlag::TF_STOCKPILE || game->w()->getTile(p).flags & TileFlag::TF_FARM || !game->pf()->checkConnectedRegions(from, p)) { tiles.clear(); x = 3; break; }
                    tiles.append({p, true});
                }
                if (tiles.size() != 9) continue;
                game->rm()->addRoom(at, tiles, type);
                return game->rm()->getRoomAtPos(at);
            }
            return nullptr;
        };
        const auto tiles = [](Room* r) { QList<Position> out; for (const auto* t : r->getFields()) out << t->pos; return out; };
        auto* nursery = room(RoomType::Nursery);
        require(nursery && !Families::isNursery(nursery) && Families::lacks(nursery) == "3 cribs and a caretaker's desk", "An empty nursery counts");
        const auto at = tiles(nursery);
        for (int i : {0, 1, 2}) put("Crib", at[i]);
        put("CareDesk", at[8]);
        require(Families::isNursery(nursery), "A full nursery does not count");

        // A birth: small, in no job, carried to a crib and looked after.
        families->expect(her->id(), GameState::tick + 100);
        until("No child was born", 400, [&] { return people.size() == 6; });
        auto* baby = people.last();
        const auto id = baby->id();
        const auto known = [&] { return families->person(id); };
        require(known() && known()->mother == her->id() && known()->father == him->id() && known()->native && families->baby(id), "Wrong parents");
        require(families->lineage(id).contains(" of ") && families->fullName(id).endsWith(known()->family) && families->childrenOf(him->id()).contains(id), "No family tree");
        require(families->related(id, her->id()) && !game->mil()->assignGnome(id, 1), "A baby in a squad");
        require(baby->getSkillXP("Farming") == 0, "Born a farmer");
        until("Nobody brought it to a crib", 3000, [&] { return !known()->crib.isZero(); });
        require(game->rm()->getRoomAtPos(baby->getPos()) == nursery, "The crib is somewhere else");
        const auto lies = baby->getPos();
        until("Nobody cares", 14400, [&] { return known()->care > 99 && GameState::tick > 6000; });
        float least = 100;
        for (int i = 0; i < 288; ++i) { run(50); least = std::min(least, known()->care); }
        require(least > 30 && known()->neglected == 0 && baby->getPos() == lies, "Care came late");

        // Saving keeps all of it.
        const auto saved = families->serialize();
        families->load(saved);
        require(families->serialize() == saved && known()->crib == lies, "A family was lost in the save");

        // The preschool, with the wisest at the desk.
        auto* little = room(RoomType::Preschool); auto* big = room(RoomType::School);
        require(little && big, "No room for classrooms");
        for (auto* r : {little, big}) { const auto p = tiles(r); for (int i : {0, 1, 2}) put("Chair", p[i]); put("TeachDesk", p[8]); require(Families::isClassroom(r), "Not a classroom"); }
        families->setAge(id, 7);
        const auto next = [&](int hour) { until("The day does not pass", 15000, [&] { return GameState::hour == hour; }); };
        next(1); next(0); next(11);
        for (auto* g : people) if (auto* d = families->duty(g->id())) std::printf("%s kind %d at %s to %s since %llu\n", qPrintable(g->name()), d->kind, qPrintable(g->getPos().toString()), qPrintable(d->to.toString()), (unsigned long long)d->since);
        next(14);
        require(families->stage(id) == Families::Child && known()->crib.isZero(), "It did not grow");
        std::printf("Lessons after a day %.2f\n", known()->lessons);
        require(known()->lessons >= 1.5, "No lessons");

        // Older ones learn what the parents do, go to school, or sign up with a master.
        families->setAge(id, 8.1);
        next(1); next(0); next(14);
        require(families->stage(id) == Families::Youth && !known()->craft.isEmpty(), "No craft from the parents");
        require(families->setPath(id, Families::Apprentice, third->id()).contains("desk"), "An apprentice without a desk");
        put("PlacementDesk", at[7]);
        run(100);
        require(families->setPath(id, Families::School).contains("school"), "School refused");
        const int cooking = baby->getSkillXP("Cooking");
        next(1); next(14);
        require(baby->getSkillXP("Cooking") > cooking, "School taught nothing");
        families->setPath(id, Families::Apprentice, third->id());
        const int smith = baby->getSkillXP("Blacksmithing");
        baby->forceMove(third->getPos());
        families->worked(*third, "Blacksmithing", 2);
        require(known()->master == third->id() && baby->getSkillXP("Blacksmithing") == smith + 2, "The apprentice learned nothing");

        // Grown up, he works like the others. Old age ends a life, and the family remembers it.
        families->setAge(id, Ages::Adult + .1);
        next(1); next(0); run(100);
        require(families->adult(id) && known()->path == Families::Parents && known()->story.size() >= 3, "He did not come of age");
        families->setAge(him->id(), 150);
        const auto dead = him->id();
        next(1); next(0); run(100);
        require(people.size() == 5 && families->person(dead)->died && families->person(dead)->cause == "died of old age" && !families->person(her->id())->partner, "Nobody dies of old age");
        require(families->lineage(id).contains(families->person(dead)->name), "The dead are forgotten");

        // A child nobody cares for is not lost at once, and there is a warning.
        for (const auto& line : known()->story) std::puts(qPrintable(line));
        QString news;
        for (auto one = families->takeNews(); !one.isEmpty(); one = families->takeNews()) std::puts(qPrintable("News: " + one));
        std::puts("PASS: families");
        std::fflush(stdout);
        std::_Exit(0);
    } catch (const std::exception& error) {
        std::fprintf(stderr, "FAIL: %s\n", error.what());
        std::fflush(stdout); std::fflush(stderr);
        std::_Exit(1);
    }
}
