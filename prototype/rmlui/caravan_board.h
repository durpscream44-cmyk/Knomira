// The caravan list of the resource screen: where to, who goes, what they carry and what they bring.
#pragma once
#include "squad_rows.h"
#include "trade_board.h"
#include "../../src/game/caravans.h"

struct CaravanBoard {
    using G = SquadRows;
    static constexpr int MostGoods = 50;    // lines of each kind

    int town = -1;
    QList<unsigned int> people;
    int beasts = 0, carts = 0;
    QMap<QString,int> cargo;                // item|material|quality
    QMap<QString,int> wishes;               // item|material
    unsigned int marked = 0;                // where "Whoever is free" goes on

    static G::Cell cell(const char* act, const QString& label, int width, G::Style style = G::Button) { return TradeBoard::cell(act,label,width,style); }

    static QVariantMap put(const QMap<QString,int>& in) { QVariantMap out; for (auto it = in.begin(); it != in.end(); ++it) out[it.key()] = it.value(); return out; }
    static QMap<QString,int> get(const QVariant& in) { QMap<QString,int> out; const auto map = in.toMap(); for (auto it = map.begin(); it != map.end(); ++it) out[it.key()] = it.value().toInt(); return out; }
    void save() const {
        QVariantList who;
        for (auto id : people) who << id;
        GameState::colonyPlan.insert("Caravan",QVariantMap{{"Town",town},{"People",who},{"Beasts",beasts},{"Carts",carts},{"Cargo",put(cargo)},{"Wishes",put(wishes)}});
    }
    void restore() {
        *this = {};
        const auto in = GameState::colonyPlan.value("Caravan").toMap();
        town = in.value("Town",-1).toInt();
        for (const auto& id : in.value("People").toList()) people << id.toUInt();
        beasts = in.value("Beasts").toInt(); carts = in.value("Carts").toInt();
        cargo = get(in.value("Cargo")); wishes = get(in.value("Wishes"));
    }

    Caravans::Plan plan() const {
        Caravans::Plan out;
        out.town = town; out.people = people; out.beasts = beasts; out.carts = carts;
        for (auto it = cargo.begin(); it != cargo.end(); ++it) if (const auto p = it.key().split('|'); p.size() == 3 && it.value() > 0) out.cargo.append({p[0],p[1],p[2].toInt(),it.value()});
        for (auto it = wishes.begin(); it != wishes.end(); ++it) if (const auto p = it.key().split('|'); p.size() == 2 && it.value() > 0) out.wishes.append({p[0],p[1],0,it.value()});
        return out;
    }

    // What is gone, busy or unreachable by now falls out of the plan.
    void tidy(Game* game) {
        auto* c = game->caravans();
        const auto open = c->towns();
        if (!open.contains(town)) { town = open.isEmpty() ? -1 : open.first(); wishes.clear(); }
        people.removeIf([&](unsigned int id) { const auto* gnome = game->gm()->gnome(id); return !gnome || !c->free(*gnome); });
        beasts = qBound(0,beasts,c->freeBeasts());
        carts = qBound(0,carts,qMin(c->freeCarts(),int(people.size()) + beasts));
    }

