// Worlds and their history: every seed can be lived in, the same settings give the same world, and it goes on.
#include "../../src/game/overworld.h"
#include <QElapsedTimer>
#include <QCryptographicHash>
#include <QJsonDocument>
#include <QJsonObject>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>

static constexpr const char* Known = "1eebca445d01260989b4644b04f47f6d"; // for Overworld::Recipe 1

static void require(bool ok, const QString& what) { if (!ok) throw std::runtime_error(what.toStdString()); }

// Every setting does what it says.
static void settings() {
    const auto count = [](const Overworld::Settings& set, auto what) { int out = 0; for (quint32 seed = 1; seed <= 12; ++seed) { auto one = set; one.seed = seed * 7717; Overworld world; world.generate(one); for (const auto& realm : world.realms()) if (realm.fell < 0 && !realm.hub) out += what(world, realm); } return out; };
    const auto foe = [](const Overworld&, const Overworld::Realm& realm) { return int(realm.foe); };
    const auto any = [](const Overworld&, const Overworld::Realm&) { return 1; };
    double last = -1;
    for (int threat = 0; threat < 5; ++threat) {
        Overworld::Settings set;
        set.threat = threat;
        const double share = double(count(set, foe)) / count(set, any);
        std::printf("Threat %d: %.0f%% of the kingdoms are hostile\n", threat, share * 100);
        require(threat ? share > last : share == 0, "More threat, but no more enemies");
        last = share;
    }
    for (const char* only : {"wolfkin", "mousekin", "undead"}) {
        Overworld::Settings set;
        for (const auto& people : People::table()) if (QString(people.id) != only) set.folks[people.id] = 0;
        const int own = People::find(only);
        const int others = count(set, [&](const Overworld&, const Overworld::Realm& realm) { return int(realm.folk != own); }), all = count(set, any);
        std::printf("Only %s: %d kingdoms, %d of others\n", only, all, others);
        require(all > 12 && !others, "Peoples that were left out came anyway");
    }
    Overworld::Settings set;
    set.folks["foxkin"] = 3;
    set.folks["gnomes"] = 0;
    const int fox = People::find("foxkin");
    const int common = count(set, [&](const Overworld&, const Overworld::Realm& realm) { return int(realm.folk == fox); }), gnomes = count(set, [&](const Overworld&, const Overworld::Realm& realm) { return int(realm.folk == 0); });
    set.folks["foxkin"] = 1;
    const int rare = count(set, [&](const Overworld&, const Overworld::Realm& realm) { return int(realm.folk == fox); });
    std::printf("Foxkin common %d, rare %d kingdoms\n", common, rare);
    require(common > rare * 2 && !gnomes, "Common or rare makes no difference");
    set = {};
    set.monsters = 3;
    Overworld quiet;
    quiet.generate(set);
    require(quiet.beasts().isEmpty(), "Monsters in a world without any");
    // More years go on with the same history.
    Overworld young, old;
    set = {};
    set.years = 100;
    young.generate(set);
    set.years = 150;
    old.generate(set);
    int same = 0;
    for (const auto& event : young.events()) if (event.year < 101) { require(old.events().size() > same && old.events()[same].text == event.text, "More years changed the past"); ++same; }
    require(old.events().size() > same, "Nothing happened in fifty years");
    // Codes.
    set.folks["mothkin"] = 0;
    Overworld::Code code;
    const auto text = Overworld::encode(set, 12, 34);
    std::printf("Code: %s\n", qPrintable(text));
    std::printf("Code of a plain world: %s\n", qPrintable(Overworld::encode({}, -1, -1)));
    require(Overworld::decode(" " + text + "\n", code) && code.settings == set && code.x == 12 && code.y == 34, "A code with peoples left out does not come back");
    int wrong = 0;
    for (int i = 4; i < text.size(); ++i) { auto typo = text; if (typo[i] == '-') continue; typo[i] = typo[i] == 'A' ? 'B' : 'A'; if (typo[i] != text[i]) wrong += Overworld::decode(typo, code); }
    require(!wrong && !Overworld::decode("KNO-", code) && !Overworld::decode("hello", code) && !Overworld::decode(QString(), code) && !Overworld::decode(text.left(20), code), "A wrong code is taken for a good one");
    require(Overworld::seedOf(" 4711 ") == 4711 && Overworld::seedOf("Dragon") == Overworld::seedOf("dragon ") && Overworld::seedOf("dragon") != Overworld::seedOf("dragons"), "Words as seeds");
}

