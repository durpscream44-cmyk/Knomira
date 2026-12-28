// What the resource screen shows and does: stock, made and used over time, targets and tips.
// Drawn by the same grid as the squad screen (squad_grid.h) with a chart above the list.
#pragma once
#include "adviser.h"
#include "chart_data.h"
#include "squad_rows.h"
#include "../../src/base/config.h"
#include "../../src/game/producers.h"

struct ResourceBoard {
    using Cell = SquadRows::Cell;
    using Row = SquadRows::Row;
    enum View { Stock, Made, Used, Views };
    enum Range { Season, Year, All, Ranges };
    enum List { Goods, Shops, Fields, Lists };
    static constexpr int MostTips = 2;

    QStringList shown{"food", "drink"};     // position is the color, empty places are free colors
    int view = Stock, range = Year, filter = 0, list = Goods;
    Adviser adviser;
    ColonyWorkOrders* orders = nullptr;    // food and drink targets, set by the host

    struct Good { QString id, name; QStringList items; Adviser::Rate rate; int minimum = 0; bool settable = false; QString target, unit; bool automatic = false; };

    static QStringList filters() { return {"Everything", "Food and drink", "Materials", "Tools and goods", "Weapons and armor", "Running out", "Piling up", "With a target"}; }
    static std::string text(const QString& in) { return in.toHtmlEscaped().toStdString(); }
    static Cell cell(const char* act, const QString& label, int width, SquadRows::Style style = SquadRows::Button) { return {act, text(label), width, style}; }

    void save() const { GameState::colonyPlan.insert("Resources",QVariantMap{{"Shown",shown},{"View",view},{"Range",range},{"Filter",filter},{"List",list}}); }
    void restore() {
        auto* kept = orders;
        *this = {};
        orders = kept;
        adviser.restore();
        if (!GameState::colonyPlan.contains("Resources")) return;
        const auto in = GameState::colonyPlan.value("Resources").toMap();
        shown = in.value("Shown").toStringList().mid(0,ChartData::Colors);
        view = qBound(0,in.value("View").toInt(),int(Views) - 1);
        range = qBound(0,in.value("Range").toInt(),int(Ranges) - 1);
        filter = qBound(0,in.value("Filter").toInt(),int(filters().size()) - 1);
        list = qBound(0,in.value("List").toInt(),int(Lists) - 1);
    }

    static const QStringList& members(const QString& id) {
        static const auto listed = [](const char* column) {
            QStringList ids;
            for (const auto& row : DB::selectRows("Items")) if (row.value(column).toInt() > 0) ids << row.value("ID").toString();
            return ids;
        };
        static const QStringList food = listed("EatValue"), drink = listed("DrinkValue");
        static QHash<QString,QStringList> single;
        if (id == "food") return food;
        if (id == "drink") return drink;
        auto& one = single[id];
        if (one.isEmpty()) one << id;
        return one;
    }
    static QString name(const QString& id) { return id == "food" ? "Any food" : id == "drink" ? "Any drink" : Adviser::name(id); }