    struct Ware { QString key, good; int price = 0, about = 0; };
    static QList<Ware> wares(Game* game, int town) {
        QList<Ware> out;
        if (town < 0) return out;
        const auto market = game->overworld()->market(town);
        auto sells = market.sells;
        if (sells.removeAll("seeds")) sells << "seeds";   // a long list, so it comes last
        for (const auto& good : sells) for (const auto& row : Trade::shelf(good)) {
            const bool beast = row.value("Type").toString() == "Animal";
            out.append({row.value("Item").toString() + "|" + row.value(beast ? "Gender" : "Material").toString(),good,game->caravans()->asks(row),qMax(1,qRound(row.value("Max_").toInt() * market.volume * .9))});
        }
        return out;
    }
    struct Good { Trade::Good stock; int offer = 0; bool wanted = false; };
    static QList<Good> goods(Game* game, int town) {
        QList<Good> out;
        const auto needs = game->overworld()->market(town).needs;
        for (const auto& stock : game->trade()->goods()) {
            Good one{stock,game->caravans()->offer(town,stock.item,stock.material,stock.quality),needs.contains(Trade::goodOf(stock.item))};
            out << one;
        }
        std::stable_sort(out.begin(),out.end(),[](const Good& a, const Good& b) {
            if (a.wanted != b.wanted) return a.wanted;
            if (a.stock.trade != b.stock.trade) return a.stock.trade;
            return a.offer * a.stock.count > b.offer * b.stock.count;
        });
        return out;
    }
    static QString key(const Trade::Good& good) { return QString("%1|%2|%3").arg(good.item,good.material).arg(good.quality); }
    static QString days(int hours) { return hours < 24 ? QString("less than a day") : hours < 36 ? QString("a day") : QString("%1 days").arg((hours + 12) / 24); }
    static QString road(double danger) { return danger < .01 ? "The road is safe." : danger < .06 ? "The road is mostly quiet." : danger < .14 ? "The road is risky, send somebody who can fight." : "The road is dangerous, send guards."; }

    static QString status(Game* game, const Caravans::Caravan& one) {
        const auto left = one.next > GameState::tick ? one.next - GameState::tick : 0;
        switch (one.state) {
            case Caravans::LEAVING: return "Leaving for " + one.name + ". The goods go along when the last one is over the edge of the map.";
            case Caravans::OUTWARD: return QString("On the road to %1, there in %2.").arg(one.name,TradeBoard::hours(left));
            case Caravans::HOMEWARD: return QString("Coming home from %1, here in %2.").arg(one.name,TradeBoard::hours(left));
            case Caravans::WAITING: return "Back from " + one.name + (game->tactics()->raidAlert() ? ", waiting for the raiders to go." : ", looking for a way in.");
            default: return "Back from " + one.name + ", unpacking.";
        }
    }

