#pragma once

#include "../../src/base/db.h"
#include "../../src/base/global.h"
#include "../../src/base/util.h"
#include "../../src/game/inventory.h"
#include "../../src/game/workshop.h"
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
