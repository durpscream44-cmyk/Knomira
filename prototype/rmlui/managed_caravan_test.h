#pragma once

// Only existing player orders. No item creation, simulated need resets, profession
// overrides or changes to clock speed. The deadline includes construction time.
static bool runManagedCaravan(GameManager& manager, QSet<unsigned int> crew, Workshop* kitchen,
                             Workshop* distillery, Room* dorm, Position home, quint64 start, int year) {
    auto* game = manager.game();
    auto* inv = game->inv();
    const int day = Global::util->ticksPerDay;
    require(day == 14400 && Global::util->ticksPerMinute == 10, "Unexpected game clock");
    const auto deadline = start + quint64(480) * day;
    const int opening[] = {32,32,0,128,32,0,32,64,128,64};
    int n = 0;
    for (const auto& r : ShellResources)
        require(inv->itemCountWithInJob(r.item, r.material) == opening[n++], "Unexpected caravan inventory");

    // Establish compact farms before hauling starts. Empty plots wait for
    // seeds produced by the first plants.
    QList<Position> land;
    for (int y = 2; y < Global::dimY-2; ++y)
        for (int x = 2; x < Global::dimX-2; ++x) land.append(Position(x,y,home.z));
    std::sort(land.begin(), land.end(), [&](Position a, Position b) {
        const auto da = a.distSquare(home), db = b.distSquare(home);
        return da == db ? a.toInt() < b.toInt() : da < db;
    });
    int plots = 0;
    for (Position tile : land) {
        if (game->rm()->getRoomAtPos(tile) || game->wsm()->workshopAt(tile) ||
            game->w()->plants().contains(tile.toInt())) continue;
        Global::sel->setAction("CreateFarm");
        Global::sel->updateSelection(tile, false, false);
        const auto& sel = Global::sel->getSelection();
        if (sel.isEmpty() || !sel.first().second) continue;
        require(!Global::sel->leftClick(tile,false,false), "Farm start");
        Global::sel->updateSelection(tile,false,false);
        require(Global::sel->leftClick(tile,false,false), "Farm end");
        auto* farm = game->fm()->getFarmAtPos(tile);
        require(farm, "Missing strawberry farm");
        farm->setPlantType("Strawberry");
        Global::sel->clear();
        if (++plots == 144) break;
    }
    require(plots == 144, "Not enough farmland");
    std::printf("Order %llu plant 144 strawberry plots from 32 starting seeds and subsequent harvests\n",quint64(GameState::tick));
    // Use disjoint strips large enough for winter food and drink reserves.
    const QRect zones[] = {{1,1,31,28},{1,29,15,20},{32,1,31,17},{32,18,31,10},
                           {16,29,7,20},{23,29,6,20},{30,29,21,20},
                           {1,49,16,14},{17,49,30,14},{47,49,16,14}};
    QList<unsigned int> piles;
    for (const auto& r : ShellResources) {
        const auto zone = zones[piles.size()];
        Global::sel->setAction("CreateStockpile");
        Position first;
        for (int y = zone.top(); y <= zone.bottom() && first.isZero(); ++y)
            for (int x = zone.left(); x <= zone.right(); ++x) {
                Position tile(x,y,home.z);
                Global::sel->updateSelection(tile,false,false);
                const auto& sel = Global::sel->getSelection();
                if (!sel.isEmpty() && sel.first().second && !game->wsm()->workshopAt(tile)) { first = tile; break; }
            }
        require(!first.isZero(), "No stockpile anchor");
        Global::sel->updateSelection(first,false,false);
        require(!Global::sel->leftClick(first,false,false), "Stockpile start");
        Position last(zone.right(),zone.bottom(),home.z);
        Global::sel->updateSelection(last,false,false);
        require(Global::sel->leftClick(last,false,false), "Stockpile end");
        Global::sel->clear();
        auto* pile = game->spm()->getStockpileAtPos(first);
        require(pile && !piles.contains(pile->id()), "Missing or merged stockpile");
        configureResourceStockpile(*pile,*inv,r);
        const auto filter = pile->filter().getActive();
        require(filter.size() == 1 && filter.contains(QPair<QString,QString>{r.item,r.material}), "Nonexclusive pile");
        piles.append(pile->id());
        std::printf("Pile %u %s %s fields %d\n",pile->id(),r.item,r.material,pile->countFields());
    }
    std::fflush(stdout);
    bool harvesting = true;
    QSet<unsigned int> lost;
    QMap<unsigned int,QPair<int,int>> previous;
    quint64 report = GameState::tick;
    int lastFruit = -1, lastWine = -1;
    while (GameState::tick < deadline) {
        const auto now = quint64(GameState::tick);
        QSet<unsigned int> missing = crew;
        int hungry = 200, thirsty = 200;
        for (const auto& g : game->gm()->gnomes()) {
            missing.remove(g->id());
            const auto h = g->need("Hunger"), t = g->need("Thirst");
            previous[g->id()] = {h,t};
            hungry = qMin(hungry,h);
            thirsty = qMin(thirsty,t);
        }
        for (auto id : missing - lost) {
            std::printf("Loss %llu %u priorHunger %d priorThirst %d\n",now,id,previous[id].first,previous[id].second);
            std::fflush(stdout);
        }
        lost.unite(missing);
        if (game->gm()->gnomes().isEmpty()) break;
        const int fruit = inv->itemCount("Fruit","Strawberry");
        const int wine = inv->itemCount("Wine","Apple")+inv->itemCount("Wine","Strawberry");
        const int bread = inv->itemCount("Bread","Wheat");
        const int grain = inv->itemCount("Grain","Wheat");
        const int flour = inv->itemCount("Flour","Wheat");
        const auto order = [&](Workshop* shop, QString recipe, bool begin, bool stop, const char* reason) {
            bool active = false;
            for (const auto& job : shop->jobList()) if (job.craftID == recipe) active = true;
            if (active && stop) {
                if (!WorkshopOrder::stopRepeat(shop,recipe)) return;
            } else if (!active && begin && !stop) {
                if (WorkshopOrder::queue(shop,inv,recipe,{},true) != WorkshopOrder::Result::Queued) return;
            } else return;
            std::printf("Order %llu %s %s fruit %d wine %d bread %d grain %d flour %d | %s\n",
                now,active ? "stop":"repeat",qPrintable(recipe),fruit,wine,bread,grain,flour,reason);
        };
        order(kitchen,"FlourKitchen",grain > 0 && flour < 3,flour >= 8 || (!grain && flour > 0),"mill grain in small batches");
        order(kitchen,"Bread",flour > 0,false,"convert available flour to food");
        order(distillery,"FruitWine",(wine < 225 && fruit >= 95) || (wine < 40 && fruit > 12),
              wine >= 260 || (fruit <= 56 && wine >= 40) || fruit <= 5,"preserve food while building a winter drink reserve");
        if ((harvesting && fruit > 530) || (!harvesting && fruit < 430)) {
            harvesting = !harvesting;
            for (auto* f : game->fm()->allFarms()) f->setHarvest(harvesting);
            std::printf("Order %llu harvest %d fruit %d wine %d | avoid excess hauling and maintain winter food\n",
                        now,harvesting,fruit,wine);
        }
        if (now >= report) {
            int planted = 0, ripe = 0;
            for (auto* f : game->fm()->allFarms()) {
                int size,tilled,crop,ready;
                f->getInfo(size,tilled,crop,ready);
                planted += crop; ripe += ready;
            }
            std::printf("Day %llu tick %llu year %d %s living %d original %d beds %d planted %d ripe %d hunger %d thirst %d\n",
                (now-start)/day,now,int(GameState::year),qPrintable(GameState::seasonString),
                int(game->gm()->gnomes().size()),int(crew.size()-lost.size()),dorm->numBeds(),planted,ripe,hungry,thirsty);
            for (int i=0; i<piles.size(); ++i) {
                auto* pile = game->spm()->getStockpile(piles[i]);
                const auto& r = ShellResources[i];
                require(pile,"Lost a stockpile");
                std::printf("Stock %llu %u %s %s free %u stored %d fields %d pending %d\n", now,piles[i],r.item,r.material,
                    inv->itemCount(r.item,r.material),pile->count(r.item,r.material),pile->countFields(),int(pile->stillHasJobs()));
            }
            std::fflush(stdout);
            report = start + ((now-start)/day + 1)*day;
        }
        lastFruit = fruit; lastWine = wine;
        advance(manager,int(qMin<quint64>(600,deadline-now)));
    }
    QSet<unsigned int> endMissing = crew;
    for (const auto& g : game->gm()->gnomes()) endMissing.remove(g->id());
    lost.unite(endMissing);
    std::printf("Finish ticks %llu years %d originals %d lastFruit %d lastWine %d\n",quint64(GameState::tick-start),
        int(GameState::year)-year,int(crew.size()-lost.size()),lastFruit,lastWine);
    return GameState::tick == deadline && int(GameState::year) >= year+10 && lost.isEmpty();
}
