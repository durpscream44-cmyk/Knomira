#pragma once
#include "workshop_orders.h"
#include "../../src/base/logger.h"
#include "../../src/base/gamestate.h"
#include "../../src/game/game.h"
#include "../../src/game/gnomemanager.h"
#include "../../src/game/farmingmanager.h"
#include "../../src/game/farm.h"
#include "../../src/game/workshopmanager.h"

// Session preference. Only one finite order per idle production line.
// Player queues, farm switches and building placement remain under player control.
struct ColonyWorkOrders {
    bool enabled = false, brewing = false;
    quint64 nextCheck = 0;
    QString kitchenStatus, drinkStatus, warning;
    int stalledChecks = 0, lastRipe = 0, lastFruit = 0;

    void toggle() {
        const bool start = !enabled;
        *this = {};
        enabled = start;
        Global::logger().log(LogType::COLONY, enabled ? "Automatic food and drink orders enabled."
                                                     : "Automatic orders off. Existing jobs kept.", 0);
    }

    void update(Game* game) {
        if (!enabled || !game || GameState::tick < nextCheck) return;
        nextCheck = GameState::tick + 120;
        const int n = int(game->gm()->gnomes().size());
        if (!n) return;
        auto* inv = game->inv();
        const int fruit = inv->itemCount("Fruit","Strawberry");
        const int bread = inv->itemCount("Bread","Wheat");
        const int flour = inv->itemCount("Flour","Wheat");
        const int grain = inv->itemCount("Grain","Wheat");
        const int drinks = inv->itemCount("Wine","Apple") + inv->itemCount("Wine","Strawberry")
                         + inv->itemCount("Beer","Wheat");
        const auto report = [](QString& previous, const QString& state, const QString& detail) {
            if (state == previous) return;
            previous = state;
            if (!detail.isEmpty()) Global::logger().log(LogType::COLONY, detail, 0);
        };
        const auto queue = [&](QString& state, const QString& recipe, const QString& material, QString reason) {
            Workshop* idle = nullptr;
            bool found = false;
            for (auto* shop : game->wsm()->workshops()) {
                if (!shop->crafts().contains(recipe)) continue;
                found = true;
                for (const auto& job : shop->jobList())
                    if (job.craftID == recipe) return;
                if (!idle && shop->jobList().isEmpty()) idle = shop;
            }
            if (!idle) {
                report(state,"waiting"+recipe,recipe + (found ? " waiting for an idle workshop." : " needs a workshop."));
                return;
            }
            if (WorkshopOrder::queue(idle,inv,recipe,{{0,material}},false) != WorkshopOrder::Result::Queued) {
                report(state,"missing"+recipe,recipe+" needs available ingredients.");
                return;
            }
            report(state,recipe,"Queued "+recipe+" "+reason);
        };
        if (bread < 12*n && (flour || grain))
            queue(kitchenStatus,flour ? "Bread" : "FlourKitchen","Wheat",
                  QString("with %1 bread and %2 grain available.").arg(bread).arg(grain));
        else report(kitchenStatus,"idle",{});
        if (drinks >= 24*n || fruit <= (drinks < 4*n ? 1 : 6)*n) brewing = false;
        else if (drinks < 21*n && fruit > (drinks < 4*n ? 1 : 7)*n) brewing = true;
        if (brewing)
            queue(drinkStatus,"FruitWine","Strawberry",
                  QString("with %1 drinks and %2 berries available.").arg(drinks).arg(fruit));
        else report(drinkStatus,"idle",{});

        int ripe = 0;
        for (auto* farm : game->fm()->allFarms()) {
            int total, tilled, planted, ready;
            farm->getInfo(total,tilled,planted,ready);
            ripe += ready;
        }
        stalledChecks = ripe && ripe >= lastRipe && fruit <= lastFruit ? stalledChecks+1 : 0;
        lastFruit = fruit;
        lastRipe = ripe;
        QString alert;
        if (stalledChecks >= 30 && fruit < 7*n)
            alert = "Ripe crops remain. Check harvest orders and hauling access.";
        else if (drinks < 4*n && fruit <= n)
            alert = "Low drinks. Gather more fruit or order another drink.";
        else if (bread+fruit < 3*n && !grain && !flour)
            alert = "Low food. Check farms and available workers.";
        report(warning,alert,alert);
    }
};
