// What the squad screen shows and does. The view is squad_grid.h.
#pragma once
#include "bell_controls.h"
#include "combat_controls.h"
#include "gear.h"
#include "squad_rows.h"
#include "../../src/game/packs.h"
#include "../../src/gui/strings.h"
#include <QRegularExpression>

struct SquadBoard {
    using Cell = SquadRows::Cell;
    using Row = SquadRows::Row;

    unsigned int open = 0;        // settler whose rules are unfolded
    unsigned int squad = 0;       // squad touched last, for drawing places
    unsigned int deleting = 0;    // asked once, deleted on the second click

    static std::string text(const QString& in) { return in.toHtmlEscaped().toStdString(); }
    static Cell cell(const char* act, const QString& label, int width, SquadRows::Style style = SquadRows::Button) { return {act, text(label), width, style}; }
    static Cell flag(const char* act, const QString& label, int width, bool on) { return cell(act, label + (on ? " ON" : " OFF"), width, on ? SquadRows::On : SquadRows::Off); }
    static std::string key(const char* kind, unsigned int id, int part = 0) { return std::string(kind) + ":" + std::to_string(id) + ":" + std::to_string(part); }
    static int health(const Gnome* gnome) { return qBound(0, qRound(100 * gnome->worstPart()), 100); }
    static QString weapon(const QString& kind) {
        auto out = kind == "None" ? QString("no weapon") : S::s("$ItemName_" + kind);
        out[0] = out[0].toUpper();
        return out;
    }
    static QString armor(const QString& kind) { return kind == "None" ? "No armor" : kind == "HeavyPlate" ? "Heavy plate" : kind; }

    static QString practisers() { return GameState::spareTraining == GameState::NOBODY ? "nobody" : GameState::spareTraining == GameState::SQUADS ? "squads" : "everyone"; }

    static QString summary(Game* game) {
        int in = 0, all = 0;
        for (auto* gnome : game->gm()->gnomes()) { ++all; in += game->mil()->getSquadForGnome(gnome->id()) != nullptr; }
        const int count = int(game->mil()->squads().size());
        return count ? QString("%1 of %2 settlers are in %3 %4.").arg(in).arg(all).arg(count).arg(count == 1 ? "squad" : "squads") : QString("No squads yet.");
    }

