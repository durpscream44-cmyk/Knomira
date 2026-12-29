// Goods for the market, made from what is left over by settlers who have nothing else to do.
// Every kind of work still comes first: these orders wait until somebody finds no other job.
#pragma once
#include "gather_manager.h"
#include "item_limits.h"
#include "workshop_orders.h"
#include "../../src/game/gnomemanager.h"
#include "../../src/game/trade.h"

struct Handicraft {
    static constexpr int Every = 300;       // ticks between two looks
    static constexpr int Patience = 1200;   // ticks an order may lie there before it makes room again
    static constexpr int Unsold = 20;       // of one kind in the stores, then something else
    static constexpr int AllUnsold = 60;
    static constexpr int MostExtra = 200, MostTrees = 300;

    bool active = true;
    int extra = 40;                         // logs and stones to gather beyond the reserve, 0 for none
    int trees = 30;                         // that stay standing near home
    int standing = -1;                      // at the last look
    QString full;                           // benches that cannot go on because nobody can put their goods away
    quint64 nextLook = 0;
    QMap<unsigned int,quint64> waiting;     // own orders and since when

    void save() const { GameState::colonyPlan.insert("Handicraft",QVariantMap{{"Active",active},{"Extra",extra},{"Trees",trees}}); }
    void restore() {
        *this = {};
        const auto in = GameState::colonyPlan.value("Handicraft").toMap();
        active = in.value("Active",true).toBool();
        extra = qBound(0,in.value("Extra",extra).toInt(),MostExtra);
        trees = qBound(0,in.value("Trees",trees).toInt(),MostTrees);
    }

    // What stays for the colony, whatever else is planned with it.
    static int reserve(const ItemLimits& limits, const QString& item) {
        static const QMap<QString,int> kept{{"Plank",30},{"Block",30},{"Bolt",20},{"LeatherStrap",15},{"Bar",15},{"RawWood",30},{"RawStone",30},{"RawSoil",30},{"RawOre",15},{"RawCoal",20},{"Dye",3},{"Gem",0},{"RawGem",0},{"Bone",5}};
        return qMax(kept.value(item,30),limits.stopLevel(item));
    }
    static bool spare(Game* game, const ItemLimits& limits, const WorkshopOrder& order) {
        if (!order.ready()) return false;
        QMap<QString,int> need;
        for (const auto& in : order.ingredients) need[in.item] += in.amount;
        for (auto it = need.begin(); it != need.end(); ++it)
            if (int(game->inv()->itemCount(it.key(),"any")) < reserve(limits,it.key()) + it.value()) return false;
        return true;
    }
    static int unsold(Game* game) {
        int all = 0;
        for (const auto& item : Trade::tradeGoods()) all += int(game->inv()->itemCountWithInJob(item,"any"));
        return all;
    }

    // An order nobody can do would only raise an alarm about missing workers.
    static bool known(Game* game, const QString& recipe) {
        const auto skill = DB::select("SkillID","Crafts",recipe).toString();
        for (auto* gnome : game->gm()->gnomes()) if (!gnome->isDead() && gnome->doesWork(skill)) return true;
        return false;
    }
    static int worth(const QString& item) { return DB::select("Value","Items",item).toInt(); }

    // The recipe that adds the most, or one that prepares the material for it.
    QString choose(Game* game, const ItemLimits& limits, Workshop* shop) const {
        QString best;
        double most = 0;
        for (const auto& id : shop->crafts()) {
            const auto output = ItemLimits::outputOf(id);
            if (!Trade::isTradeGood(output) || int(game->inv()->itemCountWithInJob(output,"any")) >= Unsold) continue;
            const auto order = WorkshopOrder::resolve(shop,game->inv(),id);
            if (!spare(game,limits,order) || !known(game,id)) continue;
            double added = 0, pieces = 0;
            for (const auto& in : order.ingredients) { added -= worth(in.item) * in.amount; pieces += in.amount; }
            added = (added + worth(output) * qMax(1,order.yieldCount)) / qMax(1.,pieces);
            // Some variety: what the stores already hold counts for less.
            added /= 1 + int(game->inv()->itemCountWithInJob(output,"any")) / 4.;
            if (added > most) { most = added; best = id; }
        }
        if (!best.isEmpty()) return best;
        // Logs become planks, stone becomes blocks, raw gems are cut, if another bench could go on with them.
        for (const auto& id : shop->crafts()) {
            const auto part = ItemLimits::outputOf(id);
            if (part.isEmpty() || int(game->inv()->itemCountWithInJob(part,"any")) >= reserve(limits,part) + 8 || !wanted(game,part)) continue;
            if (known(game,id) && spare(game,limits,WorkshopOrder::resolve(shop,game->inv(),id))) return id;
        }
        return {};
    }
    static bool wanted(Game* game, const QString& part) {
        for (auto* shop : game->wsm()->workshops())
            for (const auto& id : shop->crafts())
                if (Trade::isTradeGood(ItemLimits::outputOf(id)))
                    for (const auto& in : DB::selectRows("Crafts_Components",id)) if (in.value("ItemID").toString() == part) return true;
        return false;
    }