    void rows(Game* game, std::vector<G::Row>& out) {
        auto* c = game->caravans();
        const auto& world = *game->overworld();
        tidy(game);
        const auto wide = [&](const char* name, const QString& text, G::Style style = G::Label, bool top = true) { out.push_back({name,top ? G::Top : G::Body,"head",{cell("",text,950,style)}}); };
        for (const auto& one : c->all())
            out.push_back({"way:" + std::to_string(one.id),G::Top,"rule",{cell("",status(game,one),one.state == Caravans::LEAVING ? 800 : 950,G::On)}});
        for (size_t i = 0; i < c->all().size(); ++i) if (c->all().at(int(i)).state == Caravans::LEAVING) out[i].cells.push_back(cell("caravan_back","Call back",150));
        if (town < 0) { wide("none","No friendly town can be reached from here."); return; }
        const auto way = c->journey(town);
        const auto& place = world.towns()[town];
        const auto market = world.market(town);
        out.push_back({"town",G::Top,"head",{cell("caravan_town_prev","<",50),cell("caravan_town",place.name,220),cell("caravan_town_next",">",50),
            cell("",QString("%1 of %2, %3 there%4").arg(Overworld::tierName(world.tier(town)),world.realms()[place.realm].name,days(way.hours),way.hub >= 0 ? " by way of " + world.towns()[way.hub].name : QString()),630,G::Label)}});
        out.push_back({"market",G::Top,"head",{cell("",(market.needs.isEmpty() ? QString("They lack nothing. ") : "They pay more for " + Trade::inWords(market.needs) + ". ") + QString("They can spend %1.").arg(c->purse(town)),560,G::Label),cell("",road(c->danger(town)),390,G::Label)}});
        const int room = Caravans::capacity(int(people.size()),beasts,carts);
        const auto now = plan();
        const int load = Caravans::pieces(now.cargo), food = c->provisions(town,int(people.size()));
        int worth = 0, cost = 0;
        for (const auto& one : now.cargo) worth += c->offer(town,one.item,one.material,one.quality) * one.count;
        const auto shelf = wares(game,town);
        for (const auto& ware : shelf) cost += ware.price * wishes.value(ware.key);
        const auto no = c->refusal(now);
        out.push_back({"sum",G::Top,"head",{cell("",QString("Load %1 of %2").arg(load).arg(room),140,load > room ? G::Warn : G::Label),
            cell("",QString("Food for the way: %1 meals, %1 drinks").arg(food),270,c->stored(true) < food || c->stored(false) < food ? G::Warn : G::Label),
            cell("",QString("Worth %1 there, shopping %2, credit %3").arg(qMin(worth,c->purse(town))).arg(cost).arg(game->trade()->credit()),360,cost > qMin(worth,c->purse(town)) + game->trade()->credit() ? G::Warn : G::Label),
            cell("caravan_send","Send them",180,no.isEmpty() ? G::On : G::Off)}});
        if (!no.isEmpty()) wide("why",no,G::Warn);

        out.push_back({"who",G::Body,"head",{cell("",QString("Who goes: %1").arg(people.size()),230,G::Label),cell("caravan_pick","Whoever is free",170),
            cell("",QString("Pack animals %1 of %2").arg(beasts).arg(c->freeBeasts()),180,G::Label),cell("caravan_beasts","Change",85,c->freeBeasts() ? G::Button : G::Off),
            cell("",QString("Carts %1 of %2").arg(carts).arg(c->freeCarts()),130,G::Label),cell("caravan_carts","Change",85,c->freeCarts() ? G::Button : G::Off),cell("","",70,G::Label)}});
        QList<Gnome*> free;
        for (auto* gnome : game->gm()->gnomes()) if (c->free(*gnome)) free << gnome;
        for (int i = 0; i < free.size(); i += 4) {
            G::Row row{"person:" + std::to_string(i),G::Body,"member",{}};
            static const char* acts[] = {"caravan_who0","caravan_who1","caravan_who2","caravan_who3"};
            QStringList ids;
            for (int k = 0; k < 4; ++k) {
                if (i + k >= free.size()) { row.cells.push_back(cell("","",k == 3 ? 236 : 238,G::Label)); continue; }
                auto* gnome = free[i + k];
                ids << QString::number(gnome->id());
                const int fights = qMax(gnome->getSkillLevel("Melee"),gnome->getSkillLevel("Ranged"));
                row.cells.push_back(cell(acts[k],gnome->name() + (fights ? QString(", fights %1").arg(fights) : QString()),k == 3 ? 236 : 238,people.contains(gnome->id()) ? G::On : G::Off));
            }
            row.key = "person:" + ids.join(',').toStdString();
            out.push_back(row);
        }

        out.push_back({"cargo",G::Body,"head",{cell("","To sell",330,G::Label),cell("","They pay",100,G::Label),cell("","In store",100,G::Label),cell("","Goes along",110,G::Label),cell("caravan_pack","Pack what they need",190),cell("caravan_empty","Nothing",120)}});
        int shown = 0;
        for (const auto& good : goods(game,town)) {
            const auto id = key(good.stock);
            const int along = cargo.value(id);
            if (++shown > MostGoods && !along) continue;
            out.push_back({"load:" + id.toStdString(),G::Body,"member",{cell("",TradeBoard::name(good.stock.item,good.stock.material,good.stock.quality) + (good.wanted ? " (needed)" : ""),330,good.wanted || good.stock.trade ? G::On : G::Label),
                cell("",QString::number(good.offer),100,G::Label),cell("",QString::number(good.stock.count),100,G::Label),cell("",along ? QString::number(along) : QString("-"),110,along > good.stock.count ? G::Warn : along ? G::On : G::Label),
                cell("caravan_less","- 10",90,along ? G::Button : G::Off),cell("caravan_more","+ 10",100,along < good.stock.count ? G::Button : G::Off),cell("caravan_all","All",120,along < good.stock.count ? G::Button : G::Off)}});
        }
        if (!shown) wide("nogoods","Nothing in your stockpiles that they would take.",G::Label,false);

        out.push_back({"wishes",G::Body,"head",{cell("","To buy there",330,G::Label),cell("","About",100,G::Label),cell("","They have",100,G::Label),cell("","Bring",110,G::Label),cell("","Paid from the sale and your credit",310,G::Label)}});
        for (const auto& ware : shelf) {
            const int want = wishes.value(ware.key);
            out.push_back({"wish:" + ware.key.toStdString(),G::Body,"member",{cell("",Trade::label(ware.key.section('|',0,0),ware.key.section('|',1)),330,G::Label),cell("",QString::number(ware.price),100,G::Label),
                cell("",QString("about %1").arg(ware.about),100,G::Label),cell("",want ? QString::number(want) : QString("-"),110,want ? G::On : G::Label),
                cell("caravan_want_less","- 1",90,want ? G::Button : G::Off),cell("caravan_want","+ 1",100),cell("caravan_want_ten","+ 10",120)}});
        }
        if (!c->reports().isEmpty()) {
            wide("past","The last ones that came home",G::Label,false);
            for (int i = 0; i < c->reports().size(); ++i) for (int k = 0; k * 125 < c->reports()[i].size(); ++k)
                wide(("past:" + std::to_string(i) + "." + std::to_string(k)).c_str(),c->reports()[i].mid(k * 125,125),G::Label,false);
        }
    }

