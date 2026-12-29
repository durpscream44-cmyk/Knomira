#pragma once

#include "../../src/base/db.h"
#include "../../src/base/global.h"
#include "../../src/base/util.h"
#include "../../src/base/gamestate.h"
#include "../../src/base/logger.h"
#include "../../src/game/game.h"
#include "../../src/game/workshopmanager.h"
#include "../../src/game/jobmanager.h"
#include "../../src/game/job.h"
#include "../../src/game/inventory.h"
#include "../../src/game/workshop.h"
#include "../../src/game/gnome.h"
#include "../../src/game/gnomemanager.h"
#include "../../src/game/producers.h"
#include <algorithm>

// An order is a single batch. Keep the DB component order used by Workshop::addJob.
struct WorkshopOrder {
    struct Ingredient {
        QString item;
        int amount;
        QStringList choices;
        QString material, requirement;
        int available = 0;
    };
    QString recipe, output;
    int yieldCount = 0;
    QList<Ingredient> ingredients;

    static QString browse(Workshop* shop, const QString& current, int step) {
        if (!shop || shop->crafts().isEmpty()) return {};
        const auto& list = shop->crafts();
        const int count = int(list.size());
        return list.at((qMax(0, int(list.indexOf(current))) + step + count) % count);
    }

    static WorkshopOrder resolve(Workshop* shop, Inventory* inv, const QString& id,
                                 const QMap<int, QString>& pins = {}, int minQuality = 0) {
        WorkshopOrder order;
        if (!shop || !inv || !shop->crafts().contains(id)) return order;
        const auto row = DB::selectRow("Crafts", id);
        order.recipe = id;
        order.output = row.value("ItemID").toString();
        order.yieldCount = row.value("Amount").toInt();
        QMap<QString, QMap<QString,int>> stock;
        QList<int> priority;
        for (const auto& part : DB::selectRows("Crafts_Components", id)) {
            const int slot = int(order.ingredients.size());
            const QString item = part.value("ItemID").toString();
            const auto allowed = part.value("AllowedMaterial").toString().split('|', Qt::SkipEmptyParts);
            const auto types = part.value("AllowedMaterialType").toString().split('|', Qt::SkipEmptyParts);
            if (!stock.contains(item)) stock.insert(item, inv->materialCountsForItem(item, false,
                // Raw resources carry no quality, so a limit applies to crafted parts only.
                Global::craftable.contains(item) ? minQuality : 0));
            Ingredient input{item, part.value("Amount").toInt(), {}, {},
                             allowed.isEmpty() ? types.join(" or ") : allowed.join(" or ")};
            for (const auto& mat : Global::util->possibleMaterialsForItem(item)) {
                if (!allowed.isEmpty() && !allowed.contains(mat)) continue;
                if (!types.isEmpty() && !types.contains(Global::util->materialType(mat))) continue;
                if (stock[item].value(mat) > 0) input.choices.append(mat);
            }
            input.choices.removeDuplicates();
            input.choices.sort();
            order.ingredients.append(input);
            priority.append(slot);
        }
        // Reserve specific inputs first, e.g. the potato in shepherd's pie
        // must stay available for its own slot despite two generic vegetables.
        std::stable_sort(priority.begin(), priority.end(), [&](int a, int b) {
            if (pins.contains(a) != pins.contains(b)) return pins.contains(a);
            return order.ingredients[a].choices.size() < order.ingredients[b].choices.size();
        });
        for (int slot : priority) {
            auto& in = order.ingredients[slot];
            auto& counts = stock[in.item];
            in.material = pins.value(slot);
            if (!pins.contains(slot)) {
                for (const auto& mat : in.choices)
                    if (in.material.isEmpty() || counts.value(mat) > counts.value(in.material))
                        in.material = mat;
            }
            if (!in.choices.contains(in.material)) continue;
            in.available = counts.value(in.material);
            counts[in.material] = qMax(0, in.available - in.amount);
        }
        return order;
    }

    // 0 is Any. The DB ranks tiers from Bad (0) to Legendary.
    static QString qualityName(int rank) {
        if (rank > 0)
            for (const auto& row : DB::selectRows("Quality"))
                if (row.value("Rank").toInt() == rank)
                    return row.value("ID").toString() + (rank + 1 < DB::numRows("Quality") ? " or better" : "");
        return "Any";
    }

    bool ready() const {
        if (output.isEmpty() || yieldCount < 1 || ingredients.isEmpty()) return false;
        for (const auto& input : ingredients)
            if (input.amount <= 0 || input.available < input.amount || input.material.isEmpty()) return false;
        return true;
    }

    enum class Result { Queued, Missing, Repeating };
    static Result queue(Workshop* shop, Inventory* inv, const QString& id,
                        const QMap<int, QString>& pins, bool repeat, int minQuality = 0) {
        const auto order = resolve(shop, inv, id, pins, minQuality);
        if (!order.ready()) return Result::Missing;
        if (repeat)
            for (const auto& job : shop->jobList())
                if (job.craftID == id && job.mode == CraftMode::Repeat) return Result::Repeating;
        QStringList materials;
        for (const auto& input : order.ingredients) materials.append(input.material);
        shop->addJob(id, int(repeat ? CraftMode::Repeat : CraftMode::CraftNumber), 1, materials, minQuality);
        return Result::Queued;
    }

