// Plain advice from what the colony makes, uses and lacks. Looks once a day.
// Nothing happens without the player, unless he lets it place orders for surplus goods.
#pragma once
#include "item_limits.h"
#include "makers.h"
#include "worker_coverage.h"
#include "../../src/game/itemhistory.h"
#include "../../src/game/militarymanager.h"
#include "../../src/gui/strings.h"

struct Adviser {
    enum Act { None, Craft, Limit, Jobs };
    struct Tip {
        QString key, text, button;
        Act act = None;
        unsigned int shop = 0;
        QString item;     // to craft or to limit
        int amount = 0;
    };
    static constexpr int Window = 12;   // days it looks back, one season
    static constexpr int Hidden = 12;   // days a tip stays away after "Not now"

    QList<Tip> tips;
    bool orders = false;
    QMap<QString,int> hidden;           // tip and the day it may come back
    int checked = -1;

    static int today() { return (GameState::year * 4 + GameState::season) * 12 + GameState::day; }
    static QString name(const QString& item) {
        auto out = S::s("$ItemName_" + item);
        if (!out.isEmpty()) out[0] = out[0].toUpper();
        return out;
    }

    // Made and used per day over the last full days, at most a season.
    struct Rate { double made = 0, used = 0; int days = 0, stock = 0, gained = 0; };
    static Rate rate(const QVector<IH_point>& points) {
        Rate out;
        if (points.isEmpty()) return out;
        out.stock = points.last().total;
        int made = 0, used = 0;
        for (int i = int(points.size()) - 2; i >= 0 && out.days < Window; --i) { made += points[i].plus; used += points[i].minus; out.days += points[i].span; }
        if (out.days) { out.made = double(made) / out.days; out.used = double(used) / out.days; }
        out.gained = made - used;
        return out;
    }
    static Rate rate(Game* game, const QString& item) { return rate(game->ih()->points({item})); }

    void save() const {
        QVariantMap away;
        for (auto it = hidden.begin(); it != hidden.end(); ++it) if (it.value() > today()) away.insert(it.key(),it.value());
        GameState::colonyPlan.insert("Adviser",QVariantMap{{"Orders",orders},{"Hidden",away}});
    }
    void restore() {
        *this = {};
        const auto in = GameState::colonyPlan.value("Adviser").toMap();
        orders = in.value("Orders").toBool();
        const auto away = in.value("Hidden").toMap();
        for (auto it = away.begin(); it != away.end(); ++it) hidden.insert(it.key(),it.value().toInt());
    }

    void update(Game* game, const ItemLimits& limits, const WorkerCoverage::Report& workers, bool now = false) {
        if (!game || (!now && checked == today())) return;
        const bool newDay = checked != today();
        checked = today();
        tips.clear();
        below(game,limits);
        full(game);
        slow(game);
        idle(game);
        empty(game,limits);
        surplus(game,limits);
        if (const auto text = workers.text(); !text.isEmpty()) tips << Tip{"jobs",text,"Jobs",Jobs};
        tips.removeIf([&](const Tip& tip) { return hidden.value(tip.key) > checked; });
        if (orders && newDay)
            for (const auto& tip : tips) if (tip.act == Craft) { Global::logger().log(LogType::COLONY,"Adviser: " + craft(game,tip),0); break; }
    }

    // What the button of a tip does. The jobs screen is opened by the caller.
    QString press(Game* game, ItemLimits& limits, int at) {
        if (at < 0 || at >= tips.size()) return {};
        const auto tip = tips.at(at);
        QString answer;
        if (tip.act == Craft) answer = craft(game,tip);
        if (tip.act == Limit) {
            limits.minimums[tip.item] = tip.amount;
            limits.notes.remove(tip.item);
            limits.nextCheck = 0;
            limits.save();
            answer = QString("Keeping at least %1: %2.").arg(tip.amount).arg(name(tip.item));
        }
        if (tip.act == Craft || tip.act == Limit) hide(at);
        return answer;
    }
    void hide(int at) {
        if (at < 0 || at >= tips.size()) return;
        hidden[tips.at(at).key] = today() + Hidden;
        tips.removeAt(at);
        save();
    }

private:
    static QString craft(Game* game, const Tip& tip) {
        auto* shop = game->wsm()->workshop(tip.shop);
        if (!shop) return "That workshop is gone.";
        if (!shop->jobList().isEmpty()) return shop->name() + " is busy, try again later.";
        return ManagedOrders::queue(shop,game->inv(),tip.item) == WorkshopOrder::Result::Queued
            ? QString("Ordered at the %1: %2.").arg(shop->name(),name(ItemLimits::outputOf(tip.item))) : QString("The ingredients are gone or reserved.");
    }