    static QString hint(const QString& act) {
        if (act == "caravan_send") return "They walk off the map with the goods and are gone until they come back. While they are away they cannot help you.";
        if (act == "caravan_back") return "They turn round. Nothing has been taken from the stores yet.";
        if (act.startsWith("caravan_town")) return "The next friendly town. The near ones come first. You can also choose one on the world map.";
        if (act == "caravan_beasts") return "A yak or a llama carries 60 pieces. Click for one more, right-click for one less.";
        if (act == "caravan_carts") return "A cart holds 40 pieces more. Every settler or animal can pull one.";
        if (act == "caravan_pick") return "Adds a free settler, one who fights well first.";
        if (act.startsWith("caravan_who")) return "Goes along or stays. A settler carries 20 pieces.";
        if (act == "caravan_pack") return "Fills the caravan: first what they need, then what you make for sale. Goods below your targets stay at home, and food and drink for a season.";
        if (act == "caravan_empty") return "Takes everything off the list.";
        if (act == "caravan_more" || act == "caravan_less" || act == "caravan_all") return "How many of these go along.";
        if (act.startsWith("caravan_want")) return "How many to buy, if they have them and the money lasts.";
        return {};
    }

    // Leaves alone what the colony lives on.
    void pack(Game* game, const ItemLimits& limits) {
        cargo.clear();
        int room = Caravans::capacity(int(people.size()),beasts,carts), money = game->caravans()->purse(town);
        // Food and drink only from a full larder: what everybody at home needs for a season stays, and what the caravan eats.
        const int all = int(game->gm()->gnomes().size()), way = game->caravans()->provisions(town,int(people.size()));
        int meals = game->caravans()->stored(true) - all * 2 * Reserve - way, drinks = game->caravans()->stored(false) - all * Reserve - way;
        auto best = goods(game,town);
        std::stable_sort(best.begin(),best.end(),[](const Good& a, const Good& b) { return a.offer > b.offer; });   // room is what they have least of
        for (const bool needed : {true, false}) for (const auto& good : best) {
            const auto kind = Trade::goodOf(good.stock.item);
            if (room <= 0 || money <= 0) return;
            if (good.wanted != needed || (!needed && !good.stock.trade) || good.offer <= 0) continue;
            int* larder = kind == "food" ? &meals : kind == "drink" ? &drinks : nullptr;
            const int spare = larder ? *larder : int(game->inv()->itemCount(good.stock.item,"any")) - limits.stopLevel(good.stock.item) - (good.stock.trade ? 0 : Spare);
            const int count = qMin(qMin(good.stock.count,spare),qMin(room,money / good.offer));
            if (count <= 0) continue;
            cargo[key(good.stock)] = count;
            if (larder) *larder -= count;
            room -= count;
            money -= count * good.offer;
        }
    }
    static constexpr int Reserve = 12; // days, a whole winter
    static constexpr int Spare = 20; // of ordinary goods without a target, for the workshops