    std::vector<Row> rows(Game* game) const {
        using G = SquadRows;
        std::vector<Row> out;
        out.push_back({"top", G::Top, "head", {
            flag("combat_rules", "Squad rules", 140, GameState::squadRules), flag("combat_exhaustion", "Exhaustion", 140, GameState::exhaustion),
            flag("combat_missile", "Missile", 130, GameState::magicMissile), flag("combat_healing", "Healing", 120, GameState::healingMagic),
            flag("combat_beasts", "Battle yaks", 140, GameState::battleBeasts), flag("combat_guard", "Guarding", 130, GameState::beastGuard),
            flag("gear_make", "Make gear", 150, Gear::makes())}});
        const auto* bell = game->bell();
        out.push_back({"bell", G::Top, "head", {
            cell("", bell->bell().isZero() ? "Town bell: build one first" : bell->status(), 400, G::Label),
            cell("bell_ring", bell->state() == TownBell::QUIET ? "Ring the bell" : bell->state() == TownBell::ORDERED ? "Do not ring" : "All clear", 140, bell->state() == TownBell::QUIET ? G::Button : G::Warn),
            flag("bell_auto", "Ring for raids", 180, bell->automatic), cell("bell_keeper", "Rung by: " + BellControls::keeper(game), 230)}});

        const bool ground = !game->wsm()->getTrainingGrounds().isEmpty();
        const auto spare = game->producers()->report(Producers::Crew);
        out.push_back({"practice", G::Body, "head", {
            cell("", QString(ground ? "With nothing to do they practise" : "Build a training ground to practise with nothing to do") + (spare.looks ? QString(". Free time now: %1%").arg(spare.percent(Producers::IDLE)) : QString()), 690, G::Label),
            cell("practice_who", QString("Practise: ") + practisers(), 260, GameState::spareTraining == GameState::NOBODY ? G::Off : G::On)}});

        QList<Gnome*> free;
        for (auto* gnome : game->gm()->gnomes()) if (!game->mil()->getSquadForGnome(gnome->id())) free << gnome;
        for (const auto& squad : game->mil()->squads()) {
            const auto beasts = game->combat()->beasts(squad.id);
            out.push_back({key("squad", squad.id), G::Body, "head", {
                cell("squad_name", squad.name, 135), cell("duty_set", "Duty: " + CombatControls::dutyName(game, squad.duty), 125),
                cell("duty_alert", "Raids: " + (squad.ownAlert ? CombatControls::dutyName(game, squad.alert) : QString("as usual")), 150),
                cell("squad_raiders", CombatControls::attacksRaiders(&squad) ? "Attacks raiders" : "Defends itself", 120, CombatControls::attacksRaiders(&squad) ? G::On : G::Off),
                cell("combat_retreat", squad.retreats ? "Retreats" : "Holds on", 80, squad.retreats ? G::On : G::Off),
                cell("gear_same", "Gear for all", 100), cell("beast_enlist", beasts.isEmpty() ? "No yak" : "Has yak", 70, beasts.isEmpty() ? G::Off : G::On),
                cell("pack_beast", pack(game, squad.id), 95, game->packs()->beastOf(squad.id) || game->packs()->cartOf(squad.id) ? G::On : G::Off),
                cell("squad_delete", deleting == squad.id ? "Sure?" : "Delete", 75, deleting == squad.id ? G::Warn : G::Button)}});
            for (auto id : squad.gnomes) if (auto* gnome = game->gm()->gnome(id); gnome && !gnome->isDead()) member(game, gnome, &squad, out);
            if (squad.gnomes.isEmpty()) out.push_back({key("empty", squad.id), G::Body, "info", {cell("", "Nobody here yet. Click the squad beside a settler below.", 950, G::Label)}});
        }
        out.push_back({"free", G::Body, "head", {cell("", free.isEmpty() ? "Every settler is in a squad" : "Settlers without a squad", 950, G::Label)}});
        for (auto* gnome : free) if (!gnome->isDead()) member(game, gnome, nullptr, out);
        if (!game->mil()->places().isEmpty()) out.push_back({"places", G::Body, "head", {cell("", "Places drawn on the map", 950, G::Label)}});
        for (const auto& place : game->mil()->places()) {
            QStringList who;
            for (const auto& squad : game->mil()->squads()) if (squad.duty.place == place.id || (squad.ownAlert && squad.alert.place == place.id)) who << squad.name;
            Row row{key("place", place.id), G::Body, "member", {cell("", place.name() + ": " + (who.isEmpty() ? QString("nobody sent there") : who.join(", ")), 630, G::Label)}};
            row.cells.push_back(place.patrol ? cell("", "", 180, G::Label) : cell("place_turn", "Faces " + CombatControls::facing(place), 180));
            row.cells.push_back(cell("place_remove", "Remove", 140));
            out.push_back(row);
        }
        out.push_back({"foot", G::Foot, "foot", {cell("squad_new", "New squad", 160), cell("draw_defend", "Draw position", 180), cell("draw_patrol", "Draw patrol area", 190),
            cell("combat_practice", "Practice raid", 170), cell("close", "Close (Esc)", 160)}});
        return out;
    }

