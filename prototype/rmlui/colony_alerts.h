// Critical events that should not pass unnoticed: raids, attacks, settlers close to death and problems the
// colony cannot solve alone. The screen pauses and jumps to them unless the player switched that off.
#pragma once
#include "../../src/game/legends.h"
#include "../../src/game/families.h"
#include "../../src/game/grudges.h"
#include "../../src/game/siege.h"
#include "../../src/game/festivals.h"
#include "../../src/game/diplomacy.h"
#include "farm_manager.h"
#include "worker_coverage.h"
#include "../../src/game/anatomy.h"
#include "../../src/game/combat.h"
#include "../../src/game/monster.h"
#include "../../src/game/gnometrader.h"
#include "../../src/game/trade.h"
#include <optional>

struct ColonyAlerts {
    struct Alert { QString text; Position at; quint64 tick = 0; };
    static constexpr int Quiet = 600;       // ticks without fighting before the next attack counts as new
    static constexpr int Kept = 10;

    bool pause = true;
    QList<Alert> list;                       // newest first

    void save() const { GameState::colonyPlan.insert("Alerts",QVariantMap{{"Pause",pause}}); }
    void restore() { *this = {}; pause = GameState::colonyPlan.value("Alerts").toMap().value("Pause",true).toBool(); }
    void togglePause() { pause = !pause; save(); }

