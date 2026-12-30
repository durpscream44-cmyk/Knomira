// The trade list of the resource screen: what the merchant sells, what he takes, and selling by itself.
#pragma once
#include "handicraft.h"
#include "squad_rows.h"
#include "../../src/base/db.h"
#include "../../src/game/gnometrader.h"
#include "../../src/game/trade.h"
#include "../../src/game/overworld.h"
#include "../../src/game/game.h"
#include "../../src/gui/strings.h"

struct TradeBoard {
    using G = SquadRows;
    static constexpr int MostGoods = 60;    // lines

    bool sells = false;                     // trade goods go to every merchant without asking
    Handicraft crafts;
    unsigned int served = 0;                // the merchant who already got them

    void save() const { GameState::colonyPlan.insert("Trade",QVariantMap{{"Sells",sells}}); crafts.save(); }
    void restore() { *this = {}; sells = GameState::colonyPlan.value("Trade").toMap().value("Sells").toBool(); crafts.restore(); }

    static std::string text(const QString& in) { return in.toHtmlEscaped().toStdString(); }
    static G::Cell cell(const char* act, const QString& label, int width, G::Style style = G::Button) { return {act,text(label),width,style}; }
    static QString upper(QString in) { if (!in.isEmpty()) in[0] = in[0].toUpper(); return in; }
    static QString name(const QString& item, const QString& material, int quality = 2) {
        const bool graded = DB::select("HasQuality","Items",item).toBool();
        const auto grade = graded && quality != 2 ? S::s("$QualityName_" + DBH::qualitySID(quality)) + " " : QString();
        const auto of = S::s("$MaterialName_" + material), what = S::s("$ItemName_" + item);
        return upper(grade + (what.contains(of,Qt::CaseInsensitive) ? what : of.contains(what,Qt::CaseInsensitive) ? of : of + " " + what));
    }
    static QString wareName(const TraderItem& ware) { return ware.type == "Animal" ? upper(ware.gender.toLower() + " " + S::s("$CreatureName_" + ware.itemSID)) : name(ware.itemSID,ware.materialSID,ware.quality ? ware.quality : 2); }
    static QString hours(quint64 ticks) { const int hours = int((ticks + 599) / 600); return hours > 48 ? QString("%1 days").arg((hours + 12) / 24) : QString("%1 hours").arg(hours); }

    static QString status(Game* game) {
        auto* trade = game->trade();
        if (!trade->stall()) return "No market stall. Build one (Build, Misc), then a merchant comes about every ten days.";
        if (const auto* merchant = trade->merchant())
            return QString("%1%2 sells %3. Leaves in %4. Can spend %5.").arg(merchant->name(),trade->origin().isEmpty() ? QString() : " from " + trade->origin().section(',',0,0),Trade::kindOf(*merchant),hours(merchant->leavesOn() > GameState::tick ? merchant->leavesOn() - GameState::tick : 0)).arg(trade->purse());
        if (const auto* visitor = trade->visitor()) return visitor->leaving() ? "The merchant is leaving." : "A merchant is on his way to the stall.";
        const auto& world = *game->overworld();
        if (trade->coming() >= 0 && trade->coming() < world.towns().size() && trade->nextVisit() > GameState::tick) {
            const auto& town = world.towns()[trade->coming()];
            const bool stop = trade->via() >= 0 && trade->via() < world.towns().size();
            return QString("A caravan from %1%2 is due in %3.").arg(town.name,stop ? ", by way of " + world.towns()[trade->via()].name + "," : QString(),hours(trade->nextVisit() - GameState::tick));
        }
        return trade->nextVisit() > GameState::tick ? QString("The next merchant comes in about %1.").arg(hours(trade->nextVisit() - GameState::tick)) : QString("A merchant comes soon.");
    }