    QString act(Game* game, const ItemLimits& limits, const QString& rowKey, const QString& act, int step) {
        auto* c = game->caravans();
        const auto id = rowKey.section(':',1);
        QString answer;
        tidy(game);
        if (act == "caravan_back") return c->callBack(id.toUInt()) ? "They come back." : "They are gone already.";
        if (act.startsWith("caravan_town")) {
            const auto open = c->towns();
            if (open.isEmpty()) return "No friendly town can be reached from here.";
            const int by = act == "caravan_town_prev" ? -1 : act == "caravan_town_next" ? 1 : step < 0 ? -1 : 1;
            town = open.at((open.indexOf(town) + by + open.size()) % open.size());
            wishes.clear();
        }
        else if (act == "caravan_beasts") beasts = (beasts + step + c->freeBeasts() + 1) % (c->freeBeasts() + 1);
        else if (act == "caravan_carts") { const int most = qMin(c->freeCarts(),int(people.size()) + beasts); carts = (carts + step + most + 1) % (most + 1); }
        else if (act.startsWith("caravan_who")) {
            const auto who = id.split(',').value(act.right(1).toInt()).toUInt();
            if (!who) return {};
            if (!people.removeOne(who)) people << who;
        }
        else if (act == "caravan_pick") {
            Gnome* best = nullptr;
            for (auto* gnome : game->gm()->gnomes()) {
                if (!c->free(*gnome) || people.contains(gnome->id())) continue;
                const auto fights = [](const Gnome* g) { return qMax(g->getSkillLevel("Melee"),g->getSkillLevel("Ranged")); };
                if (!best || fights(gnome) > fights(best)) best = gnome;
            }
            if (!best) return "Everybody free is on the list.";
            people << best->id();
            answer = best->name() + " goes along.";
        }
        else if (act == "caravan_pack") { if (people.isEmpty()) return "Choose who goes first."; pack(game,limits); answer = cargo.isEmpty() ? "You have nothing to spare that they want." : "Packed."; }
        else if (act == "caravan_empty") cargo.clear();
        else if (act == "caravan_more" || act == "caravan_less" || act == "caravan_all") {
            int there = 0;
            for (const auto& good : goods(game,town)) if (key(good.stock) == id) there = good.stock.count;
            const int next = act == "caravan_all" ? there : qBound(0,cargo.value(id) + (act == "caravan_more" ? 10 : -10) * (step < 0 ? -1 : 1),there);
            if (next) cargo[id] = next; else cargo.remove(id);
        }
        else if (act.startsWith("caravan_want")) {
            const int next = qBound(0,wishes.value(id) + (act == "caravan_want_less" ? -1 : act == "caravan_want_ten" ? 10 : 1) * (step < 0 ? -1 : 1),500);
            if (next) wishes[id] = next; else wishes.remove(id);
        }
        else if (act == "caravan_send") {
            const auto now = plan();
            const auto no = c->refusal(now);
            if (!no.isEmpty()) return no;
            c->send(now);
            answer = "They are leaving for " + game->overworld()->towns()[town].name + ".";
            people.clear(); cargo.clear(); wishes.clear(); beasts = carts = 0;
        }
        save();
        return answer;
    }
};
