// The "Kingdoms" list of the resource screen: messengers who wait for an answer, and what can be done about every neighbor.
#pragma once
#include "squad_rows.h"
#include "../../src/base/gamestate.h"
#include "../../src/base/global.h"
#include "../../src/base/util.h"
#include "../../src/game/diplomacy.h"
#include "../../src/game/eventmanager.h"
#include "../../src/game/game.h"
#include "../../src/game/neighbormanager.h"
#include "../../src/game/overworld.h"

struct KingdomBoard {
    using G = SquadRows;
    static G::Cell cell(const char* act, const QString& label, int width, G::Style style = G::Button) { return {act,label.toHtmlEscaped().toStdString(),width,style}; }
    static QString begun(QString text) { if (!text.isEmpty()) text[0] = text[0].toUpper(); return text; }
    static QString days(quint64 until) {
        const quint64 left = until > GameState::tick ? until - GameState::tick : 0;
        const int n = int(left / Global::util->ticksPerDay);
        return n > 1 ? QString("%1 days").arg(n) : QString("%1 hours").arg(left * 24 / Global::util->ticksPerDay);
    }
    static QString feeling(int liked) { return liked >= Diplomacy::Ally ? "Ally" : liked >= Diplomacy::Friend ? "Friend" : liked >= 0 ? "Friendly" : liked > Diplomacy::Enemy ? "Cool" : "Enemy"; }

    static QString wars(Game* game, int realm) {
        QStringList out;
        const auto& world = *game->overworld();
        for (const auto& war : world.wars()) if (war.a == realm || war.b == realm) out << world.realms()[war.a == realm ? war.b : war.a].people;
        return out.isEmpty() ? QString() : "At war with " + out.mid(0,2).join(" and ") + (out.size() > 2 ? " and more" : "");
    }
    static QString standing(Game* game, const NeighborKingdom& one) {
        auto* talk = game->diplomacy();
        QStringList out;
        if (talk->lasting(one.realm)) out << "Peace";
        else if (talk->peace(one.realm)) out << "Truce, " + days(talk->truceEnds(one.realm)) + " left";
        else if (talk->asked(one.realm)) out << "Your messenger is on the way";
        else if (talk->hostile(one.realm)) out << "Sends raiders";
        if (const auto war = wars(game,one.realm); !war.isEmpty()) out << war;
        return out.join(". ");
    }
    static QString chance(int odds) { return odds >= 70 ? "They would probably agree." : odds >= 40 ? "They might agree." : "They would hardly agree."; }

    static void rows(Game* game, std::vector<G::Row>& out) {
        auto* talk = game->diplomacy();
        const auto& world = *game->overworld();
        const auto raid = game->em()->nextRaid();
        const bool soon = raid && raid < GameState::tick + quint64(Global::util->ticksPerDay);
        out.push_back({"kingdoms",G::Top,"head",{cell("",QString("You can give %1 in credit, goods for sale and spare food. ").arg(talk->means()) + (soon && game->em()->raidFrom() >= 0 ? "Raiders are less than a day away." : ""),950,G::Label)}});
        for (const auto& message : talk->messages()) {
            const auto key = "msg:" + std::to_string(message.id);
            out.push_back({key + ":text",G::Top,"info",{cell("",talk->text(message),800,G::Label),cell("","For " + days(message.until),150,G::Label)}});
            G::Row row{key,G::Top,"head",{}};
            if (message.kind == Diplomacy::FIGHTERS) {
                for (const char* n : {"2", "3", "4"}) row.cells.push_back(cell((std::string("fight_") + n).c_str(),QString("Send %1").arg(n),130,talk->obstacle(message,atoi(n)).isEmpty() ? G::Button : G::Off));
                row.cells.push_back(cell("msg_no","Refuse",130));
                row.cells.push_back(cell("",talk->obstacle(message,2),430,G::Label));
            } else {
                const auto why = talk->obstacle(message);
                row.cells = {cell("msg_yes",message.kind == Diplomacy::DEMAND ? QString("Pay %1").arg(message.amount) : message.kind == Diplomacy::GOODS ? QString("Send them") : QString("Agree"),200,why.isEmpty() ? G::Button : G::Off),cell("msg_no","Refuse",130),cell("",why,620,G::Label)};
            }
            out.push_back(row);
        }
        out.push_back({"kingdom_names",G::Top,"head",{cell("","Kingdom",250,G::Label),cell("","Feeling",150,G::Label),cell("","",340,G::Label),cell("","What you can do",210,G::Label)}});
        auto all = game->nm()->kingdoms();
        std::stable_sort(all.begin(),all.end(),[](const NeighborKingdom& a, const NeighborKingdom& b) { return a.distance < b.distance; });
        for (const auto& one : all) {
            if (one.realm < 0 || one.realm >= world.realms().size()) continue;
            const int liked = world.realms()[one.realm].toPlayer;
            G::Cell todo = cell("","",210,G::Off);
            if (talk->hostile(one.realm)) todo = talk->odds(one.realm) ? cell("peace",QString("Offer %1 for a truce").arg(talk->price(one.realm)),210,talk->asked(one.realm) || talk->means() < talk->price(one.realm) ? G::Off : G::Button) : cell("peace","The dead do not talk",210,G::Off);
            else if (world.realms()[one.realm].hub) todo = cell("help","Fights nobody",210,G::Off);
            else if (!talk->peace(one.realm)) todo = cell("help",talk->helper() == one.realm ? "They are coming" : "Ask for help",210,talk->helper() == one.realm ? G::On : soon && liked >= Diplomacy::Friend && one.distance <= Diplomacy::Near ? G::Button : G::Off);
            out.push_back({"realm:" + std::to_string(one.realm),G::Body,"member",{cell("kingdom_who",begun(one.name),250),
                cell("kingdom_feel",QString("%1  %2").arg(liked).arg(feeling(liked)),150,liked >= Diplomacy::Friend ? G::On : talk->hostile(one.realm) ? G::Warn : G::Off),
                cell("kingdom_who",standing(game,one),340,G::Off),todo}});
        }
    }