    // Every item the colony ever had, with the groups on top and the busiest first.
    const QList<Good>& goods(Game* game, const ItemLimits& limits, int foodMinimum, int drinkMinimum) {
        const quint64 hour = GameState::tick / 600 + 1;
        if (hour == cachedHour_ && cachedFilter_ == filter) return goods_;
        cachedHour_ = hour;
        cachedFilter_ = filter;
        goods_.clear();
        static const auto category = [] {
            QHash<QString,QString> out;
            for (const auto& row : DB::selectRows("Items")) out.insert(row.value("ID").toString(),row.value("Category").toString());
            return out;
        }();
        const auto choices = limits.choices(game);
        const QSet<QString> settable(choices.begin(),choices.end());
        QStringList ids = game->ih()->allItems().keys();
        for (const auto& id : limits.minimums.keys()) if (!ids.contains(id)) ids << id;
        QList<Good> all;
        for (const auto& id : ids) {
            Good good{id,name(id),members(id),Adviser::rate(game,id),limits.minimums.value(id),settable.contains(id)};
            const auto kind = category.value(id);
            const bool eats = members("food").contains(id) || members("drink").contains(id);
            const double days = good.rate.used > 0 ? good.rate.stock / good.rate.used : 1e9;
            const bool fits = filter == 0 || (filter == 1 && eats) || (filter == 2 && !eats && (kind == "Materials" || kind == "Grown" || kind == "Cloth" || kind == "Butchery"))
                || (filter == 3 && (kind == "Utility" || kind == "Furniture" || kind == "Containers" || kind == "Jewelry" || kind == "Workshop" || kind == "Parts"))
                || (filter == 4 && (kind == "Weapons" || kind == "Armor"))
                || (filter == 5 && ((good.rate.days && days < 6 && good.rate.used > good.rate.made) || good.rate.stock < good.minimum))
                || (filter == 6 && good.rate.gained >= 20 && good.rate.made > 1.25 * good.rate.used);
            if (const int days = limits.days.value(id)) { good.target = QString("%1 %2, %3").arg(days).arg(days == 1 ? "day" : "days").arg(good.minimum); good.unit = "Days"; }
            else if (good.minimum) { good.target = QString::number(good.minimum); good.unit = "Pieces"; }
            if (fits || (filter == 7 && good.minimum)) all << good;
        }
        std::stable_sort(all.begin(),all.end(),[](const Good& a, const Good& b) {
            const auto busy = [](const Good& g) { return g.rate.made + g.rate.used + (g.minimum ? 1e6 : 0); };
            if (busy(a) != busy(b)) return busy(a) > busy(b);
            return (a.rate.stock > 0) != (b.rate.stock > 0) ? a.rate.stock > 0 : a.name < b.name;
        });
        if (filter <= 1 || filter == 7)
            for (const QString id : {"drink", "food"}) {
                Good good{id,name(id),members(id),Adviser::rate(game->ih()->points(members(id))),id == "food" ? foodMinimum : drinkMinimum,orders != nullptr};
                const auto unit = !orders ? ColonyNeeds::Unit::Pieces : id == "food" ? orders->needs.foodUnit() : orders->needs.drinkUnit();
                const int days = !orders ? 0 : id == "food" ? orders->needs.foodDays : orders->needs.drinkDays;
                good.target = days ? QString("%1 %2, %3").arg(days).arg(days == 1 ? "day" : "days").arg(good.minimum) : QString::number(good.minimum);
                good.unit = unit == ColonyNeeds::Unit::Automatic ? "Automatic" : unit == ColonyNeeds::Unit::Days ? "Days" : "Pieces";
                good.automatic = unit == ColonyNeeds::Unit::Automatic;
                all.prepend(good);
            }
        goods_ = all;
        return goods_;
    }

    static QString amount(double value) { return value >= 10 || value == 0 ? QString::number(qRound(value)) : QString::number(value,'f',1); }
    static QString lasts(const Adviser::Rate& rate) {
        if (!rate.days) return "No full day yet";
        if (rate.made >= rate.used) return rate.gained >= 20 && rate.made > 1.25 * rate.used ? "Piling up" : rate.gained > 0 ? "Growing" : "Steady";
        const int days = qRound(rate.stock / (rate.used - rate.made));
        return days > 48 ? QString("Steady") : QString("%1 %2 left").arg(days).arg(days == 1 ? "day" : "days");
    }