    // The most urgent thing that is new since the last call.
    std::optional<Alert> update(Game* game, const FarmManager& fields, const WorkerCoverage::Report& workers = {}) {
        if (!game || GameState::tick < nextCheck) return {};
        nextCheck = GameState::tick + 10;
        QList<Alert> fresh;
        const auto add = [&](const QString& text, const Position& at) { fresh.append({text,at,GameState::tick}); };

        QSet<unsigned int> living;
        QMap<unsigned int,QPair<QString,Position>> now;
        Gnome* struck = nullptr;
        for (auto* gnome : game->gm()->gnomes()) {
            if (gnome->isDead() || gnome->isOnMission()) { if (!gnome->isDead()) living.insert(gnome->id()); continue; }
            living.insert(gnome->id());
            now.insert(gnome->id(),{gnome->name(),gnome->getPos()});
            const bool out = gnome->isUnconscious();
            const int hunger = gnome->need("Hunger"), thirst = gnome->need("Thirst");
            const auto once = [&](QSet<unsigned int>& told, bool bad, bool well, const QString& text) {
                if (bad && !told.contains(gnome->id())) { told.insert(gnome->id()); add(gnome->name() + text,gnome->getPos()); }
                else if (well) told.remove(gnome->id());
            };
            once(fainted,out,!out," is unconscious from blood loss.");
            once(starving,hunger < -50,hunger > 0," is starving.");
            once(parched,thirst < -50,thirst > 0," is dying of thirst.");
            for (const auto& entry : gnome->aggroList())
                if (const auto* enemy = game->cm()->creature(entry.id); enemy && !enemy->isDead() && Combat::adjacent(enemy->getPos(),gnome->getPos())) { struck = gnome; break; }
        }
        if (started) for (auto it = seen.begin(); it != seen.end(); ++it)
            if (!living.contains(it.key())) add(it->first + " has died.",it->second);
        seen = now;

        int raiders = 0;
        Position gate;
        for (auto* monster : game->cm()->monsters())
            if (monster->isRaider() && !monster->isDead() && !monster->isLeaving() && !raiders++) gate = monster->getPos();
        const bool raid = raiders;
        QString legend;
        if (raid && !raided) for (auto* monster : game->cm()->monsters()) if (monster->legend() >= 0) legend = game->legends()->announcement();
        if (raid && !raided) add(!legend.isEmpty() ? legend + (raiders == 1 ? QString(", is here!") : QString(", is here, with %1 others!").arg(raiders - 1)) + game->legends()->stake() : raiders == 1 ? QString("Raid! A raider has arrived.") : QString("Raid! %1 raiders have arrived.").arg(raiders),gate);
        raided = raid;
        if (raid) lastFight = GameState::tick;     // the raid itself was already told
        if (struck) {
            if (!lastFight || GameState::tick - lastFight > Quiet) add(struck->name() + " is under attack.",struck->getPos());
            lastFight = GameState::tick;
        }
        // The world comes to the colony. Worth a stop, whether it is a monster or a treasure.
        for (auto news = game->legends()->takeNews(); !news.isEmpty(); news = game->legends()->takeNews()) add(news,ColonyShelter::homeTile(game));
        // Messengers. Only those who threaten stop the game.
        for (bool urgent = false; ; ) {
            const auto news = game->diplomacy()->takeNews(urgent);
            if (news.isEmpty()) break;
            if (urgent) add(news,ColonyShelter::homeTile(game));
            else if (started) list.prepend({news,ColonyShelter::homeTile(game),GameState::tick});
        }
        for (auto news = game->families()->takeNews(); !news.isEmpty(); news = game->families()->takeNews()) {
            // Only what somebody can still change stops the game.
            if (news.contains("looks after") || news.contains("very weak")) add(news,ColonyShelter::homeTile(game));
            else if (started) list.prepend({news,ColonyShelter::homeTile(game),GameState::tick});
        }
        for (auto news = game->grudges()->takeNews(); !news.isEmpty(); news = game->grudges()->takeNews()) {
            if (news.contains("is back") || news.contains("has returned")) add(news,gate.isZero() ? ColonyShelter::homeTile(game) : gate);
            else if (started) list.prepend({news,ColonyShelter::homeTile(game),GameState::tick});
        }
        for (auto news = game->siege()->takeNews(); !news.isEmpty(); news = game->siege()->takeNews())
            add(news,game->siege()->target().isZero() ? (gate.isZero() ? ColonyShelter::homeTile(game) : gate) : game->siege()->target());
        // Good news goes into the list without stopping the game.
        for (auto news = game->festivals()->takeNews(); !news.isEmpty(); news = game->festivals()->takeNews()) if (started) list.prepend({news,ColonyShelter::homeTile(game),GameState::tick});
        if (const auto* merchant = game->trade()->merchant(); merchant && merchant->id() != welcomed) {
            welcomed = merchant->id();
            const Alert news{merchant->name() + (game->trade()->origin().isEmpty() ? QString() : " from " + game->trade()->origin() + ",") + " is at the market stall and sells " + Trade::kindOf(*merchant) + ". See Resources, Trade.",merchant->getPos(),GameState::tick};
            Global::logger().log(LogType::COLONY,news.text,0);
            if (started) list.prepend(news);
        }
        // Advice, not an emergency: it is shown, but the game goes on.
        if (fields.needsPlayer && !asked) list.prepend({fields.status,ColonyShelter::homeTile(game),GameState::tick});
        asked = fields.needsPlayer;
        // Work nobody may do stops the colony sooner or later. Told once for each kind.
        for (const auto& skill : workers.nobody)
            if (!idle.contains(skill)) add("Nobody does " + skill + ", and work is waiting. See Jobs.",ColonyShelter::base(game));
        idle = QSet<QString>(workers.nobody.begin(),workers.nobody.end());
        started = true;

        if (fresh.isEmpty()) return {};
        for (const auto& alert : fresh) {
            Global::logger().log(LogType::COLONY,"Alert: " + alert.text,0);
            list.prepend(alert);
        }
        while (list.size() > Kept) list.removeLast();
        return fresh.last();
    }

private:
    quint64 nextCheck = 0, lastFight = 0;
    unsigned int welcomed = 0;
    bool raided = false, asked = false, started = false;
    QMap<unsigned int,QPair<QString,Position>> seen;
    QSet<unsigned int> fainted, starving, parched;
    QSet<QString> idle;
};
