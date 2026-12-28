// "Keep at least" limits for any item a built workshop can make or a settler can gather.
// Below the limit work starts, at the stop level it ends. In between it keeps going if it had
// started, so orders do not flicker around one number. Saved with the colony.
#pragma once
#include "workshop_orders.h"
#include "../../src/gui/strings.h"
#include "gather_manager.h"
#include "../../src/game/itemhistory.h"
#include "../../src/base/gamestate.h"
#include "../../src/base/logger.h"
#include "../../src/game/game.h"
#include "../../src/game/workshopmanager.h"

struct ItemLimits {
    static constexpr int Max = 990, MaxDepth = 4, Batch = 20; // Batch: ingredients gathered at once
    QMap<QString,int> minimums;
    QMap<QString,int> days;      // Limits given as days of use. The number is worked out again every day.
    int counted = -1;
    QMap<QString,int> stops;     // Only where the player chose one.
    QSet<QString> restocking;    // Below the limit and not yet back at the stop level.
    QMap<QString,QString> notes; // Why an item below its limit is not being made.
    QString selected;
    quint64 nextCheck = 0;
    QString lastServed;

    static QString outputOf(const QString& craft) {
        static QHash<QString,QString> outputs;
        if (outputs.isEmpty())
            for (const auto& row : DB::selectRows("Crafts"))
                outputs.insert(row.value("ID").toString(),row.value("ItemID").toString());
        return outputs.value(craft);
    }

    // A fifth above the limit for bulk goods. Single pieces such as tools stop at the limit.
    int stopLevel(const QString& item) const {
        const int minimum = minimums.value(item);
        return qMax(minimum,stops.contains(item) ? stops.value(item) : minimum < 10 ? minimum : minimum + qMax(1,minimum/5));
    }

    void save() const {
        QVariantMap out, end;
        for (auto it = stops.begin(); it != stops.end(); ++it) end.insert(it.key(),it.value());
        GameState::colonyPlan.insert("ItemStops",end);
        for (auto it = minimums.begin(); it != minimums.end(); ++it) out.insert(it.key(),it.value());
        QVariantMap last;
        for (auto it = days.begin(); it != days.end(); ++it) last.insert(it.key(),it.value());
        GameState::colonyPlan.insert("ItemDays",last);
        GameState::colonyPlan.insert("ItemLimits",out);
    }

    void restore() {
        *this = {};
        const auto in = GameState::colonyPlan.value("ItemLimits").toMap();
        for (auto it = in.begin(); it != in.end(); ++it) minimums.insert(it.key(),qBound(1,it.value().toInt(),Max));
        const auto last = GameState::colonyPlan.value("ItemDays").toMap();
        for (auto it = last.begin(); it != last.end(); ++it)
            if (minimums.contains(it.key())) days.insert(it.key(),qBound(1,it.value().toInt(),ColonyNeeds::MostDays));
        const auto end = GameState::colonyPlan.value("ItemStops").toMap();
        for (auto it = end.begin(); it != end.end(); ++it)
            if (minimums.contains(it.key())) stops.insert(it.key(),qBound(1,it.value().toInt(),Max));
    }

    // Items with a limit stay listed even if their only workshop is removed.
    QStringList choices(Game* game) const {
        QSet<QString> found;
        for (const auto& id : minimums.keys()) found.insert(id);
        if (game)
            for (auto* shop : game->wsm()->workshops())
                for (const auto& craft : shop->crafts())
                    if (const auto item = outputOf(craft); !item.isEmpty()) found.insert(item);
        if (game) for (const auto& item : GatherManager::sources().keys()) found.insert(item);
        if (game) for (const auto& item : MineManager::items()) found.insert(item);
        QStringList list(found.begin(),found.end());
        list.sort();
        return list;
    }

    void browse(Game* game, int step) {
        const auto list = choices(game);
        if (list.isEmpty()) { selected.clear(); return; }
        const int at = int(list.indexOf(selected));
        selected = at < 0 ? list.first() : list.at((at + step + int(list.size())) % int(list.size()));
    }

