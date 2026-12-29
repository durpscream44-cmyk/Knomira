// Worlds and their history: every seed can be lived in, the same settings give the same world, and it goes on.
#include "../../src/game/overworld.h"
#include <QElapsedTimer>
#include <QCryptographicHash>
#include <QJsonDocument>
#include <QJsonObject>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>

static void require(bool ok, const QString& what) { if (!ok) throw std::runtime_error(what.toStdString()); }

int main(int argc, char** argv) {
    try {
        const int seeds = argc > 1 ? std::atoi(argv[1]) : 60;
        qint64 slowest = 0;
        int sealed = 0, awake = 0, relics = 0, fallen = 0, allGnomes = 0, allGoblins = 0, none = 0;
        for (int n = 0; n < seeds; ++n) {
            Overworld::Settings set;
            set.seed = 1000 + n * 7919;
            set.size = n % 3;
            set.kingdoms = Overworld::MinKingdoms + n % (Overworld::MaxKingdoms - 1);
            set.years = n % 10 == 0 ? 1000 : n % 10 == 1 ? 0 : 50 + n % 5 * 100;
            set.monsters = n / 3 % 3;
            set.people = n / 9 % 3;
            Overworld world;
            QElapsedTimer clock;
            clock.start();
            world.generate(set);
            slowest = qMax(slowest, clock.elapsed());
            const auto who = QString("seed %1: ").arg(set.seed);
            int gnomes = 0, goblins = 0;
            for (const auto& realm : world.realms()) if (realm.fell < 0) ++(realm.folk == Overworld::Goblins ? goblins : gnomes); else ++fallen;
            allGnomes += gnomes; allGoblins += goblins;
            require(gnomes && goblins, who + "nobody to trade with or to fear");
            require(world.events().size() <= Overworld::MaxEvents, who + "too many events");
            require(world.year() == set.years + 1, who + "wrong year");
            int last = -10000;
            for (const auto& event : world.events()) {
                require(event.year >= last && !event.text.isEmpty() && !event.text.contains('%'), who + "bad event: " + event.text);
                last = event.year;
            }
            QSet<int> taken;
            for (const auto& town : world.towns()) {
                if (town.ruined >= 0) continue;
                require(world.land(town.x, town.y) != Overworld::Sea && town.people > 0 && town.wealth >= 0, who + town.name + " is no town");
                require(!taken.contains(town.x + town.y * 1000), who + "two towns on one place");
                require(world.realms()[town.realm].fell < 0, who + town.name + " belongs to nobody");
                taken.insert(town.x + town.y * 1000);
            }
            int seals = 0;
            for (const auto& beast : world.beasts()) { seals += beast.state == 1; awake += !beast.state; }
            require(seals, who + "nothing sleeps");
            sealed += seals;
            relics += int(world.artifacts().size());
            for (int i = 0; i < 10; ++i) {
                const auto place = world.suggest(i);
                require(world.refusal(place.first, place.second).isEmpty(), who + "bad suggestion");
            }
            const auto home = world.suggest();
            require(!world.refusal(0, 0).isEmpty(), who + "settles on the sea");
            world.settle(home.first, home.second, "Probe");
            const auto near = world.neighbors();
            require(near.size() == gnomes + goblins && near.first().hours > 0 && near.last().hours < 5000, who + "neighbors");
            for (int i = 1; i < near.size(); ++i) require(near[i].hours >= near[i - 1].hours, who + "not sorted");
            // The same again, also after saving, and both go on alike.
            Overworld twin, loaded;
            twin.generate(set);
            twin.settle(home.first, home.second, "Probe");
            const auto saved = QJsonDocument(QJsonObject::fromVariantMap(world.serialize())).toJson(QJsonDocument::Compact);
            require(QJsonDocument(QJsonObject::fromVariantMap(twin.serialize())).toJson(QJsonDocument::Compact) == saved, who + "not the same world");
            require(loaded.load(QJsonDocument::fromJson(saved).object().toVariantMap()), who + "does not load");
            for (int i = 0; i < 40; ++i) {
                const auto a = world.step(), b = loaded.step();
                require(a.size() == b.size(), who + "goes on differently after loading");
                int folk[2] = {0, 0};
                for (const auto& realm : world.realms()) if (realm.fell < 0) ++folk[realm.folk];
                none += !folk[0] + !folk[1];
                for (int k = 0; k < a.size(); ++k) require(a[k].text == b[k].text, who + "other news after loading");
                for (const auto& town : world.towns()) require(town.ruined >= 0 || qMax(abs(town.x - home.first), abs(town.y - home.second)) >= 2, who + "a town on top of the colony");
            }
            if (n == 0) std::printf("Save: %d kB, checksum %s\n", int(saved.size() / 1024), QCryptographicHash::hash(saved, QCryptographicHash::Md5).toHex().constData());
            auto broken = world.serialize();
            broken["Land"] = "~~";
            require(!loaded.load(broken) && loaded.isEmpty(), who + "loads a broken world");
        }
        std::printf("%d worlds, slowest %lld ms. On average %.1f sealed, %.1f awake, %.1f relics, %.1f fallen realms\n", seeds, slowest, double(sealed) / seeds, double(awake) / seeds, double(relics) / seeds, double(fallen) / seeds);
        std::printf("%d gnome and %d goblin realms at the end\n", allGnomes, allGoblins);
        std::printf("One folk missing in %d of %d seasons of play\n", none, seeds * 40);
        require(none * 100 < seeds * 40, "Too often nobody to fear or to trade with");
        require(allGoblins * 5 > allGnomes && allGnomes * 2 > allGoblins, "One folk drives out the other");
        if (argc > 2) {
            Overworld world;
            world.generate({quint32(std::atoi(argv[2])), 1, 8, 250, 1, 1});
            for (int y = 0; y < world.height(); ++y) {
                QByteArray line;
                for (int x = 0; x < world.width(); ++x) {
                    const int t = world.townAt(x, y);
                    line += t >= 0 ? (world.towns()[t].ruined >= 0 ? 'x' : world.realms()[world.towns()[t].realm].folk == Overworld::Goblins ? 'G' : 'O') : world.beastAt(x, y) >= 0 ? '!' : world.river(x, y) ? '=' : char(world.land(x, y));
                }
                std::puts(line.constData());
            }
            std::printf("%d events, %s\n", int(world.events().size()), qPrintable(world.age()));
            for (const auto& event : world.events()) if (event.weight >= 2) std::printf("%d  %s\n", event.year, qPrintable(event.text));
        }
        std::puts("PASS: worlds, their history, and what comes after.");
        return 0;
    } catch (const std::exception& error) {
        std::fprintf(stderr, "World: %s\n", error.what());
        return 1;
    }
}