int main(int argc, char** argv) {
    try {
        const int seeds = argc > 1 ? std::atoi(argv[1]) : 60;
        qint64 slowest = 0;
        int sealed = 0, awake = 0, relics = 0, fallen = 0, allGnomes = 0, allGoblins = 0, none = 0, pairs = 0, alike = 0, hosts = 0;
        QVector<int> folks(People::table().size()); int tiers[5] = {}, ranks[4] = {};
        double raiders = 0, gear = 0, volume = 0, stops = 0, goodsThere = 0;
        int allHubs = 0, byHub = 0, ways = 0;
        QMap<QString, int> seen, sells, needs;
        // The table itself.
        const QStringList goods{"food", "drink", "seeds", "animals", "wood", "stone", "ore", "metal", "gems", "cloth", "leather", "weapons", "armor", "tools", "trinkets", "bones"};
        QSet<QString> ids;
        for (const auto& trait : Trait::table()) {
            const QString id = trait.id;
            require(!id.isEmpty() && !ids.contains(id) && !id.contains(',') && !id.contains(':') && *trait.title && *trait.text && *trait.group, "Bad modifier: " + id);
            ids.insert(id);
            for (const auto& word : Trait::words(trait.sells) + Trait::words(trait.needs)) require(goods.contains(word), id + ": no such goods: " + word);
            for (const auto& word : Trait::words(trait.sells)) require(!Trait::words(trait.needs).contains(word) || id == "merchants", id + " sells and needs " + word);
            require(trait.room > .5 && trait.wealth > .4 && trait.army > .4 && trait.trade > .2 && trait.raid > .4 && (!trait.years || trait.weight == 0 || *trait.begins), "Odd numbers: " + id);
        }
        for (int n = 0; n < seeds; ++n) {
            Overworld::Settings set;
            set.seed = 1000 + n * 7919;
            set.size = n % 5;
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
            int gnomes = 0, goblins = 0, hubs = 0;
            for (const auto& realm : world.realms()) if (realm.fell < 0) ++(realm.hub ? hubs : realm.foe ? goblins : gnomes); else ++fallen;
            allGnomes += gnomes; allGoblins += goblins;
            require(gnomes && goblins && hubs && hubs <= 5, who + "nobody to trade with or to fear");
            allHubs += hubs;
            // What they are like, and what follows from it.
            QStringList looks;
            for (int i = 0; i < world.realms().size(); ++i) {
                const auto& realm = world.realms()[i];
                if (realm.fell >= 0) continue;
                if (realm.hub) {
                    const auto market = world.market(realm.capital);
                    stops += realm.route.size(); goodsThere += market.sells.size();
                    require(world.townsOf(i) == 1, who + "a trade city that conquers");
                    for (const auto& good : market.sells) require(!market.from.value(good).isEmpty(), who + good + " from nowhere");
                    for (const auto& war : world.wars()) require(war.a != i && war.b != i, who + "a trade city at war");
                    continue;
                }
                ++folks[realm.folk]; ++ranks[realm.rank];
                QStringList mine;
                for (const auto& mark : realm.marks) { const auto& trait = Trait::table()[mark.trait]; ++seen[trait.id]; mine << trait.id; require(trait.scope == Trait::Realm && (!*trait.folk || QString(trait.folk) == People::table()[realm.folk].id), who + realm.name + " cannot be " + trait.title); }
                require(!realm.marks.isEmpty(), who + realm.name + " is like nobody");
                mine.sort();
                looks << QString::number(realm.folk) + mine.join(' ');
                if (!realm.foe) continue;
                const auto host = world.host(i);
                require(!host.species.isEmpty() && host.species.contains("Goblin") == (realm.folk != People::undead()), who + "the wrong raiders");
                ++hosts; raiders += host.size; gear += host.gear;
            }
            for (int i = 0; i < looks.size(); ++i) for (int j = i + 1; j < looks.size(); ++j) { ++pairs; alike += looks[i] == looks[j]; }
            for (int t = 0; t < world.towns().size(); ++t) {
                if (world.towns()[t].ruined >= 0) { require(world.towns()[t].marks.isEmpty(), who + "a ruin with a market"); continue; }
                ++tiers[world.tier(t)];
                require(!world.towns()[t].marks.isEmpty(), who + world.towns()[t].name + " is like every town");
                for (const auto& mark : world.towns()[t].marks) ++seen[Trait::table()[mark.trait].id];
                const auto market = world.market(t);
                volume += market.volume;
                for (const auto& word : market.sells) { ++sells[word]; require(!market.needs.contains(word) && goods.contains(word), who + "sells what it needs"); }
                for (const auto& word : market.needs) ++needs[word];
            }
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
            require(near.size() == gnomes + goblins + hubs && near.first().hours > 0 && near.last().hours < 5000, who + "neighbors");
            const auto direct = world.travel(home.first, home.second);
            const auto roads = world.journeys(home.first, home.second);
            for (int t = 0; t < roads.size(); ++t) {
                if (world.towns()[t].ruined >= 0) continue;
                const int straight = direct[world.towns()[t].x + world.towns()[t].y * world.width()];
                require(roads[t].hub < 0 ? roads[t].hours == straight : world.isHub(roads[t].hub) && roads[t].hours <= straight * 8 / 5, who + "an odd way");
                ++ways; byHub += roads[t].hub >= 0;
            }
            for (int i = 1; i < near.size(); ++i) require(near[i].hours >= near[i - 1].hours, who + "not sorted");
            // The same again, also after saving, and both go on alike.
            Overworld twin, loaded;
            twin.generate(set);
            twin.settle(home.first, home.second, "Probe");
            Overworld::Code code;
            require(Overworld::decode(world.code().toLower().replace('0', 'o'), code) && code.settings == world.settings() && code.x == home.first && code.y == home.second && code.recipe == Overworld::Recipe, who + "the code does not lead back here");
            const auto saved = QJsonDocument(QJsonObject::fromVariantMap(world.serialize())).toJson(QJsonDocument::Compact);
            require(QJsonDocument(QJsonObject::fromVariantMap(twin.serialize())).toJson(QJsonDocument::Compact) == saved, who + "not the same world");
            require(loaded.load(QJsonDocument::fromJson(saved).object().toVariantMap()), who + "does not load");
            for (int i = 0; i < 40; ++i) {
                const auto a = world.step(), b = loaded.step();
                require(a.size() == b.size(), who + "goes on differently after loading");
                int folk[2] = {0, 0};
                for (const auto& realm : world.realms()) if (realm.fell < 0 && !realm.hub) ++folk[realm.foe];
                none += !folk[0] + !folk[1];
                for (int k = 0; k < a.size(); ++k) require(a[k].text == b[k].text, who + "other news after loading");
                for (const auto& town : world.towns()) require(town.ruined >= 0 || qMax(abs(town.x - home.first), abs(town.y - home.second)) >= 2, who + "a town on top of the colony");
            }
            if (n == 0) {
                const auto sum = QCryptographicHash::hash(saved, QCryptographicHash::Md5).toHex();
                // Codes that people shared must go on giving the same worlds. If this is wrong on purpose, raise Overworld::Recipe and note the new sum.
                if (sum != Known) std::printf("The worlds changed: %s\n", sum.constData());
                require(sum == Known || qEnvironmentVariableIsSet("KNOMIRA_NEW_WORLDS"), "Worlds changed without a new recipe");
            }
            if (n == 0) std::printf("Save: %d kB, checksum %s\n", int(saved.size() / 1024), QCryptographicHash::hash(saved, QCryptographicHash::Md5).toHex().constData());
            // A world saved before there were modifiers gets some, always the same ones.
            auto old = world.serialize();
            for (const auto& [key, fields] : {std::pair{"Towns", 8}, std::pair{"Realms", 13}}) {
                auto all = old[key].toList();
                for (auto& one : all) one = QVariant(one.toList().mid(0, fields));
                old[key] = all;
            }
            Overworld first, second;
            require(first.load(old) && second.load(old) && first.serialize() == second.serialize(), who + "an old world changes with each loading");
            for (const auto& realm : first.realms()) require(!realm.marks.isEmpty(), who + "an old world stays plain");
            for (int i = 0; i < 8; ++i) first.step();
            auto broken = world.serialize();
            broken["Land"] = "~~";
            require(!loaded.load(broken) && loaded.isEmpty(), who + "loads a broken world");
        }
        settings();
        std::printf("%d worlds, slowest %lld ms. On average %.1f sealed, %.1f awake, %.1f relics, %.1f fallen realms\n", seeds, slowest, double(sealed) / seeds, double(awake) / seeds, double(relics) / seeds, double(fallen) / seeds);
        std::printf("%d friendly and %d hostile realms at the end\n", allGnomes, allGoblins);
        QStringList many;
        int absent = 0;
        for (int i = 0; i < folks.size(); ++i) { many << QString("%1 %2").arg(People::table()[i].many).arg(folks[i]); absent += !folks[i]; }
        std::printf("%s\nRanks %d %d %d %d. Hamlets to great cities %d %d %d %d %d\n", qPrintable(many.join(", ")), ranks[0], ranks[1], ranks[2], ranks[3], tiers[0], tiers[1], tiers[2], tiers[3], tiers[4]);
        std::printf("Alike %d of %d pairs of kingdoms. Raids %.2f times the usual size, armor %+.2f, trade %.2f\n", alike, pairs, raiders / hosts, gear / hosts, volume / qMax(1, tiers[0] + tiers[1] + tiers[2] + tiers[3] + tiers[4]));
        for (const auto* list : {&sells, &needs}) { QStringList line; for (auto it = list->begin(); it != list->end(); ++it) line << QString("%1 %2").arg(it.key()).arg(it.value()); std::printf("%s: %s\n", list == &sells ? "Sold" : "Needed", qPrintable(line.join(", "))); }
        std::printf("%.1f trade cities in each world, %.1f stops, %.1f kinds of goods. %d of %d journeys by way of one\n", double(allHubs) / seeds, stops / allHubs, goodsThere / allHubs, byHub, ways);
        QStringList never;
        for (const auto& trait : Trait::table()) if (!seen.contains(trait.id)) never << trait.id;
        std::printf("Never seen: %s\n", qPrintable(never.join(' ')));
        require(alike * 50 < pairs && (seeds < 50 || never.size() < 4) && (seeds < 50 || !absent) && stops > allHubs * 3 && goodsThere > allHubs * 4, "Kingdoms are too much alike");
        std::printf("One folk missing in %d of %d seasons of play\n", none, seeds * 40);
        require(none * 100 < seeds * 40, "Too often nobody to fear or to trade with");
        require(allGoblins * 5 > allGnomes * 2 && allGnomes * 3 > allGoblins * 2, "One folk drives out the other");
        if (argc > 2) {
            Overworld world;
            world.generate({quint32(std::atoi(argv[2])), 1, 8, 250, 1, 1});
            for (int y = 0; y < world.height(); ++y) {
                QByteArray line;
                for (int x = 0; x < world.width(); ++x) {
                    const int t = world.townAt(x, y);
                    line += t >= 0 ? (world.towns()[t].ruined >= 0 ? 'x' : (world.realms()[world.towns()[t].realm].hub ? 'H' : world.realms()[world.towns()[t].realm].foe ? 'G' : 'O')) : world.beastAt(x, y) >= 0 ? '!' : world.river(x, y) ? '=' : char(world.land(x, y));
                }
                std::puts(line.constData());
            }
            std::printf("%d events, %s\n", int(world.events().size()), qPrintable(world.age()));
            for (int i = 0; i < world.realms().size(); ++i) {
                const auto& realm = world.realms()[i];
                if (realm.fell >= 0) continue;
                QStringList marks;
                for (const auto& mark : realm.marks) marks << Trait::table()[mark.trait].title;
                std::printf("%s (%s): %s\n", qPrintable(realm.name), qPrintable(Overworld::folkName(realm.folk)), qPrintable(marks.join(", ")));
                for (int t = 0; t < world.towns().size(); ++t) if (world.towns()[t].realm == i && world.towns()[t].ruined < 0) {
                    QStringList own;
                    for (const auto& mark : world.towns()[t].marks) own << Trait::table()[mark.trait].title;
                    const auto market = world.market(t);
                    std::printf("   %s, %s of %d: %s. Sells %s (x%.1f). Needs %s\n", qPrintable(world.towns()[t].name), qPrintable(Overworld::tierName(world.tier(t)).toLower()), int(world.towns()[t].people), qPrintable(own.join(", ")), qPrintable(market.sells.join(' ')), market.volume, qPrintable(market.needs.join(' ')));
                }
            }
            for (const auto& event : world.events()) if (event.weight >= 2) std::printf("%d  %s\n", event.year, qPrintable(event.text));
        }
        std::puts("PASS: worlds, their history, and what comes after.");
        return 0;
    } catch (const std::exception& error) {
        std::fprintf(stderr, "World: %s\n", error.what());
        return 1;
    }
}
