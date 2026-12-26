#pragma once
// Experimental combat controls for the HUD. Every feature is off until the player turns it on.
#include "../../src/base/gamestate.h"
#include "../../src/base/global.h"
#include "../../src/game/animal.h"
#include "../../src/game/combat.h"
#include "../../src/game/creaturemanager.h"
#include "../../src/game/game.h"
#include "../../src/game/gnome.h"
#include "../../src/game/gnomemanager.h"
#include "../../src/game/militarymanager.h"
#include "../../src/game/monster.h"
#include "../../src/base/util.h"

#include <QString>
#include <limits>

struct CombatControls {
    static const Squad* squadOf(Game* game, unsigned int settler) { return settler ? game->mil()->getSquadForGnome(settler) : nullptr; }

    static Animal* beastOf(Game* game, unsigned int settler) {
        const auto* squad = squadOf(game, settler);
        const auto beasts = squad ? game->combat()->beasts(squad->id) : QList<unsigned int>();
        return beasts.isEmpty() ? nullptr : game->cm()->animal(beasts.first());
    }

    static bool attacksRaiders(const Squad* squad) {
        for (const auto& prio : squad ? squad->priorities : QList<TargetPriority>())
            if (prio.type == "Goblin") return prio.attitude == MilAttitude::ATTACK || prio.attitude == MilAttitude::HUNT;
        return false;
    }

    // Performs one button. Returns what to tell the player.
    static QString act(Game* game, unsigned int settler, const QString& action) {
        if (!game) return "No colony.";
        const auto flip = [](bool& rule, const char* name) {
            rule = !rule;
            return QString("%1 %2.").arg(name, rule ? "on" : "off");
        };
        if (action == "combat_missile") return flip(GameState::magicMissile, "Magic Missile");
        if (action == "combat_healing") return flip(GameState::healingMagic, "Healing magic");
        if (action == "combat_beasts") return flip(GameState::battleBeasts, "Battle yaks");
        if (action == "combat_guard") return flip(GameState::beastGuard, "Guarding");
        if (action == "combat_exhaustion") return flip(GameState::exhaustion, "Exhaustion");
        if (action == "combat_practice") return practice(game);

        auto* gnome = settler ? game->gm()->gnome(settler) : nullptr;
        if (!gnome || gnome->isDead()) return "Select a settler first, under Squads.";
        auto* combat = game->combat();
        const auto* state = gnome->combatState();
        if (action == "teach_missile") {
            if (state && state->missile) { combat->revokeMissile(settler); return gnome->name() + " no longer casts Magic Missile."; }
            return combat->grantMissile(settler) ? gnome->name() + " can cast Magic Missile." : QString("Turn Magic Missile on first.");
        }
        if (action == "teach_healing") {
            if (state && state->healer) { combat->revokeHealing(settler); return gnome->name() + " no longer heals."; }
            return combat->grantHealing(settler) ? gnome->name() + " heals the squad." : QString("Turn healing magic on first.");
        }
        const auto* squad = squadOf(game, settler);
        if (!squad) return "Put this settler in a squad first.";
        const auto squadID = squad->id;
        if (action == "squad_raiders") {
            const auto attitude = attacksRaiders(squad) ? MilAttitude::DEFEND : MilAttitude::ATTACK;
            game->mil()->onSetAttitude(squadID, "Goblin", attitude);
            return attitude == MilAttitude::ATTACK ? "The squad attacks raiders it can see." : "The squad only defends itself.";
        }
        auto* beast = beastOf(game, settler);
        if (action == "beast_enlist") {
            if (beast) { combat->retire(beast->id()); return "The yak returned to the livestock."; }
            if (!GameState::battleBeasts) return "Turn battle yaks on first.";
            Animal* best = nullptr;
            int distance = std::numeric_limits<int>::max();
            for (auto* animal : game->cm()->animals()) {
                if (!combat->canEnlist(animal->id())) continue;
                const int d = animal->getPos().distSquare(gnome->getPos());
                if (d < distance) { distance = d; best = animal; }
            }
            return best && combat->enlist(best->id(), squadID) ? "A yak joined the squad." : "There is no free tame adult yak.";
        }
        if (action == "beast_guard") {
            if (!beast) return "This squad has no yak.";
            if (beast->combatState()->guardedID == settler) { combat->guard(beast->id(), 0); return "The yak follows the squad."; }
            return combat->guard(beast->id(), settler) ? "The yak guards " + gnome->name() + "." : QString("Turn guarding on first.");
        }
        return {};
    }

    // Five raiders at the map edge and, with battle yaks on, a trained yak to try.
    static QString practice(Game* game) {
        if (game->gm()->gnomes().isEmpty()) return "No settlers.";
        const auto home = game->gm()->gnomes().first()->getPos();
        bool found = false;
        const auto edge = Global::util->reachableBorderPos(home, found);
        if (!found) return "Raiders cannot reach the colony.";
        for (int i = 0; i < 5; ++i)
            if (auto* raider = game->cm()->monster(game->cm()->addCreature(CreatureType::MONSTER, "Goblin", edge, Gender::MALE, true, false, 1)))
                raider->setRaider();
        if (GameState::battleBeasts)
            if (auto* yak = game->cm()->animal(game->cm()->addCreature(CreatureType::ANIMAL, "Yak", home, Gender::MALE, true, true, 1)))
                yak->setBattleTraining(50500);
        return GameState::battleBeasts ? "Five raiders are coming. A trained yak is waiting." : "Five raiders are coming.";
    }

    static QString status(Game* game, unsigned int settler) {
        auto* gnome = game && settler ? game->gm()->gnome(settler) : nullptr;
        if (!gnome || gnome->isDead()) return "Select a settler under Squads to give orders.";
        QStringList parts{gnome->name()};
        if (const auto* state = gnome->combatState(); state && state->caster()) {
            // Show recovery up to now without changing the stored pool.
            auto mana = state->mana;
            mana.settle(GameState::tick, state->manaPerInterval(), CombatState::ManaInterval);
            parts << QString("mana %1/%2").arg(mana.value).arg(mana.capacity);
        }
        if (GameState::exhaustion) {
            parts << QString("stamina %1/100").arg(Combat::stamina(*gnome));
            if (Combat::fainted(*gnome)) parts << "unconscious";
            else if (Combat::fallenBack(*gnome)) parts << "resting";
        }
        if (auto* beast = beastOf(game, settler))
            parts << QString("yak rank %1%2").arg(beast->combatState()->beastRank())
                         .arg(beast->combatState()->guardedID == settler ? ", guarding" : "");
        return parts.join(" | ");
    }
};
