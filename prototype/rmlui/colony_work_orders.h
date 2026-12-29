#pragma once
#include "workshop_orders.h"
#include "colony_needs.h"
#include "cooking.h"
#include "colony_shelter.h"
#include "../../src/base/logger.h"
#include "../../src/base/gamestate.h"
#include "../../src/game/game.h"
#include "../../src/game/gnomemanager.h"
#include "../../src/game/farmingmanager.h"
#include "../../src/game/farm.h"
#include "../../src/game/workshopmanager.h"
#include "../../src/game/squadtactics.h"

// Session preference. Only one finite order per idle production line.
// Player queues, farm switches and building placement remain under player control.
struct ColonyWorkOrders {
    static constexpr int OneDay = 2;   // pieces a settler eats or drinks in a day. With less left, orders are urgent
    bool enabled = false;
    ColonyNeeds needs;
    quint64 nextCheck = 0;
    SpareOrders spare;
    QString kitchenStatus, drinkStatus, warning;
    int stalledChecks = 0, lastRipe = 0, lastFruit = 0;

    void save() const {
        GameState::colonyPlan.insert("Needs",QVariantMap{{"On",enabled},{"Food",needs.foodSetting},{"Drink",needs.drinkSetting},{"Meals",needs.mealSetting},{"FoodDays",needs.foodDays},{"DrinkDays",needs.drinkDays}});
    }

    void restore() {
        *this = {};
        if (!GameState::colonyPlan.contains("Needs")) return;
        const auto in = GameState::colonyPlan.value("Needs").toMap();
        enabled = in.value("On").toBool();
        needs.foodDays = qBound(0,in.value("FoodDays").toInt(),ColonyNeeds::MostDays);
        needs.drinkDays = qBound(0,in.value("DrinkDays").toInt(),ColonyNeeds::MostDays);
        needs.foodSetting = qBound(ColonyNeeds::Automatic,in.value("Food").toInt(),ColonyNeeds::Max);
        needs.mealSetting = qBound(ColonyNeeds::Automatic,in.value("Meals",ColonyNeeds::Automatic).toInt(),ColonyNeeds::Max);
        needs.drinkSetting = qBound(ColonyNeeds::Automatic,in.value("Drink").toInt(),ColonyNeeds::Max);
    }

    void toggle() {
        const bool start = !enabled;
        const auto kept = needs; // The switch must not discard the player's minimums.
        *this = {};
        needs = kept;
        needs.brewing = false;
        enabled = start;
        Global::logger().log(LogType::COLONY, enabled ? "Automatic food and drink orders enabled."
                                                     : "Automatic orders off. Existing jobs kept.", 0);
        save();
    }

    // Everything edible or drinkable counts, not just what this manager can make.
    // With a place, only what a settler can walk to from there.
    static ColonyNeeds::Stock stock(Inventory* inv, const Position& from = Position()) {
        static const auto listed = [](const char* column) {
            QStringList ids;
            for (const auto& row : DB::selectRows("Items"))
                if (row.value(column).toInt() > 0) ids.append(row.value("ID").toString());
            return ids;
        };
        static const QStringList food = listed("EatValue"), drink = listed("DrinkValue");
        ColonyNeeds::Stock s;
        for (const auto& id : food) s.food += int(inv->reachableCount(id,from));
        for (const auto& id : drink) s.drink += int(inv->reachableCount(id,from));
        s.flour = int(inv->reachableCount("Flour",from));
        s.grain = int(inv->reachableCount("Grain",from));
        s.fruit = int(inv->reachableCount("Fruit",from));
        return s;
    }

    // Days without a harvest ahead: winter, and the first crop of spring needs about four more.
    // Counted from the middle of summer on, while there is time for another round of every crop.
    static double winterDays() {
        const double gone = GameState::day - 1 + GameState::hour / 24.0;
        if (GameState::seasonString == "Winter") return qMax(0.0,16 - gone);
        return GameState::seasonString == "Autumn" || (GameState::seasonString == "Summer" && gone >= 6) ? 16 : 0;
    }

    void adjust(Game* game, bool food, int direction) {
        const int n = game ? int(game->gm()->gnomes().size()) : 0;
        if (food) needs.adjustFood(n,direction); else needs.adjustDrink(n,direction);
        nextCheck = 0;
        save();
    }

    // Free hands cook and brew from what can be spared, up to the player's number of meals and half as much again in drinks.
    void whenFree(Game* game, const ColonyNeeds::Stock& have, const QMap<QString,int>& minimums) {
        const int n = int(game->gm()->gnomes().size());
        int idle = SpareOrders::idle(game);
        const bool meals = Cooking::cooked(game->inv()) < needs.mealTarget(n), drinks = needs.drinkMinimum(n) && have.drink < needs.drinkTarget(n);
        if (!meals && !drinks) return;
        for (auto* shop : game->wsm()->workshops()) {
            if (idle <= 0) return;
            if (!SpareOrders::free(game,shop)) continue;
            QString recipe;
            if (meals) {
                recipe = Cooking::choose(game,shop,false,true,have,needs,minimums);
                // A little flour opens up most of the dishes.
                if (have.flour < 5 && have.grain > n && !shop->crafts().filter("Flour").isEmpty())
                    if (const auto mill = shop->crafts().filter("Flour").first(); ManagedOrders::known(game,mill)) recipe = mill;
            }
            if (recipe.isEmpty() && drinks) recipe = Cooking::choose(game,shop,true,true,have,needs,minimums);
            if (!recipe.isEmpty() && spare.place(game,shop,recipe)) --idle;
        }
    }

