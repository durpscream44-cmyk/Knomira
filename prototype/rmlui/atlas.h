// What the world screen shows and does, without drawing it: choosing a world and a place in it, later looking things up.
#pragma once
#include "world_map.h"
#include "../../src/game/overworld.h"
#include "../../src/game/legendkinds.h"
#include <QRandomGenerator>
#include <QStringList>
#include <algorithm>

struct Atlas {
    enum Tab { Place, Realms, Legends, History, Options };
    static constexpr int Lines = 150;   // of history at once

    Overworld::Settings settings;
    Overworld draft;                    // the world a new colony would be founded in
    int x = -1, y = -1, tab = Place;
    int number = 0;                     // of the suggested place
    int since = 0;                      // history up to this year was there before more was asked for
    QList<QPair<double,double>> travellers; // caravans of the colony on the road, in cells
    QMap<int,QString> treaties;         // truces and peace with the colony
    QMap<int,QString> keepers;          // who has the relics of the colony
    QString announced;                  // the monster on its way here
    QString note;                       // what copying or pasting a code did

    void make() {
        draft.generate(settings);
        number = 0;
        since = 0;
        suggest(false);
    }
    void suggest(bool next = true) {
        if (next) ++number;
        const auto place = draft.suggest(number);
        x = place.first; y = place.second;
        tab = Place;
    }
    // One of the settings. Every change makes another world.
    bool change(const QString& id) {
        static const QList<int> years{0, 50, 100, 250, 500, 1000, 2000}, sizes{4, 0, 1, 2, 3}, monsters{3, 0, 1, 2};
        const auto after = [](const QList<int>& all, int now) { return all.at((all.indexOf(now) + 1) % all.size()); };
        note.clear();
        if (id == "embark_seed") settings.seed = quint32(QRandomGenerator::global()->bounded(100000, 1000000));
        else if (id == "atlas_size") settings.size = after(sizes, settings.size);
        else if (id == "atlas_kingdoms") settings.kingdoms = settings.kingdoms >= Overworld::MaxKingdoms ? Overworld::MinKingdoms : settings.kingdoms + 2;
        else if (id == "atlas_people") settings.people = (settings.people + 1) % 3;
        else if (id == "atlas_monsters") settings.monsters = after(monsters, settings.monsters);
        else if (id == "atlas_threat") settings.threat = (settings.threat + 1) % 5;
        else if (id == "atlas_wildlife") settings.wildlife = (settings.wildlife + 1) % 4;
        else if (id == "atlas_years") {
            int next = 0;
            for (int n : years) if (n > settings.years) { next = n; break; }
            settings.years = settings.years >= years.last() ? 0 : next;
        }
        else if (id == "atlas_more") return more();
        else if (id == "atlas_plain") { const auto seed = settings.seed; settings = {}; settings.seed = seed; }
        else if (id.startsWith("atlas_race_")) {
            const int i = id.mid(11).toInt();
            if (i < 0 || i >= People::table().size()) return false;
            // As usual, common, left out, rare.
            static const int next[] = {1, 2, 3, 0};
            const int level = next[qBound(0, settings.folk(i), 3)];
            if (level == 2) settings.folks.remove(People::table()[i].id); else settings.folks[People::table()[i].id] = level;
        }
        else return false;
        const auto open = tab;
        make();
        tab = open;
        return true;
    }
    // Fifty years more of the same history. What happened then is what the panel shows.
    bool more() {
        if (settings.years >= Overworld::MaxYears) { note = "No world is older than " + QString::number(Overworld::MaxYears) + " years."; return false; }
        const int from = draft.year(), keepX = x, keepY = y;
        settings.years = qMin(Overworld::MaxYears, settings.years + 50);
        make();
        if (draft.refusal(keepX, keepY).isEmpty()) { x = keepX; y = keepY; }
        since = from;
        tab = History;
        return true;
    }
    QString code() const { return Overworld::encode(settings, x, y); }
    // A code brings its world and its place. Any other word is a seed for the settings chosen here.
    bool paste(const QString& text) {
        Overworld::Code code;
        const auto word = text.trimmed();
        if (Overworld::decode(word, code)) {
            settings = code.settings;
            make();
            if (code.x >= 0 && draft.refusal(code.x, code.y).isEmpty()) { x = code.x; y = code.y; }
            note = code.recipe == Overworld::Recipe ? "This is the world from the code." : "The code is from another version of the game. The settings are the same, the world is not.";
            return true;
        }
        if (word.isEmpty()) { note = "There is nothing to paste. Copy a world code or a word first."; return false; }
        if (word.startsWith("KNO", Qt::CaseInsensitive) && word.contains('-')) { note = "This world code has a mistake in it."; return false; }
        if (word.size() > 40 || word.contains('\n')) { note = "That is no world code."; return false; }
        settings.seed = Overworld::seedOf(word);
        make();
        note = QString("The world of \"%1\".").arg(word);
        return true;
    }
    QString label(const QString& id) const {
        static const QStringList sizes{"small", "medium", "large", "huge", "tiny"}, people{"few", "normal", "many"}, monsters{"few", "some", "many", "none"},
            threat{"peaceful", "calm", "balanced", "dangerous", "brutal"}, wildlife{"none", "sparse", "normal", "abundant"}, levels{"off", "rare", "normal", "common"};
        if (id == "embark_seed") return QString("New world (%1)").arg(settings.seed);
        if (id == "atlas_size") return "World size: " + sizes.at(settings.size);
        if (id == "atlas_kingdoms") return QString("Kingdoms: %1").arg(settings.kingdoms);
        if (id == "atlas_people") return "Towns: " + people.at(settings.people);
        if (id == "atlas_monsters") return "Monsters: " + monsters.at(settings.monsters);
        if (id == "atlas_threat") return "Threat: " + threat.at(settings.threat);
        if (id == "atlas_wildlife") return "Wildlife: " + wildlife.at(settings.wildlife);
        if (id == "atlas_years") return settings.years ? QString("History: %1 years").arg(settings.years) : QString("History: none");
        if (id == "atlas_more") return "50 years more";
        if (id == "atlas_plain") return "Usual settings";
        if (id.startsWith("atlas_race_")) { const int i = id.mid(11).toInt(); return i < People::table().size() ? capital(People::table()[i].many) + ": " + levels.at(settings.folk(i)) : QString(); }
        return {};
    }
    // What the chosen threat means, in a sentence.
    QString threatText() const {
        static const QStringList text{"Nobody is hostile, and there are no raids.", "One kingdom in five is hostile. Raids are rare and small.", "Two kingdoms in five are hostile.",
            "Three kingdoms in five are hostile. Raids are larger and come more often.", "Four kingdoms in five are hostile. Raids are large, frequent and well armed."};
        return text.at(settings.threat);
    }

