// Combat damage regressions: armor, destroyed parts, punches and reloaded weapons.
#include <QPointer>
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
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>

#ifndef KNOMIRA_ISOLATED_TEST_DATA_ROOT
#error Combat test requires the isolated data root
#endif

static void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    qputenv("ALSOFT_DRIVERS", "null");
    QApplication app(argc, argv);
    const QString content = qEnvironmentVariable("KNOMIRA_TEST_CONTENT_DIR");
    if (qEnvironmentVariableIntValue("KNOMIRA_RUN_COMBAT") != 1 || content.isEmpty()) {
        qInfo("SKIP: set KNOMIRA_RUN_COMBAT=1 and authorized KNOMIRA_TEST_CONTENT_DIR");
        return 77;
    }
    try {
        require(QDir::isAbsolutePath(content) && QFileInfo::exists(content + "/tilesheet/default.png"),
                "Invalid authorized content directory");
        QTemporaryDir root;
        require(root.isValid(), "Could not allocate temporary root");
        QFile marker(root.filePath(".knomira-isolated-test-root"));
        require(marker.open(QIODevice::WriteOnly) && marker.write("combat-damage\n") > 0,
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
        auto* settings = Global::newGameSettings;
        settings->setSeed("120531");
        settings->setKingdomName("Combat Damage");
        settings->setWorldSize(64);
        settings->setZLevels(130);
        settings->setGround(100);
        settings->setNumGnomes(1);
        settings->setPeaceful(true);
        settings->setOceanSize(0);
        settings->setRivers(0);
        std::srand(120531);
        connector->onStartNewGame();
        auto* game = manager.game();
        require(game && game->gm()->gnomes().size() == 1, "Could not start test colony");

        const auto hp = [](const Anatomy& body, CreaturePart id) {
            for (const auto& part : body.serialize().value("Parts").toList())
                if (part.toMap().value("ID").toInt() == int(id)) return part.toMap().value("HP").toFloat();
            throw std::runtime_error("Missing body part");
        };
        // Head hits are deterministic. A blow weaker than the armor must do nothing.
        Equipment bare, plate;
        plate.head.itemID = 1;
        plate.head.item = "PlateHelm";
        const float reduction = plate.getDamageReduction(CP_HEAD);
        require(reduction > 1, "Plate has no damage reduction");
        Anatomy body;
        body.init("Humanoid", false);
        const float head = hp(body, CP_HEAD);
        body.damage(&plate, DT_BLUNT, AH_HIGH, AS_FRONT, 1);
        require(hp(body, CP_HEAD) == head && body.status() == AS_HEALTHY, "Armor changed a stopped hit");
        body.damage(&bare, DT_BLUNT, AH_HIGH, AS_FRONT, 3);
        body.damage(&plate, DT_BLUNT, AH_HIGH, AS_FRONT, 1);
        require(hp(body, CP_HEAD) == head - 3, "Armor healed the target");
        body.damage(&plate, DT_BLUNT, AH_HIGH, AS_FRONT, int(reduction) + 4);
        require(hp(body, CP_HEAD) < head - 3, "Armor stopped a hit it should not");

        // Low hits wear out feet, then legs, then the torso. Parts must never recover
        // and total health must fall by exactly the damage dealt.
        std::srand(1);
        Anatomy legs;
        legs.init("Humanoid", false);
        const QList<CreaturePart> parts{CP_TORSO, CP_LEFT_LEG, CP_RIGHT_LEG, CP_LEFT_FOOT, CP_RIGHT_FOOT};
        QMap<int, float> last;
        for (auto id : parts) last[int(id)] = hp(legs, id);
        int hits = 0;
        while (!(legs.status() & AS_DEAD) && hits < 1000) {
            legs.damage(&bare, DT_BLUNT, AH_LOW, AS_FRONT, 5);
            ++hits;
            float dealt = 0;
            for (auto id : parts) {
                const float now = hp(legs, id);
                require(now <= last[int(id)], "A destroyed part recovered");
                dealt += last[int(id)] - now;
                last[int(id)] = now;
            }
            require(dealt == 5 || (legs.status() & AS_DEAD), "Damage did not reach the body");
        }
        require(legs.status() & AS_DEAD, "Repeated hits never became fatal");
        std::printf("Repeated 5 damage low hits were fatal after %d\n", hits);

        // Fists use Strength from creation and after loading.
        auto* gnome = game->gm()->gnomes().first();
        const int strength = gnome->attribute("Str");
        const auto damage = [](Gnome* g) { return g->rightHandAttackValue().toInt(); };
        require(strength > 0 && damage(gnome) == strength, "New settler punch is not Strength");
        QVariantMap saved;
        gnome->serialize(saved);
        Gnome bareHands(saved, game);
        require(damage(&bareHands) == strength, "Loading changed punch damage");
        // A saved armed settler keeps weapon damage.
        saved["rightHandArmed"] = true;
        saved["rightHandAttackValue"] = strength + 17;
        Gnome armed(saved, game);
        require(damage(&armed) == strength + 17, "Loading replaced weapon damage with a punch");
        std::printf("Strength %d punch kept across loading\n", strength);

        connector->onEndGame();
        Global::cfg = nullptr;
        qunsetenv("KNOMIRA_TEST_DATA_ROOT");
        std::puts("PASS: combat damage regressions.");
        return 0;
    } catch (const std::exception& error) {
        std::fprintf(stderr, "Combat damage: %s\n", error.what());
        std::fflush(stderr);
        std::_Exit(1);
    }
}
