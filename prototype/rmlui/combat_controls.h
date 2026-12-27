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
#include "../../src/game/squadtactics.h"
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

    static inline int line = 0; // the rule shown for editing

    static SquadPost postOf(Game* game, unsigned int settler) {
        const auto* squad = squadOf(game, settler);
        return squad ? game->tactics()->post(*squad, settler) : SquadPost();
    }

    // Role, row and rules of the selected settler.
    static QString orders(Game* game, Gnome* gnome, const Squad& squad, const QString& action) {
        auto post = postOf(game, gnome->id());
        auto rules = post.list();
        line = qBound(0, line, qMax(0, int(rules.size()) - 1));
        const auto store = [&](const QString& text) {
            game->mil()->setPost(gnome->id(), post);
            return text;
        };
        if (action == "combat_role") {
            post = SquadPost::of(SquadRole((int(post.role) + 1) % int(SquadRole::COUNT)));
            line = 0;
            return store(gnome->name() + " is now a " + SquadPost::roleName(post.role) + ".");
        }
        if (action == "combat_row") {
            post.back = !post.back;
            return store(gnome->name() + (post.back ? " fights from the back row." : " fights in the front row."));
        }
        if (action == "combat_lead") {
            game->mil()->makeLeader(gnome->id());
            return gnome->name() + " leads the squad.";
        }
        if (action == "combat_retreat") {
            game->mil()->setRetreats(squad.id, !squad.retreats);
            return squad.retreats ? "The squad retreats once more than half are down." : "The squad stands its ground.";
        }
        if (action == "rule_next") { line = rules.isEmpty() ? 0 : (line + 1) % int(rules.size()); return {}; }
        if (action == "rule_reset") { post.rules.clear(); line = 0; return store("Back to the rules of a " + SquadPost::roleName(post.role) + "."); }
        if (action == "rule_add") {
            if (rules.size() >= SquadPost::MaxRules) return QString("A list holds %1 rules.").arg(SquadPost::MaxRules);
            rules.insert(qMin(line + 1, int(rules.size())), {SquadRule::ALWAYS, SquadRule::HOLD});
            line = qMin(line + 1, int(rules.size()) - 1);
            post.rules = rules;
            return store("New rule. Change its condition and action.");
        }
        if (rules.isEmpty()) return "Add a rule first.";
        auto& rule = rules[line];
        if (action == "rule_remove") {
            if (rules.size() == 1) return "The last rule stays. Switch it off instead.";
            rules.removeAt(line);
            line = qMin(line, int(rules.size()) - 1);
        } else if (action == "rule_up") {
            if (!line) return "This rule is already first.";
            rules.swapItemsAt(line, line - 1);
            --line;
        } else if (action == "rule_toggle") rule.enabled = !rule.enabled;
        else if (action == "rule_if") {
            // The same condition for any ally, the back row and the leader, then the next condition.
            const bool ally = rule.condition == SquadRule::ALLY_HIT || rule.condition == SquadRule::ALLY_BLEEDING || rule.condition == SquadRule::ALLY_BELOW;
            if (ally && rule.who != SquadRule::LEADER) rule.who = SquadRule::Who(rule.who + 1);
            else {
                rule.who = SquadRule::ANYONE;
                rule.condition = SquadRule::Condition((rule.condition + 1) % SquadRule::CONDITIONS);
                rule.number = rule.condition == SquadRule::NO_ENEMY_NEAR || rule.condition == SquadRule::LOW_SUPPLIES ? 3 : rule.condition == SquadRule::ALLY_BELOW || rule.condition == SquadRule::BELOW ? 50 : 0;
            }
        } else if (action == "rule_then") rule.action = SquadRule::Action((rule.action + 1) % SquadRule::ACTIONS);
        else if (action == "rule_less" || action == "rule_more") {
            const int step = action == "rule_more" ? 1 : -1;
            if (rule.condition == SquadRule::NO_ENEMY_NEAR) rule.number = qBound(1, rule.number + step, 8);
            else if (rule.condition == SquadRule::LOW_SUPPLIES) rule.number = qBound(1, rule.number + step, 10);
            else if (rule.condition == SquadRule::ALLY_BELOW || rule.condition == SquadRule::BELOW) rule.number = qBound(10, rule.number + 10 * step, 100);
            else return "This rule has no number.";
        } else return {};
        post.rules = rules;
        return store(QString("Rule %1: %2").arg(line + 1).arg(rules[line].text()));
    }

    static QString dutyName(Game* game, const SquadDuty& duty) {
        if (duty.kind == SquadDuty::TRAIN) return "Train";
        if (const auto* place = game->mil()->place(duty.place)) return (place->patrol ? "Patrol " : "Defend ") + QString::number(place->number);
        return "Off duty";
    }

    // Off duty, training and every place the player drew, one after the other.
    static SquadDuty nextDuty(Game* game, const SquadDuty& now) {
        QList<SquadDuty> all{{}, {SquadDuty::TRAIN, 0}};
        for (const bool patrol : {false, true})
            for (const auto& place : game->mil()->places())
                if (place.patrol == patrol) all.append({patrol ? SquadDuty::PATROL : SquadDuty::DEFEND, place.id});
        return all.value(int(all.indexOf(now)) + 1 < all.size() ? int(all.indexOf(now)) + 1 : 0);
    }

    // The defend position of this squad, whichever of its two orders names one.
    static const SquadPlace* positionOf(Game* game, const Squad* squad) {
        for (const auto id : squad ? QList<unsigned int>{squad->duty.place, squad->alert.place} : QList<unsigned int>())
            if (const auto* place = game->mil()->place(id); place && !place->patrol) return place;
        return nullptr;
    }

    // The place this squad is sent to, for removing.
    static const SquadPlace* placeOf(Game* game, const Squad* squad) {
        if (!squad) return nullptr;
        if (const auto* place = game->mil()->place(squad->duty.place)) return place;
        return game->mil()->place(squad->alert.place);
    }

    static QString duties(Game* game, const Squad& squad, const QString& action) {
        const auto needs = GameState::squadRules ? QString() : QString(" Turn squad rules on to use it.");
        if (action == "duty_set") {
            game->mil()->setDuty(squad.id, nextDuty(game, squad.duty), false);
            return squad.name + ": " + dutyName(game, squad.duty) + "." + needs;
        }
        if (action == "duty_alert") {
            // As usual comes before the first order and after the last one.
            if (!squad.ownAlert) game->mil()->setDuty(squad.id, {}, true);
            else if (const auto next = nextDuty(game, squad.alert); next.kind == SquadDuty::OFF) game->mil()->clearAlert(squad.id);
            else game->mil()->setDuty(squad.id, next, true);
            return "When raiders come: " + (squad.ownAlert ? dutyName(game, squad.alert) : QString("as usual")) + "." + needs;
        }
        const auto* place = action == "duty_turn" ? positionOf(game, &squad) : placeOf(game, &squad);
        if (!place) return "Send the squad to a position or area first.";
        const auto name = place->name();
        if (action == "duty_remove") { game->mil()->removePlace(place->id); return name + " removed."; }
        if (action == "duty_turn") { game->mil()->turnPlace(place->id); return name + " now faces " + facing(*place) + "."; }
        return {};
    }

    static QString facing(const SquadPlace& place) { return QStringList{"north", "east", "south", "west"}.at(place.facing); }

    static QString ruleText(Game* game, unsigned int settler) {
        const auto* squad = squadOf(game, settler);
        if (!squad) return "Put a settler in a squad to give him a role.";
        const auto post = postOf(game, settler);
        const auto rules = post.list();
        QStringList out;
        for (int i = 0; i < rules.size(); ++i)
            out << QString("%1%2. %3%4").arg(i == qBound(0, line, int(rules.size()) - 1) ? "> " : "").arg(i + 1).arg(rules[i].text(), rules[i].enabled ? "" : " (off)");
        return out.join("\n");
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
        if (action == "combat_rules") return flip(GameState::squadRules, "Squad rules");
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
        if (action.startsWith("duty_")) return duties(game, *squad, action);
        if (action == "combat_role" || action == "combat_row" || action == "combat_lead" || action == "combat_retreat" || action.startsWith("rule_"))
            return orders(game, gnome, *squad, action);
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