    static QString travel(int hours) {
        if (hours < 24) return "less than a day";
        const int days = (hours + 12) / 24;
        return days == 1 ? QString("a day") : QString("%1 days").arg(days);
    }
    static QString years(int n) { return n == 1 ? QString("1 year") : QString("%1 years").arg(n); }
    static QString date(int year) { return year < 1 ? QString("Long ago") : QString("Year %1").arg(year); }

    WorldPicture picture(const Overworld& world) const {
        WorldPicture out;
        out.width = world.width(); out.height = world.height();
        for (int cy = 0; cy < out.height; ++cy) for (int cx = 0; cx < out.width; ++cx) {
            out.land += char(world.land(cx, cy));
            out.river.push_back(world.river(cx, cy));
            out.owner.push_back(world.owner(cx, cy));
        }
        for (int i = 0; i < world.towns().size(); ++i) {
            const auto& town = world.towns()[i];
            if (town.ruined >= 0) { if (world.townAt(town.x, town.y) == i) out.marks.push_back({float(town.x), float(town.y), WorldPicture::Ruin, 0}); continue; }
            out.marks.push_back({float(town.x), float(town.y), world.realms()[town.realm].hub ? WorldPicture::Market : world.realms()[town.realm].capital == i ? WorldPicture::Capital : WorldPicture::Town, color(world, town.realm)});
        }
        for (const auto& beast : world.beasts()) if (beast.state < 2) out.marks.push_back({float(beast.x), float(beast.y), beast.state ? WorldPicture::Sleeper : WorldPicture::Monster, 0});
        if (world.settled()) out.marks.push_back({float(world.homeX()), float(world.homeY()), WorldPicture::Home, 0});
        for (const auto& [tx, ty] : travellers) out.marks.push_back({float(tx), float(ty), WorldPicture::Travellers, 0});
        if (const int town = world.townAt(x, y); town >= 0 && world.towns()[town].ruined < 0 && world.isHub(town))
            for (int t : world.realms()[world.towns()[town].realm].route) if (world.towns()[t].ruined < 0) out.roads.push_back({x, y, world.towns()[t].x, world.towns()[t].y});
        std::vector<int> colors;
        for (int i = 0; i < world.realms().size(); ++i) colors.push_back(world.realms()[i].fell < 0 ? color(world, i) : 0);
        out.colors = colors;
        out.chosenX = x; out.chosenY = y;
        out.allowed = world.settled() || world.refusal(x, y).isEmpty();
        return out;
    }

