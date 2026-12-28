// Farmsteads, tree nurseries and lumber camps: they turn seeds, fruit and cones the colony has left over into
// 60 percent of what the same would give in the open. Never the last seeds, and nothing the colony has plenty of.
#pragma once
#include "item_limits.h"

struct GrowManager {
    static constexpr int SeedsKept = 40, FruitKept = 20, TreesKept = 4;  // of each kind, for fields and groves
    static constexpr int Plenty = 100;                                   // of the product, unless there is a limit for it
    bool enabled = true;
    QString status;
    quint64 nextCheck = 0;

    void save() const { GameState::colonyPlan.insert("GrowSurplus",enabled); }
    void restore() { *this = {}; enabled = GameState::colonyPlan.value("GrowSurplus",true).toBool(); }
    void toggle() { enabled = !enabled; nextCheck = 0; save(); }

    static int kept(const QString& item, const QString& material) {
        return item == "Fruit" ? FruitKept : item == "Seed" && Global::util->materialType(material) != "Wood" ? SeedsKept : TreesKept;
    }

    // The recipe with the most left over of its input, and which kind.
    struct Pick { QString craft, material; int spare = 0; };
    static Pick choose(Game* game, Workshop* shop, const ItemLimits& limits, bool foodShort) {
        Pick best;
        for (const auto& craft : shop->crafts()) {
            const auto order = WorkshopOrder::resolve(shop,game->inv(),craft);
            if (order.ingredients.isEmpty()) continue;
            const auto& in = order.ingredients.first();
            const bool food = DB::select("EatValue","Items",order.output).toInt() > 0;
            const int enough = limits.minimums.contains(order.output) ? limits.stopLevel(order.output) : Plenty;
            if (!(food && foodShort) && int(game->inv()->itemCountWithInJob(order.output,"any")) >= enough) continue;
            const auto counts = game->inv()->materialCountsForItem(in.item,false,0);
            for (const auto& material : in.choices) {
                const int spare = counts.value(material) - kept(in.item,material);
                if (spare >= in.amount && spare > best.spare) best = {craft,material,spare};
            }
        }
        return best;
    }

    void update(Game* game, const ItemLimits& limits, bool foodShort, bool danger) {
        if (!game || GameState::tick < nextCheck) return;
        nextCheck = GameState::tick + 300;
        int shops = 0, busy = 0, resting = 0;
        for (auto* shop : game->wsm()->workshops()) {
            if (!shop->growsThings()) continue;
            ++shops;
            if (!shop->jobList().isEmpty()) { ++busy; continue; }
            if (shop->regrowing()) { ++resting; continue; }
            if (!enabled || danger || !Workshop::growingSeason()) continue;
            const auto pick = choose(game,shop,limits,foodShort);
            if (pick.craft.isEmpty()) continue;
            busy += ManagedOrders::queue(shop,game->inv(),pick.craft,{{0,pick.material}}) == WorkshopOrder::Result::Queued;
        }
        status = !shops ? "A farmstead, tree nursery or lumber camp turns leftover seeds, fruit and cones into goods."
            : !Workshop::growingSeason() ? "Large workshops rest in winter."
            : QString("%1 of %2 large workshops at work%3.%4").arg(busy).arg(shops).arg(resting ? QString(", %1 regrowing").arg(resting) : QString()).arg(busy + resting < shops && enabled ? " Nothing to spare for the others." : "");
    }
};
