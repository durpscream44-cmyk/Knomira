// The "Mood" list of the resource screen: how settlers feel and why, and the feasts of the colony.
#pragma once
#include "squad_rows.h"
#include "../../src/base/gamestate.h"
#include "../../src/base/position.h"
#include "../../src/game/festivals.h"
#include "../../src/game/game.h"
#include "../../src/game/gnome.h"
#include "../../src/game/gnomemanager.h"

struct LifeBoard {
    using G = SquadRows;
    Position tile;      // selected on the map, set by the host

    static G::Cell cell(const char* act, const QString& label, int width, G::Style style = G::Button) { return {act,label.toHtmlEscaped().toStdString(),width,style}; }
    static int average(Game* game) {
        int sum = 0;
        for (const auto* gnome : game->gm()->gnomes()) sum += gnome->need("Happiness");
        const int count = int(game->gm()->gnomes().size());
        return count ? sum / count : 0;
    }
    static QString reasons(const Gnome& gnome, int most = 99) {
        QStringList out;
        for (const auto* one : gnome.mood().all(GameState::tick)) if (out.size() < most) out << QString("%1 %2%3").arg(one->text,one->value > 0 ? "+" : "").arg(one->value);
        return out.isEmpty() ? "Nothing special" : out.join(", ");
    }

    static void rows(Game* game, std::vector<G::Row>& out) {
        auto* feast = game->festivals();
        const bool set = feast->on() || !feast->planned().isEmpty();
        out.push_back({"feast",G::Top,"head",{cell("",feast->status(),950,G::Label)}});
        out.push_back({"feast2",G::Top,"head",{cell(set ? "feast_cancel" : "feast_hold",feast->on() ? "End the feast" : set ? "Call it off" : "Hold a feast",200,set ? G::Warn : G::Button),
            cell("feast_auto",feast->automatic ? "Feasts by themselves ON" : "Feasts by themselves OFF",270,feast->automatic ? G::On : G::Off),
            cell("feast_here","Celebrate at selected tile",270),cell("feast_home",feast->hasPlace() ? "Let them choose" : "They choose",210,feast->hasPlace() ? G::Button : G::Off)}});
        const int mood = average(game);
        out.push_back({"moods",G::Top,"head",{cell("",QString("Settler (%1)").arg(game->gm()->gnomes().size()),200,G::Label),cell("",QString("Mood, %1 on average").arg(mood),190,G::Label),cell("",QString("Why"),560,G::Label)}});
        auto people = game->gm()->gnomes();
        std::stable_sort(people.begin(),people.end(),[](const Gnome* a, const Gnome* b) { return a->need("Happiness") < b->need("Happiness"); });
        for (const auto* gnome : people) {
            const int value = gnome->need("Happiness");
            out.push_back({"life:" + std::to_string(gnome->id()),G::Body,"member",{cell("goto",gnome->name(),200),
                cell("life_mood",QString("%1  %2").arg(value).arg(Mood::word(value)),190,value >= Mood::Glad ? G::On : value < 35 ? G::Warn : G::Off),
                cell("life_why",reasons(*gnome,3),560,G::Off)}});
        }
    }

    static QString hint(Game* game, const QString& row, const QString& act) {
        if (act == "list_life") return "How everybody feels, and the feasts of the colony.";
        if (act == "feast_hold") return "One evening from " + QString::number(Festivals::Begins) + ":00 on. Everybody eats and drinks together, and remembers it for days.";
        if (act == "feast_cancel") return "Everybody stays at work.";
        if (act == "feast_auto") return "Celebrates a good harvest, a won battle or a slain legend, if there is plenty to eat and no danger.";
        if (act == "feast_here") return "Click a room or a tile on the map first, then this.";
        if (act == "feast_home") return "The largest dining room, or in the open.";
        if (act == "life_mood") return "From 65 on they work a little faster, from 80 on faster still. Below 20 they work slower.";
        if (act == "life_why") if (const auto* gnome = game->gm()->gnome(row.section(':',1).toUInt())) return QString("%1: %2. The mood moves towards %3.").arg(gnome->name(),reasons(*gnome)).arg(gnome->mood().target(GameState::tick));
        return {};
    }

    QString act(Game* game, const QString& row, const QString& act) const {
        auto* feast = game->festivals();
        if (act == "feast_hold") return feast->hold();
        if (act == "feast_cancel") { feast->cancel(); return "No feast then."; }
        if (act == "feast_auto") { feast->automatic = !feast->automatic; return feast->automatic ? "The colony celebrates when there is a reason." : "They only celebrate when you ask for it."; }
        if (act == "feast_here") return tile.isZero() ? QString("Click a tile or a room on the map first.") : feast->setPlace(tile);
        if (act == "feast_home") return feast->setPlace(Position());
        return hint(game,row,act);
    }
};