    // ---- text, as RML

    static std::string safe(const QString& text) { return text.toHtmlEscaped().toStdString(); }
    static std::string line(const char* look, const QString& text) { return std::string("<div class='atlas_") + look + "'>" + safe(text) + "</div>"; }
    // Living realms never share a color while there are enough of them.
    static int color(const Overworld& world, int realm) {
        std::vector<int> taken(16, -1);
        for (int i = 0; i < world.realms().size(); ++i) {
            if (world.realms()[i].fell >= 0) continue;
            int c = i % 16;
            for (int n = 0; n < 16 && taken[size_t(c)] >= 0; ++n) c = (c + 5) % 16;
            if (taken[size_t(c)] < 0) taken[size_t(c)] = i;
            if (i == realm) return c;
        }
        return realm % 16;
    }
    static std::string swatch(int realm) {
        const auto* c = WorldPicture::Color(realm);
        return "<div class='atlas_swatch' style='background-color:rgb(" + std::to_string(c[0]) + "," + std::to_string(c[1]) + "," + std::to_string(c[2]) + ");'/>";
    }
    static QString inWords(const QStringList& all) { return all.size() < 2 ? all.join(QString()) : all.mid(0, all.size() - 1).join(", ") + " and " + all.last(); }
    static QString titles(const QList<Overworld::Mark>& marks) {
        QStringList out;
        for (const auto& mark : marks) out << Trait::table().at(mark.trait).title;
        return out.join(". ");
    }
    // One line for each modifier, those that will pass in another color.
    static std::string marks(const QList<Overworld::Mark>& all) {
        std::string out;
        for (const auto& mark : all) { const auto& trait = Trait::table().at(mark.trait); out += line(mark.until >= 0 ? "warn" : "good", QString("%1. %2").arg(trait.title,trait.text)); }
        return out;
    }
    static QString deals(const Overworld& world, int town) {
        const auto market = world.market(town);
        QString out;
        if (!world.realms()[world.towns()[town].realm].foe) out = (market.volume < .6 ? "Sells a little " : market.volume > 1.5 ? "Sells plenty of " : "Sells ") + inWords(market.sells) + ".";
        if (!market.needs.isEmpty()) out += (out.isEmpty() ? "Needs " : " Needs ") + inWords(market.needs) + ".";
        return out;
    }
    // What lies in the market of a trade city, and where it came from.
    static std::string caravans(const Overworld& world, int town) {
        const auto market = world.market(town);
        std::string out;
        QStringList stops;
        for (int t : world.realms()[world.towns()[town].realm].route) if (world.towns()[t].ruined < 0) stops << QString("%1 (%2)").arg(world.towns()[t].name,Overworld::folkName(world.realms()[world.towns()[t].realm].folk));
        out += line("text", stops.isEmpty() ? QString("No town is near enough for its caravans.") : "Its caravans go to " + inWords(stops) + ".");
        for (const auto& good : market.sells) {
            QStringList from;
            for (int t : market.from.value(good)) from << world.towns()[t].name;
            if (!from.isEmpty()) out += line("text", capital(good) + " from " + inWords(from) + ".");
        }
        return out;
    }
    static QString arms(const Overworld& world, int realm) {
        const auto host = world.host(realm);
        QStringList who;
        for (const auto& one : host.species) who << one.toLower() + "s";
        return QString("Raids with %1%2, %3.").arg(host.size < .8 ? "a few " : host.size > 1.25 ? "many " : "",inWords(who),host.gear < 0 ? "poorly armed" : host.gear > 1 ? "in the best armor" : host.gear ? "well armed" : "armed like most");
    }
    static QString grade(int value, const QStringList& words) { return words.at(qBound(0, value, 4)); }
    static QString mood(int value) { return value <= -60 ? "hates you" : value <= -20 ? "hostile" : value < 20 ? "wary" : value < 60 ? "friendly" : "a close friend"; }
    static QString trend(double t) { return t > .06 ? "growing fast" : t > .015 ? "growing" : t < -.06 ? "falling fast" : t < -.015 ? "shrinking" : "steady"; }
    static QString people(double n) { const int v = int(n); return v < 1000 ? QString::number(v / 10 * 10) : QString("%1,%2").arg(v / 1000).arg(v % 1000 / 100 * 100, 3, 10, QChar('0')); }

