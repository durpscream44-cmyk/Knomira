#pragma once
#include "workshop_orders.h"

// Opt-in disposable fixture. Supply one batch at a time, then let normal
// workshop, hauling and need jobs run. Never used by a playable colony.
static bool testWorkshopRecipes(GameManager& manager, QList<Workshop*> shops) {
    auto* game = manager.game();
    auto* inv = game->inv();
    const auto home = game->gm()->gnomes().first()->getPos();
    const QMap<QString, QString> samples{
        {"RawWood","Pine"}, {"Grain","Wheat"}, {"Flour","Wheat"}, {"Bread","Wheat"},
        {"Meat","Chicken"}, {"Sausage","Chicken"}, {"Milk","Yak"}, {"Cheese","Yak"},
        {"Egg","Duck"}, {"Mushroom","Mushroom"}, {"Wine","Apple"}, {"Fruit","Apple"},
        {"Sugar","Sugarbeet"}, {"Vegetable","Carrot"}, {"GlassJar","Glass"},
        {"Vinegar","Apple"}, {"RawCoal","Coal"}, {"FishMeat","GreenFish"},
        {"Berries","Blackberry"}, {"Honey","Bee"}
    };
    QMap<QString, unsigned int> piles;
    const auto storage = [&](const QString& output) {
        if (piles.contains(output)) return piles.value(output);
        Global::sel->setAction("CreateStockpile");
        const int width = output == "Flour" || output == "Bread" || output == "Sugar" ? 2 : 1;
        Position tile;
        int best = 100000;
        for (int y = 1; y < Global::dimY - 1; ++y)
            for (int x = 1; x < Global::dimX - width; ++x) {
                Position pos(x, y, home.z);
                if (pos.distSquare(home) >= best || pos.distSquare(home) < 9 ||
                    game->spm()->getStockpileAtPos(pos) || game->wsm()->workshopAt(pos) ||
                    game->w()->plants().contains(pos.toInt())) continue;
                Global::sel->updateSelection(pos, false, false);
                const auto& sel = Global::sel->getSelection();
                if (!sel.isEmpty() && sel.first().second) {
                    if (width == 2) {
                        Position next(x+1, y, home.z);
                        Global::sel->updateSelection(next, false, false);
                        if (sel.isEmpty() || !sel.first().second || game->spm()->getStockpileAtPos(next) ||
                            game->wsm()->workshopAt(next) || game->w()->plants().contains(next.toInt())) continue;
                    }
                    tile = pos;
                    best = pos.distSquare(home);
                }
            }
        require(!tile.isZero(), "Missing stockpile space");
        Global::sel->updateSelection(tile, false, false);
        require(!Global::sel->leftClick(tile, false, false), "First corner failed");
        Position last(tile.x + width - 1, tile.y, tile.z);
        Global::sel->updateSelection(last, false, false);
        require(Global::sel->leftClick(last, false, false), "Second corner failed");
        Global::sel->clear();
        auto* pile = game->spm()->getStockpileAtPos(tile);
        require(pile, "Stockpile missing");
        for (const auto& category : inv->categories()) pile->setCheckState(false, category);
        const auto row = DB::selectRow("Items", output);
        pile->setCheckState(true, row.value("Category").toString(), row.value("ItemGroup").toString(), output);
        piles.insert(output, pile->id());
        return pile->id();
    };
    int tried = 0, passed = 0;
    QMap<QString, QList<unsigned int>> intermediates;
    require(WorkshopOrder::queue(nullptr, inv, "Bread", {}, false) == WorkshopOrder::Result::Missing,
            "Unselected workshop accepted a recipe");
    for (auto* shop : shops) {
        QString recipe = WorkshopOrder::browse(shop, {}, 0);
        require(WorkshopOrder::browse(shop, recipe, -1) == shop->crafts().last(), "Reverse browse failed");
        for (const auto& expectedRecipe : shop->crafts()) {
            require(recipe == expectedRecipe, "Menu skipped a recipe");
            ++tried;
            for (const auto& g : game->gm()->gnomes()) {
                g->addNeed("Hunger", 140);
                g->addNeed("Thirst", 140);
                g->addNeed("Sleep", 100);
            }
            const auto row = DB::selectRow("Crafts", recipe);
            const auto output = row.value("ItemID").toString();
            const int expected = row.value("Amount").toInt();
            const auto pileID = storage(output);

            QList<unsigned int> supplied;
            for (const auto& part : DB::selectRows("Crafts_Components", recipe)) {
                const auto id = part.value("ItemID").toString();
                auto mat = part.value("AllowedMaterial").toString().section('|', 0, 0);
                if (mat.isEmpty()) mat = samples.value(id);
                require(!mat.isEmpty(), "Missing sample material");

                if ((recipe == "Bread" && id == "Flour") || (recipe == "PickledEgg" && id == "Vinegar"))
                    continue; // Only the earlier recorded batch can supply this input.
                for (int i = 0; i < part.value("Amount").toInt(); ++i) {
                    const auto uid = inv->createItem(home, id, mat);
                    require(uid, "Ingredient creation failed");
                    supplied.append(uid);
                }
            }
            // Allow any existing ingredient piles to finish hauling before ordering.
            if (recipe == "DropCandy") {
                for (int i = 0; i < 64; ++i) {
                    if (inv->itemCountInStockpile("Sugar", "Sugarbeet") == 2) break;
                    advance(manager, 16);
                }
                std::printf("DropCandy sugar stored %u free %u\n", inv->itemCountInStockpile("Sugar", "Sugarbeet"),
                            inv->itemCount("Sugar", "Sugarbeet"));
            }
            QSet<unsigned int> before;
            for (const auto& item : inv->allItems()) before.insert(item.id());
            const auto menu = WorkshopOrder::resolve(shop, inv, recipe);
            if (!menu.ready()) {
                for (const auto& in : menu.ingredients)
                    std::printf("Unavailable %s %s %s free %d need %d\\n", qPrintable(recipe),
                                qPrintable(in.item), qPrintable(in.material), in.available, in.amount);
            }
            require(menu.output == output && menu.yieldCount == expected, "Wrong menu yield");
            if (recipe == "ShepherdsPie") {
                require(menu.ingredients.size() == 4 && menu.ingredients[2].material == "Potato" &&
                        !WorkshopOrder::resolve(shop, inv, recipe, {{0, "Potato"}}).ready(),
                        "One potato counted twice");
            }
            if (recipe == "FlourKitchen") {
                require(WorkshopOrder::queue(shop, inv, "Beer", {}, false) == WorkshopOrder::Result::Missing &&
                        WorkshopOrder::queue(shop, inv, recipe, {{0, "Pine"}}, false) == WorkshopOrder::Result::Missing &&
                        WorkshopOrder::queue(shop, inv, "Bread", {}, false) == WorkshopOrder::Result::Missing,
                        "Wrong shop, invalid material or absent flour accepted");
                require(WorkshopOrder::queue(shop, inv, recipe, {{0, "Wheat"}}, true) == WorkshopOrder::Result::Queued &&
                        WorkshopOrder::queue(shop, inv, recipe, {}, true) == WorkshopOrder::Result::Repeating &&
                        WorkshopOrder::stopRepeat(shop, recipe) && shop->jobList().isEmpty(), "Repeat controls failed");
            }
            require(WorkshopOrder::queue(shop, inv, recipe, {}, false) == WorkshopOrder::Result::Queued,
                    "Menu rejected supplied recipe");
            QList<unsigned int> products;
            int stored = 0;
            for (int step = 0; step < 200; ++step) {
                advance(manager, 16);
                stored = 0;
                products.clear();
                for (const auto& item : inv->allItems())
                    if (!before.contains(item.id()) && item.itemSID() == output) {
                        products.append(item.id());
                        if (item.isInStockpile() == pileID) ++stored;
                    }
                if (stored == expected) break;
            }
            if (stored != expected) {
                for (auto uid : supplied) if (inv->itemExists(uid))
                    std::printf("Pending %s input %s job %u pile %u\n", qPrintable(recipe),
                                qPrintable(inv->itemSID(uid)), inv->isInJob(uid), inv->isInStockpile(uid));
            }
            const auto remaining = shop->jobList();
            for (const auto& pending : remaining)
                if (pending.craftID == recipe) shop->cancelJob(pending.id);
            const auto product = products.isEmpty() ? 0u : products.first();
            const auto material = product ? inv->materialSID(product) : QString("-");
            bool used = false;
            if (product && (inv->drinkValue(product) || inv->nutritionalValue(product))) {
                const QString need = inv->drinkValue(product) ? "Thirst" : "Hunger";
                const auto tester = game->gm()->gnomes().first();
                int consumed = 0;
                for (int n = 0; n < products.size(); ++n) {
                    tester->addNeed(need, -10);
                    for (int step = 0; step < 60 && tester->need(need) <= -10; ++step) advance(manager, 16);
                    if (tester->need(need) > -10) ++consumed;
                    // IsFull checks for at least 100 on a later behavior tick.
                    // Leave room for decay and finish the meal before providing
                    // the next recipe's edible ingredients.
                    tester->addNeed(need, 140);
                    advance(manager, 64);
                }
                used = consumed == expected;
                for (auto id : products) used &= !inv->itemExists(id);
            } else if (output == "Plank" && product) {
                Global::sel->setAction("BuildWall");
                Global::sel->setItemID("PlankWall");
                Global::sel->setMaterials({material});
                Position wall;
                for (int y = 1; y < Global::dimY-1 && wall.isZero(); ++y)
                    for (int x = 1; x < Global::dimX-1 && wall.isZero(); ++x) {
                        Position pos(x,y,home.z);
                        if (pos.distSquare(home) > 100 || pos.distSquare(home) < 49 ||
                            game->spm()->getStockpileAtPos(pos) || game->wsm()->workshopAt(pos)) continue;
                        Global::sel->updateSelection(pos, false, false);
                        const auto& sel = Global::sel->getSelection();
                        if (!sel.isEmpty() && sel.first().second && game->w()->isWalkable(pos)) wall = pos;
                    }
                require(!wall.isZero() && !Global::sel->leftClick(wall, false, false), "Wall start failed");
                Global::sel->updateSelection(wall, false, false);
                require(Global::sel->leftClick(wall, false, false), "Wall end failed");
                Global::sel->clear();
                for (int i = 0; i < 100 && game->w()->isWalkable(wall); ++i) advance(manager, 16);
                used = !game->w()->isWalkable(wall) && game->jm()->getJobAtPos(wall).isNull() &&
                       inv->isInStockpile(product) != pileID;
            }
            if (output == "Flour" || output == "Vinegar") {
                if (products.size() == expected && stored == expected) intermediates[output] = products;
            }
            if (recipe == "Bread" || recipe == "PickledEgg") {
                const QString input = recipe == "Bread" ? "Flour" : "Vinegar";
                const auto ids = intermediates.take(input);
                int spent = 0;
                for (auto id : ids) if (!inv->itemExists(id)) ++spent;
                const bool verified = spent == 1 && products.size() == expected;
                std::printf("Ingredient %s used %d\n", qPrintable(input), int(verified));
                if (verified) ++passed;
            }
            std::printf("Recipe %s %s %s %s expected %d made %d stored %d used %d tick %llu\n",
                        qPrintable(shop->type()), qPrintable(recipe), qPrintable(output), qPrintable(material),
                        expected, int(products.size()), stored, int(used), static_cast<unsigned long long>(GameState::tick));
            std::fflush(stdout);
            if (products.size() == expected && stored == expected && used) ++passed;
            require(game->gm()->gnomes().size() == 10, "Test colony population changed");
            recipe = WorkshopOrder::browse(shop, recipe, 1);
        }
        require(recipe == shop->crafts().first(), "Forward browse did not wrap");
    }
    std::printf("Recipe totals %d of %d\n", passed, tried);
    return tried > 0 && passed == tried;
}