    void update(Game* game, const QMap<QString,int>& minimums = {}) {
        if (!game || GameState::tick < nextCheck) return;
        if (!enabled) { if (!spare.waiting.isEmpty()) spare.clear(game,true,Cooking::isDish); return; }
        nextCheck = GameState::tick + 120;
        const bool raid = game->tactics()->raidAlert();
        spare.clear(game,raid,Cooking::isDish);
        const int n = int(game->gm()->gnomes().size());
        if (!n) return;
        ManagedOrders::sweep(game);
        auto* inv = game->inv();
        const auto have = stock(inv,ColonyShelter::base(game));
        needs.winterDays = winterDays();
        const int foodMinimum = needs.foodMinimum(n), drinkMinimum = needs.drinkMinimum(n);
        const auto report = [](QString& previous, const QString& state, const QString& detail) {
            if (state == previous) return;
            previous = state;
            if (!detail.isEmpty()) Global::logger().log(LogType::COLONY, detail, 0);
        };
        const auto queue = [&](QString& state, const QString& recipe, QString reason, bool urgent) {
            Workshop* idle = nullptr;
            Workshop* next = nullptr;
            bool found = false;
            for (auto* shop : game->wsm()->workshops()) {
                if (!shop->crafts().contains(recipe)) continue;
                found = true;
                for (const auto& job : shop->jobList())
                    if (job.craftID == recipe) { if (urgent) ManagedOrders::hurry(shop,job.id); return; }
                if (!idle && shop->jobList().isEmpty()) idle = shop;
                else if (!idle && urgent) next = shop;
            }
            if (!idle) idle = next;   // jumps the queue
            if (!idle) {
                report(state,"waiting"+recipe,recipe + (found ? " waiting for an idle workshop." : " needs a workshop."));
                return;
            }
            if (ManagedOrders::queue(idle,inv,recipe,{},urgent) != WorkshopOrder::Result::Queued) {
                report(state,"missing"+recipe,recipe+" needs available ingredients.");
                return;
            }
            report(state,recipe,QString(urgent ? "Urgent: queued " : "Queued ")+recipe+" "+reason);
        };
        const auto food = needs.nextFood(n,have);
        if (food == ColonyNeeds::Food::Bake || food == ColonyNeeds::Food::Mill)
            queue(kitchenStatus,food == ColonyNeeds::Food::Bake ? "Bread" : "FlourKitchen",
                  QString("with %1 of %2 food available.").arg(have.food).arg(foodMinimum),have.food < OneDay*n);
        else report(kitchenStatus,food == ColonyNeeds::Food::Enough ? "idle" : "empty",
                    food == ColonyNeeds::Food::Enough ? QString() : QString("Food is below the minimum with no grain or flour."));
        // No bread to be had, or a second kitchen stands idle: anything else that gives more to eat.
        const auto anything = [&](bool toDrink) {
            for (auto* shop : game->wsm()->workshops()) {
                if (!SpareOrders::free(game,shop)) continue;
                const auto recipe = Cooking::choose(game,shop,toDrink,false,have,needs,minimums);
                if (recipe.isEmpty() || ManagedOrders::queue(shop,inv,recipe,{},(toDrink ? have.drink : have.food) < OneDay*n) != WorkshopOrder::Result::Queued) continue;
                report(toDrink ? drinkStatus : kitchenStatus,"other" + recipe,QString("Queued %1 from what is there.").arg(recipe));
            }
        };
        if (food != ColonyNeeds::Food::Enough) anything(false);
        const auto drink = needs.nextDrink(n,have);
        if (drink == ColonyNeeds::Drink::Wine || drink == ColonyNeeds::Drink::Beer)
            queue(drinkStatus,drink == ColonyNeeds::Drink::Wine ? "FruitWine" : "Beer",
                  QString("with %1 of %2 drinks available.").arg(have.drink).arg(drinkMinimum),have.drink < OneDay*n);
        else report(drinkStatus,drink == ColonyNeeds::Drink::Enough ? "idle" : "empty",
                    drink == ColonyNeeds::Drink::Enough ? QString() : QString("Drinks are below the minimum with no fruit or grain to spare."));

        if (drink == ColonyNeeds::Drink::NoIngredients) anything(true);
        if (!raid) whenFree(game,have,minimums);

        int ripe = 0;
        for (auto* farm : game->fm()->allFarms()) {
            int total, tilled, planted, ready;
            farm->getInfo(total,tilled,planted,ready);
            ripe += ready;
        }
        stalledChecks = ripe && ripe >= lastRipe && have.fruit <= lastFruit ? stalledChecks+1 : 0;
        lastFruit = have.fruit;
        lastRipe = ripe;
        QString alert;
        if (stalledChecks >= 30 && have.fruit < 7*n)
            alert = "Ripe crops remain. Check harvest orders and hauling access.";
        else if (have.drink < 4*n && have.fruit <= n)
            alert = "Low drinks. Gather more fruit or order another drink.";
        else if (have.food < 3*n && !have.grain && !have.flour)
            alert = "Low food. Check farms and available workers.";
        report(warning,alert,alert);
    }
};
