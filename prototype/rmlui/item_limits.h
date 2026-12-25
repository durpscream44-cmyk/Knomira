// "Keep at least" limits for any item a built workshop can make. Queues finite
// batches through the same order path as the recipe browser. Session preference.
#pragma once
#include "workshop_orders.h"
#include "../../src/base/gamestate.h"
#include "../../src/base/logger.h"
#include "../../src/game/game.h"
#include "../../src/game/workshopmanager.h"

struct ItemLimits {
    static constexpr int Max = 990, MaxDepth = 4;
    QMap<QString,int> minimums;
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

    void save() const {
        QVariantMap out;
        for (auto it = minimums.begin(); it != minimums.end(); ++it) out.insert(it.key(),it.value());
        GameState::colonyPlan.insert("ItemLimits",out);
    }

    void restore() {
        *this = {};
        const auto in = GameState::colonyPlan.value("ItemLimits").toMap();
        for (auto it = in.begin(); it != in.end(); ++it) minimums.insert(it.key(),qBound(1,it.value().toInt(),Max));
    }

    // Items with a limit stay listed even if their only workshop is removed.
    QStringList choices(Game* game) const {
        QSet<QString> found;
        for (const auto& id : minimums.keys()) found.insert(id);
        if (game)
            for (auto* shop : game->wsm()->workshops())
                for (const auto& craft : shop->crafts())
                    if (const auto item = outputOf(craft); !item.isEmpty()) found.insert(item);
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

    void adjust(int direction) {
        if (selected.isEmpty()) return;
        const int next = moved(minimums.value(selected),direction);
        if (next) minimums[selected] = next; else minimums.remove(selected);
        notes.remove(selected);
        nextCheck = 0;
        save();
    }

    void update(Game* game) {
        if (!game || minimums.isEmpty() || GameState::tick < nextCheck) return;
        nextCheck = GameState::tick + 120;
        // Rotate the starting point so one large limit cannot hold a shared workshop.
        auto items = minimums.keys();
        const int from = int(items.indexOf(lastServed)) + 1;
        for (int i = 0; i < items.size(); ++i) {
            const auto item = items.at((from + i) % items.size());
            const int stock = int(game->inv()->itemCount(item,"any")), minimum = minimums.value(item);
            if (stock >= minimum) { notes.remove(item); continue; }
            QSet<QString> visited;
            QString detail;
            const auto outcome = make(game,item,visited,0,detail);
            if (outcome == Outcome::Queued) {
                lastServed = item;
                Global::logger().log(LogType::COLONY,QString("Queued %1 to keep %2 %3 (have %4).")
                    .arg(detail).arg(minimum).arg(item).arg(stock),0);
                detail = "Making " + detail;
            } else if (notes.value(item) != detail && outcome == Outcome::Missing) {
                Global::logger().log(LogType::COLONY,item + " is below its limit. " + detail,0);
            }
            notes[item] = detail;
        }
    }

private:
    enum class Outcome { Queued, Working, Missing };

    // Queue one batch of the item, or of the first missing ingredient we can make.
    static Outcome make(Game* game, const QString& item, QSet<QString>& visited, int depth, QString& detail) {
        if (depth >= MaxDepth || visited.contains(item)) return Outcome::Missing;
        visited.insert(item);
        bool recipe = false, busy = false;
        QStringList missing;
        for (auto* shop : game->wsm()->workshops())
            for (const auto& craft : shop->crafts()) {
                if (outputOf(craft) != item) continue;
                recipe = true;
                for (const auto& job : shop->jobList())
                    if (job.craftID == craft) { detail = "Making " + craft; return Outcome::Working; }
                const auto order = WorkshopOrder::resolve(shop,game->inv(),craft);
                for (const auto& in : order.ingredients)
                    if (in.available < in.amount && !missing.contains(in.item)) missing.append(in.item);
                if (!order.ready()) continue;
                // Leave the player's own queue alone.
                if (!shop->jobList().isEmpty()) { busy = true; continue; }
                if (WorkshopOrder::queue(shop,game->inv(),craft,{},false) == WorkshopOrder::Result::Queued) {
                    detail = craft;
                    return Outcome::Queued;
                }
            }
        if (busy) { detail = "Waiting for an idle workshop."; return Outcome::Working; }
        for (const auto& input : missing) {
            const auto outcome = make(game,input,visited,depth + 1,detail);
            if (outcome != Outcome::Missing) return outcome;
        }
        // Name the ingredient closest to the item the player asked for.
        detail = !recipe ? "No workshop makes " + item + "." : "Needs " + missing.join(" or ") + ".";
        return Outcome::Missing;
    }
};