    // What the detail line says about a button.
    QString hint(Game* game, const std::string& rowKey, const std::string& actName) const {
        const auto act = QString::fromStdString(actName);
        const auto needs = GameState::squadRules ? QString() : QString(" Only used with squad rules on.");
        if (act == "combat_rules") return "Squads act together: roles, rows, shared targets, rules and duties.";
        if (act == "combat_exhaustion") return "Fighting tires. Worn out fighters fall back and recover.";
        if (act == "combat_missile") return "Lets you teach Magic Missile to single settlers.";
        if (act == "combat_healing") return "Lets you teach healing to single settlers.";
        if (act == "combat_beasts") return "Lets a tame adult yak join a squad.";
        if (act == "combat_guard") return "Lets a battle yak guard one settler.";
        if (act == "gear_make") return "Workshops make weapons and armor that settlers should wear and do not have, and wheelbarrows, carts and backpacks for haulers.";
        if (act == "practice_who") return "Who goes to the training ground when there is no work. Slower than training as a duty, and only up to level 8 without a better trainer.";
        if (act == "bell_ring") return "Somebody runs to the bell and everyone gathers. Choose the place under Town bell beside the map.";
        if (act == "bell_auto") return "The bell is rung as soon as raiders arrive. Those who fight stay out.";
        if (act == "bell_keeper") return "Who runs to the bell: anyone, one squad or one settler.";
        if (act == "squad_name") return "Click to rename this squad.";
        if (act == "duty_set") return "What the squad does all day: its own work, train, or a place you drew." + needs;
        if (act == "duty_alert") return "What the squad does while raiders are near. As usual means the same as every day." + needs;
        if (act == "squad_raiders") return "Whether the squad goes after raiders it can see, or only defends itself.";
        if (act == "combat_retreat") return "Whether the squad falls back once more than half are down." + needs;
        if (act == "gear_same") return "Everyone in the squad gets the same weapon and armor as the leader.";
        if (act == "beast_enlist") return "A tame adult yak joins or leaves the squad. Needs battle yaks on.";
        if (act == "pack_beast") return packHint(game, QString::fromStdString(rowKey).split(':').value(1).toUInt());
        if (act == "squad_delete") return "Deletes the squad. Its members stay in the colony.";
        if (act == "squad_new") return "Adds an empty squad.";
        if (act == "draw_defend" || act == "draw_patrol") {
            const auto* to = game->mil()->squad(squad);
            return QString(act == "draw_defend" ? "Click two corners on the map for a position to hold." : "Click two corners on the map for an area to patrol.") + (to ? " " + to->name + " is sent there." : QString()) + needs;
        }
        if (act == "combat_practice") return "Five goblins attack from the edge of the map. They are real, so be ready.";
        if (act == "place_turn") return "Where the front row stands.";
        if (act == "place_remove") return "Squads sent there are off duty again.";
        auto* gnome = settlerOf(game, rowKey);
        if (!gnome) return {};
        const auto name = gnome->name();
        if (act == "lead") return QString("%1: weakest body part at %2 %.%3 Click to make him the leader.").arg(name).arg(health(gnome)).arg(gnome->isUnconscious() ? " Unconscious." : "");
        if (act == "move") return "Click to move " + name + " to the next squad.";
        if (act == "role") return "What " + name + " is there for. A role brings its own row and rules." + needs;
        if (act == "row") return "The front row fights up close, the back row stays behind it." + needs;
        if (act == "sidearm") return QString("Drawn when an enemy gets close. Armor and sidearm weigh %1, %2 can carry %3. A dagger is always light enough.").arg(Gear::weight(Gear::kitOf(game, gnome))).arg(gnome->name()).arg(gnome->attribute("Str"));
        if (act == "weapon") return "Hammers go through armor and make enemies stagger. Blades cut deeper and make bare ones bleed. " + Gear::status(game, gnome);
        if (act == "armor") return Gear::status(game, gnome);
        if (act == "missile") return name + (knows(gnome, false) ? " casts" : " does not cast") + " Magic Missile." + (GameState::magicMissile ? "" : " Turn Missile on above first.");
        if (act == "heal") return name + (knows(gnome, true) ? " heals" : " does not heal") + " the squad with magic." + (GameState::healingMagic ? "" : " Turn Healing on above first.");
        if (act == "yak") return "Whether the squad's yak guards " + name + "." + (GameState::beastGuard ? "" : " Turn Guarding on above first.");
        if (act == "rules") return "Shows the rules " + name + " fights by. The first one that fits is used." + needs;
        if (act == "rule_reset") return "Back to the rules that come with the role.";
        if (act == "rule_up") return "Moves this rule up. Rules higher up go first.";
        return "Click for the next choice, right-click for the previous one.";
    }