    std::string text(const Overworld& world) const {
        switch (tab) {
            case Realms: return realms(world);
            case Legends: return legends(world);
            case History: return history(world);
            case Options: return {};
            default: return place(world);
        }
    }

    std::string place(const Overworld& world) const {
        if (!world.inside(x, y)) return line("text", "Click a place on the map.");
        static const QHash<char, QString> about{
            {Overworld::Plain, "Good soil and open ground. Some trees."}, {Overworld::Forest, "Plenty of wood."},
            {Overworld::Swamp, "Wet and overgrown. Wild plants and trees."}, {Overworld::Hills, "Fewer trees, and stone close by."},
            {Overworld::Desert, "Hardly a tree or a plant. A hard start."}, {Overworld::Tundra, "Cold and nearly bare. A hard start."},
            {Overworld::Mountain, "Bare rock and snow."}, {Overworld::Sea, "Open water."}};
        std::string out;
        const int town = world.townAt(x, y), beast = world.beastAt(x, y), owner = world.owner(x, y);
        const bool home = world.settled() && world.homeX() == x && world.homeY() == y;
        QString title = home ? world.homeName() : town >= 0 ? world.towns()[town].name : Overworld::landName(world.land(x, y));
        out += line("head", title);
        if (home) out += line("text", "Your colony, in " + world.whereabouts(x, y) + ".");
        if (town >= 0) {
            const auto& t = world.towns()[town];
            if (t.ruined >= 0) out += line("text", QString("Ruins. Founded in year %1, empty since year %2.").arg(t.founded).arg(t.ruined));
            else out += line("text", QString("%1 of %2. About %3 people. Founded in year %4.").arg(Overworld::tierName(world.tier(town)) + (world.realms()[t.realm].capital == town ? " and capital" : ""),world.realms()[t.realm].name,people(t.people)).arg(t.founded));
            if (t.ruined < 0) {
                out += marks(t.marks);
                const auto text = deals(world, town);
                if (!text.isEmpty()) out += line("text", text);
                if (world.isHub(town)) out += caravans(world, town);
                else if (world.settled()) {
                    const auto way = world.journeys(world.homeX(), world.homeY()).at(town);
                    if (!world.realms()[t.realm].foe) out += line("text", QString("A caravan needs %1 to you%2.").arg(travel(way.hours),way.hub >= 0 ? ", by way of " + world.towns()[way.hub].name : QString()));
                }
                out += line("head", capital(world.realms()[t.realm].name)) + line("text", capital(Overworld::folkName(world.realms()[t.realm].folk)) + ".") + marks(world.realms()[t.realm].marks);
                if (world.realms()[t.realm].foe) out += line("text", arms(world, t.realm));
            }
        }
        if (beast >= 0) out += line("warn", tale(world, beast));
        out += line("text", about.value(char(world.land(x, y))) + (world.river(x, y) ? " A river runs through it." : ""));
        if (owner >= 0 && town < 0) out += line("text", "Land of " + world.realms()[owner].name + "." + (world.settled() ? "" : " They will not like you settling here."));
        if (!world.settled()) {
            const auto no = world.refusal(x, y);
            out += no.isEmpty() ? line("good", "You can settle here.") : line("warn", no);
        }
        if (world.land(x, y) != Overworld::Sea) {
            out += line("head", world.settled() ? "From here" : "Your neighbors would be");
            int shown = 0;
            for (const auto& near : world.neighbors(x, y)) {
                if (++shown > 6) break;
                out += entry(world, near.realm, QString("%1, %2 away").arg(world.towns()[near.town].name,travel(near.hours)), near);
            }
            QStringList wild;
            for (int i = 0; i < world.beasts().size(); ++i) {
                const auto& b = world.beasts()[i];
                if (b.state < 2 && i != beast && qMax(abs(b.x - x), abs(b.y - y)) <= 8) wild << QString("%1, %2%3").arg(b.name,LegendKind::one(b.kind),b.state ? ", asleep" : "");
            }
            if (!wild.isEmpty()) { out += line("head", "Monsters nearby"); for (const auto& one : wild) out += line("text", one); }
        }
        QStringList past;
        for (auto e = world.events().rbegin(); e != world.events().rend() && past.size() < 8; ++e)
            if ((town >= 0 && e->town == town) || (beast >= 0 && e->beast == beast)) past << date(e->year) + ": " + e->text;
        if (!past.isEmpty()) { out += line("head", "What happened here"); for (const auto& one : past) out += line("text", one); }
        return out;
    }