    static QString hint(Game* game, const QString& row, const QString& act) {
        auto* talk = game->diplomacy();
        const int id = row.section(':',1,1).toInt();
        if (act == "list_kingdoms") return "Who wants what from you, and who could help you.";
        if (act == "peace") return talk->odds(id) ? QString("A year without their raiders. %1 If not, your messenger brings the money back.").arg(chance(talk->odds(id))) : "They want nothing you could give.";
        if (act == "help") return QString("When raiders are less than a day away, friends within five days can meet them on the road. It costs %1 of their liking.").arg(Diplomacy::Favor);
        if (act == "kingdom_feel") return QString("From %1 on they help when you ask, from %2 on by themselves. Trade, caravans and help in war count.").arg(Diplomacy::Friend).arg(Diplomacy::Ally);
        if (act == "kingdom_who") for (const auto& one : game->nm()->kingdoms()) if (one.realm == id) {
            const auto& realm = game->overworld()->realms()[id];
            return QString("%1, %2, %3 hours away. %4").arg(begun(one.name),Overworld::folkName(realm.folk)).arg(one.distance).arg(wars(game,id));
        }
        for (const auto& message : talk->messages()) if (row == QString("msg:%1").arg(message.id)) {
            if (act == "msg_no") return message.kind == Diplomacy::DEMAND ? "Their raiders come." : message.kind == Diplomacy::OFFER ? "They go on as before." : "They like you a little less.";
            if (act == "msg_yes" && message.kind == Diplomacy::GOODS) return QString("The plainest pieces first. They will like you more, and %1 will like you less.").arg(game->overworld()->realms()[message.enemy].name);
            if (act == "msg_yes") return "Credit is used first, then goods made for sale, then food beyond ten pieces for everybody.";
            if (act.startsWith("fight_")) return "Your best armed settlers go there, fight one battle and come home. Some will be hurt, but nobody dies on the way.";
        }
        return {};
    }

    static QString act(Game* game, const QString& row, const QString& act) {
        auto* talk = game->diplomacy();
        const int id = row.section(':',1,1).toInt();
        if (act == "peace") return talk->askPeace(id);
        if (act == "help") return talk->askHelp(id);
        if (act == "msg_yes") return talk->accept(id);
        if (act == "msg_no") return talk->refuse(id);
        if (act.startsWith("fight_")) return talk->accept(id,act.mid(6).toInt());
        return hint(game,row,act);
    }
    static bool mine(const std::string& act) { return act == "peace" || act == "help" || act.rfind("msg_",0) == 0 || act.rfind("fight_",0) == 0 || act.rfind("kingdom_",0) == 0; }
};