    // step is 1 or -1. Renaming, drawing and closing are up to the window.
    QString act(Game* game, const std::string& rowKey, const std::string& actName, int step) {
        const auto act = QString::fromStdString(actName);
        const auto part = QString::fromStdString(rowKey).split(':');
        const auto id = part.value(1).toUInt();
        if (act != "squad_delete") deleting = 0;
        if (act == "practice_who") {
            GameState::spareTraining = (GameState::spareTraining + (step < 0 ? 2 : 1)) % 3;
            return GameState::spareTraining == GameState::NOBODY ? "Nobody practises in free time." : GameState::spareTraining == GameState::SQUADS ? "Squad members practise when they have nothing to do." : "Everyone practises when there is nothing to do.";
        }
        if (act == "bell_keeper") return keeper(game, step);
        if (act.startsWith("bell_")) return BellControls::act(game, act, 0, Position());
        if (act == "gear_make") return Gear::act(game, 0, act);
        if (act == "squad_new") { squad = game->mil()->addSquad(); return "New squad. Click the squad beside a settler to add him."; }
        if (part.value(0) == "place") {
            const auto* place = game->mil()->place(id);
            if (!place) return {};
            const auto name = place->name();
            if (act == "place_remove") { game->mil()->removePlace(id); return name + " removed."; }
            for (int i = 0; i < (step > 0 ? 1 : 3); ++i) game->mil()->turnPlace(id);
            return name + " now faces " + CombatControls::facing(*game->mil()->place(id)) + ".";
        }
        if (part.value(0) == "squad") return squadAction(game, id, act, step);
        if (auto* gnome = settlerOf(game, rowKey)) return memberAction(game, gnome, act, part.value(2).toInt(), step);
        return CombatControls::act(game, 0, act);
    }

    // The value before or after now in a list that starts over.
    template<class T> static T turned(const QList<T>& list, const T& now, int step) {
        const int size = int(list.size()), at = int(list.indexOf(now));
        return at < 0 ? list.first() : list.at((at + step + size) % size);
    }