    // Logs or stones a bench could turn into something for the market, directly or by way of planks and blocks.
    static bool useful(Game* game, const QString& raw) {
        if (wanted(game,raw)) return true;
        for (auto* shop : game->wsm()->workshops())
            for (const auto& id : shop->crafts())
                for (const auto& in : DB::selectRows("Crafts_Components",id))
                    if (in.value("ItemID").toString() == raw && wanted(game,ItemLimits::outputOf(id))) return true;
        return false;
    }

    // Free hands fetch what the benches could use, but the forest keeps its trees.
    void gather(Game* game, const ItemLimits& limits, const GatherManager& gathering, int idle) {
        standing = GatherManager::forest(game);
        if (!extra || idle <= 0 || ColonyShelter::anchor(game).isZero() || !gathering.enabled || gathering.danger) return;
        QString detail;
        const auto missing = [&](const QString& raw) { return reserve(limits,raw) + extra - int(game->inv()->itemCount(raw,"any")); };
        if (const int logs = missing("RawWood"); logs > 0 && standing > trees && useful(game,"RawWood"))
            gathering.gather(game,"RawWood",logs,true,detail,qMin(idle,qMin(3,standing - trees)),true);
        if (const int stones = missing("RawStone"); stones > 0 && gathering.mines && useful(game,"RawStone"))
            gathering.mines->supply(game,"RawStone",stones,detail,true);
    }
    // Takes back what nobody has started: raiders came, or it is no longer wanted.
    static void recall(Game* game) {
        QList<unsigned int> ids;
        for (const auto& job : game->jm()->allJobs())
            if (job && job->priority() == Job::Spare && !job->isWorked() && (job->type() == "FellTree" || job->type() == "Mine")) ids << job->id();
        for (auto id : ids) game->jm()->deleteJob(id);
    }

    // The engine stops a bench at 20 pieces. Two stay free for real orders.
    static bool piled(Game* game, Workshop* shop) { auto out = shop->outputPos(); return game->inv()->countItemsAtPos(out) >= (shop->isQuarry() ? 20 : 18); }

    void update(Game* game, const ItemLimits& limits, const GatherManager& gathering, bool raid) {
        if (!game || GameState::tick < nextLook) return;
        nextLook = GameState::tick + Every;
        clear(game,raid || !active);
        full.clear();
        if (!active || raid || gathering.danger || !extra || (standing >= 0 && standing <= trees)) recall(game);
        if (!active || raid) return;
        int idle = 0;
        for (auto* gnome : game->gm()->gnomes()) idle += !gnome->isDead() && gnome->spends() == Producers::IDLE;
        gather(game,limits,gathering,idle);
        for (auto* shop : game->wsm()->workshops()) if (shop->active() && piled(game,shop) && (shop->isQuarry() ? extra > 0 : !choose(game,limits,shop).isEmpty()))
            if (const auto name = shop->name(); full.count(',') < 1 && !full.contains(name)) full += (full.isEmpty() ? "" : ", ") + name;
        if (unsold(game) >= AllUnsold) return;
        for (auto* shop : game->wsm()->workshops()) {
            if (idle <= 0) return;
            if (!shop->active() || !shop->jobList().isEmpty() || shop->crafts().isEmpty()) continue;
            if (piled(game,shop)) continue;
            const auto recipe = choose(game,limits,shop);
            if (recipe.isEmpty()) continue;
            if (ManagedOrders::queue(shop,game->inv(),recipe) != WorkshopOrder::Result::Queued) continue;
            const auto id = shop->jobList().last().id;
            shop->whenFree(id);
            waiting.insert(id,GameState::tick);
            --idle;
        }
    }

    // Makes room for real orders, and for another try after a while.
    void clear(Game* game, bool all) {
        QSet<unsigned int> there;
        for (auto* shop : game->wsm()->workshops()) {
            const auto jobs = shop->jobList();
            const bool others = std::any_of(jobs.begin(),jobs.end(),[](const CraftJob& job) { return !job.spare; });
            for (const auto& job : jobs) {
                if (!job.spare) continue;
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
