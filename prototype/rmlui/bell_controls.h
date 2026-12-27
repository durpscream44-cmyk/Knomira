// The town bell section of the HUD. The bell itself lives in src/game/townbell.h.
#pragma once
#include "colony_shelter.h"
#include "../../src/game/game.h"
#include "../../src/game/gnome.h"
#include "../../src/game/gnomemanager.h"
#include "../../src/game/militarymanager.h"
#include "../../src/game/townbell.h"

struct BellControls {
    static QString keeper(Game* game) {
        const auto* bell = game->bell();
        if (bell->keeperSquad())
            for (const auto& squad : game->mil()->squads()) if (squad.id == bell->keeperSquad()) return squad.name;
        if (const auto* gnome = bell->keeper() ? game->gm()->gnome(bell->keeper()) : nullptr) return gnome->name();
        return "anyone";
    }

    // Anyone, then the selected settler, then his squad.
    static QString nextKeeper(Game* game, unsigned int settler) {
        auto* bell = game->bell();
        const auto* gnome = settler ? game->gm()->gnome(settler) : nullptr;
        const auto* squad = gnome ? game->mil()->getSquadForGnome(settler) : nullptr;
        const bool squadNow = bell->keeperSquad() && squad && squad->id == bell->keeperSquad();
        if (gnome && bell->keeper() != settler && !squadNow) bell->setKeeper(settler,0);
        else if (gnome && bell->keeper() == settler && squad) bell->setKeeper(0,squad->id);
        else bell->setKeeper(0,0);
        const auto who = keeper(game);
        return who == "anyone" ? gnome ? QString("Whoever is nearest rings the bell.") : QString("Whoever is nearest rings the bell. Select a settler under Squads to choose one.")
                               : who + " rings the bell. If nobody there can, someone else does.";
    }

    static QString act(Game* game, const QString& action, unsigned int settler, const Position& tile) {
        auto* bell = game->bell();
        if (action == "bell_ring") {
            if (bell->state() != TownBell::QUIET) { bell->allClear(); return "Everyone goes back to work."; }
            return bell->order();
        }
        if (action == "bell_auto") {
            bell->automatic = !bell->automatic;
            return bell->automatic ? "The bell is rung when raiders arrive." : "The bell is only rung when you ask for it.";
        }
        if (action == "bell_keeper") return nextKeeper(game,settler);
        if (action == "bell_here") return tile.isZero() ? QString("Click a tile or a room on the map first.") : bell->setPlace(tile);
        if (action == "bell_home") return bell->setPlace(Position());
        return {};
    }

    static void follow(Game* game, const ColonyShelter& shelter) {
        using Phase = ColonyShelter::Phase;
        game->bell()->sheltered = shelter.active();
        game->bell()->closing = shelter.phase == Phase::Recall || shelter.phase == Phase::Closing;
    }
};