    void rows(Game* game, const ItemLimits& limits, std::vector<G::Row>& out) const {
        auto* trade = game->trade();
        out.push_back({"trade",G::Top,"head",{cell("",status(game),690,G::Label),cell("",QString("Your credit: %1").arg(trade->credit()),260,G::Label)}});
        out.push_back({"trade",G::Top,"head",{cell("","Trade goods are what the colony has no use for: statues, rings, dolls.",440,G::Label),
            cell("trade_crafts",QString("Make them in free time: ") + (crafts.active ? "ON" : "OFF"),270,crafts.active ? G::On : G::Off),
            cell("trade_sells",QString("Sell them for me: ") + (sells ? "ON" : "OFF"),240,sells ? G::On : G::Off)}});
        const bool dorm = !ColonyShelter::anchor(game).isZero();
        const int standing = crafts.standing < 0 ? GatherManager::forest(game) : crafts.standing;
        out.push_back({"trade",G::Top,"head",{cell("",crafts.active && !crafts.full.isEmpty() ? QString("No room in a stockpile, so it piles up: ") + crafts.full.toLower() : QString("In free time they also fetch logs and stone for the benches."),440,crafts.active && !crafts.full.isEmpty() ? G::Warn : G::Label),
            cell("trade_extra",crafts.extra ? QString("Extra in store: %1").arg(crafts.extra) : QString("Extra in store: none"),220,crafts.active && crafts.extra ? G::On : G::Off),
            cell("trade_trees",QString("Trees to leave: %1 (").arg(crafts.trees) + (dorm ? QString("now %1)").arg(standing) : QString("no dorm yet)")),290,standing > crafts.trees ? G::On : G::Warn)}});
        auto* merchant = trade->merchant();
        if (merchant && !trade->origin().isEmpty())
            out.push_back({"origin",G::Top,"head",{cell("","From " + trade->origin() + (trade->via() >= 0 ? ", by way of " + game->overworld()->towns().value(trade->via()).name : QString()) + ". " + (trade->needs().isEmpty() ? QString("They lack nothing.") : "They need " + Trade::inWords(trade->needs()) + ", and pay 40% more for it."),950,G::Label)}});
        if (merchant) {
            out.push_back({"wares",G::Body,"head",{cell("","He sells",410,G::Label),cell("","Price",100,G::Label),cell("","Has",100,G::Label),cell("","",340,G::Label)}});
            const auto& stock = merchant->inventory();
            bool any = false;
            for (int i = 0; i < stock.size(); ++i) {
                if (stock.at(i).amount <= 0) continue;
                any = true;
                const int price = trade->price(i);
                const auto style = [&](int amount) { return trade->credit() >= price * amount && stock.at(i).amount >= amount ? G::Button : G::Off; };
                out.push_back({"ware:" + std::to_string(i),G::Body,"member",{cell("",wareName(stock.at(i)) + (stock.at(i).maker.isEmpty() ? QString() : " from " + stock.at(i).maker),410,G::Label),cell("",QString::number(price),100,G::Label),cell("",QString::number(stock.at(i).amount),100,G::Label),
                    cell("buy_1","Buy 1",100,style(1)),cell("buy_10","Buy 10",120,style(10)),cell("buy_all","Buy all",120,style(stock.at(i).amount))}});
            }
            if (!any) out.push_back({"none",G::Body,"info",{cell("","Everything is sold.",950,G::Label)}});
        }
        const auto goods = trade->goods();
        out.push_back({"goods",G::Body,"head",{cell("",merchant ? "He buys" : "What a merchant would pay",410,G::Label),cell("","Each",100,G::Label),cell("","In store",100,G::Label),cell("",merchant ? "" : "Selling needs a merchant",340,G::Label)}});
        int shown = 0;
        for (const auto& good : goods) {
            if (++shown > MostGoods) break;
            G::Row row{key(good),G::Body,"member",{cell("",name(good.item,good.material,good.quality) + (good.wanted ? " (needed)" : ""),410,good.trade || good.wanted ? G::On : G::Label),cell("",QString::number(good.value),100,G::Label),cell("",QString::number(good.count),100,G::Label)}};
            const auto style = merchant && trade->purse() >= good.value ? G::Button : G::Off;
            row.cells.push_back(cell("sell_1","Sell 1",100,style));
            row.cells.push_back(cell("sell_10","Sell 10",120,good.count >= 10 ? style : G::Off));
            row.cells.push_back(cell("sell_all",limits.stopLevel(good.item) ? "Sell extra" : "Sell all",120,style));
            out.push_back(row);
        }
        if (goods.isEmpty()) out.push_back({"nogoods",G::Body,"info",{cell("","Nothing in your stockpiles that a merchant would take.",950,G::Label)}});
    }

    static std::string key(const Trade::Good& good) { return QString("sell:%1|%2|%3").arg(good.item,good.material).arg(good.quality).toStdString(); }

