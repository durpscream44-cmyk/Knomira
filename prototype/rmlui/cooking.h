// Which dish or drink a kitchen or distillery could make from what is there. Read from the recipes, so new ones work by themselves.
#pragma once
#include "workshop_orders.h"
#include "colony_needs.h"

struct Cooking {
    static int eats(const QString& item) { return DB::select("EatValue","Items",item).toInt(); }
    static int drinks(const QString& item) { return DB::select("DrinkValue","Items",item).toInt(); }
    static QString outputOf(const QString& recipe) { return DB::select("ItemID","Crafts",recipe).toString(); }

    // Cooked food only. What a field gives counts as food too, but nobody had to cook it.
    static const QStringList& meals() {
        static const QStringList all = [] {
            QStringList out;
            for (const auto& row : DB::selectRows("Items")) if (row.value("ItemGroup").toString() == "Cooked" && row.value("EatValue").toInt() > 0) out << row.value("ID").toString();
            return out;
        }();
        return all;
    }
    static int cooked(Inventory* inv) {
        int all = 0;
        for (const auto& item : meals()) all += int(inv->itemCount(item,"any"));
        return all;
    }
    // Food or drink that comes from a stove or a barrel, and the flour for it. Not what grows.
    static bool isDish(const QString& recipe) {
        static const QSet<QString> all = [] {
            QSet<QString> out;
            for (const auto& row : DB::selectRows("Crafts")) {
                const auto skill = row.value("SkillID").toString(), item = row.value("ItemID").toString();
                if ((skill == "Cooking" || skill == "Brewing") && (eats(item) > 0 || drinks(item) > 0 || item == "Flour")) out << row.value("ID").toString();
            }
            return out;
        }();
        return all.contains(recipe);
    }

    // With whenFree there is no hurry: only what can be spared, and something else each time.
    // Otherwise food or drink is short: only what leaves more pieces to eat or drink than before.
    static QString choose(Game* game, Workshop* shop, bool drink, bool whenFree, const ColonyNeeds::Stock& have, const ColonyNeeds& needs,
                          const QMap<QString,int>& minimums = {}) {
        const int settlers = int(game->gm()->gnomes().size());
        const bool foodShort = have.food < needs.foodMinimum(settlers), drinkShort = have.drink < needs.drinkMinimum(settlers);
        QString best;
        double most = 0;
        for (const auto& id : shop->crafts()) {
            if (!isDish(id)) continue;
            const auto output = outputOf(id);
            const int value = drink ? drinks(output) : eats(output);
            if (value <= 0) continue;
            const auto order = WorkshopOrder::resolve(shop,game->inv(),id);
            if (!order.ready() || !ManagedOrders::known(game,id)) continue;
            double gain = value * order.yieldCount;
            int food = drink ? 0 : order.yieldCount;    // pieces more or less afterwards
            bool fits = true;
            QMap<QString,int> uses;
            for (const auto& in : order.ingredients) uses[in.item] += in.amount;
            for (auto it = uses.begin(); it != uses.end() && fits; ++it) {
                const int stock = int(game->inv()->itemCount(it.key(),"any"));
                if (eats(it.key()) > 0) { food -= it.value(); if (!drink) gain -= eats(it.key()) * it.value(); }
                if (drinks(it.key()) > 0) { if (drink) gain -= drinks(it.key()) * it.value(); else fits = !drinkShort; }
                // Fruit is also wine, coal is also steel.
                const int kept = qMax(minimums.value(it.key()),it.key() == "RawCoal" ? 20 : whenFree && it.key() == "Fruit" ? 6 * settlers : 0);
                fits = fits && stock - it.value() >= kept;
            }
            if (!fits || gain <= 0) continue;
            if (drink ? food < 0 && foodShort : whenFree ? have.food + food < needs.foodMinimum(settlers) && food < 0 : food <= 0) continue;
            const double score = gain / (1 + int(game->inv()->itemCountWithInJob(output,"any")) / 2.);
            if (score > most) { most = score; best = id; }
        }
        return best;
    }
};