    // A target that stays short, with the reason the order system gives.
    void below(Game* game, const ItemLimits& limits) {
        for (const auto& item : limits.restocking) {
            const int minimum = limits.minimums.value(item);
            if (!minimum) continue;
            const auto points = game->ih()->points({item});
            int days = 0;
            for (int i = int(points.size()) - 2; i >= 0 && points[i].span == 1 && points[i].total < minimum; --i) ++days;
            if (days < 2) continue;
            auto why = limits.notes.value(item);
            if (why.startsWith("Waiting for an idle")) why = "Its workshop is busy all day. A second one would help.";
            else if (why.startsWith("Making")) why = "It is being made, but not fast enough. A second workshop or another worker would help.";
            tips << Tip{"below:" + item,QString("%1: below %2 for %3 days. %4").arg(name(item)).arg(minimum).arg(days).arg(why)};
        }
    }

    // A workshop stops when its output tile is full.
    void full(Game* game) {
        for (auto* shop : game->wsm()->workshops())
            if (auto out = shop->outputPos(); game->inv()->countItemsAtPos(out) >= 20)
                tips << Tip{"full:" + QString::number(shop->id()),QString("%1 has stopped: its output is full. Make room in a stockpile or get more haulers.").arg(shop->name())};
    }

    // What has been held up for days: the worst workshop, the worst field and a workshop at its limit.
    static constexpr int SlowDays = 3, SlowShop = 25, SlowField = 30;   // percent
    void slow(Game* game) {
        for (const auto& maker : Makers::all(game,true)) {
            if (maker.days < SlowDays || !maker.held || maker.trouble < SlowShop || maker.why == Producers::FULL) continue;   // full() tells about that
            const bool worker = maker.why == Producers::NO_WORKER;
            QString text = QString(worker ? "%1 waits for a worker %2% of the time. Give more settlers that work." : "%1 lacks material %2% of the time.").arg(maker.name).arg(maker.trouble);
            if (const auto what = worker ? QString() : lacking(game,maker.key); !what.isEmpty()) text += " Missing now: " + what + ".";
            tips << Tip{"slow:" + QString::fromStdString(maker.key),text,worker ? "Jobs" : "",worker ? Jobs : None};
            break;
        }
        for (const auto& maker : Makers::all(game,true)) {
            if (maker.days < SlowDays || !maker.limit) continue;
            tips << Tip{"limit:" + QString::fromStdString(maker.key),QString("%1 is busy all day. If you need more of it, build a second one.").arg(maker.name)};
            break;
        }
        for (const auto& maker : Makers::all(game,false)) {
            if (maker.days < SlowDays || !maker.held || maker.trouble < SlowField) continue;
            tips << Tip{"slow:" + QString::fromStdString(maker.key),QString("%1: ripe crops or open work wait for a farmer %2% of the time. Let more settlers farm, or plant less.").arg(maker.name).arg(maker.trouble),"Jobs",Jobs};
            break;
        }
    }
    // Settlers who wander about for a good part of the day.
    static constexpr int IdleShare = 25;   // percent of the whole day, sleep and meals included
    void idle(Game* game) {
        const int free = game->producers()->report(Producers::Crew).percent(Producers::IDLE);
        if (free < IdleShare || game->producers()->daysOf(Producers::Crew) < SlowDays) return;
        QString text = QString("Your settlers have nothing to do for %1% of the day.").arg(free);
        if (!game->mil()->squads().isEmpty() && game->wsm()->getTrainingGrounds().isEmpty()) text += " With a training ground, squad members would practise fighting then.";
        else text += " Good time to build, or to set higher targets.";
        tips << Tip{"idle",text};
    }
    static QString lacking(Game* game, const std::string& key) {
        auto* shop = game->wsm()->workshop(QString::fromStdString(key).section(':',1).toUInt());
        if (!shop) return {};
        for (const auto& job : shop->jobList())
            if (!job.paused) for (const auto& need : job.requiredItems) if (need.avail < need.amount) return name(need.itemSID);
        return {};
    }