    static QString hint(const QString& act) {
        if (act == "trade_crafts") return "Settlers with nothing else to do make trade goods from material that is left over.";
        if (act == "trade_extra") return "Logs and stones to gather beyond the reserve of 30 or your target. Stone comes from a quarry or a mining reserve only.";
        if (act == "trade_trees") return "Free settlers stop felling when this many grown trees are left within 30 tiles of the dorm. Without a dorm nobody gathers. Fruit trees and groves are never touched.";
        if (act == "trade_sells") return "Every merchant is offered all trade goods as soon as he is at the stall. The credit is yours.";
        if (act.startsWith("buy_")) return "Paid from your credit. It is put down at the market stall.";
        if (act == "sell_all") return "Down to the target you set for it, or all of it without one.";
        if (act.startsWith("sell_")) return "Taken from your stockpiles, added to your credit.";
        return {};
    }

    QString act(Game* game, const ItemLimits& limits, const QString& rowKey, const QString& act, int step = 1) {
        auto* trade = game->trade();
        if (act == "trade_crafts") { crafts.active = !crafts.active; crafts.nextLook = 0; save(); return crafts.active ? "Free settlers make trade goods from what is left over." : "No trade goods in free time."; }
        if (act == "trade_extra") {
            crafts.extra = (crafts.extra + 20 * step + Handicraft::MostExtra + 20) % (Handicraft::MostExtra + 20);
            crafts.nextLook = 0; save();
            return crafts.extra ? QString("Free settlers gather up to %1 extra logs and stones.").arg(crafts.extra) : QString("Nobody gathers for the benches.");
        }
        if (act == "trade_trees") {
            crafts.trees = qBound(0,crafts.trees + 10 * step,Handicraft::MostTrees);
            crafts.nextLook = 0; save();
            return QString("At least %1 trees near home stay standing, unless you need wood for something else.").arg(crafts.trees);
        }
        if (act == "trade_sells") { sells = !sells; served = 0; save(); return sells ? "Trade goods are sold to every merchant." : "You sell yourself."; }
        if (!trade->merchant()) return "There is no merchant at the stall.";
        if (act.startsWith("buy_")) {
            const int ware = rowKey.section(':',1).toInt();
            const auto& stock = trade->merchant()->inventory();
            if (ware < 0 || ware >= stock.size()) return {};
            const auto label = wareName(stock.at(ware));
            const int price = trade->price(ware), got = trade->buy(ware,act == "buy_1" ? 1 : act == "buy_10" ? 10 : stock.at(ware).amount);
            return got ? QString("Bought %1 %2 for %3.").arg(got).arg(label).arg(got * price) : QString("That costs %1 and your credit is %2. Sell something first.").arg(price).arg(trade->credit());
        }
        if (act.startsWith("sell_")) {
            const auto parts = rowKey.section(':',1).split('|');
            if (parts.size() != 3) return {};
            int amount = act == "sell_1" ? 1 : 10;
            if (act == "sell_all") amount = qMax(0,int(game->inv()->itemCount(parts[0],"any")) - limits.stopLevel(parts[0]));
            if (!amount) return "All of it is needed for your target.";
            const int before = trade->credit(), sold = trade->sell(parts[0],parts[1],parts[2].toInt(),amount);
            return sold ? QString("Sold %1 %2 for %3.").arg(sold).arg(name(parts[0],parts[1],parts[2].toInt())).arg(trade->credit() - before) : QString("He cannot spend that much any more.");
        }
        return {};
    }

    // Returns what happened, for the log.
    QString update(Game* game, const ItemLimits& limits, const GatherManager& gathering, bool raid) {
        if (!game) return {};
        crafts.update(game,limits,gathering,raid);
        const auto* merchant = game->trade()->merchant();
        if (!merchant || !sells || served == merchant->id()) return {};
        served = merchant->id();
        const int before = game->trade()->credit();
        int pieces = 0;
        for (const auto& good : game->trade()->goods()) {
            if (!good.trade) continue;
            const int most = int(game->inv()->itemCount(good.item,"any")) - limits.stopLevel(good.item);
            pieces += game->trade()->sell(good.item,good.material,good.quality,qMin(good.count,most));
        }
        return pieces ? QString("Sold %1 trade goods for %2.").arg(pieces).arg(game->trade()->credit() - before) : QString();
    }
};