    // One line for each workshop or field, whatever is held up most on top.
    struct Maker { std::string key; QString name, made, main, busy, remark; bool held = false; int trouble = 0; double perDay = 0; };
    static constexpr int HeldAt = 15;      // percent of the time
    static constexpr double Known = .5;    // days until the numbers mean something
    static QString amounts(const Producers::Report& report) {
        QList<QPair<int,QString>> parts;
        for (auto it = report.made.begin(); it != report.made.end(); ++it) parts << qMakePair(it.value(),it.key());
        std::sort(parts.begin(),parts.end(),[](const auto& a, const auto& b) { return a.first > b.first; });
        QStringList out;
        for (const auto& [count, item] : parts.mid(0,2)) out << QString("%1 %2").arg(Adviser::name(item),amount(count / report.days));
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
        for (auto state : {P::FULL,P::NO_MATERIAL}) if (report.percent(state) > report.percent(worst)) worst = state;
        maker.trouble = report.percent(worst);
        // A field that stands empty may just be waiting for spring.
        maker.held = maker.trouble >= HeldAt && !(field && worst == P::NO_MATERIAL);
        if (maker.trouble >= HeldAt)
            maker.remark = QString(worst == P::FULL ? "Output full %1% of the time" : worst == P::NO_WORKER ? field ? "Waits for a farmer %1% of the time" : "Waits for a worker %1% of the time"
                : field ? "Stands empty %1% of the time" : "Lacks material %1% of the time").arg(maker.trouble);
        else if (!field && report.percent(P::WORKING) >= 85) { maker.remark = "Busy all day, at its limit"; maker.trouble = HeldAt; }
        else if (report.percent(P::PAUSED) >= 50) maker.remark = "Paused";
        else if (!field && report.percent(P::IDLE) >= 85) maker.remark = "Hardly anything ordered";
        else if (report.percent(P::RESTING) >= 50) maker.remark = field ? "Nothing, it grows" : "Rests between batches";
        else maker.remark = "Nothing, it keeps up";
        if (!maker.held && maker.trouble < HeldAt) maker.trouble = 0;
    }
    QList<Maker> makers(Game* game) const {
        QList<Maker> out;
        if (list == Shops)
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
                int plots = 0, tilled = 0, planted = 0, ready = 0, all = 0, green = 0;
                bool ending = true;
                for (auto* farm : farms) { farm->getInfo(plots,tilled,planted,ready); all += plots; green += planted; ending &= farm->runningOut(); }
                maker.busy = QString("%1 of %2").arg(green).arg(all);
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
    // Where a line of the list is on the map.
    static Position place(Game* game, const std::string& rowKey) {
        const auto key = QString::fromStdString(rowKey);
        const auto id = key.section(':',1).toUInt();
        if (key.startsWith("shop:")) { auto* shop = game->wsm()->workshop(id); return shop ? shop->outputPos() : Position(); }
        if (key.startsWith("small:")) { for (const auto& [name, farms] : fields(game)) if (name == key) return farms.first()->pos(); return {}; }
        if (key.startsWith("field:")) { auto* farm = game->fm()->getFarm(id); return farm ? farm->pos() : Position(); }
        return {};
    }

    std::vector<Row> rows(Game* game, const ItemLimits& limits, int foodMinimum, int drinkMinimum) {
        using G = SquadRows;
        std::vector<Row> out;
        const auto pick = [](const char* act, const QString& label, int width, bool on) { return cell(act,label,width,on ? G::On : G::Button); };
        out.push_back({"top",G::Top,"head",{pick("view_stock","In stock",100,view == Stock),pick("view_made","Made per day",120,view == Made),pick("view_used","Used per day",120,view == Used),cell("","",30,G::Label),
            pick("range_season","Season",90,range == Season),pick("range_year","Year",80,range == Year),pick("range_all","All years",100,range == All),cell("","",30,G::Label),
            cell("adviser",adviser.orders ? "Adviser orders ON" : "Adviser orders OFF",145,adviser.orders ? G::On : G::Off),
            orders ? cell("food_orders",orders->enabled ? "Food orders ON" : "Food orders OFF",135,orders->enabled ? G::On : G::Warn) : cell("","",135,G::Label)}});
        for (int i = 0; i < qMin(MostTips,int(adviser.tips.size())); ++i) {
            const auto& tip = adviser.tips.at(i);
            out.push_back({"tip:" + tip.key.toStdString(),G::Top,"rule",{cell("",tip.text,750,G::Label),tip.act == Adviser::None ? cell("","",100,G::Label) : cell("tip",tip.button,100),cell("tip_away","Not now",100)}});
        }
        const auto foot = [&] {
            out.push_back({"foot",G::Foot,"foot",{pick("list_goods","Goods",130,list == Goods),pick("list_shops","Workshops",150,list == Shops),pick("list_fields","Fields",130,list == Fields),cell("","",60,G::Label),
                cell("clear","Clear the chart",190),cell("close","Close (Esc)",160)}});
        };
        if (list != Goods) {
            out.push_back({"heading",G::Top,"head",{cell("",list == Shops ? "Workshop" : "Field",215,G::Label),cell("",list == Shops ? "Made a day" : "Harvested a day",325,G::Label),cell("",list == Shops ? "Working" : "Planted",100,G::Label),cell("","What holds it up",310,G::Label)}});
            const auto all = makers(game);
            for (const auto& maker : all)
                out.push_back({maker.key,G::Body,"member",{cell("goto",maker.name,215),
                    maker.main.isEmpty() ? cell("",maker.made,325,G::Label) : cell("show_made",maker.made,325,shown.contains(maker.main) ? G::Style(G::Line0 + shown.indexOf(maker.main)) : G::Off),
                    cell("",maker.busy,100,G::Label),cell("remark",maker.remark,310,maker.held ? G::Warn : G::Off)}});
            if (all.isEmpty()) out.push_back({"none",G::Body,"info",{cell("",list == Shops ? "No workshops yet." : "No fields yet.",950,G::Label)}});
            foot();
            return out;
        }
        out.push_back({"heading",G::Top,"head",{cell("filter","List: " + filters().at(filter),250),cell("","In stock",85,G::Label),cell("","Made a day",95,G::Label),cell("","Used a day",95,G::Label),cell("","Outlook",140,G::Label),cell("","Keep at least",150,G::Label),cell("","Counted in",110,G::Label)}});
        for (const auto& good : goods(game,limits,foodMinimum,drinkMinimum)) {
            const int color = int(shown.indexOf(good.id));
            const bool low = good.minimum && good.rate.stock < good.minimum;
            const auto outlook = lasts(good.rate);
            out.push_back({"good:" + good.id.toStdString(),G::Body,"member",{
                cell("show",good.name,250,color < 0 ? G::Off : G::Style(G::Line0 + color)),
                cell("",QString::number(good.rate.stock),85,G::Label),cell("",amount(good.rate.made),95,G::Label),cell("",amount(good.rate.used),95,G::Label),
                cell("",outlook,140,G::Label),
                good.settable ? cell("limit",good.minimum ? good.target : QString("No target"),150,low ? G::Warn : good.minimum ? G::On : G::Off) : cell("",good.minimum ? good.target : QString(),150,G::Label),
                good.settable && good.minimum ? cell("unit",good.unit,110) : cell("","",110,G::Label)}});
        }
        foot();
        return out;
    }

    QString hint(Game* game, const std::string& rowKey, const std::string& act) const {
        const auto id = QString::fromStdString(rowKey).section(':',1);
        if (act.rfind("tip",0) == 0)
            for (const auto& tip : adviser.tips) if (tip.key == id) return act == "tip_away" ? "Hides this advice for a season. " + tip.text : tip.text;
        if (act == "goto") return "Closes this screen and shows it on the map.";
        if (act == "remark" || act == "show_made") {
            const auto report = this->report(game,rowKey);
            using P = Producers;
            const bool field = rowKey.rfind("shop:",0) != 0;
            QStringList parts;
            const QStringList names = field ? QStringList{"worked on","waiting for a farmer","","empty","growing","","paused"} : QStringList{"working","waiting for a worker","output full","material missing","resting","nothing ordered","paused"};
            for (int i = 0; i < P::STATES; ++i) if (const int part = report.percent(P::State(i)); part && !names.at(i).isEmpty()) parts << QString("%1 %2%").arg(names.at(i)).arg(part);
            if (parts.isEmpty()) return "Nothing seen yet.";
            return QString(act == "show_made" ? "Click to draw it on the chart. " : "") + QString("Last %1 days: ").arg(amount(report.days)) + parts.join(", ") + ".";
        }
        if (act == "list_goods") return "Every kind of goods, with stock and targets.";
        if (act == "list_shops") return "What each workshop makes and what holds it up. The ones with trouble come first.";
        if (act == "list_fields") return "What each field gives and what holds it up.";
        if (act == "show") return shown.contains(id) ? "Click to take it off the chart." : "Click to draw it on the chart, at most eight at once.";
        if (act == "limit" && (id == "food" || id == "drink")) return QString("Kitchens, distilleries and fields work towards this. Click for more, right-click for less.%1").arg(orders && !orders->enabled ? " Food orders are off, so nothing happens yet." : "");
        if (act == "unit") return id == "food" || id == "drink" ? "Automatic follows the settlers and the season. Click for a fixed number or for days, two meals and one drink a day for everyone."
            : "Click to switch between a fixed number and days of use, counted by the average of the last season.";
        if (act == "food_orders") return "Bakes, brews and farms towards the food and drink targets by itself.";
        if (act == "limit") return "Workshops, gatherers and miners keep at least this many. Click for more, right-click for less.";
        if (act == "filter") return "Click for the next list. Numbers per day are the average of the last season.";
        if (act == "adviser") return "When on, the adviser orders one valuable piece a day from goods that pile up. It never touches your own orders.";
        if (act == "clear") return "Takes every line off the chart.";
        if (act.rfind("view",0) == 0) return "What the chart shows. Dashed lines are your targets, red days were below them.";
        if (act.rfind("range",0) == 0) return QString("How far back. The last year is kept day by day, older ones by season. %1 records so far.").arg(game->ih()->records());
        return {};
    }

    // Closing, and the jobs screen for a tip, are left to the caller: returns "jobs" for that.
    QString act(Game* game, ItemLimits& limits, const std::string& rowKey, const std::string& act, int step) {
        const auto id = QString::fromStdString(rowKey).section(':',1);
        cachedHour_ = 0;
        QString answer;
        if (act == "goto") return "goto";
        if (act == "remark") return hint(game,rowKey,act);
        if (act == "show_made") {
            const auto item = report(game,rowKey).main();
            return item.isEmpty() ? QString() : this->act(game,limits,"good:" + item.toStdString(),"show",step);
        }
        if (act == "list_goods" || act == "list_shops" || act == "list_fields") { list = act == "list_goods" ? Goods : act == "list_shops" ? Shops : Fields; save(); return {}; }
        if (act == "food_orders" && orders) { orders->toggle(); return orders->enabled ? "The colony looks after food and drink itself." : "Food and drink are left to you."; }
        if ((act == "limit" || act == "unit") && (id == "food" || id == "drink")) {
            if (!orders) return {};
            const int settlers = int(game->gm()->gnomes().size());
            if (act == "unit") orders->needs.turnUnit(id == "food",settlers,step); 
            else if (id == "food") orders->needs.adjustFood(settlers,step);
            else orders->needs.adjustDrink(settlers,step);
            orders->nextCheck = 0;
            orders->save();
            return QString("%1: at least %2.").arg(name(id)).arg(id == "food" ? orders->needs.foodMinimum(settlers) : orders->needs.drinkMinimum(settlers));
        }
        if (act == "unit") {
            limits.turnUnit(game,id);
            return limits.days.contains(id) ? QString("%1: enough for %2 days, that is %3 now.").arg(name(id)).arg(limits.days.value(id)).arg(limits.minimums.value(id)) : QString("%1: at least %2.").arg(name(id)).arg(limits.minimums.value(id));
        }
        if (act == "view_stock" || act == "view_made" || act == "view_used") view = act == "view_stock" ? Stock : act == "view_made" ? Made : Used;
        else if (act == "range_season" || act == "range_year" || act == "range_all") range = act == "range_season" ? Season : act == "range_year" ? Year : All;
        else if (act == "filter") filter = int((filter + step + filters().size()) % filters().size());
        else if (act == "adviser") { adviser.orders = !adviser.orders; adviser.save(); return adviser.orders ? "The adviser may order one piece a day." : "The adviser only gives advice."; }
        else if (act == "clear") shown.clear();
        else if (act == "show") {
            if (const int at = int(shown.indexOf(id)); at >= 0) shown[at].clear();
            else if (const int free = int(shown.indexOf(QString())); free >= 0) shown[free] = id;
            else if (shown.size() < ChartData::Colors) shown << id;
            else answer = "Eight lines are drawn already. Take one off first.";
        } else if (act == "limit") {
            const auto before = limits.selected;
            limits.selected = id;
            limits.adjust(step,game);
            limits.selected = before;
            const int minimum = limits.minimums.value(id);
            return minimum ? QString("%1: keeping at least %2, work stops at %3.").arg(name(id)).arg(minimum).arg(limits.stopLevel(id)) : name(id) + ": no target.";
        } else if (act == "tip" || act == "tip_away") {
            int at = -1;
            for (int i = 0; i < adviser.tips.size(); ++i) if (adviser.tips.at(i).key == id) at = i;
            if (act == "tip_away") { adviser.hide(at); return "Hidden for a season."; }
            if (at >= 0 && adviser.tips.at(at).act == Adviser::Jobs) return "jobs";
            return adviser.press(game,limits,at);
        }
        save();
        return answer;
    }

    // The chart and the numbers around it.
    struct Picture { ChartData data; int top = 1; QStringList names; QList<int> colors; QList<QPair<float,QString>> seasons; };
    Picture picture(Game* game, const ItemLimits& limits, int foodMinimum, int drinkMinimum) const {
        Picture out;
        struct Line { int color; QVector<IH_point> points; int minimum; };
        QList<Line> lines;
        int from = 0;
        for (int color = 0; color < shown.size(); ++color) {
            const auto& id = shown.at(color);
            if (id.isEmpty()) continue;
            Line line{color,game->ih()->points(members(id)),view != Stock ? 0 : id == "food" ? foodMinimum : id == "drink" ? drinkMinimum : limits.minimums.value(id)};
            // Today is not over yet, so it has a stock but no numbers per day.
            if (view != Stock && line.points.size() > 1) line.points.removeLast();
            lines << line;
            out.names << name(id);
            out.colors << color;
        }
        if (lines.isEmpty()) return out;
        const auto& days = lines.first().points;
        const int wanted = range == Season ? 12 : range == Year ? 48 : 1 << 20;
        int total = 0;
        from = int(days.size());
        while (from > 0 && total < wanted) total += days[--from].span;
        const auto value = [&](const IH_point& p) { return view == Stock ? double(p.total) : double(view == Made ? p.plus : p.minus) / p.span; };
        double most = 1;
        for (const auto& line : lines) {
            for (int i = from; i < line.points.size(); ++i) most = qMax(most,value(line.points[i]));
            most = qMax(most,double(line.minimum));
        }
        // 1, 2 or 5 times a power of ten, in four even parts.
        double unit = 1;
        for (int i = 0; unit * 4 < most; ++i) unit *= i % 3 == 1 ? 2.5 : 2;
        out.top = int(unit * 4);
        // A record stands at the middle of its days.
        const auto place = [&](int i, int before) { return total <= 1 ? .5f : float((before + days[i].span * .5) / total); };
        for (const auto& line : lines) {
            ChartData::Line drawn{line.color,{}};
            int before = 0;
            for (int i = from; i < line.points.size(); ++i) {
                drawn.points.push_back({place(i,before),float(value(line.points[i]) / out.top)});
                // Which days were short is only clear with one line.
                if (lines.size() == 1 && line.minimum && line.points[i].total < line.minimum) out.data.bands.push_back({float(before) / total,float(before + days[i].span) / total});
                before += days[i].span;
            }
            out.data.lines.push_back(drawn);
            if (line.minimum) out.data.levels.push_back({line.color,float(double(line.minimum) / out.top)});
        }
        static const auto names = [] { QHash<int,QString> out; out[0] = "Spring"; out[1] = "Summer"; out[2] = "Autumn"; out[3] = "Winter"; return out; }();
        int before = 0;
        for (int i = from; i < days.size(); ++i) {
            if (i == from || days[i].season != days[i - 1].season) {
                const float x = float(before) / total;
                if (i != from) out.data.marks.push_back(x);
                if (range != All || days[i].season == 0 || i == from) out.seasons << qMakePair(x,names.value(days[i].season) + (days[i].season == 0 || i == from ? QString(", year %1").arg(days[i].year) : QString()));
            }
            before += days[i].span;
        }
        return out;
    }

    // Everything around the lines: legend, numbers at the side and seasons below.
    static std::string frame(const Picture& picture) {
        std::string out = "<div class='chart_legend'>";
        for (int i = 0; i < picture.names.size(); ++i) out += "<span class='chart_name chart_color" + std::to_string(picture.colors.at(i)) + "'>" + text(picture.names.at(i)) + "</span>";
        if (picture.names.isEmpty()) out += "Click goods in the list to draw them here.";
        out += "</div><div class='chart_side'><div class='chart_top'>" + std::to_string(picture.top) + "</div><div class='chart_middle'>" + std::to_string(picture.top / 2) + "</div><div class='chart_zero'>0</div></div><linechart id='resource_chart'/>";
        out += "<div class='chart_seasons'>";
        float last = -1;
        for (const auto& [x, label] : picture.seasons) {
            if (x - last < .1f && last >= 0) continue;   // no room for another word
            last = x;
            out += "<div class='chart_season' style='left:" + std::to_string(x * 100) + "%;'>" + text(label) + "</div>";
        }
        return out + "</div>";
    }

    QString summary() const { return adviser.tips.isEmpty() ? QString("Nothing to report. The screen shows what is made and used.") : adviser.tips.first().text; }

private:
    QList<Good> goods_;
    quint64 cachedHour_ = 0;
    int cachedFilter_ = -1;
};
