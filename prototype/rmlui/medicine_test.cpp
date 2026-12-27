// Medics, bandages and first aid.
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
#include "../../src/game/medicine.h"
#include "../../src/game/combat.h"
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
#error Medicine test requires the isolated data root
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

// Reaches the protected body without a test-only accessor in the engine.
struct Body : Creature { static Anatomy& of(Creature* c) { return c->*&Body::m_anatomy; } };

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    qputenv("ALSOFT_DRIVERS", "null");
    QApplication app(argc, argv);
    const QString content = qEnvironmentVariable("KNOMIRA_TEST_CONTENT_DIR");
    if (qEnvironmentVariableIntValue("KNOMIRA_RUN_MEDICINE") != 1 || content.isEmpty()) {
        qInfo("SKIP: set KNOMIRA_RUN_MEDICINE=1 and authorized KNOMIRA_TEST_CONTENT_DIR");
        return 77;
    }
    try {
        require(QDir::isAbsolutePath(content) && QFileInfo::exists(content + "/tilesheet/default.png"),
                "Invalid authorized content directory");
        QTemporaryDir root;
        require(root.isValid(), "Could not allocate temporary root");
        QFile marker(root.filePath(".knomira-isolated-test-root"));
        require(marker.open(QIODevice::WriteOnly) && marker.write("medicine\n") > 0,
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
        auto* medicine = game->medicine();
        const auto body = [](Gnome* g) -> Anatomy& { return Body::of(g); };
        const auto feed = [&] { for (auto* g : people) { g->addNeed("Thirst", 90); g->addNeed("Hunger", 90); g->addNeed("Sleep", 90); } };
        // Cuts until the body loses this much blood per tick.
        const auto bleed = [&](Anatomy& a, float rate) {
            Equipment bare;
            for (int i = 0; i < 200 && a.bleeding() < rate; ++i) a.damage(&bare, DT_SLASH, AH_LOW, i % 2 ? AS_LEFT : AS_RIGHT, 12);
            require(a.bleeding() >= rate && !(a.status() & AS_DEAD), "Could not wound");
        };
        const auto heal = [&] { for (auto* g : people) { Anatomy fresh; fresh.init("Humanoid", false); body(g) = fresh; } };
        const auto run = [&](int ticks) { for (int t = 0; t < ticks; t += 50) { feed(); advance(manager, 50); } };
        run(200);

        // Anatomy alone: three wounds kill, one does not.
        Anatomy one, three;
        for (auto* a : {&one, &three}) a->init("Humanoid", false);
        bleed(one, 0.5); bleed(three, 1.5);
        for (int i = 0; i < 9000; ++i) { one.statusChanged(); three.statusChanged(); }
        require(!(one.status() & AS_DEAD) && (three.status() & AS_DEAD), "Bleeding rules changed");

        // A dressing adds half again to a night's healing and survives a save.
        Anatomy plain;
        plain.init("Humanoid", false);
        Equipment bare;
        for (int i = 0; i < 100 && plain.worstPart() > 0.5; ++i) plain.damage(&bare, DT_BLUNT, AH_LOW, AS_LEFT, 6);
        Anatomy dressed;
        dressed.deserialize(plain.serialize());
        dressed.dress();
        const float before = plain.worstPart();
        for (int i = 0; i < 4800; ++i) {
            plain.heal(); dressed.heal();
            if (i == 2400) { const auto saved = dressed.serialize(); dressed.deserialize(saved); }
        }
        std::printf("One night: %.2f, plain %.2f, dressed %.2f\n", before, plain.worstPart(), dressed.worstPart());
        require(!dressed.dressed() && dressed.worstPart() - before > 1.2 * (plain.worstPart() - before), "The dressing does not help");

        // Three wounds and bandages in the stock: one bandage, and the patient lives.
        auto* patient = people[0];
        const auto stock = [&] { return int(game->inv()->itemCount("Bandage", "any")); };
        const QString cloth = [&] { for (const auto& row : DB::selectRows("Materials")) if (row.value("Type").toString() == "Cloth") return row.value("ID").toString(); return QString(); }();
        for (int i = 0; i < 3; ++i) game->inv()->createItem(people[1]->getPos(), "Bandage", cloth);
        require(stock() == 3, "No bandages");
        bleed(body(patient), 1.5);
        int waited = 0;
        while (body(patient).bleeding() > 0 && waited < 2000) { run(50); waited += 50; }
        std::printf("With a bandage: %d ticks, %d left, treated %d\n", waited, stock(), int(medicine->treated));
        require(waited < 1000 && medicine->bandages == 1 && stock() == 2, "The wounded settler was not bandaged once");
        run(100);
        for (auto* g : people) require(g->carriedItems().isEmpty() || !game->inv()->itemSID(g->carriedItems().first()).contains("Bandage"), "A medic keeps a bandage");
        require(!patient->isDead(), "The patient died");

        // Calm wounds: only a settler with the skill dresses them, and only on the hour.
        heal();
        for (auto* g : people) { auto order = g->skillPrios(); order.removeAll("Medic"); g->setSkillPrios(order); }
        Equipment none;
        for (int i = 0; i < 100 && body(patient).worstPart() > 0.5; ++i) body(patient).damage(&none, DT_BLUNT, AH_LOW, AS_LEFT, 6);
        body(patient).stopBleeding();
        run(1300);
        require(stock() == 2 && !body(patient).dressed(), "Someone without the skill dressed a wound");
        WorkPriorities work;
        work.setLevel(game, people[2], "Medic", 10);
        require(people[2]->skillPrios().first() == "Medic", "The jobs screen cannot choose a medic");
        run(1300);
        std::printf("Calm wound: %d bandages left, worst %.2f\n", stock(), body(patient).worstPart());
        require(stock() == 1 && people[2]->getSkillXP("Medic") > 0, "The medic did not dress the wound");

        // Everyone bleeds at once, one bandage: all live.
        heal();
        for (auto* g : people) bleed(body(g), 1.5);
        for (int i = 0; i < 40; ++i) { run(100); if (qEnvironmentVariableIsSet("KNOMIRA_TRACE")) { std::printf("T%d", i); for (auto* g : people) { auto* t = medicine->treatment(g->id()); std::printf(" %.2f/%d%s", body(g).bleeding(), int(body(g).status()), t ? t->patient == g->id() ? "s" : "m" : ""); } std::printf("\n"); } }
        int alive = 0;
        for (auto* g : people) alive += !g->isDead() && body(g).bleeding() < 0.5;
        std::printf("All wounded: %d of 5 live, %d bandages left, treated %d\n", alive, stock(), int(medicine->treated));
        require(medicine->bandages == 3, "One bandage was used more than once");
        require(alive == 5 && stock() == 0, "First aid did not save everyone");

        // Not next to an enemy, and an unused bandage is free again.
        heal();
        game->inv()->createItem(people[1]->getPos(), "Bandage", cloth);
        const auto done = medicine->treated;
        bleed(body(patient), 1.0);
        require(game->combat()->enemyWithin(patient->getPos(), 3) == false, "Unexpected enemy");
        advance(manager, 21);
        int medics = 0;
        for (auto* g : people) if (medicine->treatment(g->id())) { ++medics; }
        require(medics <= 1, "More than one medic for one patient");
        body(patient).stopBleeding();
        run(1500);
        for (const auto item : game->inv()->getClosestItems(people[1]->getPos(), true, "Bandage", "any", 5)) require(!game->inv()->isInJob(item), "A bandage stayed reserved");
        std::printf("Afterwards: %d bandages, treated %d more\n", stock(), int(medicine->treated - done));
        connector->onEndGame();
        Global::cfg = nullptr;
        qunsetenv("KNOMIRA_TEST_DATA_ROOT");
        std::puts("PASS: medics, bandages and first aid.");
        return 0;
    } catch (const std::exception& error) {
        std::fflush(stdout);
        std::fprintf(stderr, "Medicine: %s\n", error.what());
        std::fflush(stderr);
        std::_Exit(1);
    }
}