    static QString tale(const Overworld& world, int i) {
        const auto& b = world.beasts()[i];
        const auto where = world.whereabouts(b.x, b.y);
        if (b.state == 1) return QString("%1, %2, sealed %3 ago by %4 beneath %5.").arg(b.name,LegendKind::one(b.kind),years(qMax(1, world.year() - b.since)),b.by,where);
        return QString("%1, %2, has its lair in %3.%4").arg(b.name,LegendKind::one(b.kind),where,b.kills ? QString(" It has killed %1.").arg(people(qMax(10, b.kills))) : QString());
    }

    std::string entry(const Overworld& world, int id, const QString& more, const Overworld::Neighbor& near) const {
        const auto& r = world.realms()[id];
        static const QStringList wealth{"very poor", "poor", "getting by", "rich", "very rich"}, arms{"nearly defenseless", "weak", "able to fight", "strong", "very strong"};
        QStringList facts{grade(near.wealth, wealth) + ", " + trend(r.trend), grade(near.military, arms)};
        facts << (world.settled() ? mood(r.toPlayer) : Overworld::folkName(r.folk) + (r.foe ? ", they will raid you" : ", they may trade"));
        if (treaties.contains(id)) facts << treaties.value(id);
        const auto like = titles(r.marks);
        return "<div class='atlas_entry'>" + swatch(color(world, id)) + "<div class='atlas_name'>" + safe(capital(r.name)) + "</div><div class='atlas_small'>" + safe(more) + "</div><div class='atlas_small'>" + safe(capital(facts.join(". "))) + ".</div>" + (like.isEmpty() ? std::string() : "<div class='atlas_like'>" + safe(like) + ".</div>") + "</div>";
    }
    static QString capital(QString text) { if (!text.isEmpty()) text[0] = text[0].toUpper(); for (int i = int(text.indexOf(". ")); i >= 0; i = int(text.indexOf(". ", i + 2))) if (i + 2 < text.size()) text[i + 2] = text[i + 2].toUpper(); return text; }

    std::string realms(const Overworld& world) const {
        std::string out = line("text", QString("Year %1, the %2.").arg(world.year()).arg(world.age()));
        const auto all = world.settled() ? world.neighbors() : world.neighbors(x, y);
        for (const auto& near : all) {
            const auto& r = world.realms()[near.realm];
            QStringList wars;
            for (const auto& war : world.wars()) if (war.a == near.realm || war.b == near.realm) wars << world.realms()[war.a == near.realm ? war.b : war.a].people;
            const int towns = world.townsOf(near.realm);
            QString more = ((world.settled() ? capital(Overworld::folkName(r.folk)) + ", ruled by " : QString("Ruled by ")) + "%1. %2, about %3 people. %4 years old. %5 away.").arg(world.figures()[r.ruler].name,towns == 1 ? QString("One town") : QString("%1 towns").arg(towns),people(world.peopleOf(near.realm))).arg(qMax(1, world.year() - r.founded)).arg(travel(near.hours));
            if (!wars.isEmpty()) more += " At war with " + wars.join(" and ") + ".";
            out += entry(world, near.realm, capital(more), near);
        }
        QStringList gone;
        for (auto r = world.realms().rbegin(); r != world.realms().rend() && gone.size() < 12; ++r) if (r->fell >= 0) gone << QString("%1, years %2 to %3").arg(capital(r->name)).arg(r->founded).arg(r->fell);
        if (!gone.isEmpty()) { out += line("head", "Fallen realms"); for (const auto& one : gone) out += line("text", one); }
        return out;
    }