    // Single steps for furniture and tools, tens for bulk goods.
    static int moved(int value, int direction) {
        if (direction > 0) return value < 10 ? value + 1 : qMin(Max,(value/10 + 1)*10);
        return value <= 10 ? qMax(0,value - 1) : ((value + 9)/10 - 1)*10;
    }

    // What days of use come to, by the use of the last season. An item nobody uses yet counts as one a day.
    static int worth(Game* game, const QString& item, int days) {
        const double used = usedPerDay(game,item,12);
        return qBound(1,int(std::ceil(days * (used > 0 ? used : 1))),Max);
    }

    void countDays(Game* game, bool now = false) {
        const int today = (GameState::year * 4 + GameState::season) * 12 + GameState::day;
        if (days.isEmpty() || (!now && today == counted)) return;
        counted = today;
        for (auto it = days.begin(); it != days.end(); ++it) { minimums[it.key()] = worth(game,it.key(),it.value()); stops.remove(it.key()); }
        save();
    }

    // From a number to days of use and back.
    void turnUnit(Game* game, const QString& item) {
        if (!minimums.contains(item)) return;
        if (days.remove(item)) { save(); return; }
        const double used = qMax(1.0,usedPerDay(game,item,12));
        days[item] = qBound(1,qRound(minimums.value(item) / used),ColonyNeeds::MostDays);
        nextCheck = 0;
        countDays(game,true);
    }

    void adjust(int direction, Game* game = nullptr) {
        if (selected.isEmpty()) return;
        if (game && days.contains(selected)) {
            if (direction < 0 && days.value(selected) == 1) { days.remove(selected); minimums.remove(selected); restocking.remove(selected); }
            else days[selected] = ColonyNeeds::movedDays(days.value(selected),direction);
            notes.remove(selected);
            nextCheck = 0;
            countDays(game,true);
            save();
            return;
        }
        days.remove(selected);
        const int next = moved(minimums.value(selected),direction);
        if (next) minimums[selected] = next; else { minimums.remove(selected); stops.remove(selected); restocking.remove(selected); }
        notes.remove(selected);
        nextCheck = 0;
        save();
    }

    void adjustStop(int direction) {
        if (!minimums.contains(selected) || days.contains(selected)) return;
        stops[selected] = qMax(minimums.value(selected),moved(stopLevel(selected),direction));
        nextCheck = 0;
        save();
    }

    void update(Game* game, const GatherManager& gathering = {}, bool foodShort = false) {
        if (!game || minimums.isEmpty() || GameState::tick < nextCheck) return;
        nextCheck = GameState::tick + 120;
        countDays(game);
        ManagedOrders::sweep(game);
        // Rotate the starting point so one large limit cannot hold a shared workshop.
        auto items = minimums.keys();
        const auto home = ColonyShelter::base(game);
        Gathering by{gathering,foodShort,false};
        const int from = int(items.indexOf(lastServed)) + 1;
        for (int i = 0; i < items.size(); ++i) {
            const auto item = items.at((from + i) % items.size());
            const int stock = int(game->inv()->reachableCount(item,home)), minimum = minimums.value(item), stop = stopLevel(item);
            if (stock < minimum) restocking.insert(item);
            else if (stock >= stop) restocking.remove(item);
            if (!restocking.contains(item)) { notes.remove(item); continue; }
            by.urgent = stock < usedPerDay(game,item);
            QSet<QString> visited;
            QString detail;
            const auto outcome = make(game,item,stop - stock,by,visited,0,detail);
            if (outcome == Outcome::Queued) {
                lastServed = item;
                Global::logger().log(LogType::COLONY,QString(by.urgent ? "Urgent: " : "") + QString("Queued %1 to keep %2 %3 (have %4).")
                    .arg(detail).arg(stop).arg(item).arg(stock),0);
                detail = "Making " + detail;
            } else if (notes.value(item) != detail && outcome == Outcome::Missing) {
                Global::logger().log(LogType::COLONY,item + " is below its limit. " + detail,0);
            }
            notes[item] = detail;
        }
    }

    // Average of the last full days. Less than that in stock makes an order urgent.
    static double usedPerDay(Game* game, const QString& item, int span = 3) {
        const auto points = game->ih()->points({item});
        int used = 0, days = 0;
        for (int i = int(points.size()) - 2; i >= 0 && days < span; --i) { used += points[i].minus; days += points[i].span; }
        return days ? double(used) / days : 0;
    }