    static QString pack(Game* game, unsigned int squad) {
        const auto* beast = game->cm()->animal(game->packs()->beastOf(squad));
        return beast ? "Pack " + beast->species().toLower() : QString(game->packs()->cartOf(squad) ? "Hand cart" : "No pack");
    }
    static QString packHint(Game* game, unsigned int squad) {
        const auto* packs = game->packs();
        const auto cart = packs->cartOf(squad);
        if (!packs->beastOf(squad) && !cart) return "A tame yak, llama or cow that carries bolts, bandages, food and drink for the squad and never fights. Or a hand cart that a member pulls.";
        const auto* puller = cart ? game->gm()->gnome(packs->duty(cart)->puller) : nullptr;
        const QString who = !cart ? QString(" It fills up from the stores in quiet times.") : puller ? " " + puller->name() + " is pulling it." : GameState::squadRules ? QString(" Nobody is pulling it right now.") : QString(" Turn Squad rules on, or nobody pulls it.");
        return QString("Carries %1 bolts, %2 bandages, %3 meals and %4 drinks.").arg(packs->carried(squad, Packs::BOLTS))
            .arg(packs->carried(squad, Packs::BANDAGES)).arg(packs->carried(squad, Packs::FOOD)).arg(packs->carried(squad, Packs::DRINK)) + who;
    }

private:
    // None, then one kind after the other.
    static QString nextPack(Game* game, unsigned int squad, int step) {
        auto* packs = game->packs();
        const auto* now = game->cm()->animal(packs->beastOf(squad));
        QStringList kinds{""};
        for (const auto* kind : {"Yak", "Llama", "Cow"}) {
            bool some = now && now->species() == kind;
            for (auto* animal : game->cm()->animals()) some |= animal->species() == kind && free(game, animal->id());
            if (some) kinds << kind;
        }
        const auto cart = packs->cartOf(squad);
        const auto* mil = game->mil()->squad(squad);
        if (cart || game->inv()->itemCount("Cart", "any")) kinds << "Cart";
        if (kinds.size() == 1) return "There is no free cart and no free tame grown yak, llama or cow.";
        if (mil->gnomes.isEmpty()) return "Put someone in this squad first.";
        const auto kind = turned(QList<QString>(kinds), now ? now->species() : cart ? QString("Cart") : QString(), step);
        if (now) packs->release(now->id());
        if (cart) packs->release(cart);
        if (kind.isEmpty()) return cart ? "The cart is free for hauling again." : "The pack beast returned to the livestock.";
        if (kind == "Cart") return packs->takeCart(squad) ? QString("A cart carries supplies for %1. %2").arg(mil->name, GameState::squadRules ? "A member with the pull rule pulls it, or the last one in line." : "Turn Squad rules on, or nobody pulls it.") : QString("No free cart can be reached.");
        const auto* leader = mil->gnomes.isEmpty() ? nullptr : game->gm()->gnome(mil->gnomes.first());
        Animal* best = nullptr;
        const auto worth = [&](Animal* a) { return (packs->has(a->id()) ? 100000 : 0) + (leader ? int(a->getPos().distSquare(leader->getPos())) : 0); };
        for (auto* animal : game->cm()->animals())
            if (animal->species() == kind && free(game, animal->id()) && (!best || worth(animal) < worth(best))) best = animal;
        if (!best) return "There is no free " + kind.toLower() + ".";
        if (packs->has(best->id())) packs->release(best->id()); // it pulled carts until now
        return packs->take(best->id(), squad) ? "A " + kind.toLower() + " carries supplies for " + mil->name + "." : QString("That animal is busy.");
    }
    static bool free(Game* game, unsigned int animal) {
        const auto* duty = game->packs()->duty(animal);
        return duty ? !duty->squadID : game->packs()->canTake(animal);
    }
    static Gnome* settlerOf(Game* game, const std::string& rowKey) {
        const auto part = QString::fromStdString(rowKey).split(':');
        return part.value(0) == "settler" || part.value(0) == "rule" ? game->gm()->gnome(part.value(1).toUInt()) : nullptr;
    }
    static bool knows(Gnome* gnome, bool healing) {
        const auto* state = gnome->combatState();
        return state && (healing ? state->healer : state->missile);
    }