    // Goods that run out within days and that nobody has set a target for.
    void empty(Game* game, const ItemLimits& limits) {
        const auto wanted = limits.choices(game);
        for (const auto& row : DB::selectRows("Items")) {
            const auto item = row.value("ID").toString();
            // Food and drink have their own targets.
            if (row.value("EatValue").toInt() || row.value("DrinkValue").toInt() || limits.minimums.contains(item) || !wanted.contains(item)) continue;
            const auto now = rate(game,item);
            if (now.days < 3 || now.used < .5 || now.made >= now.used || !now.stock || now.stock > 4 * now.used) continue;
            const int keep = qMin(ItemLimits::Max,(int(now.used * 6) / 10 + 1) * 10);
            tips << Tip{"empty:" + item,QString("%1: %2 left, gone in %3. Keep at least %4?").arg(name(item)).arg(now.stock).arg(now.stock < 1.5 * now.used ? QString("a day") : QString("about %1 days").arg(qRound(now.stock / now.used))).arg(keep),
                        "Keep " + QString::number(keep),Limit,0,item,keep};
        }
    }

    // Goods made far faster than used, and the most valuable thing built workshops make of them.
    void surplus(Game* game, const ItemLimits& limits) {
        static const auto worth = [] {
            QHash<QString,int> out;
            for (const auto& row : DB::selectRows("Items")) out.insert(row.value("ID").toString(),row.value("Value").toInt());
            return out;
        }();
        // Things that go into other things are no use as trade goods.
        static const auto parts = [] {
            QSet<QString> out;
            for (const auto& row : DB::selectRows("Crafts_Components")) out.insert(row.value("ItemID").toString());
            return out;
        }();
        struct Best { double value = 0; bool isNew = false; Tip tip; } best;
        QHash<QString,Rate> rates;
        const auto rateOf = [&](const QString& item) { if (!rates.contains(item)) rates.insert(item,rate(game,item)); return rates.value(item); };
        const auto piles = [&](const QString& item) {
            const auto now = rateOf(item);
            return now.days >= 6 && now.gained >= 20 && now.made > 1.25 * now.used && now.stock >= 40 + limits.stopLevel(item);
        };
        // What piles up may go in directly, or one step before: logs become planks become a statue.
        QHash<QString,QString> from;
        for (auto* shop : game->wsm()->workshops())
            for (const auto& id : shop->crafts())
                for (const auto& in : DB::selectRows("Crafts_Components",id))
                    if (const auto item = in.value("ItemID").toString(); piles(item)) from.insert(ItemLimits::outputOf(id),item);
        for (auto* shop : game->wsm()->workshops())
            for (const auto& id : shop->crafts()) {
                const auto output = ItemLimits::outputOf(id);
                if (output.isEmpty() || parts.contains(output) || !worth.value(output)) continue;
                const auto order = WorkshopOrder::resolve(shop,game->inv(),id);
                if (!order.ready()) continue;
                double value = worth.value(output) * qMax(1,order.yieldCount);
                QString much;
                for (const auto& in : order.ingredients) {
                    value -= worth.value(in.item) * in.amount;
                    if (piles(in.item)) much = in.item;
                    else if (rateOf(in.item).stock < limits.stopLevel(in.item) + in.amount) { value = 0; break; }
                    else if (from.contains(in.item)) much = from.value(in.item);
                }
                if (much.isEmpty() || value <= 0) continue;
                const bool isNew = !rateOf(output).made && !rateOf(output).stock;
                if (std::pair(isNew,value) <= std::pair(best.isNew,best.value)) continue;
                const auto now = rateOf(much);
                best = {value,isNew,Tip{"much:" + much,QString("%1 more %2 made than used. The %3 can make: %4, worth %5.").arg(now.gained).arg(name(much),shop->name(),name(output)).arg(worth.value(output)),
                                        "Make one",Craft,shop->id(),id,1}};
            }
        if (best.value > 0) tips << best.tip;
    }
};