    static bool stopRepeat(Workshop* shop, const QString& id) {
        if (!shop) return false;
        const auto jobs = shop->jobList();
        for (const auto& job : jobs)
            if (job.craftID == id && job.mode == CraftMode::Repeat) {
                shop->cancelJob(job.id);
                return true;
            }
        return false;
    }
};

// Orders the colony placed by itself. An order is bound to one material. When that is used up before
// the order starts, it would block the workshop forever, so it is withdrawn. Player orders are never touched.
struct ManagedOrders {
    static constexpr int Patience = 600; // ticks an order may wait for its material

    static WorkshopOrder::Result queue(Workshop* shop, Inventory* inv, const QString& recipe, const QMap<int, QString>& pins = {}, bool urgent = false) {
        QSet<unsigned int> before;
        for (const auto& job : shop->jobList()) before.insert(job.id);
        const auto result = WorkshopOrder::queue(shop,inv,recipe,pins,false);
        if (result != WorkshopOrder::Result::Queued) return result;
        auto own = GameState::colonyPlan.value("OwnOrders").toMap();
        for (const auto& job : shop->jobList()) if (!before.contains(job.id)) own.insert(QString::number(job.id),0);
        GameState::colonyPlan.insert("OwnOrders",own);
        if (urgent) for (const auto& job : QList<CraftJob>(shop->jobList())) if (!before.contains(job.id)) shop->hurry(job.id);
        return result;
    }

    // Speeds up an order the colony placed itself. The player's own are left as they are.
    static void hurry(Workshop* shop, unsigned int job) {
        if (GameState::colonyPlan.value("OwnOrders").toMap().contains(QString::number(job))) shop->hurry(job);
    }

    static void sweep(Game* game) {
        const auto own = GameState::colonyPlan.value("OwnOrders").toMap();
        if (own.isEmpty()) return;
        QVariantMap left;
        for (auto* shop : game->wsm()->workshops()) {
            const auto jobs = shop->jobList();
            for (const auto& job : jobs) {
                const auto key = QString::number(job.id);
                if (!own.contains(key)) continue;
                QString missing;
                for (const auto& need : job.requiredItems)
                    if (int(game->inv()->reachableCount(need.itemSID,shop->outputPos(),need.materialSID)) < need.amount) missing = need.materialSID + " " + need.itemSID;
                // Someone at work has already claimed the material.
                for (const auto& work : game->jm()->allJobs()) if (work->isWorked() && work->craftJobID() == job.id) missing.clear();
                quint64 since = own.value(key).value<quint64>();
                if (missing.isEmpty()) since = 0;
                else if (!since) since = GameState::tick;
                else if (GameState::tick - since >= Patience) {
                    Global::logger().log(LogType::COLONY,QString("Withdrew the order for %1: no %2 left.").arg(job.craftID,missing),0);
                    shop->cancelJob(job.id);
                    continue;
                }
                left.insert(key,since);
            }
        }
        GameState::colonyPlan.insert("OwnOrders",left);
    }

    // An order nobody can do would only raise an alarm about missing workers.
    static bool known(Game* game, const QString& recipe) {
        const auto skill = DB::select("SkillID","Crafts",recipe).toString();
        for (auto* gnome : game->gm()->gnomes()) if (!gnome->isDead() && gnome->doesWork(skill)) return true;
        return false;
    }
};

// Orders for whoever finds no other work. One lies in a workshop at a time and makes room for any real order.
struct SpareOrders {
    static constexpr int Patience = 1200;   // ticks one may lie there before something else is tried
    QMap<unsigned int,quint64> waiting;     // own orders and since when

    static bool free(Game* game, Workshop* shop) {
        auto out = shop->outputPos();
        return shop->active() && shop->jobList().isEmpty() && !shop->crafts().isEmpty() && game->inv()->countItemsAtPos(out) < 18;
    }
    static int idle(Game* game) {
        int hands = 0;
        for (auto* gnome : game->gm()->gnomes()) hands += !gnome->isDead() && gnome->spends() == Producers::IDLE;
        return hands;
    }
    bool place(Game* game, Workshop* shop, const QString& recipe) {
        if (ManagedOrders::queue(shop,game->inv(),recipe) != WorkshopOrder::Result::Queued) return false;
        const auto id = shop->jobList().last().id;
        shop->whenFree(id);
        waiting.insert(id,GameState::tick);
        return true;
    }
    // Takes back the ones of its own kind that wait too long or are in the way.
    template <class Mine> void clear(Game* game, bool all, Mine mine) {
        QSet<unsigned int> there;
        for (auto* shop : game->wsm()->workshops()) {
            const auto jobs = shop->jobList();
            const bool others = std::any_of(jobs.begin(),jobs.end(),[](const CraftJob& job) { return !job.spare; });
            for (const auto& job : jobs) {
                if (!job.spare || !mine(job.craftID)) continue;
                there.insert(job.id);
                if (!waiting.contains(job.id)) waiting.insert(job.id,GameState::tick);
                const auto work = shop->currentJob();
                if (work && work->isWorked() && work->craftJobID() == job.id) { waiting[job.id] = GameState::tick; continue; }
                if (all || others || GameState::tick - waiting.value(job.id) > Patience) { shop->cancelJob(job.id); there.remove(job.id); }
            }
        }
        waiting.removeIf([&](auto it) { return !there.contains(it.key()); });
    }
};