    void member(Game* game, Gnome* gnome, const Squad* squad, std::vector<Row>& out) const {
        using G = SquadRows;
        const auto id = gnome->id();
        const auto kit = Gear::kitOf(game, gnome);
        const bool short_ = !Gear::missing(game, gnome).isEmpty();
        const bool leads = squad && game->tactics()->leader(*squad) == id;
        const auto post = squad ? game->tactics()->post(*squad, id) : SquadPost();
        const auto blank = [](int width) { return cell("", "", width, G::Label); };
        Row row{key("settler", id), G::Body, "member", {}};
        auto name = gnome->name() + (leads ? " (leads)" : "");
        const bool hurt = gnome->isUnconscious() || health(gnome) < 50;
        row.cells.push_back(squad ? cell("lead", name, 140, hurt ? G::Warn : leads ? G::On : G::Button) : cell("", name, 140, G::Label));
        row.cells.push_back(cell("move", squad ? squad->name : QString("No squad"), 100, squad ? G::Button : G::Off));
        row.cells.push_back(squad ? cell("role", SquadPost::roleName(post.role), 105) : blank(105));
        row.cells.push_back(squad ? cell("row", post.back ? "Back" : "Front", 60) : blank(60));
        row.cells.push_back(cell("weapon", weapon(kit.weapon), 100, kit.weapon == "None" ? G::Off : short_ && Gear::missing(game, gnome).contains(kit.weapon) ? G::Warn : G::On));
        const bool bow = kit.weapon == "Crossbow";
        row.cells.push_back(bow ? cell("sidearm", kit.sidearm == "None" ? QString("No sidearm") : weapon(kit.sidearm), 100, kit.sidearm == "None" ? G::Off : gnome->sidearm() ? G::On : G::Warn) : blank(100));
        row.cells.push_back(cell("armor", armor(kit.armor), 100, kit.armor == "None" ? G::Off : short_ ? G::Warn : G::On));
        row.cells.push_back(squad ? cell("missile", "Missile", 70, knows(gnome, false) ? G::On : G::Off) : blank(70));
        row.cells.push_back(squad ? cell("heal", "Heals", 60, knows(gnome, true) ? G::On : G::Off) : blank(60));
        const auto* beast = squad ? CombatControls::beastOf(game, id) : nullptr;
        row.cells.push_back(beast ? cell("yak", "Yak", 50, beast->combatState()->guardedID == id ? G::On : G::Off) : blank(50));
        row.cells.push_back(squad ? cell("rules", open == id ? "Hide" : "Rules", 60, open == id ? G::On : G::Button) : blank(60));
        out.push_back(row);
        if (!squad || open != id) return;
        const auto rules = post.list();
        for (int i = 0; i < rules.size(); ++i) {
            const auto& rule = rules[i];
            // "if A: B" is one sentence in the engine. Both halves can be changed.
            const auto words = rule.text();
            const int split = int(words.indexOf(QRegularExpression("[:,] ")));
            const bool number = rule.condition == SquadRule::NO_ENEMY_NEAR || rule.condition == SquadRule::LOW_SUPPLIES || rule.condition == SquadRule::ALLY_BELOW || rule.condition == SquadRule::BELOW;
            out.push_back({key("rule", id, i), G::Body, "rule", {
                cell("", QString::number(i + 1) + ".", 40, G::Label), cell("rule_if", split < 0 ? QString("Always") : words.left(split), 330),
                cell("rule_then", split < 0 ? words : words.mid(split + 2), 250), number ? cell("rule_number", "Number", 80) : blank(80),
                cell("rule_toggle", rule.enabled ? "Used" : "Off", 70, rule.enabled ? G::On : G::Off), i ? cell("rule_up", "Up", 60) : blank(60), cell("rule_remove", "Remove", 100)}});
        }
        out.push_back({key("rule", id, qMax(0, int(rules.size()) - 1)) + ":end", G::Body, "rule", {blank(40), cell("rule_add", "Add a rule", 200), cell("rule_reset", "Rules of the role", 200)}});
    }

    static QString keeper(Game* game, int step) {
        auto* bell = game->bell();
        QList<QPair<unsigned int, unsigned int>> all{{0, 0}};
        for (const auto& squad : game->mil()->squads()) all.append({0, squad.id});
        for (auto* gnome : game->gm()->gnomes()) if (!gnome->isDead()) all.append({gnome->id(), 0});
        const auto next = turned(all, {bell->keeper(), bell->keeperSquad()}, step);
        bell->setKeeper(next.first, next.second);
        const auto who = BellControls::keeper(game);
        return who == "anyone" ? QString("Whoever is nearest rings the bell.") : who + " rings the bell. If nobody there can, someone else does.";
    }

    QString squadAction(Game* game, unsigned int id, const QString& act, int step) {
        auto* mil = game->mil();
        const auto* it = mil->squad(id);
        if (!it) return {};
        squad = id;
        const auto name = it->name;
        if (act == "squad_delete") {
            if (deleting != id) { deleting = id; return "Click again to delete " + name + "."; }
            deleting = 0;
            mil->removeSquad(id);
            squad = 0;
            return name + " is gone.";
        }
        if (act == "duty_set" || act == "duty_alert") {
            const bool alert = act == "duty_alert";
            QList<SquadDuty> all{{}, {SquadDuty::TRAIN, 0}};
            for (const bool patrol : {false, true}) for (const auto& place : mil->places())
                if (place.patrol == patrol) all.append({patrol ? SquadDuty::PATROL : SquadDuty::DEFEND, place.id});
            if (!alert) mil->setDuty(id, turned(all, it->duty, step), false);
            else {
                // One more choice in front: the same as every day.
                const int size = int(all.size()) + 1, now = it->ownAlert ? int(all.indexOf(it->alert)) + 1 : 0, next = (now + step + size) % size;
                if (next) mil->setDuty(id, all.at(next - 1), true); else mil->clearAlert(id);
            }
            return name + (alert ? " when raiders come: " + (it->ownAlert ? CombatControls::dutyName(game, it->alert) : QString("as usual")) : ": " + CombatControls::dutyName(game, it->duty)) + "." +
                (GameState::squadRules ? "" : " Turn squad rules on to use it.");
        }
        if (act == "pack_beast") return nextPack(game, id, step);
        if (act == "combat_retreat") {
            mil->setRetreats(id, !it->retreats);
            return it->retreats ? "The squad retreats once more than half are down." : "The squad stands its ground.";
        }
        if (act == "squad_raiders") {
            const bool now = !CombatControls::attacksRaiders(it);
            mil->onSetAttitude(id, "Goblin", now ? MilAttitude::ATTACK : MilAttitude::DEFEND);
            return now ? "The squad attacks raiders it can see." : "The squad only defends itself.";
        }
        if (it->gnomes.isEmpty()) return "Put someone in this squad first.";
        const auto leader = game->tactics()->leader(*it) ? game->tactics()->leader(*it) : it->gnomes.first();
        if (act == "gear_same") return Gear::act(game, leader, "gear_squad");
        return CombatControls::act(game, leader, act);
    }

