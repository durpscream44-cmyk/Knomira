// What each workshop and field makes and what holds it up, in words. For the resource screen and the adviser.
#pragma once
#include "../../src/game/farm.h"
#include "../../src/game/farmingmanager.h"
#include "../../src/game/game.h"
#include "../../src/game/producers.h"
#include "../../src/game/workshop.h"
#include "../../src/game/workshopmanager.h"
#include "../../src/gui/strings.h"

#include <algorithm>

struct Makers {
    static QString name(const QString& item) {
        auto out = S::s("$ItemName_" + item);
        if (!out.isEmpty()) out[0] = out[0].toUpper();
        return out;
    }
    // One line for each workshop or field, whatever is held up most on top.
    struct Maker { std::string key; QString name, made, main, busy, remark; bool held = false; int trouble = 0; double perDay = 0, days = 0; Producers::State why = Producers::IDLE; bool limit = false; };
    static constexpr int HeldAt = 15;      // percent of the time
    static constexpr double Known = .5;    // days until the numbers mean something
    static QString amounts(const Producers::Report& report) {
        QList<QPair<int,QString>> parts;
        for (auto it = report.made.begin(); it != report.made.end(); ++it) parts << qMakePair(it.value(),it.key());
        std::sort(parts.begin(),parts.end(),[](const auto& a, const auto& b) { return a.first > b.first; });
        QStringList out;
        const auto amount = [](double value) { return value >= 10 || value == 0 ? QString::number(qRound(value)) : QString::number(value,'f',1); };
        for (const auto& [count, item] : parts.mid(0,2)) out << QString("%1 %2").arg(name(item),amount(count / report.days));
        if (parts.size() > 2) out << QString("%1 more").arg(parts.size() - 2);
        return out.join(", ");
    }
    static QString crop(const QString& plant) {
        auto out = S::s("$MaterialName_" + plant);
        if (!out.isEmpty()) out[0] = out[0].toUpper();
        return out;
    }
    // Berries and trees often stand on fields of one tile. Those share a line for each crop.
    static constexpr int Small = 4;
    static QList<QPair<QString,QList<Farm*>>> fields(Game* game) {
        auto farms = game->fm()->allFarms().values();
        std::sort(farms.begin(),farms.end(),[](Farm* a, Farm* b) { return a->id() < b->id(); });
        QList<QPair<QString,QList<Farm*>>> out;
        QMap<QString,QList<Farm*>> small;
        for (auto* farm : farms)
            if (farm->countTiles() < Small) small[farm->plantType()] << farm;
            else out << qMakePair("field:" + QString::number(farm->id()),QList<Farm*>{farm});
        for (auto it = small.begin(); it != small.end(); ++it) out << qMakePair("small:" + it.key(),it.value());
        return out;
    }
    static Producers::Report report(Game* game, const std::string& rowKey) {
        const auto key = QString::fromStdString(rowKey);
        if (!key.startsWith("small:")) return game->producers()->report(key.section(':',1).toUInt());
        Producers::Report out;
        for (const auto& [name, farms] : fields(game)) if (name == key) for (auto* farm : farms) out.add(game->producers()->report(farm->id()));
        return out;
    }
    static void judge(Maker& maker, const Producers::Report& report, bool field) {
        using P = Producers;
        if (report.days < Known) { maker.made = maker.remark = "No full day yet"; return; }
        maker.made = report.made.isEmpty() ? QString("Nothing") : amounts(report);
        maker.main = report.main();
        maker.perDay = report.total() / report.days;
        P::State worst = P::NO_WORKER;
        for (auto state : {P::FULL,P::NO_MATERIAL}) if (!(field && state == P::FULL) && report.percent(state) > report.percent(worst)) worst = state;
        maker.trouble = report.percent(worst);
        maker.why = worst;
        maker.days = report.days;
        // A field that stands empty may just be waiting for spring.
        maker.held = maker.trouble >= HeldAt && !(field && worst == P::NO_MATERIAL);
        if (maker.trouble >= HeldAt)
            maker.remark = QString(worst == P::FULL ? "Output full %1% of the time" : worst == P::NO_WORKER ? field ? "Waits for a farmer %1% of the time" : "Waits for a worker %1% of the time"
                : field ? "Stands empty %1% of the time" : "Lacks material %1% of the time").arg(maker.trouble);
        else if (!field && report.percent(P::WORKING) >= 85) { maker.remark = "Busy all day, at its limit"; maker.trouble = HeldAt; maker.limit = true; }
        else if (report.percent(P::PAUSED) >= 50) maker.remark = "Paused";
        else if (!field && report.percent(P::IDLE) >= 85) maker.remark = "Hardly anything ordered";
        else if (field && report.percent(P::FULL) >= HeldAt) maker.remark = "Enough in stock, left on the plant";
        else if (report.percent(P::RESTING) >= 50) maker.remark = field ? "Nothing, it grows" : "Rests between batches";
        else maker.remark = "Nothing, it keeps up";
        if (!maker.held && maker.trouble < HeldAt) maker.trouble = 0;
    }
    static QList<Maker> all(Game* game, bool shops) {
        QList<Maker> out;
        if (shops)
            for (auto* shop : game->wsm()->workshops()) {
                if (shop->type() == "MarketStall" || shop->type() == "MeleeTraining" || shop->type() == "WasteDisposal") continue;   // they make nothing
                const auto report = game->producers()->report(shop->id());
                auto name = shop->name();
                if (!name.isEmpty()) name[0] = name[0].toUpper();
                Maker maker{"shop:" + std::to_string(shop->id()),name};
                judge(maker,report,false);
                maker.busy = QString("%1%").arg(report.percent(Producers::WORKING));
                out << maker;
            }
        else
            for (const auto& [key, farms] : fields(game)) {
                Maker maker{key.toStdString(),crop(farms.first()->plantType())};
                if (key.startsWith("small:")) maker.name += QString(", %1 small").arg(farms.size());
                judge(maker,report(game,maker.key),true);
                int plots = 0, tilled = 0, planted = 0, ready = 0, tiles = 0, green = 0;
                bool ending = true;
                for (auto* farm : farms) { farm->getInfo(plots,tilled,planted,ready); tiles += plots; green += planted; ending &= farm->runningOut(); }
                maker.busy = QString("%1 of %2").arg(green).arg(tiles);
                if (ending) { maker.remark = "Is being given up"; maker.held = false; maker.trouble = 0; }
                out << maker;
            }
        // Several of one kind get numbers, in the order they were built.
        QMap<QString,int> count, turn;
        for (const auto& maker : out) ++count[maker.name];
        for (auto& maker : out) if (count.value(maker.name) > 1) { const auto name = maker.name; maker.name += " " + QString::number(++turn[name]); }
        std::stable_sort(out.begin(),out.end(),[](const Maker& a, const Maker& b) {
            if (a.held != b.held) return a.held;
            if (a.trouble != b.trouble) return a.trouble > b.trouble;
            return a.perDay != b.perDay ? a.perDay > b.perDay : a.name < b.name;
        });
        return out;
    }
};
