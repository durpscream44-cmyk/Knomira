// Sworn enemies that return, beasts that come back, the chronicle and what is carved in stone.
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
#include "../../src/game/animal.h"
#include "../../src/game/chronicle.h"
#include "../../src/game/grudges.h"
#include "chronicle_board.h"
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
#include <QImage>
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
#error Stories test requires the isolated data root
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
    if (qEnvironmentVariableIntValue("KNOMIRA_RUN_STORIES") != 1 || content.isEmpty()) {
        qInfo("SKIP: set KNOMIRA_RUN_STORIES=1 and authorized KNOMIRA_TEST_CONTENT_DIR");
        return 77;
    }
    try {
        require(QDir::isAbsolutePath(content) && QFileInfo::exists(content + "/tilesheet/default.png"),
                "Invalid authorized content directory");
        QTemporaryDir root;
        require(root.isValid(), "Could not allocate temporary root");
        QFile marker(root.filePath(".knomira-isolated-test-root"));
        require(marker.open(QIODevice::WriteOnly) && marker.write("stories\n") > 0,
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

        const auto folk = [&]() -> QList<Gnome*>& { return game->gm()->gnomes(); };
        auto& people = folk();
        auto* families = game->families();
        families->children = false;
        auto* grudges = game->grudges();
        auto* story = game->chronicle();
        const auto until = [&](const char* what, int most, auto done) {
            for (int t = 0; t < most; t += 20) {
                if (done()) return;
                for (auto* g : folk()) { g->addNeed("Thirst", 90); g->addNeed("Hunger", 90); g->addNeed("Sleep", 90); }
                advance(manager, 20);
            }
            require(done(), what);
        };
        advance(manager, 20);
        const auto at = people.first()->getPos();
        QList<Position> room;
        for (int y = -9; y < 10; ++y) for (int x = -9; x < 10; ++x) {
            const Position here(at.x + x, at.y + y, at.z);
            if (here.valid() && game->w()->isWalkableGnome(here) && !(game->w()->getTileFlag(here) & TileFlag::TF_OCCUPIED) && !game->w()->getTile(here).wallType) room << here;
        }
        require(room.size() > 30, "No room");
        const auto place = [&](const QString& item) {
            for (const auto& here : room) {
                if (game->w()->getTile(here).wallType || !game->w()->isWalkable(here)) continue;
                const unsigned int id = game->inv()->createItem(here, item, QString("Granite"));
                require(id && game->w()->constructItem(item, here, 0, QList<unsigned int>{id}, here), qPrintable("Could not place " + item));
                return here;
            }
            throw std::runtime_error("No tile left");
        };
        const auto raider = [&](Position where) {
            auto* one = game->cm()->monster(game->cm()->addCreature(CreatureType::MONSTER, "Goblin", where, Gender::MALE, true, false, 1));
            require(one, "No raider");
            one->setRaider(); one->setRealm(0);
            return one;
        };

        // One who kills has a name from then on, and the family has a grudge.
        auto* victim = people.at(0); auto* widow = people.at(1); auto* other = people.at(2);
        families->setAge(victim->id(), 30); families->setAge(widow->id(), 30);
        families->wed(victim->id(), widow->id());
        const auto dead = victim->id(), left = widow->id(), third = other->id();
        auto* killer = raider(room.last());
        AttackResult blow; blow.hit = blow.killed = true;
        grudges->struck(*killer, *victim, blow);
        victim->die();
        require(killer->sworn() == 0 && grudges->foes().size() == 1 && killer->name().contains("the Killer"), "The killer has no name");
        require(grudges->hates(*widow, *killer) && !grudges->hates(*other, *killer), "The wrong ones hate it");
        killer->giveUp();
        until("The killer did not leave", 15000, [&] { return grudges->foes().first().state == Foe::Away; });
        require(grudges->chance(0) == 0, "Back on the same day");

        // It is kept in the save, and comes back after a year.
        auto saved = grudges->serialize();
        auto list = saved["Foes"].toList(); auto entry = list[0].toMap(); entry["Seen"] = 0; list[0] = entry; saved["Foes"] = list;
        const auto tick = GameState::tick; GameState::tick = 60ull * Global::util->ticksPerDay + tick;
        grudges->load(saved);
        const int chance = grudges->chance(0), who = grudges->pick(0);
        GameState::tick = tick;
        require(who == 0 && chance >= Grudges::Base && chance <= Grudges::Most && grudges->pick(1) < 0, "It never comes back");
        auto* again = raider(room.last());
        grudges->join(*again, who);
        const auto name = grudges->foes().first().full();
        require(again->name().startsWith(name) && grudges->named(*again) && grudges->foes().first().visits == 1 && grudges->takeNews().contains("is back"), "Back without a word");
        for (const auto& line : ChronicleBoard::enemies(game)) std::puts(qPrintable(line));
        again->forceMove(game->gm()->gnome(left)->getPos());
        again->addAggro(left, 50);
        again->kill(false);
        until("Nobody noticed its end", 200, [&] { return grudges->foes().first().state == Foe::Slain; });
        require(story->trophies().size() == 1 && !story->trophies().first().beast, "No trophy");

        // There is a picture for each of them.
        const QImage sheet(content + "/tilesheet/knomira.png");
        require(!sheet.isNull() && sheet.width() == DB::selectRows("BaseSprites", "Tilesheet", "knomira.png").size() * 32, "The pictures of the new furniture are broken");

        // What is set up tells of it.
        const auto altar = place("WeaponAltar"), statue = place("VictoryStatue"), tomb = place("Tomb"), wall = place("Monument");
        for (const auto& stone : {altar, statue, tomb, wall}) std::puts(qPrintable("Carved: " + story->inscription(stone)));
        require(story->inscription(altar).contains(name) && story->inscription(statue).contains("slew " + name), "Nothing of it on the altar or the statue");
        require(story->inscription(tomb).contains(families->fullName(dead)) && !story->inscription(wall).contains("waiting"), "Wrong tomb or wall");
        require(story->inscription(place("TrophyMount")).contains("Nothing"), "A mount without a beast");

        // A beast that tasted blood slips away and returns.
        QString kind;
        for (const auto& id : DB::ids("Animals")) if (id.contains("Bear")) { kind = id; break; }
        require(!kind.isEmpty(), "No bears");
        auto* bear = game->cm()->animal(game->cm()->addCreature(CreatureType::ANIMAL, kind, room.last(), Gender::MALE, true, false));
        grudges->struck(*bear, *game->gm()->gnome(third), blow);
        const int beast = bear->sworn();
        require(beast == 1 && grudges->foes().at(1).beast && bear->name().contains("the Man-Eater"), "The bear has no name");
        bear->destroy();
        advance(manager, 20);
        saved = grudges->serialize(); list = saved["Foes"].toList(); entry = list[1].toMap(); entry["State"] = int(Foe::Away); list[1] = entry; saved["Foes"] = list; grudges->load(saved);
        require(grudges->comeBack(beast), "The bear stays away");
        Animal* back = nullptr;
        for (auto* one : game->cm()->animals()) if (one->sworn() == beast) back = one;
        require(back && back->name() == grudges->foes().at(1).full() && grudges->takeNews().contains("has returned"), "Nobody saw the bear return");
        back->kill(false);
        until("The bear lives", 200, [&] { return grudges->foes().at(1).state == Foe::Slain; });
        const auto head = place("TrophyMount");
        std::puts(qPrintable("Carved: " + story->inscription(head)));
        require(story->inscription(head).contains("head of"), "No head on the wall");

        // All of it is still there after loading, and the returned raider keeps its number.
        auto* guest = raider(room.last());
        guest->setSworn(0);
        const auto crib = place("Crib"), desk = place("TeachDesk");
        const auto carvings = QStringList{story->inscription(altar), story->inscription(tomb), story->inscription(head)};
        manager.setPaused(true);
        connector->onSaveGame();
        QString folder = canonical + "/save";
        for (int depth = 0; depth < 2; ++depth) {
            const auto entries = QDir(folder).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Time);
            require(!entries.isEmpty(), "No save was written");
            folder += "/" + entries.first();
        }
        std::printf("Saved in %s\n", qPrintable(folder));
        connector->onEndGame();
        connector->onLoadGame(folder);
        game = manager.game();
        require(game, "Could not load the save");
        families = game->families(); grudges = game->grudges(); story = game->chronicle();
        require(carvings == QStringList{story->inscription(altar), story->inscription(tomb), story->inscription(head)} && story->trophies().size() == 2, "The stones are blank after loading");
        int known = 0;
        for (auto* one : game->cm()->monsters()) if (one->sworn() == 0) { ++known; one->destroy(); }
        require(known == 1 && grudges->foes().size() == 2, "The enemy is a stranger after loading");
        Q_UNUSED(crib); Q_UNUSED(desk);

        // Three on show make a hall to be proud of.
        game->rm()->addRoom(at, {{altar, true}, {statue, true}, {head, true}}, RoomType::TrophyHall);
        until("No pride in the hall", 15000, [&] { return story->hall() == 3; });
        game->w()->deconstruct(head, head, true);
        require(story->inscription(head).isEmpty() && !story->trophies().last().at, "The trophy is gone for good");

        // Old enemies die, and sometimes a child goes on.
        saved = grudges->serialize(); list = saved["Foes"].toList(); entry = list[0].toMap();
        entry["State"] = int(Foe::Away); entry["Born"] = -1000000000ll; list = {};
        for (int i = 0; i < 20; ++i) list << entry;
        saved["Foes"] = list; grudges->load(saved);
        grudges->yearPassed();
        int heirs = 0, gone = 0;
        for (const auto& foe : grudges->foes()) { heirs += foe.generation == 2 && foe.title.startsWith("child of") && foe.haters.contains(left); gone += foe.state == Foe::Died; }
        require(gone == 20 && heirs > 2 && heirs < 18, "No heirs, or too many");

        // The same news is worth less each time.
        const int first = story->tell("sandwich", 5, "A legendary sandwich."), second = story->tell("sandwich", 5, "Another one.");
        require(first == 7 && second == 3 && story->tell("sandwich", 5, "And again.") < Chronicle::Worthy, "Every sandwich is told");
        for (int i = 0; i < 20; ++i) story->tell(QString("kind%1").arg(i), 1 + i % 8, "Something.");
        int count = 0; for (const auto& tale : story->tales()) count += tale.year == int(GameState::year);
        require(count == Chronicle::PerYear, "The chronicle has no end");
        const auto book = story->serialize(); story->load(book);
        require(story->serialize() == book, "The chronicle is not kept");
        for (const auto& line : ChronicleBoard::page(game, 0)) std::puts(qPrintable(line));
        std::puts("PASS: stories");
        std::fflush(stdout);
        std::_Exit(0);
    } catch (const std::exception& error) {
        std::fprintf(stderr, "FAIL: %s\n", error.what());
        std::fflush(stdout); std::fflush(stderr);
        std::_Exit(1);
    }
}