    QString memberAction(Game* game, Gnome* gnome, const QString& act, int line, int step) {
        auto* mil = game->mil();
        const auto id = gnome->id();
        const auto* mine = mil->getSquadForGnome(id);
        if (mine) squad = mine->id;
        const auto repeat = [&](const char* name, int steps) { QString out; for (int i = 0; i < steps; ++i) out = CombatControls::act(game, id, name); return out; };
        if (act == "move") {
            QList<unsigned int> all{0};
            for (const auto& one : mil->squads()) all << one.id;
            if (all.size() == 1) return "Add a squad first, with the button below.";
            const auto to = turned(all, mine ? mine->id : 0u, step);
            mil->assignGnome(id, to);
            if (to) squad = to;
            return gnome->name() + (to ? " is now in " + mil->squad(to)->name + "." : QString(" is in no squad."));
        }
        if (act == "sidearm") {
            auto kit = Gear::kitOf(game, gnome);
            // What is too heavy for him is passed over.
            do kit.sidearm = turned(QList<QString>(Gear::sidearms()), kit.sidearm, step); while (Gear::tooHeavy(gnome, kit));
            Gear::give(game, gnome, kit);
            return Gear::status(game, gnome);
        }
        if (act == "weapon" || act == "armor") {
            auto kit = Gear::kitOf(game, gnome);
            if (act == "weapon") kit.weapon = turned(QList<QString>(Gear::weapons()), kit.weapon, step);
            else kit.armor = turned(QList<QString>(Gear::armors()), kit.armor, step);
            const bool lighter = Gear::tooHeavy(gnome, kit);
            Gear::give(game, gnome, kit);
            return (lighter ? QString("That armor and sidearm are too heavy together, so the dagger comes along instead. ") : QString()) + Gear::status(game, gnome);
        }
        if (act == "lead") return repeat("combat_lead", 1);
        if (act == "role") return repeat("combat_role", step > 0 ? 1 : int(SquadRole::COUNT) - 1);
        if (act == "row") return repeat("combat_row", 1);
        if (act == "missile") return repeat("teach_missile", 1);
        if (act == "heal") return repeat("teach_healing", 1);
        if (act == "yak") return repeat("beast_guard", 1);
        if (act == "rules") { open = open == id ? 0 : id; return {}; }
        if (!act.startsWith("rule_")) return {};
        CombatControls::line = line;
        // Going back is going forward all the way round.
        if (act == "rule_if") return repeat("rule_if", step > 0 ? 1 : int(SquadRule::CONDITIONS) + 3 * 2 - 1);
        if (act == "rule_then") return repeat("rule_then", step > 0 ? 1 : int(SquadRule::ACTIONS) - 1);
        if (act == "rule_number") return repeat(step > 0 ? "rule_more" : "rule_less", 1);
        return repeat(act.toUtf8().constData(), 1);
    }
};