    std::string legends(const Overworld& world) const {
        std::string out;
        if (world.settled() && !announced.isEmpty()) out += line("warn", announced);
        if (std::any_of(world.artifacts().begin(), world.artifacts().end(), [](const auto& a) { return a.held; })) out += line("head", "Relics of your colony");
        for (int i = 0; i < world.artifacts().size(); ++i) if (const auto& a = world.artifacts()[i]; a.held) out += line("good", QString("%1, %2, made by %3%4%5.").arg(a.name,Overworld::relicKind(a),a.maker,a.made > 0 ? QString(" in year %1").arg(a.made) : QString(),keepers.value(i).isEmpty() ? QString() : ", " + keepers.value(i)));
        QStringList asleep, awake;
        for (int i = 0; i < world.beasts().size(); ++i) if (world.beasts()[i].state < 2 && !(world.settled() && announced.startsWith(world.beasts()[i].name + ","))) (world.beasts()[i].state ? asleep : awake) << tale(world, i);
        if (!asleep.isEmpty()) { out += line("head", "Sealed, for now"); for (const auto& one : asleep) out += line("text", one); }
        if (!awake.isEmpty()) { out += line("head", "Monsters that roam"); for (const auto& one : awake) out += line("text", one); }
        QList<const Overworld::Figure*> known;
        for (const auto& f : world.figures()) if (f.role && f.deeds) known << &f;
        std::stable_sort(known.begin(), known.end(), [](auto* a, auto* b) { return a->deeds > b->deeds; });
        if (!known.isEmpty()) out += line("head", "Heroes and villains");
        for (int i = 0; i < known.size() && i < 14; ++i) {
            const auto& f = *known[i];
            const auto life = f.died < 0 ? QString("born in year %1, still alive").arg(f.born) : QString("years %1 to %2, %3").arg(f.born).arg(f.died).arg(f.by);
            out += line("text", QString("%1, %2 of %3 (%4).").arg(f.name,f.role == 1 ? "hero" : "usurper",world.realms()[f.realm].people,life));
        }
        if (!world.artifacts().isEmpty()) out += line("head", "Relics of the world");
        for (const auto& a : world.artifacts()) {
            if (a.held) continue;
            const auto where = a.town >= 0 ? "kept in " + world.towns()[a.town].name : a.beast >= 0 ? "in the hoard of " + world.beasts()[a.beast].name : "lost in " + world.whereabouts(a.x, a.y);
            out += line("text", QString("%1, %2, made by %3%4, %5.").arg(a.name,Overworld::relicKind(a),a.maker,a.made > 0 ? QString(" in year %1").arg(a.made) : QString(),where));
        }
        return out.empty() ? line("text", "This world is too young for legends.") : out;
    }

    // Who rose and who fell in the years that were added.
    std::string changes(const Overworld& world) const {
        QStringList rose, fell;
        for (const auto& r : world.realms()) {
            if (r.founded >= since && r.fell < 0) rose << r.name;
            if (r.fell >= since && r.founded < since) fell << r.name;
        }
        std::string out = line("head", QString("Year %1 to %2").arg(since).arg(world.year() - 1));
        out += line("good", rose.isEmpty() ? QString("No new kingdom lasted.") : "New: " + inWords(rose) + ".");
        out += line("warn", fell.isEmpty() ? QString("No kingdom fell.") : "Gone: " + inWords(fell) + ".");
        return out;
    }

    std::string history(const Overworld& world) const {
        std::string out;
        int shown = 0;
        bool divided = false;
        if (since && !world.settled()) out += changes(world);
        for (auto e = world.events().rbegin(); e != world.events().rend() && shown < Lines; ++e) {
            if (e->weight < 2) continue;
            ++shown;
            if (since && !divided && e->year < since) { divided = true; out += line("head", QString("Before year %1").arg(since)); }
            out += line(e->weight > 2 ? "great" : "text", date(e->year) + ": " + e->text);
        }
        return out.empty() ? line("text", "Nothing happened yet.") : out;
    }
};