    // Makes some of an item once, ingredients first. Returns whether anything is under way.
    static bool produce(Game* game, const QString& item, int amount, const GatherManager& gathering, bool foodShort, QString& detail) {
        QSet<QString> visited;
        const auto outcome = make(game,item,amount,{gathering,foodShort,false},visited,0,detail);
        if (outcome == Outcome::Queued) detail = "Making " + detail;
        return outcome != Outcome::Missing;
    }

private:
    struct Gathering { const GatherManager& manager; bool foodShort, urgent; };
    enum class Outcome { Queued, Working, Missing };

    // Which workshop to build for an item nobody makes yet, the simplest first.
    static QString makers(const QString& item) {
        static const auto shops = [] {
            QHash<QString,QStringList> out;
            for (const auto& row : DB::selectRows("Workshops"))
                for (const auto& craft : row.value("Crafts").toString().split('|',Qt::SkipEmptyParts))
                    if (const auto made = outputOf(craft); !made.isEmpty() && !out[made].contains(row.value("ID").toString())) out[made] << row.value("ID").toString();
            return out;
        }();
        QStringList names;
        for (const auto& shop : shops.value(item)) if (names.size() < 3) names << S::s("$WorkshopName_" + shop);
        return names.join(" or ");
    }

    // Queue one batch of the item, or of the first missing ingredient we can make.
    static Outcome make(Game* game, const QString& item, int amount, const Gathering& by, QSet<QString>& visited, int depth, QString& detail) {
        if (depth >= MaxDepth || visited.contains(item)) return Outcome::Missing;
        visited.insert(item);
        bool recipe = false, busy = false;
        QStringList missing;
        QString full;
        for (auto* shop : game->wsm()->workshops())
            for (const auto& craft : shop->crafts()) {
                // Large workshops only use up what is left over, see GrowManager.
                if (shop->growsThings() || outputOf(craft) != item) continue;
                recipe = true;
                // The engine stops a shop with 20 items on its output tile. Name that instead of waiting in silence.
                if (auto out = shop->outputPos(); game->inv()->countItemsAtPos(out) >= 20) { full = shop->name(); continue; }
                for (const auto& job : shop->jobList())
                    if (job.craftID == craft) { if (by.urgent) ManagedOrders::hurry(shop,job.id); detail = "Making " + craft; return Outcome::Working; }
                const auto order = WorkshopOrder::resolve(shop,game->inv(),craft);
                for (const auto& in : order.ingredients)
                    if (in.available < in.amount && !missing.contains(in.item)) missing.append(in.item);
                if (!order.ready()) continue;
                // Leave the player's own queue alone.
                if (!by.urgent && !shop->jobList().isEmpty()) { busy = true; continue; }
                if (ManagedOrders::queue(shop,game->inv(),craft,{},by.urgent) == WorkshopOrder::Result::Queued) {
                    detail = craft;
                    return Outcome::Queued;
                }
            }
        if (busy) { detail = "Waiting for an idle workshop."; return Outcome::Working; }
        if (!full.isEmpty()) {
            detail = "The output of " + full + " is full. " + item + " needs room in a stockpile.";
            return Outcome::Missing;
        }
        for (const auto& input : missing) {
            const auto outcome = make(game,input,qMin(amount,Batch),by,visited,depth + 1,detail);
            if (outcome != Outcome::Missing) return outcome;
        }
        if (by.manager.gather(game,item,amount,by.foodShort,detail)) return Outcome::Working;
        if (by.manager.mines && MineManager::mineable(item)) return by.manager.mines->supply(game,item,amount,detail) ? Outcome::Working : Outcome::Missing;
        // Name the ingredient closest to the item the player asked for.
        detail = !recipe && GatherManager::gatherable(item) ? "No ripe or grown " + item + " near home." : !recipe ? (makers(item).isEmpty() ? "No workshop makes " + item + "." : "Build a workshop for " + item + ": " + makers(item) + ".") : "Needs " + missing.join(" or ") + ".";
        return Outcome::Missing;
    }
};
