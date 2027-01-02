#include "life_board.h"
#include "kingdom_board.h"
#include "../../src/game/caravans.h"
#include "../../src/game/diplomacy.h"
#include "../../src/game/legends.h"
#include "../../src/game/overworld.h"
#include "../../src/game/trade.h"
#include "../../src/game/overworld.h"
#include <QCryptographicHash>
// Shared combat: request rules, Magic Missile, healing, battle yak, Guard, save and a full raid.
#include <QPointer>
#include "../../src/base/config.h"
#include "../../src/base/selection.h"
#include "../../src/game/stockpilemanager.h"
#include "../../src/game/stockpile.h"
#include "../../src/game/farm.h"
#include "../../src/game/farmingmanager.h"
#include "../../src/game/plant.h"
#include "../../src/game/world.h"
#include "../../src/game/job.h"
#include "../../src/game/jobmanager.h"
#include "../../src/game/workshop.h"
#include "../../src/game/workshopmanager.h"
#include "../../src/base/db.h"
#include "../../src/base/global.h"
#include "../../src/base/gamestate.h"
#include "../../src/base/io.h"
#include "../../src/base/io_data_root.h"
#include "../../src/base/util.h"
#include "../../src/game/game.h"
#include "../../src/game/gamemanager.h"
#include "../../src/game/anatomy.h"
#include "../../src/game/gnome.h"
#include "../../src/game/gnomemanager.h"
#include "../../src/game/inventory.h"
#include "../../src/game/newgamesettings.h"
#include "../../src/gui/eventconnector.h"
#include "../../src/gui/strings.h"

#include "combat_controls.h"
#include "gear.h"
#include "bell_controls.h"
#include "squad_board.h"

#include <QApplication>
#include <QDir>
#include <QEvent>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QTimer>
#include "../../src/base/logger.h"
#include "../../src/game/creaturemanager.h"
#include "../../src/game/militarymanager.h"
#include "../../src/game/animal.h"
#include "../../src/game/combat.h"
#include "../../src/game/medicine.h"
#include "../../src/game/squadtactics.h"
#include "../../src/game/eventmanager.h"
#include "../../src/game/monster.h"
#include "../../src/game/neighbormanager.h"
#include "../../src/game/pasture.h"
#include <QElapsedTimer>
#include <QHashSeed>
#include <QJsonDocument>
#include <QQueue>
#include <algorithm>
#include <array>
#include <cmath>
#include <ctime>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>

#ifndef KNOMIRA_ISOLATED_TEST_DATA_ROOT
#error Squad raid test requires the isolated data root
#endif

static void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

static void advance(GameManager& manager, int ticks) {
    auto* game = manager.game();
    manager.setPaused(false);
    for (auto* timer : game->findChildren<QTimer*>(QString(), Qt::FindDirectChildrenOnly)) timer->stop();
    for (int i = 0; i < ticks; ++i) {
        game->loop();
        if (i % 64 == 63) QCoreApplication::sendPostedEvents(nullptr, QEvent::MetaCall);
    }
    manager.setPaused(true);
}

static Game* fresh(GameManager& manager, EventConnector* connector, int seed) {
    if (manager.game()) connector->onEndGame();
    Global::repeatableRandom = true;
    std::srand(120531);
    connector->onStartNewGame();
    auto* game = manager.game();
    require(game && game->gm()->gnomes().size() == 4, "Could not start test colony");
    std::srand(seed);
    return game;
}

// A clear straight row on one level, wide enough that nobody can block it.
static Position arena(Game* game, int length) {
    const auto home = game->gm()->gnomes().first()->getPos();
    for (int r = 0; r < 24; ++r) for (int dy = -r; dy <= r; ++dy) for (int dx = -r; dx <= r; ++dx) {
        const Position at(home.x + dx, home.y + dy, home.z);
        if (at.x < 2 || at.y < 3 || at.x + length > Global::dimX - 3 || at.y > Global::dimY - 4) continue;
        bool clear = true;
        for (int x = 0; clear && x <= length; ++x) for (int y = -2; clear && y <= 2; ++y)
            clear = game->w()->isWalkableGnome(Position(at.x + x, at.y + y, at.z));
        if (clear) return at;
    }
    throw std::runtime_error("No clear ground for the test");
}

static QVariantMap saved(Creature* c) {
    QVariantMap out;
    if (auto* animal = dynamic_cast<Animal*>(c)) animal->serialize(out);
    else if (auto* gnome = dynamic_cast<Gnome*>(c)) gnome->serialize(out);
    else if (auto* monster = dynamic_cast<Monster*>(c)) monster->serialize(out);
    return out;
}

static int health(Creature* c) {
    int total = 0;
    for (const auto& part : saved(c).value("Anatomy").toMap().value("Parts").toList()) total += part.toMap().value("HP").toInt();
    return total;
}

static AttackRequest swing(Creature* from, Creature* at, int skill = 20, int damage = 1) {
    AttackRequest request;
    request.attackerID = from->id();
    request.targetID = at->id();
    request.skill = skill;
    request.damage = damage;
    request.interval = 10;
    return request;
}

// Lets one unit process cooldowns where it stands.
static void settle(Game* game, Creature* c, Position at, int ticks) {
    GameState::tick += ticks;
    c->onTick(GameState::tick, false, false, false, false);
    c->forceMove(at);
    (void)game;
}

static void rules(GameManager& manager, EventConnector* connector) {
    auto* game = fresh(manager, connector, 1);
    auto* combat = game->combat();
    const auto at = arena(game, 14);
    auto* gnome = game->gm()->gnomes()[0];
    auto* other = game->gm()->gnomes()[1];
    gnome->forceMove(at);
    const auto spawn = [&](Position where) {
        auto* m = game->cm()->monster(game->cm()->addCreature(CreatureType::MONSTER, "Goblin", where, Gender::MALE, true, false, 1));
        m->setSkillLevel("Dodge", 0);
        return m;
    };
    auto* goblin = spawn(at.eastOf());
    using S = AttackStatus;

    // Weapon rules. A rejected attack changes nothing.
    const int full = health(goblin);
    require(combat->request(swing(gnome, gnome)).status == S::NOT_HOSTILE, "Attacked itself");
    require(combat->request(swing(gnome, other)).status == S::NOT_HOSTILE, "Attacked a friend");
    require(combat->request(swing(goblin, spawn(at.southOf()))).status == S::NOT_HOSTILE, "Raiders fought each other");
    AttackRequest nobody = swing(gnome, goblin);
    nobody.targetID = 4000000000u;
    require(combat->request(nobody).status == S::NO_TARGET, "Attacked nobody");
    goblin->forceMove(Position(at.x + 2, at.y, at.z));
    require(combat->request(swing(gnome, goblin)).status == S::OUT_OF_RANGE, "Weapon reached two tiles");
    goblin->forceMove(at.eastOf());
    require(health(goblin) == full, "A rejected attack hurt the target");
    const auto hit = combat->request(swing(gnome, goblin, 500, 3));
    require(hit.committed() && hit.hit && hit.damage == 3 && hit.targetID == goblin->id() && health(goblin) == full - 3 &&
            hit.readyTick == GameState::tick + 10, "A hit was not reported or applied once");
    require(combat->request(swing(gnome, goblin)).status == S::NOT_READY, "Swung again during the cooldown");
    settle(game, gnome, at, 10);
    AttackResult kill;
    for (int i = 0; i < 400 && !kill.killed; ++i) {
        settle(game, gnome, at, 10);
        kill = combat->request(swing(gnome, goblin, 500, 40));
        require(kill.committed(), "A legal attack was refused");
    }
    require(kill.killed, "The target never died");
    settle(game, gnome, at, 10);
    require(combat->request(swing(gnome, goblin)).status == S::NO_TARGET, "Hit a target killed this tick");
    require(combat->request(swing(goblin, gnome)).status == S::INVALID_ATTACKER, "A dead unit attacked");

    // Magic Missile.
    auto* mark = spawn(Position(at.x + 10, at.y, at.z));
    require(!combat->grantMissile(gnome->id()) && !combat->tryCast(*gnome, *mark), "Missile worked while switched off");
    GameState::magicMissile = true;
    require(!combat->tryCast(*gnome, *mark) && !gnome->combatState(), "An ordinary settler can cast");
    require(combat->grantMissile(gnome->id()), "Could not configure a caster");
    AttackRequest cast = swing(gnome, mark, 10, Combat::MissileDamage);
    cast.slot = AttackSlot::SPELL;
    const auto* state = gnome->combatState();
    const auto untouched = [&] { return state->mana.value == 100 && state->stamina.value == 100; };
    mark->forceMove(Position(at.x + 11, at.y, at.z));
    require(combat->request(cast).status == S::OUT_OF_RANGE && untouched(), "Missile flew 11 tiles or was charged");
    mark->forceMove(Position(at.x + 6, at.y, at.z));
    const auto block = game->inv()->createItem(at, "Block", "Granite");
    require(game->w()->construct("BlockWall", Position(at.x + 3, at.y, at.z), 0, {block}, at), "Could not build a wall");
    require(combat->request(cast).status == S::NO_SIGHT && untouched(), "Missile went through a wall or was charged");
    require(game->w()->deconstruct(Position(at.x + 3, at.y, at.z), at, true), "Could not remove the wall");
    mark->forceMove(Position(at.x + 10, at.y, at.z));
    require(combat->request(cast).committed() && state->mana.value == 95 && state->stamina.value == 100 - qMax(3, 8 - state->endurance / 5),
            "A cast did not cost 5 mana and one stamina charge");
    require(combat->request(cast).status == S::NOT_READY && state->mana.value == 95, "Cast during the cooldown");

    // A dodged cast is paid once. Damage ignores three points of armor.
    mark->setSkillLevel("Dodge", 6000000);
    bool missed = false;
    for (int i = 0; i < 400 && !missed; ++i) {
        settle(game, gnome, at, 300);
        const int before = qMin(100, state->mana.value + 6);
        const auto result = combat->request(cast);
        if (!result.committed()) { mark = spawn(Position(at.x + 10, at.y, at.z)); mark->setSkillLevel("Dodge", 6000000); cast.targetID = mark->id(); continue; }
        missed = !result.hit;
        require(!missed || (state->mana.value == before - 5 && result.damage == 0), "A miss was not paid exactly once");
    }
    require(missed, "Never saw a miss");
    Equipment plate;
    plate.chest.itemID = 1;
    plate.chest.item = "PlateChest";
    const int armor = int(plate.getDamageReduction(CP_TORSO));
    Anatomy body, pierced;
    body.init("Humanoid", false);
    pierced.init("Humanoid", false);
    const int normal = body.damage(&plate, DT_BLUNT, AH_MIDDLE, AS_FRONT, 8).damage;
    const int through = pierced.damage(&plate, DT_BLUNT, AH_MIDDLE, AS_FRONT, 8, 3).damage;
    require(armor > 0 && normal == qMax(0, 8 - armor) && through == qMin(8, qMax(0, 8 - qMax(0, armor - 3))), "Missile did not ignore 3 armor");

    // Cast rate from the design notes: 24, 29 and 34 casts in 1200 ticks.
    int counts[3] = {}, twentieth = 0;
    for (int run = 0; run < 3; ++run) {
        auto* caster = game->gm()->gnomes()[1 + run];
        caster->forceMove(at);
        require(combat->grantMissile(caster->id(), run * 50), "Could not configure a caster");
        auto* target = spawn(Position(at.x + 10, at.y, at.z));
        const quint64 start = GameState::tick, asked = combat->stats.requests;
        for (int t = 0; t < 1200; ++t) {
            caster->onTick(GameState::tick, false, false, false, false);
            caster->forceMove(at);
            if (saved(target).value("Anatomy").toMap().value("Status").toUInt() & AS_DEAD) target = spawn(Position(at.x + 10, at.y, at.z));
            if (combat->tryCast(*caster, *target) && ++counts[run] == 20 && !run) twentieth = int(GameState::tick - start);
            ++GameState::tick;
        }
        // Every request was a cast: nothing is retried while mana recovers.
        require(int(combat->stats.requests - asked) == counts[run], "A caster kept asking while it could not cast");
        caster->forceMove(at.westOf());
    }
    std::printf("Casts in 1200 ticks at Mana Control 0, 50, 100: %d %d %d, twentieth after %d\n", counts[0], counts[1], counts[2], twentieth);
    require(counts[0] == 24 && counts[1] == 29 && counts[2] == 34 && twentieth == 190, "Mana recovery does not match the design");
    const int left = state->mana.value;
    require(combat->revokeMissile(gnome->id()) && !combat->canCast(*gnome), "Could not take the spell away");
    require(combat->grantMissile(gnome->id()) && state->mana.value == left, "Learning again refilled the mana");
}

static void healing(GameManager& manager, EventConnector* connector) {
    auto* game = fresh(manager, connector, 2);
    auto* combat = game->combat();
    const auto at = arena(game, 14);
    auto* healer = game->gm()->gnomes()[0];
    auto* hurt = game->gm()->gnomes()[1];
    healer->forceMove(at);
    hurt->forceMove(Position(at.x + 5, at.y, at.z));
    using S = AttackStatus;
    using H = Combat::HealSpell;
    require(!combat->grantHealing(healer->id()) && combat->heal(healer->id(), hurt->id(), H::HEAL) == S::DISABLED, "Healing worked while switched off");
    GameState::healingMagic = true;
    require(combat->grantHealing(healer->id()), "Could not configure a healer");
    const auto* state = healer->combatState();
    require(combat->heal(healer->id(), hurt->id(), H::HEAL) == S::NO_TARGET && state->mana.value == 100, "Healed or charged for a healthy settler");
    const int full = health(hurt);
    // Slashes open bleeding wounds.
    while (health(hurt) > full - 40) hurt->attack(DT_SLASH, AH_MIDDLE, 500, 8, hurt->getPos().eastOf(), 0);
    const auto bleeding = [&] { return saved(hurt).value("Anatomy").toMap().value("Bleeding").toFloat() > 0; };
    require(bleeding(), "The test wound does not bleed");
    int before = health(hurt);
    require(combat->heal(healer->id(), hurt->id(), H::HEAL) == S::COMMITTED && !bleeding() && health(hurt) == before + 15 &&
            state->mana.value == 90 && state->stamina.value < 100, "Heal did not stop bleeding and restore 15 HP for 10 mana");
    require(combat->heal(healer->id(), hurt->id(), H::HEAL) == S::NOT_READY && state->mana.value == 90, "Healed during the cooldown");
    hurt->forceMove(Position(at.x + 11, at.y, at.z));
    settle(game, healer, at, 10);
    require(combat->heal(healer->id(), hurt->id(), H::HEAL) == S::OUT_OF_RANGE, "Heal reached 11 tiles");
    hurt->forceMove(Position(at.x + 5, at.y, at.z));

    // Regeneration restores 1 HP every 10 ticks for 200 ticks. Casting it twice does not double it.
    before = health(hurt);
    require(combat->heal(healer->id(), hurt->id(), H::REGENERATION) == S::COMMITTED, "Regeneration was refused");
    settle(game, healer, at, 10);
    require(combat->heal(healer->id(), hurt->id(), H::REGENERATION) == S::COMMITTED, "Regeneration could not be refreshed");
    int gained = 0;
    for (int t = 0; t < 400; ++t) {
        ++GameState::tick;
        hurt->onTick(GameState::tick, false, false, false, false);
        if (t == 99) gained = health(hurt) - before;
    }
    std::printf("Regeneration: %d HP after 100 ticks, %d in all\n", gained, health(hurt) - before);
    require(gained >= 9 && gained <= 11 && health(hurt) - before >= 15 && health(hurt) - before <= 21, "Regeneration rate is wrong");

    // Neither spell revives the dead.
    while (!(saved(hurt).value("Anatomy").toMap().value("Status").toUInt() & AS_DEAD)) hurt->attack(DT_BLUNT, AH_HIGH, 500, 30, hurt->getPos().eastOf(), 0);
    settle(game, healer, at, 20);
    require(combat->heal(healer->id(), hurt->id(), H::HEAL) == S::NO_TARGET, "Healed the dead");

    // Left alone, a healer looks after its squad.
    auto* mate = game->gm()->gnomes()[2];
    require(game->mil()->moveGnomeDown(healer->id()) && game->mil()->moveGnomeDown(mate->id()), "Could not form a squad");
    mate->forceMove(at.eastOf());
    mate->attack(DT_SLASH, AH_MIDDLE, 500, 12, mate->getPos().eastOf(), 0);
    const int wounded = health(mate);
    advance(manager, 60);
    require(health(mate) > wounded, "The healer ignored a wounded squad mate");
}

static void yakAndGuard(GameManager& manager, EventConnector* connector) {
    auto* game = fresh(manager, connector, 3);
    auto* combat = game->combat();
    const auto at = arena(game, 14);
    auto* ally = game->gm()->gnomes()[0];
    auto* second = game->gm()->gnomes()[1];
    ally->forceMove(at);
    second->forceMove(at.southOf());
    const auto squad = game->mil()->squads().first().id;
    require(game->mil()->moveGnomeDown(ally->id()) && game->mil()->moveGnomeDown(second->id()), "Could not form a squad");
    const auto yak = [&](Position where, bool adult, bool tame) {
        return game->cm()->animal(game->cm()->addCreature(CreatureType::ANIMAL, "Yak", where, Gender::MALE, adult, tame, 1));
    };
    auto* beast = yak(at.eastOf(), true, true);
    auto* calf = yak(at.westOf(), false, true);
    auto* wild = yak(at.westOf(), true, false);
    auto* spare = yak(at.westOf(), true, true);
    require(!combat->enlist(beast->id(), squad), "Enlisted a yak while switched off");
    GameState::battleBeasts = true;
    require(!combat->enlist(calf->id(), squad) && !combat->enlist(wild->id(), squad) && !combat->enlist(beast->id(), 1), "Enlisted an unfit yak");
    require(combat->enlist(beast->id(), squad) && !combat->enlist(beast->id(), squad) && combat->beasts(squad) == QList<unsigned int>{beast->id()} &&
            !game->mil()->squads().first().gnomes.contains(beast->id()) && !spare->isBattleBeast(), "Wrong battle roster");

    // Training changes accuracy and speed, never strength.
    require(beast->battleSkill() == 1 && beast->battleInterval() == 15, "Wrong untrained yak");
    beast->trainForBattle(50500);
    require(beast->battleSkill() == 5 && beast->battleInterval() == 10 && beast->combatState()->beastRank() == 100, "Wrong trained yak");

    // Squads told to attack every neighbour leave their own beast alone.
    for (const auto& type : game->cm()->types()) game->mil()->onSetAttitude(squad, type, type == "Yak" ? MilAttitude::HUNT : MilAttitude::FLEE);
    game->cm()->removeCreature(calf->id()); game->cm()->removeCreature(wild->id()); game->cm()->removeCreature(spare->id());
    const int unhurt = health(beast);
    advance(manager, 200);
    require(health(beast) == unhurt && !ally->attackTarget() && !second->attackTarget(), "The squad hunts its own yak");
    for (const auto& type : game->cm()->types()) game->mil()->onSetAttitude(squad, type, MilAttitude::FLEE);

    // A wild yak stands in for the attacker, because a goblin would add blows of its own.
    auto* goblin = yak(Position(at.x + 1, at.y + 1, at.z), true, false);
    const auto place = [&] {
        ally->forceMove(at);
        beast->forceMove(at.eastOf());
        goblin->forceMove(Position(at.x + 1, at.y + 1, at.z));
    };
    const auto blow = [&](int wait) {
        settle(game, goblin, goblin->getPos(), wait);
        place();
        return combat->request(swing(goblin, ally, 500, 2));
    };
    require(!combat->guard(beast->id(), ally->id()) && blow(20).targetID == ally->id(), "Guard worked while switched off");
    GameState::beastGuard = true;
    require(combat->guard(beast->id(), ally->id()), "Guard order was refused");
    const int allyHealth = health(ally), beastHealth = health(beast);
    auto result = blow(20);
    const quint64 first = GameState::tick;
    require(result.committed() && result.guarded && result.targetID == beast->id() && health(ally) == allyHealth && health(beast) == beastHealth - 2,
            "The yak did not take the blow");
    bool allyKnows = false;
    for (const auto& entry : ally->aggroList()) allyKnows |= entry.id == goblin->id();
    require(allyKnows, "The guarded ally did not notice the attacker");
    require(saved(beast).value("biteCooldown").toInt() >= 10, "Guarding did not delay the yak's next attack");
    while (GameState::tick + 10 < first + 60) require(!blow(10).guarded, "Guarded twice within 60 ticks");
    require(blow(int(first + 60 - GameState::tick)).guarded, "Guard did not recover after 60 ticks");

    // Not beside its ally, out of the attacker's reach, or facing a spell: no interception.
    settle(game, goblin, goblin->getPos(), 80);
    place();
    beast->forceMove(Position(at.x + 3, at.y, at.z));
    require(!combat->request(swing(goblin, ally, 500, 1)).guarded, "Guarded from afar");
    settle(game, goblin, goblin->getPos(), 80);
    place();
    beast->forceMove(at.westOf());
    require(!combat->request(swing(goblin, ally, 500, 1)).guarded, "Guarded from behind the ally");
    GameState::magicMissile = true;
    auto* shaman = game->cm()->monster(game->cm()->addCreature(CreatureType::MONSTER, "Goblin", Position(at.x + 1, at.y + 1, at.z), Gender::MALE, true, false, 1));
    require(!combat->grantMissile(goblin->id()) && combat->grantMissile(shaman->id()), "Could not configure an enemy caster");
    place();
    require(combat->tryCast(*shaman, *ally) && shaman->combatState()->mana.value == 95 && combat->stats.intercepts == 2, "Enemy missile failed or was intercepted");
    game->cm()->removeCreature(shaman->id());

    // Reassigning, leaving the squad and death all end the order.
    require(combat->guard(beast->id(), second->id()) && !blow(80).guarded, "The old ally is still guarded");
    require(combat->guard(beast->id(), ally->id()) && game->mil()->removeGnome(ally->id()) && !beast->combatState()->guardedID && !blow(80).guarded,
            "Guarded someone who left the squad");
    require(!combat->guard(beast->id(), ally->id()), "Guards someone outside the squad");
    require(game->mil()->moveGnomeDown(ally->id()) && combat->guard(beast->id(), ally->id()), "Could not guard again");

    // Retirement keeps the animal and its training.
    const auto id = beast->id();
    require(combat->retire(id) && game->cm()->animal(id) == beast && !beast->isBattleBeast() && beast->combatState()->beastXP == 50500 &&
            combat->beasts(squad).isEmpty() && !blow(80).guarded, "Retirement lost the yak or its training");
    require(combat->enlist(id, squad) && beast->battleSkill() == 5 && combat->guard(id, ally->id()), "A retired yak could not return");

    // A dead yak leaves one corpse and no order behind.
    const auto corpses = game->inv()->itemCount("AnimalCorpse", "Yak");
    while (!(saved(beast).value("Anatomy").toMap().value("Status").toUInt() & AS_DEAD)) beast->attack(DT_BLUNT, AH_HIGH, 500, 30, at, goblin->id());
    require(!blow(80).guarded, "A dead yak guarded");
    advance(manager, 3);
    require(!game->cm()->animal(id) && game->inv()->itemCount("AnimalCorpse", "Yak") == corpses + 1 && combat->beasts(squad).isEmpty(),
            "The dead yak was not cleaned up once");
}

struct Battle {
    QList<unsigned int> goblins;
    unsigned int yak = 0;
};

// Four unarmed settlers against raiders. One may cast, one may heal and a trained yak may guard.
static Battle setup(Game* game, bool features, int raiders) {
    Battle battle;
    auto* combat = game->combat();
    const auto at = arena(game, 14);
    const auto squad = game->mil()->squads().first().id;
    for (const auto& type : game->cm()->types())
        game->mil()->onSetAttitude(squad, type, type == "Goblin" ? MilAttitude::HUNT : MilAttitude::FLEE);
    GameState::magicMissile = GameState::healingMagic = GameState::battleBeasts = GameState::beastGuard = features;
    const auto gnomes = game->gm()->gnomes();
    for (int i = 0; i < 4; ++i) {
        gnomes[i]->forceMove(Position(at.x, at.y - 1 + i % 3, at.z));
        gnomes[i]->setSkillLevel("Unarmed", 400);
        gnomes[i]->updateAttackValues();
        require(game->mil()->moveGnomeDown(gnomes[i]->id()), "Could not form a squad");
    }
    battle.yak = game->cm()->addCreature(CreatureType::ANIMAL, "Yak", at.westOf(), Gender::MALE, true, true, 1);
    if (features) {
        require(combat->grantMissile(gnomes[3]->id(), 50) && combat->grantHealing(gnomes[2]->id(), 50) && combat->enlist(battle.yak, squad), "Could not set up the squad");
        game->cm()->animal(battle.yak)->trainForBattle(50500);
        require(combat->guard(battle.yak, gnomes[0]->id()), "Could not set the guard");
    }
    for (int i = 0; i < raiders; ++i) {
        const auto id = game->cm()->addCreature(CreatureType::MONSTER, "Goblin", Position(at.x + 13, at.y - 2 + i % 5, at.z), Gender::MALE, true, false, 1);
        game->cm()->monster(id)->setRaider();
        battle.goblins.append(id);
    }
    return battle;
}

static void saveAndLoad(GameManager& manager, EventConnector* connector, const QString& root) {
    auto* game = fresh(manager, connector, 4);
    const auto battle = setup(game, true, 5);
    GameState::exhaustion = true;
    int guard = 0;
    for (; guard < 1000 && !(game->combat()->stats.intercepts && game->combat()->stats.casts > 3); ++guard) advance(manager, 1);
    require(guard < 1000, "The fight never got going");
    const auto snapshot = [&](Game* g) {
        QStringList out;
        const auto add = [&](Creature* c) {
            const auto map = saved(c);
            const auto state = map.value("Combat").toMap();
            QStringList line{QString::number(c->id()), c->getPos().toString(), QString::number(health(c)),
                             map.value("Anatomy").toMap().value("Bleeding").toString(), map.value("CurrentAttackTarget").toString()};
            for (auto key : {"globalCooldown", "biteCooldown", "leftHandCooldown", "rightHandCooldown", "LastOnTick"}) line << map.value(key).toString();
            for (auto it = state.begin(); it != state.end(); ++it) line << it.key() + "=" + (it.value().typeId() == QMetaType::QVariantMap
                ? QString::fromUtf8(QJsonDocument::fromVariant(it.value()).toJson(QJsonDocument::Compact)) : it.value().toString());
            out << line.join(' ');
        };
        for (auto* gnome : g->gm()->gnomes()) add(gnome);
        for (auto id : battle.goblins) if (auto* c = g->cm()->creature(id)) add(c);
        if (auto* c = g->cm()->creature(battle.yak)) add(c);
        return out;
    };
    const auto before = snapshot(game);
    const auto squad = game->mil()->squads().first().id;
    connector->onSaveGame();
    QString folder = root + "/save";
    for (int level = 0; level < 2; ++level) {
        const auto entries = QDir(folder).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Time);
        require(!entries.isEmpty(), "No save was written");
        folder += "/" + entries.first();
    }
    connector->onLoadGame(folder);
    game = manager.game();
    require(game && GameState::magicMissile && GameState::healingMagic && GameState::battleBeasts && GameState::beastGuard && GameState::exhaustion, "Switches were not saved");
    const auto after = snapshot(game);
    for (int i = 0; i < before.size() && i < after.size(); ++i)
        if (before[i] != after[i]) std::printf("Saved  %s\nLoaded %s\n", qPrintable(before[i]), qPrintable(after[i]));
    require(before == after, "Loading changed the fight");
    require(game->combat()->beasts(squad) == QList<unsigned int>{battle.yak}, "The battle roster was not rebuilt");
    const auto intercepted = game->combat()->stats.intercepts;
    for (int i = 0; i < 6000 && game->cm()->count("Goblin") && !game->gm()->gnomes().isEmpty(); ++i) advance(manager, 1);
    require(!game->cm()->count("Goblin") || game->gm()->gnomes().isEmpty(), "The reloaded fight never ended");
    std::printf("Reloaded mid-fight: %d units unchanged, fight finished, %llu more intercepts\n", int(before.size()), game->combat()->stats.intercepts - intercepted);

    // An older save has none of this and must come back as ordinary units.
    QVariantMap old;
    GameState::serialize(old);
    old.remove("combatRules");
    GameState::load(old);
    require(!GameState::magicMissile && !GameState::healingMagic && !GameState::battleBeasts && !GameState::beastGuard && !GameState::exhaustion, "An older save turned features on");
}

// Wounds heal, bleeding stops, dodging helps and squads leave livestock alone.
static void wounds(GameManager& manager, EventConnector* connector) {
    // Hit chance falls with every level of Dodge and never rises again.
    require(Combat::hitChance(3, 3) == 75 && Combat::hitChance(8, 3) == 100 && Combat::hitChance(0, 14) == 5 && Combat::hitChance(0, 60) == 5, "Wrong hit chance");
    for (int d = 0; d < 40; ++d) require(Combat::hitChance(10, d + 1) <= Combat::hitChance(10, d), "More Dodge was hit more often");

    auto* game = fresh(manager, connector, 6);
    const auto at = arena(game, 14);
    auto* goblin = game->cm()->monster(game->cm()->addCreature(CreatureType::MONSTER, "Goblin", at, Gender::MALE, true, false, 1));
    int landed[4] = {};
    for (int level = 0; level < 4; ++level) {
        // Skill levels in this game: 1, 5, 8 and 13 for this much experience.
        goblin->setSkillLevel("Dodge", std::array{0, 1250, 5250, 58250}[level]);
        const int dodge = goblin->getSkillLevel("Dodge");
        for (int i = 0; i < 4000; ++i) {
            AttackResult result;
            goblin->attack(DT_BLUNT, AH_MIDDLE, 5, 0, goblin->getPos(), 0, &result);
            landed[level] += result.hit;
        }
        const double seen = landed[level] / 40.0;
        std::printf("Skill 5 against Dodge %d: %.1f%% hit, expected %d%%\n", dodge, seen, Combat::hitChance(5, dodge));
        require(std::abs(seen - Combat::hitChance(5, dodge)) < 3 && (!level || landed[level] < landed[level - 1]), "Dodging does not work as described");
    }

    // Bleeding from 1, 2 and 3 serious wounds, without help. A scratch does not bleed.
    Equipment bare;
    Anatomy scratch;
    scratch.init("Humanoid", false);
    scratch.damage(&bare, DT_SLASH, AH_HIGH, AS_FRONT, 5);
    require(!scratch.isBleeding(), "A scratch bleeds");
    for (int cuts = 1; cuts <= 3; ++cuts) {
        Anatomy body;
        body.init("Humanoid", false);
        for (int i = 0; i < cuts; ++i) body.damage(&bare, DT_SLASH, AH_HIGH, AS_FRONT, 6);
        int ticks = 0, passedOut = 0;
        for (; body.isBleeding() && !(body.status() & AS_DEAD) && ticks < 40000; ++ticks) {
            body.statusChanged();
            if (!passedOut && body.status() & AS_UNCONSCIOUS) passedOut = ticks;
        }
        std::printf("%d cuts: %s after %d ticks%s\n", cuts, body.status() & AS_DEAD ? "dead" : "closed", ticks, passedOut ? ", passed out" : "");
        require(bool(body.status() & AS_DEAD) == (cuts == 3), "Wrong outcome for bleeding");
        for (int i = 0; cuts < 3 && i < 40000; ++i) body.statusChanged();
        require(cuts == 3 || !(body.status() & AS_UNCONSCIOUS), "Never woke up after bleeding");
    }

    // Sleep heals, also across a save. A destroyed part stays destroyed.
    Anatomy body;
    body.init("Humanoid", false);
    body.damage(&bare, DT_BLUNT, AH_HIGH, AS_FRONT, 20);
    // 30 of 50 HP left. An eight hour night gives a quarter of the full HP, 12 of 50.
    for (int i = 0; i < 4700; ++i) body.heal();
    Anatomy loaded;
    loaded.deserialize(body.serialize());
    for (int i = 0; i < 100; ++i) loaded.heal();
    std::printf("Worst part after one night: %.2f of full HP, from 0.60\n", loaded.worstPart());
    require(loaded.worstPart() > 0.83f && loaded.worstPart() < 0.86f, "A night does not heal a quarter, or a save lost part of it");
    for (int i = 0; i < 4800; ++i) loaded.heal();
    require(loaded.worstPart() == 1 && !(loaded.status() & AS_WOUNDED), "Healed wounds are still counted");

    // In the colony: a wounded settler takes several nights and a wounded yak about two days.
    auto* gnome = game->gm()->gnomes()[0];
    auto* yak = game->cm()->animal(game->cm()->addCreature(CreatureType::ANIMAL, "Yak", at, Gender::MALE, true, true, 1));
    game->cm()->removeCreature(goblin->id());
    const int whole = health(gnome), wholeYak = health(yak);
    gnome->attack(DT_BLUNT, AH_MIDDLE, 500, 20, gnome->getPos(), 0);
    yak->attack(DT_BLUNT, AH_HIGH, 500, 20, yak->getPos(), 0);
    require(health(gnome) == whole - 20 && health(yak) == wholeYak - 20, "Could not wound the test units");
    const auto squad = game->mil()->squads().first().id;
    for (auto* g : game->gm()->gnomes()) require(game->mil()->moveGnomeDown(g->id()), "Could not form a squad");
    // Even an order to hunt yaks must not reach the colony's own.
    for (const auto& type : game->cm()->types()) game->mil()->onSetAttitude(squad, type, type == "Yak" ? MilAttitude::HUNT : MilAttitude::FLEE);
    int settlerDone = 0, yakDone = 0;
    for (int t = 0; t < 14 * 14400 && !(settlerDone && yakDone); t += 100) {
        for (auto* g : game->gm()->gnomes()) { g->addNeed("Thirst", 60); g->addNeed("Hunger", 60); }
        advance(manager, 100);
        if (!settlerDone && health(gnome) == whole) settlerDone = t + 100;
        if (!yakDone && health(yak) == wholeYak) yakDone = t + 100;
        require(!gnome->attackTarget(), "The squad hunts livestock");
    }
    std::printf("Recovered: settler after %d ticks, yak after %d\n", settlerDone, yakDone);
    require(settlerDone > 2 * 14400 && yakDone > 14400, "Wounds healed in no time");
    require(settlerDone && yakDone, "Wounds did not heal in the colony");
}

// Everyone tires. A tired settler steps out while others hold, a sleepy one goes to bed and a drained one lies down.
static void exhaustion(GameManager& manager, EventConnector* connector) {
    const auto place = [&](int seed) {
        auto* game = fresh(manager, connector, seed);
        for (const auto& type : game->cm()->types())
            game->mil()->onSetAttitude(game->mil()->squads().first().id, type, type == "Goblin" ? MilAttitude::HUNT : MilAttitude::FLEE);
        GameState::exhaustion = true;
        return game;
    };
    const auto pool = [](Creature* c) { return const_cast<CombatState*>(c->combatState()); };
    const auto feed = [](Game* game) { for (auto* g : game->gm()->gnomes()) { g->addNeed("Thirst", 60); g->addNeed("Hunger", 60); } };

    // Swinging without a break empties the pool, then only half as many swings are possible.
    auto* game = place(20);
    auto at = arena(game, 14);
    auto* gnome = game->gm()->gnomes()[0];
    auto* target = game->cm()->animal(game->cm()->addCreature(CreatureType::ANIMAL, "Yak", at, Gender::MALE, true, false, 1));
    require(Combat::stamina(*gnome) == 100, "A rested settler is not fresh");
    int early = 0, late = 0, refused = 0;
    for (int i = 0; i < 160; ++i) {
        gnome->forceMove(target->getPos().eastOf());
        const auto status = game->combat()->request(swing(gnome, target, 3, 0)).status;
        if (status == AttackStatus::COMMITTED) ++(i < 40 ? early : late);
        refused += status == AttackStatus::EXHAUSTED;
        advance(manager, 11);
    }
    std::printf("Swings: %d of the first 40, %d of the last 120, %d refused, %d stamina left\n", early, late, refused, Combat::stamina(*gnome));
    require(early == 40 && refused > 20 && late > 60 && late < 110, "Stamina does not limit swings as described");

    // Alone and tired: stay and fight. With a comrade in the line: step out, recover, return.
    game = place(21);
    at = arena(game, 14);
    auto* tired = game->gm()->gnomes()[0];
    auto* ally = game->gm()->gnomes()[1];
    for (int i = 2; i < 4; ++i) game->gm()->gnomes()[i]->forceMove(Position(at.x + 14, at.y, at.z));
    auto* goblin = game->cm()->monster(game->cm()->addCreature(CreatureType::MONSTER, "Goblin", at, Gender::MALE, true, false, 1));
    goblin->setSkillLevel("Dodge", 100000000);
    ally->forceMove(Position(at.x + 14, at.y + 1, at.z));
    tired->forceMove(at.eastOf());
    require(game->combat()->request(swing(tired, goblin, 3, 0)).committed(), "No fight");
    require(game->mil()->moveGnomeDown(tired->id()), "Could not form a squad");
    pool(tired)->stamina.value = 10;
    for (int i = 0; i < 40; ++i) { advance(manager, 1); require(!Combat::fallenBack(*tired), "Left the fight with nobody to hold the line"); }
    ally->forceMove(goblin->getPos().westOf());
    require(game->mil()->moveGnomeDown(ally->id()), "Could not form a squad");
    require(game->combat()->request(swing(ally, goblin, 3, 0)).committed(), "The comrade does not fight");
    pool(tired)->stamina.value = 10;
    int out = 0, back = 0, away = 0;
    for (int t = 0; t < 1500 && !back; ++t) {
        advance(manager, 1);
        if (!out && Combat::fallenBack(*tired)) out = t + 1;
        if (out && Combat::fallenBack(*tired)) away = std::max(away, int(std::max(std::abs(tired->getPos().x - goblin->getPos().x), std::abs(tired->getPos().y - goblin->getPos().y))));
        if (out && !Combat::fallenBack(*tired)) back = t + 1;
        require(!Combat::fallenBack(*ally) || Combat::stamina(*ally) < 50, "The rested comrade left");
    }
    std::printf("Tired settler stepped out after %d ticks, %d tiles away, back after %d with %d stamina\n", out, away, back, Combat::stamina(*tired));
    require(out && back && away > 1, "Did not step out and return");

    // Too sleepy: leaves for bed and stays asleep.
    game = place(22);
    at = arena(game, 14);
    auto* sleepy = game->gm()->gnomes()[0];
    ally = game->gm()->gnomes()[1];
    goblin = game->cm()->monster(game->cm()->addCreature(CreatureType::MONSTER, "Goblin", at, Gender::MALE, true, false, 1));
    sleepy->forceMove(at.eastOf());
    ally->forceMove(at.westOf());
    require(game->combat()->request(swing(sleepy, goblin, 3, 0)).committed() && game->combat()->request(swing(ally, goblin, 3, 0)).committed(), "No fight");
    for (auto* g : {sleepy, ally}) require(game->mil()->moveGnomeDown(g->id()), "Could not form a squad");
    sleepy->addNeed("Sleep", -sleepy->need("Sleep"));
    // Make the goblin outlast the comrade's punches, so that there is somebody to get away from.
    goblin->setSkillLevel("Dodge", 100000000);
    float lowest = 0;
    const auto enemy = goblin->id();
    int slept = 0, fit = 0, away2 = 0;
    for (int t = 0; t < 9000 && !fit; t += 10) {
        feed(game);
        advance(manager, 10);
        const float need = sleepy->need("Sleep");
        lowest = std::min(lowest, need);
        if (!slept && Combat::fallenBack(*sleepy) && need > lowest + 1) {
            slept = t;
            away2 = std::max(std::abs(sleepy->getPos().x - at.x), std::abs(sleepy->getPos().y - at.y));
            if (game->cm()->monster(enemy)) game->cm()->removeCreature(enemy);
        }
        if (slept && !Combat::fallenBack(*sleepy)) fit = t;
    }
    std::printf("Sleepy settler asleep after %d ticks, %d tiles from the goblin, fit after %d with %d sleep\n", slept, away2, fit, int(sleepy->need("Sleep")));
    for (int i = 0; i < 100 && sleepy->thoughtBubble() == "Tired"; ++i) advance(manager, 10);
    require(sleepy->thoughtBubble() != "Tired", "Kept resting after the fight");
    require(slept && away2 > 4 && fit && int(sleepy->need("Sleep")) >= 50, "Did not leave the fight to sleep");

    // Drained of blood: lies still until it wakes. With the rule off it would keep going.
    game = place(23);
    at = arena(game, 14);
    auto* hurt = game->gm()->gnomes()[0];
    hurt->forceMove(at);
    for (int i = 0; i < 40 && !(saved(hurt).value("Anatomy").toMap().value("Bleeding").toFloat() > 0.9f); ++i) hurt->attack(DT_SLASH, AH_HIGH, 500, 6, hurt->getPos(), 0);
    int down = 0, woke = 0;
    Position lay;
    for (int t = 0; t < 40000 && !woke; t += 10) {
        feed(game);
        hurt->addNeed("Sleep", 60);
        for (auto* g : game->gm()->gnomes()) game->medicine()->drop(g->id());   // nobody helps
        advance(manager, 10);
        require(!hurt->isDead(), "Bled to death from two cuts");
        if (!down && Combat::fainted(*hurt)) { down = t; lay = hurt->getPos(); }
        if (down && Combat::fainted(*hurt)) require(hurt->getPos() == lay && Combat::dodge(*hurt) == 0, "An unconscious settler moved");
        if (down && !Combat::fainted(*hurt)) woke = t;
    }
    std::printf("Fainted after %d ticks, woke after %d\n", down, woke);
    require(down && woke, "Never fainted or never woke");
    for (int i = 0; i < 300 && hurt->getPos() == lay; ++i) advance(manager, 10);
    require(hurt->getPos() != lay, "Did not get up again");
}

// A sword squad arms itself, fights and leaves every item behind exactly once. Also drives the HUD buttons.
// Roles, rules, the shared target and a leader who can be replaced.
static void squadRules(GameManager& manager, EventConnector* connector) {
    using R = SquadRule;
    // Rules and posts survive a save, and nonsense in a save does no harm.
    for (int role = 0; role < int(SquadRole::COUNT); ++role)
        for (const auto& rule : SquadPost::preset(SquadRole(role))) {
            require(R::load(rule.serialize()) == rule && !rule.text().contains("  ") && rule.text().endsWith("."), "A rule changed in the save");
        }
    const auto odd = R::load({{"If", 99}, {"Then", -4}, {"Number", 5000}, {"Who", 7}});
    require(odd.condition < R::CONDITIONS && odd.action == R::ATTACK_TARGET && odd.number == 100 && odd.who == R::LEADER, "A broken rule was not repaired");

    auto* game = fresh(manager, connector, 31);
    auto battle = setup(game, true, 5);
    GameState::squadRules = true;
    auto* mil = game->mil();
    auto* tactics = game->tactics();
    const auto gnomes = game->gm()->gnomes();
    const auto squad = [&]() -> const Squad& { return mil->squads().first(); };
    require(tactics->post(squad(), gnomes[2]->id()).role == SquadRole::MAGE_SUPPORT && tactics->post(squad(), gnomes[3]->id()).role == SquadRole::MAGE_ATTACK &&
            tactics->post(squad(), gnomes[0]->id()).role == SquadRole::FIGHTER, "Settlers without a role do not get a fitting one");
    require(mil->setPost(gnomes[1]->id(), SquadPost::of(SquadRole::GUARD)) && !mil->setPost(999999, {}), "Could not set a role");
    require(tactics->leader(squad()) == gnomes[0]->id() && mil->makeLeader(gnomes[1]->id()) && tactics->leader(squad()) == gnomes[1]->id(), "The first able member must lead");

    // One target for all, and a guard who goes for whoever attacks the back row.
    int shared = 0, checked = 0;
    for (int i = 0; i < 4000 && game->cm()->count("Goblin"); ++i) {
        advance(manager, 1);
        const auto target = tactics->target(squad().id);
        if (!target || i % 10) continue;
        for (auto* g : game->gm()->gnomes()) if (g->attackTarget()) { ++checked; shared += g->attackTarget() == target; }
    }
    std::printf("Squad rules: %d of %d attacks on the shared target, looks %llu, steps back %llu, rescues %llu, searches %llu\n", shared, checked,
                tactics->looks, tactics->steps, tactics->rescues, game->combat()->stats.targetSearches);
    advance(manager, 40);
    require(checked && shared * 2 > checked && !game->cm()->count("Goblin") && !tactics->fighting(squad().id), "The squad did not fight together");

    // A rule list of one line does what it says: hold, whatever happens elsewhere.
    game = fresh(manager, connector, 32);
    battle = setup(game, false, 1);
    GameState::squadRules = true;
    const auto crew = game->gm()->gnomes();
    SquadPost statue;
    statue.rules = {{R::HAS_TARGET, R::HOLD}};
    game->mil()->setPost(crew[3]->id(), statue);
    advance(manager, 40);
    const auto stand = crew[3]->getPos();
    int moved = 0;
    for (int i = 0; i < 400 && game->cm()->count("Goblin"); ++i) { advance(manager, 1); moved += game->tactics()->fighting(game->mil()->squads().first().id) && crew[3]->getPos() != stand; }
    require(!moved && !game->cm()->count("Goblin"), "A settler told to hold walked off");

    // The next one leads when the leader is out cold, and he leads again when he is back.
    auto* head = crew[0];
    for (int i = 0; i < 40 && !head->isDead() && !(saved(head).value("Anatomy").toMap().value("Bleeding").toFloat() > 0.9f); ++i) head->attack(DT_SLASH, AH_HIGH, 500, 6, head->getPos(), 0);
    for (int i = 0; i < 900 && !head->isUnconscious() && !head->isDead(); ++i) {
        for (auto* g : game->gm()->gnomes()) { game->medicine()->drop(g->id()); for (auto need : {"Hunger", "Thirst", "Sleep"}) g->addNeed(need, 90); }
        advance(manager, 10);
    }
    std::printf("Leader: unconscious %d dead %d, leader is second %d\n", head->isUnconscious(), head->isDead(), game->tactics()->leader(game->mil()->squads().first()) == crew[1]->id());
    require(head->isUnconscious() && game->tactics()->leader(game->mil()->squads().first()) == crew[1]->id(), "Nobody took over from the leader");

    // Retreat is the player's choice, happens once and ends.
    for (const bool allowed : {false, true}) {
        game = fresh(manager, connector, 33);
        battle = setup(game, false, 9);
        GameState::squadRules = true;
        game->mil()->setRetreats(game->mil()->squads().first().id, allowed);
        for (int i = 0; i < 6000 && game->cm()->count("Goblin") && !game->gm()->gnomes().isEmpty(); ++i) advance(manager, 1);
        std::printf("Nine raiders, retreat %d: %d settlers left, %llu retreats\n", allowed, int(game->gm()->gnomes().size()), game->tactics()->retreats);
        require(allowed ? game->tactics()->retreats == 1 : !game->tactics()->retreats, "The squad retreated against its orders");
    }

    // Through the save, with a role, own rules and the leader in place.
    game = fresh(manager, connector, 34);
    setup(game, false, 1);
    const auto member = game->gm()->gnomes()[2]->id();
    auto post = SquadPost::of(SquadRole::RANGED);
    post.back = false;
    post.rules = {{R::ALLY_BELOW, R::HEAL, 40, R::LEADER, false}, {R::ALWAYS, R::ATTACK_NEAREST}};
    game->mil()->setPost(member, post);
    game->mil()->makeLeader(member);
    game->mil()->setRetreats(game->mil()->squads().first().id, true);
    auto map = Squad(game->mil()->squads().first()).serialize();
    const Squad again({"Goblin"}, map);
    require(again.gnomes.first() == member && again.retreats && again.posts.value(member).rules == post.rules && again.posts.value(member).role == post.role && !again.posts.value(member).back,
            "The squad's orders were not saved");
    map.remove("Posts"); map.remove("Retreats");
    require(Squad({"Goblin"}, map).posts.isEmpty(), "An older squad must load without roles");
    game->mil()->removeGnome(member);
    require(!game->mil()->squads().first().posts.contains(member), "A role stayed behind");
    GameState::squadRules = false;
}

// Defend positions, patrol areas and orders for raids.
static void squadDuties(GameManager& manager, EventConnector* connector) {
    auto* game = fresh(manager, connector, 41);
    const auto at = arena(game, 18);
    auto* mil = game->mil();
    const auto squad = mil->squads().first().id;
    const auto crew = game->gm()->gnomes();
    for (auto* g : crew) { require(mil->moveGnomeDown(g->id()), "Could not form a squad"); g->forceMove(at); }
    for (const auto& type : game->cm()->types()) mil->onSetAttitude(squad, type, type == "Goblin" ? MilAttitude::HUNT : MilAttitude::FLEE);
    const auto feed = [&] { for (auto* g : game->gm()->gnomes()) for (auto need : {"Hunger", "Thirst", "Sleep"}) g->addNeed(need, 90); };
    const auto run = [&](int ticks) { for (int i = 0; i < ticks; i += 20) { feed(); advance(manager, 20); } };
    const auto area = [&](int x, int w, int h) { QList<Position> out; for (int dy = 0; dy < h; ++dy) for (int dx = 0; dx < w; ++dx) out.append(Position(at.x + x + dx, at.y - 2 + dy, at.z)); return out; };

    // Numbers are reused and squads forget a place that is gone.
    const auto one = mil->addPlace(area(2, 4, 5), false), two = mil->addPlace(area(8, 2, 2), false), walk = mil->addPlace(area(2, 8, 5), true);
    require(!mil->addPlace({}, false) && mil->place(one)->number == 1 && mil->place(two)->number == 2 && mil->place(walk)->number == 1, "Places are numbered wrongly");
    require(mil->setDuty(squad, {SquadDuty::DEFEND, two}, false) && !mil->setDuty(squad, {SquadDuty::DEFEND, 12345}, false), "A squad took a place that does not exist");
    mil->removePlace(two);
    require(mil->squads().first().duty.kind == SquadDuty::OFF && mil->place(mil->addPlace(area(8, 2, 2), false))->number == 2, "A removed place left something behind");

    // Without the switch nobody moves.
    mil->setDuty(squad, {SquadDuty::DEFEND, one}, false);
    run(100);
    require(!game->tactics()->onDuty(crew[0]->id()), "Duties work without squad rules");
    GameState::squadRules = true;
    mil->setPost(crew[3]->id(), SquadPost::of(SquadRole::MAGE_ATTACK));
    mil->turnPlace(one); // faces east now
    const auto posted = [&] {
        QSet<unsigned int> tiles;
        for (auto* g : game->gm()->gnomes()) if (mil->place(one)->tiles.contains(g->getPos())) tiles.insert(g->getPos().toInt());
        return int(tiles.size());
    };
    run(600);
    std::printf("Defend: %d of 4 on their own tile, front x %d %d %d, back x %d\n", posted(), crew[0]->getPos().x - at.x, crew[1]->getPos().x - at.x, crew[2]->getPos().x - at.x, crew[3]->getPos().x - at.x);
    require(posted() == 4 && crew[0]->getPos().x == at.x + 5 && crew[1]->getPos().x == at.x + 5 && crew[3]->getPos().x == at.x + 2, "The squad did not take its position");

    // Someone far away is left alone. Whoever comes near is fought, then everyone returns.
    const auto far = game->cm()->addCreature(CreatureType::MONSTER, "Goblin", Position(at.x + 17, at.y, at.z), Gender::MALE, true, false, 1);
    auto* goblin = game->cm()->monster(far);
    for (int i = 0; i < 200; ++i) { goblin->forceMove(Position(at.x + 17, at.y, at.z)); advance(manager, 1); }
    require(posted() == 4 && !game->tactics()->fighting(squad), "Defenders ran after someone far away");
    for (auto* g : crew) { g->setSkillLevel("Unarmed", 600); g->updateAttackValues(); }
    goblin->forceMove(Position(at.x + 9, at.y, at.z));
    int fought = 0;
    for (int i = 0; i < 6000 && game->cm()->count("Goblin"); i += 5) { feed(); advance(manager, 5); fought += game->tactics()->fighting(squad); }
    require(fought && !game->cm()->count("Goblin"), "Defenders ignored a goblin at their position");
    for (auto* g : game->gm()->gnomes()) g->setImmobile(false);
    run(600);
    require(posted() == int(game->gm()->gnomes().size()), "The squad did not return to its position");

    // Hunger comes before duty.
    crew[0]->addNeed("Hunger", 5);
    int ate = 0;
    for (int i = 0; i < 3000 && !ate; i += 20) { advance(manager, 20); for (auto* g : crew) g->addNeed("Thirst", 90); ate = crew[0]->need("Hunger") > 20; }
    require(ate, "A hungry defender did not go to eat");

    // A patrol sees every corner.
    mil->setDuty(squad, {SquadDuty::PATROL, walk}, false);
    QSet<int> corners;
    for (int i = 0; i < 4000 && corners.size() < 4; i += 10) {
        feed(); advance(manager, 10);
        const auto p = crew[1]->getPos();
        for (int c = 0; c < 4; ++c) if (abs(p.x - (at.x + (c % 2 ? 9 : 2))) <= 1 && abs(p.y - (at.y + (c / 2 ? 2 : -2))) <= 1) corners.insert(c);
    }
    std::printf("Patrol: %d of 4 corners\n", int(corners.size()));
    require(corners.size() == 4, "The patrol does not walk its area");

    // Off duty, but at the position while raiders are about, and home again afterwards.
    mil->setDuty(squad, {}, false);
    mil->setDuty(squad, {SquadDuty::DEFEND, one}, true);
    run(100);
    require(!game->tactics()->onDuty(crew[1]->id()), "Off duty does not free the squad");
    auto* raider = game->cm()->monster(game->cm()->addCreature(CreatureType::MONSTER, "Goblin", Position(at.x + 17, at.y, at.z), Gender::MALE, true, false, 1));
    raider->setRaider();
    for (int i = 0; i < 600; ++i) { raider->forceMove(Position(at.x + 17, at.y, at.z)); if (i % 20 == 0) feed(); advance(manager, 1); }
    require(game->tactics()->raidAlert() && posted() == int(game->gm()->gnomes().size()), "The raid order did not send the squad to its position");
    game->cm()->removeCreature(raider->id());
    run(100);
    require(!game->tactics()->raidAlert() && !game->tactics()->onDuty(crew[1]->id()), "The raid order did not end with the raid");

    // Everything is saved with the colony, not with the shared settings.
    const auto place = SquadPlace::load(mil->place(one)->serialize());
    const Squad again({"Goblin"}, Squad(mil->squads().first()).serialize());
    require(place.tiles == mil->place(one)->tiles && place.facing == 1 && place.number == 1 && !place.patrol && again.ownAlert && again.alert == mil->squads().first().alert && again.duty.kind == SquadDuty::OFF,
            "Duties were not saved");
    require(mil->serialize().value("Places").toList().size() == mil->places().size(), "Places are missing from the save");
    GameState::squadRules = false;
}

static void gearAndControls(GameManager& manager, EventConnector* connector) {
    auto* game = fresh(manager, connector, 5);
    const auto at = arena(game, 14);
    const auto gnomes = game->gm()->gnomes();
    const auto role = game->mil()->addRole();
    game->mil()->setArmorType(role, "RightHandHeld", "Sword", "any");
    game->mil()->setArmorType(role, "ChestArmor", "Leather", "any");
    QSet<unsigned int> gear;
    for (auto* gnome : gnomes) {
        gnome->forceMove(at);
        gnome->setRole(role);
        require(game->mil()->moveGnomeDown(gnome->id()), "Could not form a squad");
        gear.insert(game->inv()->createItem(at, "Sword", QList<unsigned int>{game->inv()->createItem(at, "SwordBlade", "Iron"), game->inv()->createItem(at, "Hilt", "Iron")}));
        gear.insert(game->inv()->createItem(at, "LeatherCuirass", QString("CowLeather")));
    }
    const auto worn = [&] {
        QMap<unsigned int, int> count;
        for (auto* gnome : game->gm()->gnomes()) for (auto id : gnome->equipment().wornItems()) if (gear.contains(id)) ++count[id];
        return count;
    };
    int waited = 0;
    for (; waited < 8000 && worn().size() < gear.size(); waited += 20) advance(manager, 20);
    std::printf("Gear: %d of %d pieces worn after %d ticks\n", int(worn().size()), int(gear.size()), waited);
    require(worn().size() == gear.size(), "The squad did not arm itself");
    const auto settler = gnomes[0]->id();
    const auto press = [&](const char* id) { return CombatControls::act(game, settler, id); };
    require(press("teach_missile").contains("first") && press("beast_enlist").contains("first"), "A control ignored its switch");
    require(!CombatControls::attacksRaiders(CombatControls::squadOf(game, settler)), "Squads attack by default");
    for (auto id : {"combat_missile", "combat_healing", "combat_beasts", "combat_guard", "combat_exhaustion"}) press(id);
    press("squad_raiders");
    const auto message = press("combat_practice");
    press("teach_missile"); press("teach_healing"); press("beast_enlist"); press("beast_guard");
    auto* beast = CombatControls::beastOf(game, settler);
    require(CombatControls::attacksRaiders(CombatControls::squadOf(game, settler)) && gnomes[0]->combatState()->missile && gnomes[0]->combatState()->healer &&
            beast && beast->combatState()->guardedID == settler && beast->battleSkill() == 5 && game->cm()->count("Goblin") == 5, "The combat controls did not work");
    std::printf("Controls: %s %s\n", qPrintable(message), qPrintable(CombatControls::status(game, settler)));
    int killed = 0;
    for (int i = 0; i < 40000 && game->cm()->count("Goblin") && !game->gm()->gnomes().isEmpty(); i += 5) {
        advance(manager, 5);
        // One settler falls mid-fight, to check what happens to the gear.
        if (!killed && game->combat()->stats.status[0] > 20) { gnomes[1]->attack(DT_BLUNT, AH_HIGH, 500, 200, at, 0); ++killed; }
        for (auto count : worn()) require(count == 1, "Two settlers wear the same item");
    }
    advance(manager, 5);
    require(killed && !game->cm()->count("Goblin") && !game->gm()->gnomes().isEmpty(), "The practice raid did not finish");
    int held = 0, ground = 0;
    for (auto id : gear) {
        require(game->inv()->itemExists(id), "Gear vanished");
        const bool isWorn = worn().contains(id);
        held += isWorn;
        ground += !isWorn && !game->inv()->isHeldBy(id);
    }
    std::printf("Gear after the raid: %d worn, %d on the ground\n", held, ground);
    require(held + ground == gear.size() && ground >= 2, "Fallen settlers kept or lost their gear");
    // Roles and rules through the buttons.
    auto* survivor = game->gm()->gnomes().first();
    const auto order = [&](const char* id) { return CombatControls::act(game, survivor->id(), id); };
    const auto role0 = CombatControls::postOf(game, survivor->id()).role;
    order("combat_role");
    require(CombatControls::postOf(game, survivor->id()).role != role0, "The role button did nothing");
    order("rule_reset");
    const auto rules0 = CombatControls::postOf(game, survivor->id()).list();
    for (int i = 0; i < 9; ++i) order("rule_add");
    require(CombatControls::postOf(game, survivor->id()).list().size() == SquadPost::MaxRules, "Rule list has no limit");
    for (int i = 0; i < 40; ++i) for (auto id : {"rule_if", "rule_then", "rule_less", "rule_more", "rule_toggle", "rule_next", "rule_up"}) order(id);
    for (int i = 0; i < 9; ++i) order("rule_remove");
    require(CombatControls::postOf(game, survivor->id()).list().size() == 1 && !CombatControls::ruleText(game, survivor->id()).isEmpty(), "Rules could not be removed");
    order("rule_reset");
    require(CombatControls::postOf(game, survivor->id()).list() == rules0, "The role's rules did not come back");
    // Everything off again returns ordinary units to ordinary behaviour.
    for (auto id : {"combat_missile", "combat_healing", "combat_beasts", "combat_guard", "combat_exhaustion"}) press(id);
    const auto used = game->combat()->stats;
    advance(manager, 200);
    require(game->combat()->stats.casts == used.casts && game->combat()->stats.heals == used.heals && game->combat()->stats.intercepts == used.intercepts,
            "Switched off features kept running");
}

struct Outcome { double settlers = 0, wins = 0, ticks = 0, fallBacks = 0; };
static Outcome lastOutcome;

static void crossbows(GameManager& manager, EventConnector* connector) {
    auto* game = fresh(manager, connector, 5);
    const auto at = arena(game, 14);
    auto* inv = game->inv();
    auto* combat = game->combat();
    auto* mil = game->mil();
    const auto crew = game->gm()->gnomes();
    auto* archer = crew[0];
    for (auto* gnome : crew) { gnome->forceMove(at); require(mil->moveGnomeDown(gnome->id()), "Could not form a squad"); }

    // The choice under Equipment becomes a uniform, and pressing on comes back to nothing.
    const auto press = [&](const char* id) { return Gear::act(game, archer->id(), id); };
    while (Gear::kitOf(game, archer).weapon != "Crossbow") press("gear_weapon");
    press("gear_armor");
    require(Gear::kitOf(game, archer) == Gear::Kit{"Crossbow", "Leather"} && mil->roleIsCivilian(archer->roleID()), "The chosen gear was not stored");
    auto need = Gear::missing(game, archer);
    require(need.value("Crossbow") == 1 && !need.contains("CrossbowBolt") && need.value("LeatherHelm") == 1 && need.size() == 7, "Missing gear is counted wrongly");
    press("gear_squad");
    require(crew[2]->roleID() == archer->roleID(), "The squad did not get the same gear");
    for (int i = 0; i < 5; ++i) press("gear_armor");
    require(Gear::kitOf(game, archer) == Gear::Kit{"Crossbow", "None"} && Gear::kitOf(game, crew[2]).armor == "Leather", "Changing one settler changed the others");
    const auto roles = mil->roles().size();
    for (int i = 0; i < 6; ++i) press("gear_armor");
    require(mil->roles().size() == roles, "Gear made the same role twice");
    for (auto* gnome : crew) if (gnome != archer) gnome->setRole(0);

    // Fetches the crossbow and a full quiver on his own.
    const auto make = [&](const Position& where) { return inv->createItem(where, "Crossbow", QList<unsigned int>{inv->createItem(where, "CrossbowBow", "Iron"), inv->createItem(where, "CrossbowStock", "Oak")}); };
    const Position shelf(at.x + 3, at.y, at.z);
    const auto bow = make(shelf);
    for (int i = 0; i < 26; ++i) inv->createItem(shelf, "CrossbowBolt", "Iron");
    require(inv->attackValue(bow) == 5, "The crossbow is no item");
    int waited = 0;
    for (; waited < 9000 && archer->carriedBolts() < 20; waited += 20) advance(manager, 20);
    require(archer->equipment().rightHandHeld.itemID == bow && archer->bolts() == 20, "The archer did not arm himself");
    require(Gear::missing(game, archer) == QMap<QString,int>{{"Dagger", 1}}, "The dagger is not asked for");
    const auto dagger = inv->createItem(shelf, "Dagger", QList<unsigned int>{inv->createItem(shelf, "Bar", "Iron"), inv->createItem(shelf, "Hilt", "Oak")});
    for (int i = 0; i < 100 && !archer->sidearm(); ++i) advance(manager, 20);
    require(archer->sidearm() == dagger && inv->attackValue(dagger) == 6, "The archer did not fetch his dagger");
    require(Gear::missing(game, archer).isEmpty(), "A full kit still counts as missing");
    std::printf("Crossbow and %d bolts fetched after %d ticks. %s\n", archer->bolts(), waited, qPrintable(Gear::status(game, archer)));

    // Another one-handed weapon beside it, as far as Strength allows.
    {
        const int strength = archer->attribute("Str");
        require(Gear::tooHeavy(archer, {"Crossbow", "HeavyPlate", "Sword"}) == (strength < 8) && !Gear::tooHeavy(archer, {"Crossbow", "HeavyPlate", "Dagger"}), "Weight is judged wrongly");
        const auto sword = inv->createItem(shelf, "Sword", QList<unsigned int>{inv->createItem(shelf, "SwordBlade", "Iron"), inv->createItem(shelf, "Hilt", "Oak")});
        Gear::give(game, archer, {"Crossbow", "None", "Sword"});
        for (int i = 0; i < 100 && archer->sidearm() != sword; ++i) advance(manager, 20);
        require((archer->sidearm() == sword) == (strength >= 3) && archer->bolts() == 20, "The sidearm was not swapped");
        QVariantMap role = game->mil()->uniform(archer->roleID())->serialize();
        const Uniform loaded(role);
        require(Combat::sidearmOf(&loaded) == Gear::kitOf(game, archer).sidearm, "The sidearm is not saved");
        role.insert("Items", [&] { auto items = role.value("Items").toMap(); items.remove("Sidearm"); return items; }());
        const Uniform old(role);
        require(Combat::sidearmOf(&old) == "Dagger", "Old uniforms get no dagger");
        SquadBoard board;
        for (int i = 0; i < 6; ++i) { board.act(game, SquadBoard::key("settler", archer->id()), "sidearm", 1); require(!Gear::tooHeavy(archer, Gear::kitOf(game, archer)), "The button offers what is too heavy"); }
        Gear::give(game, archer, {"Crossbow", "None"});
        for (int i = 0; i < 100 && archer->sidearm() != dagger; ++i) advance(manager, 20);
        require(archer->sidearm() == dagger, "The dagger did not come back");
        std::printf("Strength %d carries: sword %d, sword with plate %d\n", strength, !Gear::tooHeavy(archer, {"Crossbow", "None", "Sword"}), !Gear::tooHeavy(archer, {"Crossbow", "Plate", "Sword"}));
    }

    // Range, sight and the cost of a shot.
    const auto spawn = [&](const Position& where) {
        auto* m = game->cm()->monster(game->cm()->addCreature(CreatureType::MONSTER, "Goblin", where, Gender::MALE, true, false, 1));
        m->setSkillLevel("Dodge", 0);
        return m;
    };
    archer->forceMove(at);
    archer->setSkillLevel("Crossbow", 5);
    auto* goblin = spawn(Position(at.x + 9, at.y, at.z));
    AttackRequest shot;
    shot.attackerID = archer->id(); shot.targetID = goblin->id(); shot.slot = AttackSlot::SHOT; shot.damage = 1;
    require(combat->request(shot).status == AttackStatus::OUT_OF_RANGE && archer->bolts() == 20, "Shot too far");
    shot.attackerID = crew[1]->id();
    require(combat->request(shot).status == AttackStatus::DISABLED, "Shot without a crossbow");
    goblin->forceMove(Position(at.x + 8, at.y, at.z));
    const int lying = inv->itemCount("CrossbowBolt", "any");
    int shots = 0, hits = 0;
    for (int i = 0; i < 400 && archer->bolts() && !goblin->isDead(); ++i) {
        archer->forceMove(at);
        goblin->forceMove(Position(at.x + 8, at.y, at.z));
        combat->tryShoot(*archer, *goblin);
        require(!combat->tryShoot(*archer, *goblin), "Two shots without a pause");
        advance(manager, 15);
    }
    shots = int(combat->stats.shots);
    hits = int(combat->stats.shotHits);
    require(shots > 1 && archer->bolts() == 20 - shots && int(inv->itemCount("CrossbowBolt", "any")) == lying + shots - hits,
            "Bolts were not spent once each, or missed ones are gone");
    std::printf("Shot %d times, hit %d times, target %s\n", shots, hits, goblin->isDead() ? "dead" : "alive");
    for (auto* m : game->cm()->monsters()) game->cm()->removeCreature(m->id());

    // Saved with the settler.
    QVariantMap saved;
    archer->serialize(saved);
    require(Gnome(saved, game).bolts() == archer->bolts() && Gnome(saved, game).sidearm() == archer->sidearm(), "Bolts or dagger were lost when loading");

    // In a fight he shoots first and is only met later. Without bolts he goes in.
    GameState::squadRules = true;
    mil->setPost(archer->id(), SquadPost::of(SquadRole::RANGED));
    mil->onSetAttitude(mil->getSquadForGnome(archer->id())->id, "Goblin", MilAttitude::ATTACK);
    for (auto* gnome : crew) if (gnome != archer) mil->removeGnome(gnome->id());
    const auto before = combat->stats.shots;
    archer->forceMove(at);
    goblin = spawn(Position(at.x + 7, at.y, at.z));
    const auto far = [&] { return !goblin->isDead() && !Combat::adjacent(archer->getPos(), goblin->getPos()); };
    for (int i = 0; i < 200 && far() && combat->stats.shots == before; ++i) advance(manager, 1);
    require(combat->stats.shots > before, "The archer did not shoot in a fight");
    GameState::squadRules = false;
    for (auto* m : game->cm()->monsters()) game->cm()->removeCreature(m->id());

    // Another weapon: the bolts are put down.
    Gear::give(game, archer, {"Sword", "None"});
    advance(manager, 400);
    require(!archer->carriedBolts() && !archer->sidearm(), "He kept bolts or a dagger without a crossbow");
}

// Bolts pin and weaken, hammers throw off balance, and an archer defends himself with a dagger.
static void limbs(GameManager& manager, EventConnector* connector) {
    auto* game = fresh(manager, connector, 1);
    const auto at = arena(game, 14);
    auto* inv = game->inv();
    auto* combat = game->combat();
    auto* mil = game->mil();
    auto* archer = game->gm()->gnomes().first();
    const auto clear = [&] { for (auto* m : game->cm()->monsters()) game->cm()->removeCreature(m->id()); for (auto* a : game->cm()->animals()) if (a->species() == "Wolf") game->cm()->removeCreature(a->id()); };
    const auto spawn = [&](const Position& where) { return game->cm()->monster(game->cm()->addCreature(CreatureType::MONSTER, "Goblin", where, Gender::MALE, true, false, 1)); };
    const auto equip = [&](bool dagger) {
        Gear::give(game, archer, {"None", "Leather"});
        for (int i = 0; i < 60 && (archer->sidearm() || archer->carriedBolts() || archer->equipment().rightHandHeld.itemID); ++i) { for (auto need : {"Hunger", "Thirst", "Sleep"}) archer->addNeed(need, 100); advance(manager, 10); }
        Gear::give(game, archer, {"Crossbow", "None", dagger ? "Dagger" : "None"});
        for (auto kind : {"Dagger", "CrossbowBolt"}) for (auto id : inv->getClosestItems(at, true, QString(kind), QString("any"), 500)) if (!inv->isInJob(id) && !inv->isHeldBy(id)) inv->destroyObject(id);
        archer->forceMove(at);
        const auto here = archer->getPos();
        if (!archer->equipment().rightHandHeld.itemID) inv->createItem(here, "Crossbow", QList<unsigned int>{inv->createItem(here, "CrossbowBow", "Iron"), inv->createItem(here, "CrossbowStock", "Oak")});
        for (int i = 0; i < 20; ++i) inv->createItem(here, "CrossbowBolt", "Iron");
        if (dagger) inv->createItem(here, "Dagger", QList<unsigned int>{inv->createItem(here, "Bar", "Iron"), inv->createItem(here, "Hilt", "Oak")});
        // What he just put down may still be claimed for a moment.
        for (int i = 0; i < 60 && (archer->bolts() != 20 || bool(archer->sidearm()) != dagger); ++i) {
            archer->forceMove(at);
            archer->armNow();
            advance(manager, 5);
        }
        require(archer->bolts() == 20 && bool(archer->sidearm()) == dagger, "Could not arm the archer");
    };
    archer->forceMove(at);
    archer->setSkillLevel("Crossbow", 20);
    equip(true);

    // Many shots at targets that stand still: pinned ones do not move, and never twice in a row.
    int pins = 0, weak = 0, shots = 0;
    for (int i = 0; i < 400 && (pins < 3 || !weak); ++i) {
        clear();
        // Arms are only hit from the side.
        auto* goblin = spawn(i % 2 ? Position(at.x + 6, at.y, at.z) : Position(at.x + 4, at.y + 4, at.z));
        goblin->setSkillLevel("Dodge", 0);
        while (archer->bolts() < 2) equip(true);
        archer->forceMove(at);
        AttackRequest shot;
        shot.attackerID = archer->id(); shot.targetID = goblin->id(); shot.slot = AttackSlot::SHOT; shot.damage = 5; shot.skill = 20; shot.type = DT_PIERCING;
        const auto result = combat->request(shot);
        if (!result.committed()) { advance(manager, 5); continue; }
        ++shots;
        if (Combat::pinned(*goblin)) {
            ++pins;
            require(result.hit && result.damage > 0, "Pinned without a wound");
            const auto from = goblin->getPos();
            advance(manager, Combat::PinTicks - 5);
            require(goblin->getPos() == from || goblin->isDead(), "A pinned raider walked");
        } else if (Combat::weakened(*goblin)) {
            ++weak;
        }
        advance(manager, 5);
    }
    require(pins >= 3 && weak, "Bolts never pin or weaken");
    std::printf("Limb shots: %d pinned and %d weakened by %d shots\n", pins, weak, shots);

    // A hammer delays the next blow.
    clear();
    auto* goblin = spawn(Position(at.x + 1, at.y, at.z));
    archer->forceMove(at);
    auto blow = swing(archer, goblin, 50, 6);
    blow.stagger = 100;
    const auto before = combat->stats.staggers;
    for (int i = 0; i < 100 && combat->stats.staggers == before; ++i) { goblin->forceMove(Position(at.x + 1, at.y, at.z)); combat->request(blow); if (combat->stats.staggers == before) advance(manager, 1); }
    require(combat->stats.staggers > before && combat->request(swing(goblin, archer)).status == AttackStatus::NOT_READY, "A hammer does not stagger");
    clear();

}

// Alone against a wolf, the fight that cost a colony its archer. What the bolts and the other weapon are worth.
static void duels(GameManager& manager, EventConnector* connector) {
    const int fights = std::max(6, qEnvironmentVariableIntValue("KNOMIRA_WOLVES"));
    struct Kind { const char* name; const char* weapon; const char* side; bool limbs; };
    for (const auto& kind : {Kind{"crossbow", "Crossbow", "None", false}, Kind{"crossbow, limb shots", "Crossbow", "None", true}, Kind{"crossbow and dagger", "Crossbow", "Dagger", false},
                             Kind{"crossbow and dagger, limb shots", "Crossbow", "Dagger", true}, Kind{"crossbow and sword, limb shots", "Crossbow", "Sword", true}, Kind{"sword", "Sword", "None", true}}) {
        int won = 0, hurt = 0, stabs = 0;
        for (int fight = 0; fight < fights; ) {
            // Everyone fights once, then the next crew arrives. Wounds would tell in a second fight.
            auto* game = fresh(manager, connector, 8);
            const auto at = arena(game, 14);
            auto* inv = game->inv();
            GameState::squadRules = true;
            game->combat()->limbShots = kind.limbs;
            srand(1000 + fight); // a new world starts the dice over
            const auto crew = game->gm()->gnomes();
            for (auto* gnome : crew) gnome->forceMove(Position(at.x, at.y + 13, at.z));
            for (auto* gnome : crew) {
                if (++fight > fights) break;
                gnome->forceMove(at);
                game->mil()->moveGnomeDown(gnome->id());
                if (kind.weapon == QString("Crossbow")) game->mil()->setPost(gnome->id(), SquadPost::of(SquadRole::RANGED));
                for (const char* skill : {"Crossbow", "Melee", "Dodge"}) gnome->setSkillLevel(skill, 5);
                Gear::give(game, gnome, {kind.weapon, "None", kind.side});
                const auto part = [&](const char* sid, const char* one, const char* two) { inv->createItem(at, sid, QList<unsigned int>{inv->createItem(at, one, "Iron"), inv->createItem(at, two, "Oak")}); };
                part("Crossbow", "CrossbowBow", "CrossbowStock"); part("Sword", "SwordBlade", "Hilt"); part("Dagger", "Bar", "Hilt");
                for (int i = 0; i < 20; ++i) inv->createItem(at, "CrossbowBolt", "Iron");
                gnome->armNow();
                const bool side = kind.side != QString("None") && !Gear::tooHeavy(gnome, {kind.weapon, "None", kind.side});
                require(gnome->equipment().rightHandHeld.item == kind.weapon && (!side || gnome->sidearm()), "Could not arm for the duel");
                for (auto need : {"Hunger", "Thirst", "Sleep"}) gnome->addNeed(need, 100);
                auto* wolf = game->cm()->animal(game->cm()->addCreature(CreatureType::ANIMAL, "Wolf", Position(at.x + 7, at.y, at.z), Gender::MALE, true, false, 1));
                const auto wolfID = wolf->id();
                wolf->noteAttacker(gnome->id(), 5);
                gnome->noteAttacker(wolfID, 5);
                const auto down = [](Creature* c) { return bool(saved(c).value("Anatomy").toMap().value("Status").toUInt() & AS_DEAD); };
                const int full = health(gnome);
                int left = full;
                bool beaten = false;
                for (int i = 0; i < 3000 && !beaten && gnome->worstPart() > 0.35f; ++i) { advance(manager, 1); left = health(gnome); beaten = !game->cm()->animal(wolfID) || down(game->cm()->animal(wolfID)); }
                won += beaten;
                hurt += full - left;
                if (game->cm()->animal(wolfID)) game->cm()->removeCreature(wolfID);
                game->mil()->removeGnome(gnome->id());
                gnome->forceMove(Position(at.x, at.y + 13, at.z));
            }
            stabs += int(game->combat()->stats.stabs);
        }
        std::printf("Wolf against %s: beaten %d of %d times, %d damage taken, %d blows with the sidearm\n", kind.name, won, fights, hurt / fights, stabs);
        if (kind.side == QString("Dagger")) require(stabs, "The dagger was never used");
    }
    GameState::squadRules = false;
}

static void createWeapon(Inventory* inv, const Position& at, const QString& kind) {
    QList<unsigned int> parts;
    for (const auto& row : DB::selectRows("Items_Components", "ID", kind)) parts << inv->createItem(at, row.value("ItemID").toString(), QString("Iron"));
    inv->createItem(at, kind, parts);
}

// Which weapon for whom: one settler against raiders in each kind of armor.
static void weapons(GameManager& manager, EventConnector* connector) {
    require(Combat::penetration("Hammer") > 0 && !Combat::penetration("Sword"), "Only hammers go through armor");
    require(Monster::raidArmor(2, 0, 3).isEmpty() && Monster::raidArmor(3, 0, 4) == "Leather" && Monster::raidArmor(3, 1, 4).isEmpty() && Monster::raidArmor(9, 0, 10) == "Plate" && Monster::raidArmor(9, 5, 10).isEmpty(), "Wrong armor for the year");
    const int fights = std::max(4, qEnvironmentVariableIntValue("KNOMIRA_WEAPONS"));
    for (const char* armor : {"", "Leather", "Chainmail", "Plate"}) for (const char* weapon : {"Sword", "Hammer", "BattleAxe", "Warhammer"}) {
        long ticks = 0; int won = 0, hurt = 0;
        for (int fight = 0; fight < fights; ) {
            auto* game = fresh(manager, connector, 8);
            const auto at = arena(game, 14);
            auto* inv = game->inv();
            srand(5000 + fight);
            const auto crew = game->gm()->gnomes();
            for (auto* gnome : crew) gnome->forceMove(Position(at.x, at.y + 13, at.z));
            for (auto* gnome : crew) {
                if (++fight > fights) break;
                gnome->forceMove(at);
                createWeapon(inv, at, weapon);
                Gear::give(game, gnome, {weapon, "None"});
                gnome->armNow();
                require(gnome->equipment().rightHandHeld.item == weapon, "Could not arm for the weapon test");
                for (const char* skill : {"Melee", "Dodge"}) gnome->setSkillLevel(skill, 5);
                for (auto need : {"Hunger", "Thirst", "Sleep"}) gnome->addNeed(need, 100);
                const auto id = game->cm()->addCreature(CreatureType::MONSTER, "Goblin", Position(at.x + 1, at.y, at.z), Gender::MALE, true, false, 1);
                auto* goblin = game->cm()->monster(id);
                goblin->setArmor(armor);
                if (!fight || fight == 1) {
                    QVariantMap out;
                    goblin->serialize(out);
                    require(Monster(out, game).armor() == armor && Monster(out, game).name() == goblin->name(), "Armor is not saved");
                }
                goblin->noteAttacker(gnome->id(), 5);
                gnome->noteAttacker(id, 5);
                const int full = health(gnome);
                const auto start = GameState::tick;
                const auto down = [&] { auto* m = game->cm()->monster(id); return !m || !m->isAlive(); };
                while (!down() && GameState::tick - start < 3000 && gnome->worstPart() > 0.3f) advance(manager, 1);
                won += down(); ticks += long(GameState::tick - start); hurt += full - health(gnome);
                if (game->cm()->monster(id)) game->cm()->removeCreature(id);
                gnome->forceMove(Position(at.x, at.y + 13, at.z));
            }
        }
        std::printf("Weapon %-9s against %-9s: won %d of %d, %ld ticks, %d hurt\n", weapon, *armor ? armor : "bare", won, fights, ticks / fights, hurt / fights);
        std::fflush(stdout);
    }
}

// Raiders of all kinds: squads know them, they carry something, and the dead do not bleed.
static void raiders(GameManager& manager, EventConnector* connector) {
    require(Monster::raidArmor(2, 0, 3, 4).isEmpty() && Monster::raidArmor(3, 0, 4, 3) == "Plate" && Monster::raidArmor(5, 0, 4, -3).isEmpty(), "The kingdom makes no difference to the armor");
    auto* game = fresh(manager, connector, 5);
    const auto at = arena(game, 14);
    const auto types = game->cm()->types();
    require(types.contains("Goblin") && !types.contains("Skeleton") && !types.contains("Zombie"), "Squads would need a new order for the dead");
    for (auto* gnome : game->gm()->gnomes()) gnome->forceMove(Position(at.x, at.y + 13, at.z));
    int bled = 0, blood = 0, fell = 0, slow = 0;
    QMap<QString, int> left;
    for (int i = 0; i < 400; ++i) {
        const char* kind = i % 3 == 0 ? "Skeleton" : i % 3 == 1 ? "Zombie" : "Goblin";
        const auto id = game->cm()->addCreature(CreatureType::MONSTER, kind, at, Gender::MALE, true, false, 1);
        auto* raider = game->cm()->monster(id);
        require(raider && game->cm()->animalsByType("Goblin").contains(id), "A squad ordered against raiders does not see this one");
        raider->setRaider();
        raider->setLoot({"weapons", "bones", "gems"});
        raider->setArmor(i % 4 ? "" : "Chainmail");
        if (i < 3) {
            QVariantMap out, again;
            raider->serialize(out);
            Monster(out, game).serialize(again);
            require(again.value("Loot") == out.value("Loot") && !out.value("Loot").toStringList().isEmpty(), "Loot is not saved");
            slow += raider->moveSpeed() < 50 && raider->moveSpeed() > 30;
            // One cut deep enough to bleed, over and over.
            for (int n = 0; n < 30 && raider->isAlive(); ++n) { AttackResult blow; raider->attack(DT_SLASH, AH_MIDDLE, 20, 12, at, 0, &blow); (QString(kind) == "Goblin" ? blood : bled) += blow.bleeding; }
        }
        if (const auto item = raider->dropLoot(); !item.isEmpty()) { ++fell; ++left[item]; }
        game->cm()->removeCreature(id);
    }
    QStringList names;
    for (auto it = left.begin(); it != left.end(); ++it) names << QString("%1 %2").arg(it.key()).arg(it.value());
    std::printf("400 raiders left %d things: %s\n", fell, qPrintable(names.join(", ")));
    require(!bled && blood && slow == 1 && fell > 60 && fell < 180 && left.contains("ChainHelm") && left.contains("Bone"), "Loot, blood or speed of raiders");
}

// Eight settlers with swords against one monster of the world.
struct Hunt { bool won = false; int left = 0, ticks = 0; };
static Hunt hunt(GameManager& manager, EventConnector* connector, const char* kind, int might, int seed, const QString& armor, int crew = 8) {
    Global::newGameSettings->setNumGnomes(crew);
    if (manager.game()) connector->onEndGame();
    Global::repeatableRandom = true;
    std::srand(120531);
    connector->onStartNewGame();
    Global::newGameSettings->setNumGnomes(4);
    auto* game = manager.game();
    std::srand(seed);
    const auto at = arena(game, 14);
    const auto squad = game->mil()->squads().first().id;
    for (const auto& type : game->cm()->types()) game->mil()->onSetAttitude(squad, type, type == "Goblin" ? MilAttitude::HUNT : MilAttitude::FLEE);
    auto* inv = game->inv();
    const auto make = [&](const QString& what) {
        QList<unsigned int> parts;
        for (const auto& row : DB::selectRows("Items_Components", "ID", what)) parts << inv->createItem(at, row.value("ItemID").toString(), row.value("ItemID").toString() == "Hilt" ? QString("Oak") : QString("Iron"));
        inv->createItem(at, what, parts);
    };
    int i = 0;
    for (auto* gnome : game->gm()->gnomes()) {
        gnome->forceMove(at);
        gnome->setSkillLevel("Melee", 400);
        gnome->setSkillLevel("Dodge", 100);
        Gear::give(game, gnome, {"Sword", armor});
        make("Sword");
        for (const auto& slot : DB::selectRows("Uniform_Slots")) if (slot.value("Type").toString() == armor)
            for (int n = 0; n < 2; ++n) inv->createItem(at, slot.value("ItemID").toString(), armor == "Leather" ? QString("CowLeather") : QString("Iron"));
        for (int n = 0; n < 12; ++n) gnome->armNow();
    }
    // They dress by themselves.
    const auto ready = [&] {
        for (auto* gnome : game->gm()->gnomes()) if (const auto& e = gnome->equipment(); e.rightHandHeld.item != "Sword" || (armor != "None" && (!e.chest.itemID || !e.head.itemID || !e.leg.itemID || !e.foot.itemID))) return false;
        return true;
    };
    for (int n = 0; n < 600 && !ready(); ++n) { for (auto* gnome : game->gm()->gnomes()) for (auto need : {"Hunger", "Thirst", "Sleep"}) gnome->addNeed(need, 100); advance(manager, 10); }
    require(ready(), "Could not arm the squad");
    std::srand(seed);
    for (auto* gnome : game->gm()->gnomes()) {
        gnome->forceMove(Position(at.x, at.y - 2 + i++ % 5, at.z));
        game->mil()->moveGnomeDown(gnome->id());
    }
    auto& world = *game->overworld();
    require(!world.beasts().isEmpty(), "A world without a monster");
    auto& beast = world.beast(0);
    beast.kind = kind; beast.strength = might; beast.state = 0;
    require(game->legends()->arrive(0, Position(at.x + 13, at.y, at.z)), "The monster did not arrive");
    const quint64 start = GameState::tick;
    while (int(game->cm()->animalsByType("Goblin").size()) && !game->gm()->gnomes().isEmpty() && GameState::tick - start < 20000) advance(manager, 1);
    advance(manager, 5);
    return {game->cm()->animalsByType("Goblin").isEmpty(), int(game->gm()->gnomes().size()), int(GameState::tick - start)};
}

static void legends(GameManager& manager, EventConnector* connector, const QString& root) {
    // Every kind that can come has its pictures, its followers and a name.
    auto* game = fresh(manager, connector, 5);
    const auto at = arena(game, 14);
    for (auto* gnome : game->gm()->gnomes()) gnome->forceMove(Position(at.x, at.y, at.z));
    const Position far(at.x + 13, at.y, at.z);
    auto& world = *game->overworld();
    auto* tales = game->legends();
    int come = 0;
    for (const auto& kind : LegendKind::table()) {
        require(kind.might && (kind.weight || kind.sealed), "A kind that is never made");
        if (!*kind.look) continue;
        ++come;
        for (const auto& back : {"", "Back"}) for (const auto& row : DB::selectRows("Creature_Parts", QString(kind.look) + back))
            require(DB::numRows("BaseSprites", row.value("BaseSprite").toString()) == 1, "A monster without a picture");
        require(!DB::selectRows("Creature_Parts", QString(kind.look) + "Back").isEmpty() && DB::numRows("Monsters", kind.look) == 1, "A monster without a picture");
        world.beast(0).kind = kind.id; world.beast(0).strength = kind.might; world.beast(0).state = 0;
        const auto before = int(game->cm()->animalsByType("Goblin").size());
        require(tales->arrive(0, far) && int(game->cm()->animalsByType("Goblin").size()) == before + 1 + kind.escorts, "It did not come with all who follow it");
        for (auto* monster : game->cm()->monsters()) {
            require(game->cm()->animalsByType("Goblin").contains(monster->id()), "Squads do not see it");
            QVariantMap out, again;
            monster->serialize(out);
            Monster copy(out, game);
            copy.serialize(again);
            require(again.value("Anatomy") == out.value("Anatomy") && again.value("Legend") == out.value("Legend") && again.value("Blow") == out.value("Blow") && again.value("Speed") == out.value("Speed"), "It is another one after loading");
        }
        const auto all = game->cm()->monsters();
        for (auto* monster : all) game->cm()->removeCreature(monster->id());
    }
    require(come >= 10 && game->cm()->types().filter("Golem").isEmpty(), "Few monsters, or squads need orders for each");

    // One breaks its seal. History, alerts and the raid warning know, also after loading.
    auto& beast = world.beast(0);
    beast.kind = "troll"; beast.strength = 3; beast.state = 1; beast.by = "Old King Bor"; beast.since = -900;
    tales->load({});
    require(tales->send(0, GameState::tick + 4 * Global::util->ticksPerDay) && !tales->send(1, GameState::tick) && tales->coming() == 0 && !world.beasts()[0].state, "It did not set out, or two at once");
    const auto news = tales->takeNews();
    std::printf("%s\n", qPrintable(news));
    require(news.contains("seal") && news.contains("Old King Bor") && news.contains("4 days") && world.events().last().text == news, "Nobody heard of it");
    int relic = -1;
    for (int i = 0; i < world.artifacts().size(); ++i) if (world.artifacts()[i].beast == 0) relic = i;
    require(relic >= 0, "It guards nothing");
    connector->onSaveGame();
    QString folder = root + "/save";
    for (int level = 0; level < 2; ++level) folder += "/" + QDir(folder).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Time).first();
    connector->onLoadGame(folder);
    game = manager.game();
    tales = game->legends();
    require(tales->coming() == 0 && game->overworld()->artifacts()[relic].beast == 0, "It is forgotten after loading");
    GameState::peaceful = false;
    for (int i = 0; i < 6 * Global::util->ticksPerDay && game->cm()->animalsByType("Goblin").isEmpty(); i += 50) advance(manager, 50);
    Monster* troll = nullptr;
    for (auto* monster : game->cm()->monsters()) if (monster->legend() == 0) troll = monster;
    require(troll && troll->isRaider(), "It never came");
    std::printf("%s, is here!%s\n", qPrintable(tales->announcement()), qPrintable(tales->stake()));
    require(tales->stake().contains(game->overworld()->artifacts()[relic].name), "Nobody says what can be won");
    std::printf("%s came with %d health\n", qPrintable(troll->name()), health(troll));

    // Whoever kills it is remembered and wins what it guarded.
    for (int i = 0; i < 400 && !troll->isDead(); ++i) troll->attack(DT_SLASH, AH_MIDDLE, 50, 60, troll->getPos(), game->gm()->gnomes().first()->id());
    const auto id = troll->id();
    advance(manager, 5);
    const auto held = game->overworld()->artifacts()[relic].held;
    require(!game->cm()->creature(id) && game->overworld()->beasts()[0].state == 2 && tales->coming() < 0, "Its death is not history");
    require(held && game->inv()->itemExists(held) && tales->isRelic(held) && tales->owned() == 1 && !tales->keeper(relic).isEmpty(), "It left no relic");
    require(!game->trade()->pieces(game->inv()->itemSID(held), game->inv()->materialSID(held)).contains(held), "A relic can be sold by mistake");
    for (auto text = tales->takeNews(); !text.isEmpty(); text = tales->takeNews()) std::printf("%s\n", qPrintable(text));
    Overworld copy;
    copy.load(game->overworld()->serialize());
    require(copy.artifacts()[relic].held == held, "The relic is not saved");

    // The leader of a raid drops what he carries. Behind closed gates monsters go home, and keep theirs.
    int theirs = -1;
    for (int i = 0; i < copy.artifacts().size(); ++i) if (copy.artifacts()[i].town >= 0) theirs = i;
    if (theirs >= 0) {
        auto* chief = game->cm()->monster(game->cm()->addCreature(CreatureType::MONSTER, "Goblin", game->gm()->gnomes().first()->getPos(), Gender::MALE, true, false, 1));
        const int plain = health(chief);
        chief->setRaider();
        std::printf("%s\n", qPrintable(tales->lead(*chief, theirs)));
        require(health(chief) > plain && chief->relic() == theirs, "The leader is like the others");
        for (int i = 0; i < 200; ++i) chief->attack(DT_SLASH, AH_MIDDLE, 50, 60, chief->getPos(), 0);
        advance(manager, 5);
        require(tales->owned() == 2, "The leader took it to the grave");
    }
    auto& last = game->overworld()->beast(1);
    last.kind = "iron titan"; last.strength = 7; last.state = 0;
    require(tales->arrive(1, game->gm()->gnomes().first()->getPos()), "No second one");
    for (auto* monster : game->cm()->monsters()) if (monster->legend() == 1) tales->left(*monster);
    require(tales->coming() < 0 && game->overworld()->beasts()[1].state == 0 && tales->owned() == (theirs >= 0 ? 2 : 1), "One that left counts as beaten");

    // A few fights. KNOMIRA_LEGENDS makes a table of all of them.
    const auto easy = hunt(manager, connector, "troll", 3, 1, "Chainmail");
    const auto hard = hunt(manager, connector, "golden colossus", 10, 1, "None", 4);
    std::printf("Eight in mail against a troll: %d left after %d ticks. Four without armor against the greatest colossus: %d left after %d\n", easy.left, easy.ticks, hard.left, hard.ticks);
    require(easy.won && easy.left >= 6 && !hard.won, "Monsters are too strong or too weak");
}

static void festivals(GameManager& manager, EventConnector* connector, const QString& root) {
    // Feelings: what happened last counts, bad ones too, and they pass.
    for (const auto& one : Feeling::table()) require(one.value && *one.text && one.days >= 0 && Feeling::find(one.id) == &one, "A feeling without meaning");
    Mood mood;
    mood.feel("raw", 0, 14400); mood.feel("cooked", 10, 14400);
    require(mood.all(20).size() == 1 && mood.target(20) == 56 && mood.target(20000) == 50, "Meals do not follow each other");
    mood.feel("feast", 0, 14400); mood.feel("supper", 0, 14400);
    require(mood.target(20) == 74, "Two feasts at once");
    float value = 50; for (int i = 0; i < 24; ++i) value = mood.after(value, 20);
    require(value == 74 && Mood::pace(value) == 95 && Mood::pace(85) == 90 && Mood::pace(50) == 100 && Mood::pace(10) == 110, "The mood does not settle");
    Mood copy; copy.load(mood.serialize()); require(copy.target(20) == 74, "Feelings are not saved");

    auto* game = fresh(manager, connector, 5);
    GameState::peaceful = true;   // no raid of its own comes in between
    const auto at = arena(game, 8);
    const auto rest = [&] { for (auto* gnome : game->gm()->gnomes()) for (auto need : {"Hunger", "Thirst", "Sleep"}) gnome->addNeed(need, 95); };
    const auto have = [](Gnome* gnome, const char* what) { for (const auto* one : gnome->mood().all(GameState::tick)) if (QString(one->id) == what) return true; return false; };
    for (auto* gnome : game->gm()->gnomes()) { gnome->forceMove(at); require(gnome->need("Happiness") == Mood::Normal, "A new settler has a mood already"); }
    rest();
    auto* feast = game->festivals();
    require(feast->automatic && !feast->on() && feast->planned().isEmpty(), "A feast from the start");
    while (game->inv()->numFoodItems()) { Position p = at; const auto id = game->inv()->getFoodItem(p); if (!id) break; game->inv()->destroyObject(id); }
    if (game->inv()->numFoodItems() < Festivals::FoodEach * 4) require(feast->hold().contains("not enough food"), "A feast without food");
    feast->cancel();
    for (int i = 0; i < 60; ++i) { game->inv()->createItem(at, "Bread", "Wheat"); game->inv()->createItem(at, "Wine", "Apple"); }
    require(feast->obstacle().isEmpty(), qPrintable("Why not? " + feast->obstacle()));
    require(feast->setPlace(at).contains("here"), "No place for it");

    // One evening. In the middle the colony is saved and loaded.
    std::printf("%s\n", qPrintable(feast->hold()));
    for (int i = 0; i < 2 * 14400 && !feast->on(); i += 30) { if (i % 1200 == 0) rest(); advance(manager, 30); }
    require(feast->on() && GameState::hour == Festivals::Begins, "It never began");
    rest();
    const int food = game->inv()->numFoodItems(), drink = game->inv()->numDrinkItems();
    advance(manager, 1200);
    int here = 0;
    for (auto* gnome : game->gm()->gnomes()) here += feast->there(gnome->getPos());
    std::printf("%s Food %d to %d, drink %d to %d\n", qPrintable(feast->status()), food, game->inv()->numFoodItems(), drink, game->inv()->numDrinkItems());
    require(here >= 3 && game->inv()->numFoodItems() <= food - 4 && game->inv()->numDrinkItems() <= drink - 4, "Nobody eats, drinks or comes");
    const auto before = feast->serialize();
    connector->onSaveGame();
    QString folder = root + "/save";
    for (int level = 0; level < 2; ++level) folder += "/" + QDir(folder).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Time).first();
    connector->onLoadGame(folder);
    game = manager.game(); feast = game->festivals();
    require(feast->serialize() == before && feast->on(), "The feast is not saved");
    GameState::peaceful = true;
    while (!feast->takeNews().isEmpty()) {}
    advance(manager, 1500);
    require(!feast->on(), "It never ends");
    const auto told = feast->takeNews();
    std::printf("%s\n", qPrintable(told));
    require(told.contains("4 of 4") && feast->planned().isEmpty(), "Somebody missed it");
    for (auto* gnome : game->gm()->gnomes()) require(have(gnome, "feast") && have(gnome, "cooked"), "Nobody remembers it");
    rest(); advance(manager, 3 * 600);
    for (auto* gnome : game->gm()->gnomes()) { require(gnome->need("Happiness") > Mood::Normal, "They are not happier"); std::printf("%s %d: %s\n", qPrintable(gnome->name()), gnome->need("Happiness"), qPrintable(LifeBoard::reasons(*gnome))); }

    // Won battles and dead legends call for one, a siege does not. With feasts off nothing does.
    std::vector<SquadRows::Row> rows;
    LifeBoard::rows(game, rows);
    require(rows.size() == 3 + 4u, "The list misses somebody");
    for (const auto& row : rows) { int width = 0; for (const auto& cell : row.cells) width += cell.width; require(width == SquadRows::Units, "A row does not fit"); }
    LifeBoard life;
    const auto kill = [&](int count) {
        QList<Monster*> foes;
        const auto spot = game->gm()->gnomes().first()->getPos();
        for (int i = 0; i < 3; ++i) { auto* foe = game->cm()->monster(game->cm()->addCreature(CreatureType::MONSTER, "Goblin", spot, Gender::MALE, true, false, 1)); foe->setRaider(); foes << foe; }
        advance(manager, 31);
        QList<unsigned int> ids; for (auto* foe : foes) ids << foe->id();
        for (int i = 0; i < 3; ++i) if (auto* foe = game->cm()->monster(ids[i])) {
            if (i < count) for (int n = 0; n < 200; ++n) foe->attack(DT_SLASH, AH_MIDDLE, 50, 60, foe->getPos(), 0);
            else game->cm()->removeCreature(ids[i]);
        }
        advance(manager, 62);
    };
    life.act(game, "feast2", "feast_auto"); kill(3); require(feast->planned().isEmpty(), "They celebrate although they should not");
    life.act(game, "feast2", "feast_auto"); kill(1); require(feast->planned().isEmpty(), "One dead goblin is no victory");
    kill(3); require(feast->planned() == "victory" && have(game->gm()->gnomes().first(), "victory"), "Nobody celebrates a victory");
    feast->suggest("harvest"); require(feast->planned() == "victory", "The lesser reason wins");
    feast->suggest("legend"); require(feast->planned() == "legend", "A legend is worth less than goblins");
    life.act(game, "feast2", "feast_cancel"); require(feast->planned().isEmpty(), "It is still planned");

    // Raiders end it, and who was there too shortly remembers nothing new.
    for (int i = 0; i < 80; ++i) { game->inv()->createItem(at, "Bread", "Wheat"); game->inv()->createItem(at, "Wine", "Apple"); }
    life.act(game, "feast2", "feast_hold");
    for (int i = 0; i < 2 * 14400 && !feast->on(); i += 30) { if (i % 1200 == 0) rest(); advance(manager, 30); }
    require(feast->on(), "The second one never began");
    while (!feast->takeNews().isEmpty()) {}
    kill(3);
    require(!feast->on() && feast->takeNews().contains("Danger"), "They dance while raiders come");
    std::puts("Feasts and moods work");
}

static void kingdoms(GameManager& manager, EventConnector* connector, const QString& root) {
    Global::newGameSettings->setNumGnomes(9);
    if (manager.game()) connector->onEndGame();
    Global::repeatableRandom = true;
    std::srand(120531);
    connector->onStartNewGame();
    Global::newGameSettings->setNumGnomes(4);
    auto* game = manager.game();
    GameState::peaceful = false;
    game->nm()->adopt();
    auto* inv = game->inv();
    auto* talk = game->diplomacy();
    auto& world = *game->overworld();
    const auto at = arena(game, 14);
    const auto rest = [&] { for (auto* gnome : manager.game()->gm()->gnomes()) for (auto need : {"Hunger", "Thirst", "Sleep"}) gnome->addNeed(need, 95); };
    const auto pass = [&](int ticks) { for (int i = 0; i < ticks; i += 200) { rest(); advance(manager, 200); } };
    const auto told = [&] { QString all; bool urgent = false; for (auto one = talk->takeNews(urgent); !one.isEmpty(); one = talk->takeNews(urgent)) { std::printf("  %s\n", qPrintable(one)); all += one + "\n"; } return all; };
    const auto clear = [&] { const auto all = game->cm()->monsters(); for (auto* one : all) game->cm()->removeCreature(one->id()); };
    int foe = -1, dead = -1, ally = -1;
    for (const auto& one : game->nm()->kingdoms()) {
        const auto& realm = world.realms()[one.realm];
        std::printf("%s, %s, %d hours, foe %d, liked %d, temper %d%s\n", qPrintable(one.name), qPrintable(Overworld::folkName(realm.folk)), one.distance, realm.foe, realm.toPlayer, realm.temper, realm.hub ? ", trade city" : "");
        if (realm.foe && realm.folk != People::undead() && foe < 0) foe = one.realm;
        if (realm.foe && realm.folk == People::undead()) dead = one.realm;
        if (!realm.foe && !realm.hub && one.distance <= Diplomacy::Near && ally < 0) ally = one.realm;
    }
    require(foe >= 0 && ally >= 0 && talk->hostile(foe) && !talk->hostile(ally), "A world without friend and foe");
    for (auto& one : game->nm()->kingdoms()) one.nextRaid = GameState::tick + 4000 * 14400ull;

    // Every way to come here is used by somebody, and the wild ones only later.
    {
        const auto kept = world.realms()[foe];
        auto& realm = world.realms()[foe];
        QSet<QString> seen, early;
        for (int year : {1, 9}) for (int temper : {20, 90}) for (int liked : {-30, -90}) {
            GameState::year = year; realm.temper = temper; realm.toPlayer = liked;
            for (int i = 0; i < 200; ++i) { const QString id = talk->plan(foe).id; seen << id; if (year == 1) early << id; }
        }
        require(seen.size() == RaidPlan::table().size() && early.size() == 2, "A kind of raid nobody sends, or too much in the first year");
        GameState::year = 9;
        if (dead >= 0) for (int i = 0; i < 100; ++i) require(!talk->plan(dead).thieves && !talk->plan(dead).captain, "The dead steal");
        GameState::year = 1; realm = kept;
    }

    // Thieves take what is worth most and run. One who is caught gives it back.
    QList<QPair<Position, bool>> field;
    for (int y = 0; y < 2; ++y) for (int x = 0; x < 3; ++x) field.append({Position(at.x + x, at.y + y, at.z), true});
    game->spm()->addStockpile(field.first().first, field);
    auto* pile = game->spm()->getStockpileAtPos(field.first().first);
    require(pile, "No stockpile");
    const auto fill = [&] { for (int f = 0; f < 6; ++f) for (int i = 0; i < 4; ++i) { const auto id = inv->createItem(field[f].first, "Statuette", "Gold"); inv->setQuality(id, 2); if (inv->itemExists(id)) pile->insertItem(field[f].first, id); } };
    fill();
    const auto stored = [&] { return int(inv->tradeInventory("Statuette", "Gold").size()); };
    const int before = stored();
    require(before >= 12, "The stockpile is empty");
    for (auto* gnome : game->gm()->gnomes()) gnome->forceMove(Position(at.x + 13, at.y, at.z));
    const auto thief = [&](int n) { QList<unsigned int> out; for (int i = 0; i < n; ++i) { Position p(at.x + 1, at.y - 2, at.z); const auto id = game->cm()->addCreature(CreatureType::MONSTER, "Goblin", p, Gender::MALE, true, false, 1); game->cm()->monster(id)->setRaider(); game->cm()->monster(id)->setThief(); out << id; } return out; };
    talk->arrived(foe, 1);
    const auto first = thief(1).first();
    for (int i = 0; i < 600 && game->cm()->monster(first)->booty().isEmpty(); ++i) advance(manager, 1);
    require(game->cm()->monster(first)->booty().size() == Monster::Pieces && game->cm()->monster(first)->isLeaving() && stored() == before - Monster::Pieces, "The thief took nothing, or more than he can carry");
    {
        QVariantMap out, again;
        game->cm()->monster(first)->serialize(out);
        Monster copy(out, game);
        copy.serialize(again);
        require(again.value("Booty") == out.value("Booty") && copy.isThief() && copy.isLeaving(), "The booty is not saved");
    }
    for (int i = 0; i < 14400 && game->cm()->monster(first); i += 50) { rest(); advance(manager, 50); }
    require(!game->cm()->monster(first), "The thief never left");
    advance(manager, 60);
    require(told().contains("got away with 3 pieces"), "Nobody noticed the theft");
    const auto second = thief(1).first();
    for (int i = 0; i < 600 && game->cm()->monster(second)->booty().isEmpty(); ++i) advance(manager, 1);
    require(stored() < before - Monster::Pieces, "The second thief found nothing");
    for (int i = 0; i < 200; ++i) game->cm()->monster(second)->attack(DT_SLASH, AH_MIDDLE, 50, 60, game->cm()->monster(second)->getPos(), 0);
    advance(manager, 5);
    require(!game->cm()->monster(second) && int(inv->itemCount("Statuette", "Gold")) == before - Monster::Pieces, "What he took is gone with him");
    clear(); told();

    // An army runs when its captain falls. A siege has more patience than others.
    talk->arrived(foe, 8);
    QList<unsigned int> army;
    for (int i = 0; i < 8; ++i) { Position p(at.x + 1, at.y - 2, at.z); const auto id = game->cm()->addCreature(CreatureType::MONSTER, "Goblin", p, Gender::MALE, true, false, 1); game->cm()->monster(id)->setRaider(); army << id; }
    const int plain = health(game->cm()->monster(army[0]));
    game->cm()->monster(army[0])->setCaptain("Gruk Longtooth");
    require(health(game->cm()->monster(army[0])) > plain && game->cm()->monster(army[0])->relic() < 0, "The captain is like the others");
    for (int i = 0; i < 300; ++i) game->cm()->monster(army[0])->attack(DT_SLASH, AH_MIDDLE, 50, 60, game->cm()->monster(army[0])->getPos(), 0);
    advance(manager, 5);
    int run = 0; for (auto* one : game->cm()->monsters()) run += one->isLeaving();
    require(told().contains("Gruk Longtooth") && run >= 2, "Nobody cares about the captain");
    clear(); advance(manager, 60);
    {
        auto* one = game->cm()->monster(game->cm()->addCreature(CreatureType::MONSTER, "Goblin", at, Gender::MALE, true, false, 1));
        one->setRaider(); one->setPatience(3);
        QVariantMap out; one->serialize(out);
        out["BlockedSince"] = QVariant::fromValue(quint64(1)); GameState::tick = 2 * 14400; out["ID"] = one->id();
        Monster copy(out, game); QVariantMap again; copy.serialize(again);
        require(again.value("Patience").toInt() == 3, "The siege is not saved");
    }
    clear();

    // A demand. Whoever pays is left alone, raiders on the way turn back, and the peace holds.
    GameState::year = 3;
    for (int i = 0; i < 30; ++i) inv->createItem(at, "Statuette", "Pine");
    game->trade()->book(500);
    const auto raid = [&](int realm) { for (const auto& one : game->nm()->kingdoms()) if (one.realm == realm) game->em()->addRaidEvent(one); };
    int tries = 0;
    while (!talk->demands(foe) && ++tries < 200) {}
    require(tries < 200 && talk->messages().size() == 1 && told().contains("wants"), "Nobody asks for tribute");
    require(talk->demands(foe) && talk->messages().size() == 1, "They do not wait for the answer");
    if (dead >= 0) for (int i = 0; i < 50; ++i) require(!talk->demands(dead), "The dead ask for money");
    std::vector<SquadRows::Row> rows;
    const auto fits = [&] { rows.clear(); KingdomBoard::rows(game, rows); for (const auto& row : rows) { int width = 0; for (const auto& cell : row.cells) { width += cell.width; require(cell.text.size() * 8 <= size_t(cell.width) * 11 / 10 + 40 || cell.width > 300, ("A text is too long: " + cell.text).c_str()); } require(width == SquadRows::Units, "A row does not fit"); } };
    fits();
    raid(foe);
    require(game->em()->nextRaid() && game->em()->raidFrom() == foe, "Nobody is on the way");
    const int had = talk->means(), price = talk->messages().first().amount;
    const auto key = QString("msg:%1").arg(talk->messages().first().id);
    std::printf("%s\n", qPrintable(KingdomBoard::act(game, key, "msg_yes")));
    require(talk->peace(foe) && !talk->hostile(foe) && talk->messages().isEmpty() && !game->em()->nextRaid(), "Paid for nothing");
    require(talk->means() <= had - price && talk->means() >= had - price - 200, "The price is wrong");
    told(); fits();
    for (auto& one : game->nm()->kingdoms()) if (one.realm == foe) one.nextRaid = GameState::tick;
    pass(400);
    require(!game->em()->nextRaid() && talk->messages().isEmpty(), "They come in spite of the truce");
    require(talk->askPeace(foe).contains("not your enemies") && talk->truceEnds(foe) > GameState::tick, "Two truces at once");

    // Friends at war. Goods, then fighters, who come home with a tale. Helping against somebody we have a truce with ends it.
    world.realms()[ally].toPlayer = 45;
    QVariantMap map = world.serialize();
    auto wars = map["Wars"].toList();
    wars = QVariantList{QVariant(QVariantList{"Test War", ally, foe, world.year(), 1, 0, 0})};
    map["Wars"] = wars;
    require(world.load(map) && world.atWar(ally, foe), "No war");
    require(KingdomBoard::wars(game, ally).startsWith("At war"), "The list does not know the war");
    QList<QPair<Position, bool>> larder;
    for (int y = 0; y < 2; ++y) for (int x = 4; x < 10; ++x) larder.append({Position(at.x + x, at.y + y, at.z), true});
    game->spm()->addStockpile(larder.first().first, larder);
    const auto put = [&](int f, const char* item, const char* material, int count) { auto* heap = game->spm()->getStockpileAtPos(larder[f].first); for (int i = 0; i < count; ++i) heap->insertItem(larder[f].first, inv->createItem(larder[f].first, item, material)); };
    const auto stock = [&] { for (int f = 0; f < 12; ++f) put(f, f % 2 ? "Bread" : "Wine", f % 2 ? "Wheat" : "Apple", 10); };
    stock();
    std::printf("Larder: %d food, %d drink\n", int(inv->tradeInventory("Bread", "Wheat").size()), int(inv->tradeInventory("Wine", "Apple").size()));
    bool goods = false, fighters = false;
    QVariantMap ask, call;
    for (int i = 0; i < 400 && !(goods && fighters); ++i) {
        talk->season();
        for (const auto& one : talk->messages()) { if (one.kind == Diplomacy::GOODS && one.realm == ally) { goods = true; ask = talk->serialize(); } if (one.kind == Diplomacy::FIGHTERS && one.realm == ally) { fighters = true; call = talk->serialize(); } }
        const auto all = talk->messages(); for (const auto& one : all) talk->refuse(one.id);
    }
    require(goods && fighters, "Friends never ask for help");
    told();
    world.realms()[ally].toPlayer = 45;
    talk->load(ask);
    require(talk->serialize() == ask, "Messengers are not saved");
    Diplomacy::Message want; for (const auto& one : talk->messages()) if (one.kind == Diplomacy::GOODS) want = one;
    fits();
    std::printf("%s %s\n", qPrintable(talk->text(want)), qPrintable(talk->obstacle(want)));
    require(talk->obstacle(want).isEmpty(), "They ask for what is not there");
    talk->accept(want.id);
    require(world.realms()[ally].toPlayer == 60 && world.wars().first().wonA == 1 && !talk->peace(foe) && talk->hostile(foe), "The help changed nothing, or nobody minds");
    require(told().contains("The peace is over"), "The broken truce is a secret");
    const auto brave = game->gm()->gnomes();
    for (int i = 0; i < 4; ++i) { Gear::give(game, brave[i], {"Sword", "None"}); }
    talk->load(call);
    for (const auto& one : talk->messages()) if (one.kind == Diplomacy::FIGHTERS) want = one;
    fits();
    require(talk->obstacle(want, 2).contains("weapon"), "They go without weapons");
    for (int i = 0; i < 6; ++i) { inv->createItem(at, "Sword", QList<unsigned int>{inv->createItem(at, "SwordBlade", "Iron"), inv->createItem(at, "Hilt", "Oak")}); }
    for (int i = 0; i < 40; ++i) { for (int n = 0; n < 4; ++n) brave[n]->armNow(); pass(200); }
    std::printf("Fighters: %s\n", qPrintable(talk->obstacle(want, 2)));
    require(talk->obstacle(want, 2).isEmpty(), "Armed settlers cannot go");
    require(!talk->obstacle(want, 7).isEmpty(), "Everybody leaves");
    talk->accept(want.id, 2);
    require(game->caravans()->all().size() == 1 && game->caravans()->all().first().against == foe, "Nobody went to war");
    const int people = int(game->gm()->gnomes().size()), liked = world.realms()[ally].toPlayer;
    for (int i = 0; i < 40000 && game->caravans()->all().first().state == Caravans::LEAVING; i += 200) pass(200);
    require(game->caravans()->all().first().state == Caravans::OUTWARD, "They never left");
    require(Caravans(game).serialize() != game->caravans()->serialize() && game->caravans()->serialize()["All"].toList().first().toMap()["Against"].toInt() == foe, "The war party is not saved");
    for (int i = 0; i < 60000 && !game->caravans()->all().isEmpty(); i += 200) { game->caravans()->hurry(2000); pass(200); }
    require(game->caravans()->all().isEmpty() && int(game->gm()->gnomes().size()) == people && world.realms()[ally].toPlayer >= liked + 10, "They did not come home, or nobody thanks them");
    std::printf("%s\n", qPrintable(game->caravans()->reports().first()));
    require(game->caravans()->reports().first().contains("battle"), "They have nothing to tell");

    // Friends against raiders: called ones always come, and at least one raider gets through.
    world.realms()[ally].toPlayer = 30;
    require(talk->askHelp(ally).contains("on the way"), "Help against nobody");
    raid(foe);
    require(talk->askHelp(ally).contains("well enough"), "Strangers help");
    world.realms()[ally].toPlayer = 50;
    require(talk->askHelp(ally).contains("sends fighters") && talk->helper() == ally && world.realms()[ally].toPlayer == 40, "Friends do not help");
    const int left = talk->arriving(foe, 9);
    require(left >= 1 && left <= 6 && talk->helper() < 0 && talk->arriving(foe, 1) == 1, "The help is worth nothing, or too much");
    int own = 0; world.realms()[ally].toPlayer = 90; for (int i = 0; i < 100; ++i) own += talk->arriving(foe, 9) < 9;
    require(own > 20 && own < 100, "An ally never comes by himself, or always");
    game->em()->recallRaid(foe); told();

    // Peace. Beaten enemies want it, and after enough truces it lasts and opens their gates.
    game->trade()->book(100000);
    const int shy = talk->odds(foe);
    for (int n = 0; n < 3; ++n) { talk->arrived(foe, 1); Position p(at.x + 1, at.y - 2, at.z); auto* one = game->cm()->monster(game->cm()->addCreature(CreatureType::MONSTER, "Goblin", p, Gender::MALE, true, false, 1)); one->setRaider(); for (int i = 0; i < 200; ++i) one->attack(DT_SLASH, AH_MIDDLE, 50, 60, one->getPos(), 0); pass(200); }
    require(talk->odds(foe) >= qMin(95, shy + 40) && (dead < 0 || talk->askPeace(dead).contains("dead")), "Beating them changes nothing");
    const int rich = talk->means();
    std::printf("Odds %d, now %d. %s\n", shy, talk->odds(foe), qPrintable(talk->askPeace(foe)));
    require(talk->asked(foe) && talk->means() == rich - talk->price(foe), "No messenger");
    fits();
    for (int round = 0; round < 60 && !talk->lasting(foe); ++round) {
        auto state = talk->serialize();
        if (talk->peace(foe)) state["Truce"] = QVariantList{QVariant(QVariantList{foe, QVariant::fromValue(quint64(1))})};
        else if (talk->asked(foe)) { auto away = state["Envoys"].toList().first().toList(); away[1] = QVariant::fromValue(quint64(1)); state["Envoys"] = QVariantList{QVariant(away)}; }
        else { state["Refused"] = QVariantList(); }
        talk->load(state);
        advance(manager, 60);
        if (!talk->peace(foe) && !talk->asked(foe)) talk->askPeace(foe);
    }
    told();
    require(talk->lasting(foe) && !talk->hostile(foe), "There is never real peace");
    bool open = false; for (int town : game->caravans()->towns()) open |= world.towns()[town].realm == foe;
    require(open, "Peace, but their gates are closed");
    fits();
    const auto last = talk->serialize();
    connector->onSaveGame();
    QString folder = root + "/save";
    for (int level = 0; level < 2; ++level) folder += "/" + QDir(folder).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Time).first();
    connector->onLoadGame(folder);
    require(manager.game()->diplomacy()->serialize() == last && manager.game()->diplomacy()->lasting(foe), "The peace is not saved");
    std::puts("Kingdoms ask, thank, steal and make peace");
}

// The same seed leads to the same ground, trees, plants and animals, whatever the clock says.
static void sameMap(GameManager& manager, EventConnector* connector) {
    const auto look = [&] {
        if (manager.game()) connector->onEndGame();
        Global::repeatableRandom = false;
        Global::reseedRandom();
        connector->onStartNewGame();
        auto* game = manager.game();
        require(game && !Global::repeatableRandom, "Could not start, or chance stays frozen");
        QCryptographicHash sum(QCryptographicHash::Md5);
        for (const auto& tile : game->w()->world()) { const quint32 v[] = {quint32(tile.wallType), quint32(tile.floorType), tile.wallMaterial, tile.floorMaterial}; sum.addData(QByteArrayView(reinterpret_cast<const char*>(v), sizeof v)); }
        for (auto& plant : game->w()->plants()) sum.addData((plant.plantID() + plant.getPos().toString()).toUtf8());
        QStringList beasts;
        for (auto* animal : game->cm()->animals()) beasts << animal->species() + animal->getPos().toString();
        beasts.sort();
        sum.addData(beasts.join(' ').toUtf8());
        std::printf("Map: %d plants, %d animals, %s\n", int(game->w()->plants().size()), int(beasts.size()), sum.result().toHex().constData());
        return sum.result();
    };
    require(look() == look(), "The same seed gives another map");
    // What comes in a raid is up to the kingdom that sends it.
    auto* game = manager.game();
    auto& world = *game->overworld();
    GameState::peaceful = false;
    int seen = 0;
    QSet<QString> kinds;
    // One of them belongs to the Wolfkin now.
    for (auto& realm : world.realms()) if (realm.foe && realm.fell < 0 && realm.folk == People::find("goblins")) { realm.folk = People::find("wolfkin"); break; }
    for (int i = 0; i < world.realms().size(); ++i) {
        if (!world.realms()[i].foe || world.realms()[i].fell >= 0) continue;
        NeighborKingdom from;
        from.type = KingdomType::GOBLIN;
        from.realm = i;
        from.name = world.realms()[i].name;
        from.distance = 0;
        const int before = int(game->cm()->monsters().size());
        game->em()->addRaidEvent(from);
        for (int n = 0; n < 200 && game->cm()->monsters().size() == before; ++n) advance(manager, 1);
        const auto host = world.host(i);
        const int came = int(game->cm()->monsters().size()) - before;
        require(came >= 1 && came <= GameState::year + 1 + qMax(1, (GameState::year + 1) / 2), "The wrong number of raiders");
        for (auto* raider : game->cm()->monsters()) { require(raider->isRaider(), "Not a raider"); kinds.insert(raider->name()); }
        std::printf("%s (%s, x%.1f, gear %+d): %d raiders\n", qPrintable(from.name), qPrintable(Overworld::folkName(world.realms()[i].folk)), host.size, host.gear, came);
        ++seen;
        // The next ones leave the colony some days of rest.
        auto* talk = game->diplomacy();
        require(came <= talk->most() && talk->calmUntil() > quint64(GameState::tick) + 6 * 14400, "Too many, or no rest after a raid");
        game->em()->addRaidEvent(from);
        const int now = int(game->cm()->monsters().size());
        advance(manager, 20);
        require(int(game->cm()->monsters().size()) == now && game->em()->recallRaid(i), "The next raid did not wait");
        auto state = talk->serialize(); state["Calm"] = 0; talk->load(state);
    }
    std::printf("Raiders: %s\n", qPrintable(QStringList(kinds.begin(), kinds.end()).join(", ")));
    require(seen > 1 && std::any_of(kinds.begin(), kinds.end(), [](const QString& name) { return name.startsWith("Wolfkin"); }), "Nobody raids, or under the wrong name");
}

static void packBeasts(GameManager& manager, EventConnector* connector, const QString& root) {
    auto* game = fresh(manager, connector, 5);
    const auto at = arena(game, 14);
    auto* inv = game->inv();
    auto* mil = game->mil();
    auto* packs = game->packs();
    packs->automatic = false;
    const auto crew = game->gm()->gnomes();
    auto *archer = crew[0], *medic = crew[1], *fighter = crew[2];
    const auto beast = [&](const char* kind, Gender gender, bool adult = true, bool tame = true) { return game->cm()->addCreature(CreatureType::ANIMAL, kind, at, gender, adult, tame, 1); };
    const auto run = [&](int ticks, bool fed = true) {
        for (int i = 0; i < ticks; i += 20) {
            for (auto* gnome : game->gm()->gnomes()) for (auto need : {"Hunger", "Thirst", "Sleep"}) if (fed || need == QString("Sleep")) gnome->addNeed(need, 100);
            advance(manager, 20);
        }
    };
    const auto until = [&](auto done, int most = 4000) { int waited = 0; for (; waited < most && !done(); waited += 20) run(20); return done() ? waited : -1; };

    // Who may carry.
    GameState::squadRules = true;
    for (auto* gnome : {archer, medic, fighter}) { gnome->forceMove(at); require(mil->moveGnomeDown(gnome->id()), "Could not form a squad"); }
    const auto squad = mil->getSquadForGnome(archer->id())->id;
    const auto yak = beast("Yak", Gender::MALE), calf = beast("Yak", Gender::MALE, false), wild = beast("Yak", Gender::MALE, true, false), llama = beast("Llama", Gender::MALE);
    require(!packs->take(calf, squad) && !packs->take(wild, squad) && !packs->take(yak, 1), "Took an unfit animal");
    require(packs->take(yak, squad) && !packs->take(llama, squad) && packs->beastOf(squad) == yak, "Wrong pack beast");
    GameState::battleBeasts = true;
    require(!game->combat()->enlist(yak, squad) && game->combat()->enlist(beast("Yak", Gender::MALE), squad), "A pack beast and a battle yak must be two animals");

    // It fills up while there is peace.
    Gear::give(game, archer, {"Crossbow", "None"});
    mil->setPost(archer->id(), SquadPost::of(SquadRole::RANGED));
    mil->setPost(medic->id(), SquadPost::of(SquadRole::MEDIC));
    const Position shelf(at.x + 3, at.y, at.z);
    inv->createItem(shelf, "Crossbow", QList<unsigned int>{inv->createItem(shelf, "CrossbowBow", "Iron"), inv->createItem(shelf, "CrossbowStock", "Oak")});
    for (int i = 0; i < 60; ++i) inv->createItem(shelf, "CrossbowBolt", "Iron");
    for (int i = 0; i < 12; ++i) inv->createItem(shelf, "Bandage", "Cotton");
    using P = Packs;
    const auto full = [&] { for (int kind = 0; kind < P::SUPPLIES; ++kind) if (packs->carried(squad, P::Supply(kind)) <= P::Keeps[kind] * 2 / 3) return false; return true; };
    const int filled = until([&] { return full() && archer->bolts() == Combat::BoltsCarried; }, 20000);
    std::printf("Pack beast filled after %d ticks: %d bolts, %d bandages, %d meals, %d drinks\n", filled, packs->carried(squad, P::BOLTS), packs->carried(squad, P::BANDAGES), packs->carried(squad, P::FOOD), packs->carried(squad, P::DRINK));
    require(filled >= 0, "The pack beast did not fill up");
    require(packs->carried(squad, P::BOLTS) <= P::Keeps[P::BOLTS] && SquadBoard::packHint(game, squad).contains("bolts"), "It carries too much");

    // Out with the squad it stays near, feeds them and hands over bolts.
    const auto post = mil->addPlace({Position(at.x + 12, at.y, at.z), Position(at.x + 12, at.y + 1, at.z), Position(at.x + 11, at.y, at.z)}, false);
    mil->setDuty(squad, {SquadDuty::DEFEND, post}, false);
    const auto near = [&] { return game->cm()->animal(yak)->getPos().distSquare(archer->getPos()) <= 9 && archer->getPos().distSquare(Position(at.x + 12, at.y, at.z)) <= 9; };
    require(until(near) >= 0, "The pack beast did not come along");
    require(until([&] { return !packs->lacks(*medic, P::BANDAGES); }) >= 0, "The medic got no bandages");
    fighter->addNeed("Hunger", 40); fighter->addNeed("Thirst", 40);
    const int meals = packs->carried(squad, P::FOOD);
    for (int i = 0; i < 200 && (fighter->need("Hunger") < 50 || fighter->need("Thirst") < 50); ++i) advance(manager, 1);
    require(fighter->need("Hunger") > 50 && fighter->need("Thirst") > 50 && packs->carried(squad, P::FOOD) == meals - 1, "Nobody was fed at his post");

    // In a fight the archer who runs low walks to the beast and shoots on.
    mil->onSetAttitude(squad, "Goblin", MilAttitude::ATTACK);
    while (archer->bolts() > 1) archer->spendBolt(archer->getPos(), true);
    for (auto id : inv->getClosestItems(at, true, QString("CrossbowBolt"), QString("any"), 1000)) inv->destroyObject(id);
    archer->forceMove(Position(at.x + 4, at.y, at.z));
    game->cm()->animal(yak)->forceMove(at);
    const auto goblin = game->cm()->addCreature(CreatureType::MONSTER, "Goblin", Position(at.x + 12, at.y + 2, at.z), Gender::MALE, true, false, 1);
    int waited = 0;
    bool walked = false;
    for (; waited < 400 && archer->bolts() < 10; ++waited) {
        advance(manager, 1);
        if (const auto* order = game->tactics()->order(*archer)) walked |= order->action == SquadRule::RESTOCK;
    }
    std::printf("Archer restocked to %d bolts after %d ticks, by order %d\n", archer->bolts(), waited, walked);
    require(archer->bolts() >= 10, "The archer did not restock");
    require(!game->cm()->animal(yak)->attackTarget(), "The pack beast fights");
    if (auto* m = game->cm()->monster(goblin)) game->cm()->removeCreature(m->id());

    // Carts: one spare animal for each, the herd keeps its breeders.
    for (int i = 0; i < 2; ++i) inv->createItem(shelf, "Cart", "Pine");
    for (int i = 0; i < 2; ++i) beast("Cow", Gender::FEMALE);
    beast("Cow", Gender::MALE);
    packs->automatic = true;
    run(620);
    int cows = 0;
    for (auto* animal : game->cm()->animals()) if (animal->species() == "Cow" && packs->has(animal->id())) ++cows;
    require(!cows, "The herd lost its breeders");
    for (int i = 0; i < 3; ++i) beast("Cow", Gender::FEMALE);
    run(620);
    require(packs->carters() == 2, "Not one animal for each cart");

    // Everything is there again after loading, and dropped when the beast dies.
    const int bolts = packs->carried(squad, P::BOLTS), bandages = packs->carried(squad, P::BANDAGES), food = packs->carried(squad, P::FOOD);
    connector->onSaveGame();
    QString folder = root + "/save";
    for (int level = 0; level < 2; ++level) {
        const auto entries = QDir(folder).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Time);
        require(!entries.isEmpty(), "No save was written");
        folder += "/" + entries.first();
    }
    connector->onEndGame();
    connector->onLoadGame(folder);
    game = manager.game();
    require(game, "Could not load the save");
    packs = game->packs(); inv = game->inv(); mil = game->mil();
    std::printf("Pack beast %u was %u, %d carters, %d/%d %d/%d %d/%d\n", packs->beastOf(squad), yak, packs->carters(), packs->carried(squad, P::BOLTS), bolts, packs->carried(squad, P::BANDAGES), bandages, packs->carried(squad, P::FOOD), food);
    require(packs->beastOf(squad) == yak && packs->carters() == 2 && packs->carried(squad, P::BOLTS) == bolts && packs->carried(squad, P::BANDAGES) == bandages &&
            packs->carried(squad, P::FOOD) == food, "The pack beast lost something in the save");
    require(food > 0, "Nothing left to check");
    const auto load = packs->duty(yak)->load;
    auto* carrier = game->cm()->animal(yak);
    while (!(saved(carrier).value("Anatomy").toMap().value("Status").toUInt() & AS_DEAD)) carrier->attack(DT_BLUNT, AH_HIGH, 500, 30, at, 0);
    advance(manager, 5);
    require(!packs->beastOf(squad), "A dead beast is still on duty");
    for (auto id : load) require(!inv->itemExists(id) || !inv->isHeldBy(id) || inv->isHeldBy(id) != yak, "Its load is gone with it");

    // The button goes through what is there.
    SquadBoard board;
    const auto key = SquadBoard::key("squad", squad);
    require(board.act(game, key, "pack_beast", 1).contains("carries supplies") && packs->beastOf(squad), "The button found no beast");
    for (int i = 0; i < 4 && packs->beastOf(squad); ++i) board.act(game, key, "pack_beast", 1);
    require(!packs->beastOf(squad), "The button never sends it home");
    std::puts("Pack beasts: PASS");
}

static void handCarts(GameManager& manager, EventConnector* connector, const QString& root) {
    auto* game = fresh(manager, connector, 5);
    const auto at = arena(game, 14);
    auto* inv = game->inv();
    auto* mil = game->mil();
    auto* packs = game->packs();
    packs->automatic = false;
    const auto crew = game->gm()->gnomes();
    auto *archer = crew[0], *medic = crew[1], *fighter = crew[2];
    const auto run = [&](int ticks) {
        for (int i = 0; i < ticks; i += 20) {
            for (auto* gnome : game->gm()->gnomes()) for (auto need : {"Hunger", "Thirst", "Sleep"}) gnome->addNeed(need, 100);
            advance(manager, 20);
        }
    };
    const auto until = [&](auto done, int most = 4000) { int waited = 0; for (; waited < most && !done(); waited += 20) run(20); return done() ? waited : -1; };
    const Position shelf(at.x + 3, at.y, at.z);
    GameState::squadRules = true;
    for (auto* gnome : {archer, medic, fighter}) { gnome->forceMove(at); require(mil->moveGnomeDown(gnome->id()), "Could not form a squad"); }
    const auto squad = mil->getSquadForGnome(archer->id())->id;
    SquadBoard board;
    const auto key = SquadBoard::key("squad", squad);
    QList<unsigned int> herd;
    for (auto* animal : game->cm()->animals()) if (animal->isTame()) herd << animal->id();
    for (auto id : herd) game->cm()->removeCreature(id);
    require(board.act(game, key, "pack_beast", 1).contains("no free cart"), "Found a cart that is not there");
    const auto cart = inv->createItem(shelf, "Cart", "Pine");
    require(board.act(game, key, "pack_beast", 1).contains("A cart carries") && packs->cartOf(squad) == cart && !packs->takeCart(squad), "The squad got no cart");
    require(!inv->itemCount("Cart", "any") && packs->squadCarts() == 1, "Haulers could still take the cart");
    require(SquadBoard::pack(game, squad) == "Hand cart", "Wrong label");

    // Whoever has the rule fills it from the stores and brings it back.
    Gear::give(game, archer, {"Crossbow", "None"});
    mil->setPost(archer->id(), SquadPost::of(SquadRole::RANGED));
    mil->setPost(medic->id(), SquadPost::of(SquadRole::MEDIC));
    const Position store(at.x + 9, at.y, at.z);
    inv->createItem(shelf, "Crossbow", QList<unsigned int>{inv->createItem(shelf, "CrossbowBow", "Iron"), inv->createItem(shelf, "CrossbowStock", "Oak")});
    for (int i = 0; i < 60; ++i) inv->createItem(store, "CrossbowBolt", "Iron");
    for (int i = 0; i < 12; ++i) inv->createItem(store, "Bandage", "Cotton");
    using P = Packs;
    bool others = false, towed = false;
    const auto full = [&] {
        others |= packs->tows(archer->id()) || packs->tows(fighter->id());
        towed |= packs->tows(medic->id()) && medic->drag() == P::Drag;
        for (int kind = 0; kind < P::SUPPLIES; ++kind) if (packs->carried(squad, P::Supply(kind)) <= P::Keeps[kind] * 2 / 3) return false;
        return archer->bolts() == Combat::BoltsCarried;
    };
    const int filled = until(full, 20000);
    std::printf("Hand cart filled after %d ticks: %d bolts, %d bandages, %d meals, %d drinks\n", filled, packs->carried(squad, P::BOLTS), packs->carried(squad, P::BANDAGES), packs->carried(squad, P::FOOD), packs->carried(squad, P::DRINK));
    require(filled >= 0 && towed && !others, "The medic did not fill the cart");
    require(until([&] { return !packs->tows(medic->id()) && inv->getItemPos(cart).distSquare(shelf) <= 8; }) >= 0, "The cart did not come back");

    // Out with the squad.
    const auto post = mil->addPlace({Position(at.x + 12, at.y, at.z), Position(at.x + 12, at.y + 1, at.z), Position(at.x + 11, at.y, at.z)}, false);
    mil->setDuty(squad, {SquadDuty::DEFEND, post}, false);
    require(until([&] { return packs->tows(medic->id()) && inv->getItemPos(cart).distSquare(archer->getPos()) <= 9 && inv->getItemPos(cart).x >= at.x + 9; }) >= 0, "The cart did not come along");
    fighter->addNeed("Hunger", 40); fighter->addNeed("Thirst", 40);
    for (int i = 0; i < 200 && (fighter->need("Hunger") < 50 || fighter->need("Thirst") < 50); ++i) advance(manager, 1);
    require(fighter->need("Hunger") > 50 && fighter->need("Thirst") > 50, "Nobody was fed at the cart");

    // Everything is there again after loading.
    const int bolts = packs->carried(squad, P::BOLTS), bandages = packs->carried(squad, P::BANDAGES), food = packs->carried(squad, P::FOOD);
    connector->onSaveGame();
    QString folder = root + "/save";
    for (int level = 0; level < 2; ++level) {
        const auto entries = QDir(folder).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Time);
        require(!entries.isEmpty(), "No save was written");
        folder += "/" + entries.first();
    }
    const auto ids = QList<unsigned int>{archer->id(), medic->id(), fighter->id()};
    connector->onEndGame();
    connector->onLoadGame(folder);
    game = manager.game();
    require(game, "Could not load the save");
    packs = game->packs(); inv = game->inv(); mil = game->mil();
    archer = game->gm()->gnome(ids[0]); medic = game->gm()->gnome(ids[1]); fighter = game->gm()->gnome(ids[2]);
    require(packs->cartOf(squad) == cart && packs->carried(squad, P::BOLTS) == bolts && packs->carried(squad, P::BANDAGES) == bandages && packs->carried(squad, P::FOOD) == food &&
            inv->isUsedBy(cart), "The hand cart lost something in the save");
    require(until([&] { return packs->tows(medic->id()); }) >= 0, "Nobody pulls the cart after loading");

    // An enemy next to the medic: he lets go, and the archer walks to the cart for bolts.
    const Position there(at.x + 5, at.y, at.z);
    for (auto id : inv->getClosestItems(at, true, QString("CrossbowBolt"), QString("any"), 1000)) inv->destroyObject(id);
    mil->onSetAttitude(squad, "Goblin", MilAttitude::ATTACK);
    while (archer->bolts() > 1) archer->spendBolt(archer->getPos(), true);
    const auto stood = inv->getItemPos(cart);
    archer->forceMove(there);
    const auto goblin = game->cm()->addCreature(CreatureType::MONSTER, "Goblin", Position(medic->getPos().x, medic->getPos().y - 1, at.z), Gender::MALE, true, false, 1);
    advance(manager, 5);
    require(!packs->tows(medic->id()) && inv->getItemPos(cart).distSquare(stood) <= 2, "The medic did not drop the handles");
    int waited = 0;
    bool walked = false, again = false;
    for (; waited < 1500 && (archer->bolts() < 10 || !again); ++waited) {
        advance(manager, 1);
        if (const auto* order = game->tactics()->order(*archer)) walked |= order->action == SquadRule::RESTOCK;
        if (auto* m = game->cm()->monster(goblin); m && waited == 400) game->cm()->removeCreature(m->id());
        again |= packs->tows(medic->id());
    }
    std::printf("Archer restocked to %d bolts at the cart after %d ticks, by order %d, pulled again %d\n", archer->bolts(), waited, walked, again);
    require(archer->bolts() >= 10 && again, "The archer did not restock at the cart, or nobody took it again");

    // Given back, it is an ordinary cart and its load lies beside it.
    const auto load = packs->duty(cart)->load;
    require(!load.isEmpty() && board.act(game, key, "pack_beast", 1).contains("free for hauling") && !packs->cartOf(squad), "The button never gives it back");
    require(inv->itemCount("Cart", "any") == 1, "The cart stayed reserved");
    for (auto id : load) require(inv->itemExists(id) && !inv->isHeldBy(id), "The load is gone");
    // The squad is gone, so is its claim.
    require(packs->takeCart(squad), "Could not take it again");
    mil->removeSquad(squad);
    advance(manager, 5);
    require(!packs->squadCarts() && inv->itemCount("Cart", "any") == 1, "The cart still belongs to a squad that is gone");
    std::puts("Hand carts: PASS");
}

static void practice(GameManager& manager, EventConnector* connector) {
    auto* game = fresh(manager, connector, 7);
    const auto at = arena(game, 14);
    Position yard(at.x + 8, at.y, at.z);
    auto* mil = game->mil();
    const auto crew = game->gm()->gnomes();
    auto *archer = crew[0], *fighter = crew[1], *farmer = crew[2];
    for (auto* gnome : crew) gnome->forceMove(at);
    require(GameState::spareTraining == GameState::SQUADS && !GameState::squadRules, "Squads do not practise by default");
    require(mil->moveGnomeDown(archer->id()) && mil->moveGnomeDown(fighter->id()), "Could not form a squad");
    Gear::give(game, archer, {"Crossbow", "None"});
    game->inv()->createItem(at, "Crossbow", QList<unsigned int>{game->inv()->createItem(at, "CrossbowBow", "Iron"), game->inv()->createItem(at, "CrossbowStock", "Oak")});
    auto* ground = game->wsm()->addWorkshop("MeleeTraining", yard, 0);
    require(ground, "No training ground");
    const auto run = [&](int ticks) {
        for (int i = 0; i < ticks; i += 20) {
            for (auto* gnome : game->gm()->gnomes()) for (auto need : {"Hunger", "Thirst", "Sleep"}) gnome->addNeed(need, 100);
            advance(manager, 20);
        }
    };
    int waited = 0;
    for (; waited < 4000 && archer->equipment().rightHandHeld.item != "Crossbow"; waited += 100) run(100);
    require(archer->equipment().rightHandHeld.item == "Crossbow", "The archer has no crossbow");
    const auto xp = [](Gnome* gnome, const char* skill) { QVariantMap out; gnome->serialize(out); return out.value("Skills").toMap().value(skill).toInt(); };
    const int bow = xp(archer, "Crossbow"), club = xp(archer, "Melee"), sword = xp(fighter, "Melee"), dodge = xp(fighter, "Dodge"), peace = xp(farmer, "Melee");
    bool apart = false;
    int sessions = 0;
    for (int i = 0; i < 60; ++i) {
        run(100);
        const auto a = archer->getPos(), b = fighter->getPos();
        const bool both = archer->spends() == Producers::PRACTICE && fighter->spends() == Producers::PRACTICE;
        sessions += both;
        apart |= both && a != b && abs(a.x - yard.x) <= 2 && abs(b.x - yard.x) <= 2;
    }
    std::printf("Practice: crossbow +%d, archer's club +%d, sword +%d, dodge +%d, farmer +%d, both at it %d of 60\n", xp(archer, "Crossbow") - bow, xp(archer, "Melee") - club, xp(fighter, "Melee") - sword, xp(fighter, "Dodge") - dodge, xp(farmer, "Melee") - peace, sessions);
    require(xp(archer, "Crossbow") > bow + 10 && xp(archer, "Melee") == club && xp(fighter, "Melee") > sword + 10 && xp(fighter, "Dodge") > dodge + 10, "They did not practise");
    require(xp(farmer, "Melee") == peace && apart, "A farmer practised, or they share a tile");
    const auto spare = game->producers()->report(Producers::Crew);
    require(spare.percent(Producers::PRACTICE) > 10 && spare.looks > 100, "Practice is not in the numbers");

    // Dummies teach the basics only.
    const auto level = [&](Gnome* gnome, int value) { for (auto skill : {"Melee", "Crossbow", "Dodge"}) for (int points = 0; gnome->getSkillLevel(skill) < value; points += 50) gnome->setSkillLevel(skill, points); };
    level(fighter, Gnome::PracticeLevel);
    const int known = xp(fighter, "Melee");
    run(2000);
    require(xp(fighter, "Melee") == known && fighter->spends() != Producers::PRACTICE, "Dummies teach masters");

    // Everyone, then nobody.
    SquadBoard board;
    require(board.act(game, "practice", "practice_who", 1).contains("Everyone"), "Wrong answer");
    run(3000);
    require(xp(farmer, "Melee") > peace, "The farmer did not practise");
    require(board.act(game, "practice", "practice_who", 1).contains("Nobody"), "Wrong answer");
    run(400);
    const int stopped = xp(archer, "Crossbow");
    run(2000);
    require(xp(archer, "Crossbow") == stopped, "They still practise");
    QVariantMap saved;
    GameState::serialize(saved);
    require(saved.value("combatRules").toMap().value("SpareTraining").toInt() == GameState::NOBODY, "The choice is not saved");
    std::puts("Practice in free time: PASS");
}

static void townBell(GameManager& manager, EventConnector* connector) {
    auto* game = fresh(manager, connector, 5);
    const auto at = arena(game, 14);
    auto* bell = game->bell();
    auto* mil = game->mil();
    auto* inv = game->inv();
    const auto crew = game->gm()->gnomes();
    using B = TownBell;
    const auto run = [&](int ticks) {
        for (int i = 0; i < ticks; i += 20) {
            for (auto* gnome : game->gm()->gnomes()) for (auto need : {"Hunger", "Thirst", "Sleep"}) gnome->addNeed(need, 100);
            advance(manager, 20);
        }
    };
    const auto until = [&](auto done) { int waited = 0; for (; waited < 3000 && !done(); waited += 20) run(20); return done() ? waited : -1; };
    const auto here = [&] { int count = 0; for (auto* gnome : game->gm()->gnomes()) count += bell->gathered(gnome->getPos()); return count; };
    const auto scatter = [&] { for (int i = 0; i < 4; ++i) crew[i]->forceMove(Position(at.x + 11 + i % 2, at.y - 1 + i, at.z)); };

    require(bell->order().contains("Build an alarm bell") && bell->state() == B::QUIET, "Rang a bell that does not exist");
    // Placed in the open, not in a dining room.
    const auto item = inv->createItem(at, "AlarmBell", QList<unsigned int>{inv->createItem(at, "AlarmBellBell", "Iron"), inv->createItem(at, "AlarmBellBase", "Oak")});
    inv->pickUpItem(item, crew[0]->id());
    require(game->w()->constructItem("AlarmBell", at, 0, {item}, at), "The bell cannot stand in the open");
    inv->destroyObject(item); // as the builder does

    // Peace: the chosen settler rings, everyone comes, a squad on duty as well.
    GameState::squadRules = true;
    scatter();
    for (int i = 0; i < 2; ++i) require(mil->moveGnomeDown(crew[i]->id()), "Could not form a squad");
    const auto squad = mil->getSquadForGnome(crew[0]->id())->id;
    const auto post = mil->addPlace({Position(at.x + 12, at.y, at.z), Position(at.x + 12, at.y + 1, at.z)}, false);
    mil->setDuty(squad, {SquadDuty::DEFEND, post}, false);
    run(60);
    bell->setKeeper(crew[2]->id(), 0);
    require(bell->order().isEmpty() && bell->state() == B::ORDERED && bell->ringer() == crew[2]->id(), "The keeper was not sent");
    require(!bell->calls(*crew[3]), "Called before the bell rang");
    const int rang = until([&] { return bell->state() == B::RUNG; });
    const int came = until([&] { return here() == 4; });
    std::printf("Bell: rung after %d ticks, all four there after %d more. %s\n", rang, came, qPrintable(bell->status()));
    require(rang >= 0 && came >= 0, "Not everyone came to the bell");
    run(600);
    require(here() >= 3, "They did not stay");

    // Another place, and it is saved.
    require(!bell->setPlace(Position(at.x + 7, at.y, at.z)).isEmpty() && until([&] { return here() == 4 && !bell->gathered(at); }) >= 0, "They did not go to the gathering place");
    GameState::townBell = bell->serialize();
    TownBell again(game);
    again.init();
    require(again.state() == B::RUNG && again.place() == bell->place() && again.keeper() == crew[2]->id() && again.bell() == at && again.automatic, "The bell was not saved");
    bell->allClear();
    require(bell->state() == B::QUIET && !bell->calls(*crew[3]), "All clear did not end the call");
    // Forgotten calls end by themselves.
    bell->order();
    require(until([&] { return bell->state() == B::RUNG; }) >= 0, "Second ring failed");
    run(B::PeaceHours * 600 + 100);
    require(bell->state() == B::QUIET, "A forgotten call never ended");

    // A raid: the guards ring, those who fight stay out, the others gather until it is over.
    bell->setPlace(Position());
    bell->setKeeper(0, squad);
    scatter();
    const auto spawn = [&](const Position& where) {
        auto* m = game->cm()->monster(game->cm()->addCreature(CreatureType::MONSTER, "Goblin", where, Gender::MALE, true, false, 1));
        m->setRaider();
        return m;
    };
    bell->sheltered = true;
    // Far away and walled off by distance, so that nobody is attacked.
    Position edge(at.x > 32 ? 4 : 59, at.y > 32 ? 4 : 59, at.z);
    for (int i = 0; i < 40 && !game->w()->isWalkableGnome(edge); ++i) edge.x += at.x > 32 ? 1 : -1;
    auto* raider = spawn(edge);
    const auto id = raider->id();
    const auto still = [&] { if (auto* m = game->cm()->monster(id)) m->forceMove(edge); };
    still(); advance(manager, 60);
    require(bell->state() == B::QUIET, "Rang although the gates are shut");
    bell->sheltered = false;
    advance(manager, 31); still();
    require(bell->state() == B::ORDERED && (bell->ringer() == crew[0]->id() || bell->ringer() == crew[1]->id()), "The bell squad was not sent");
    for (int i = 0; i < 100 && bell->state() != B::RUNG; ++i) { advance(manager, 10); still(); }
    require(bell->state() == B::RUNG && bell->calls(*crew[2]) && bell->calls(*crew[3]) && !bell->calls(*crew[0]) && !bell->calls(*crew[1]), "The wrong people were called");
    bell->closing = true;
    require(!bell->calls(*crew[2]), "Called away while the gates are being closed");
    bell->closing = false;
    for (int i = 0; i < 200 && !(bell->gathered(crew[2]->getPos()) && bell->gathered(crew[3]->getPos())); ++i) { advance(manager, 10); still(); }
    require(bell->gathered(crew[2]->getPos()) && bell->gathered(crew[3]->getPos()) && !bell->gathered(crew[0]->getPos()), "They did not retreat to the bell");
    // The player ends it during the raid: no second ring by itself.
    bell->allClear();
    for (int i = 0; i < 12; ++i) { advance(manager, 10); still(); }
    require(bell->state() == B::QUIET, "Rang again after the player ended it");
    require(bell->order().isEmpty(), "Could not ring again by hand");
    // The ringer falls, someone else takes over.
    const auto fallen = bell->ringer();
    game->gm()->gnome(fallen)->attack(DT_BLUNT, AH_HIGH, 500, 500, at, 0);
    for (int i = 0; i < 200 && bell->state() != B::RUNG; ++i) { advance(manager, 10); still(); }
    require(bell->state() == B::RUNG && (!game->gm()->gnome(fallen) || game->gm()->gnome(fallen)->isDead()), "Nobody took over from the fallen ringer");
    game->cm()->removeCreature(id);
    advance(manager, 60);
    require(bell->state() == B::QUIET, "The call did not end with the raid");

    // The buttons.
    const auto press = [&](const char* what, unsigned int who = 0) { return BellControls::act(game, what, who, Position()); };
    press("bell_keeper"); require(BellControls::keeper(game) == "anyone", "Keeper was not cleared");
    press("bell_keeper", crew[3]->id()); require(bell->keeper() == crew[3]->id(), "Could not choose the selected settler");
    press("bell_keeper", crew[3]->id()); require(BellControls::keeper(game) == "anyone", "Keeper without a squad did not go back to anyone");
    press("bell_auto"); require(!bell->automatic, "Could not switch raids off");
    press("bell_ring"); require(bell->state() == B::ORDERED, "The button did not order a ring");
    press("bell_ring"); require(bell->state() == B::QUIET, "The button did not take it back");

    // Taken down, it can be used again.
    const bool taken = game->w()->deconstruct(at, at, false);
    std::printf("Bell taken down %d, in stock %d of %d\n", taken, int(inv->itemCount("AlarmBell", "any")), int(inv->itemCountWithInJob("AlarmBell", "any")));
    require(taken && inv->itemCount("AlarmBell", "any") == 1, "The bell was lost when taken down");
    advance(manager, 60);
    require(bell->bell().isZero() && bell->order().contains("Build"), "The bell still rings after it is gone");
    GameState::squadRules = false;
    std::puts("Bell: raid, relief, all clear and saving work");
}

static void squadScreen(GameManager& manager, EventConnector* connector) {
    auto* game = fresh(manager, connector, 5);
    const auto at = arena(game, 6);
    auto* mil = game->mil();
    const auto crew = game->gm()->gnomes();
    SquadBoard board;
    std::vector<SquadRows::Row> shown;
    while (!mil->squads().isEmpty()) mil->removeSquad(mil->squads().first().id);
    const auto find = [&](const std::string& row, const std::string& act) -> const SquadRows::Cell* {
        shown = board.rows(game);
        for (const auto& line : shown) if (line.key == row) for (const auto& cell : line.cells) if (cell.act == act) return &cell;
        return nullptr;
    };
    // Only what is on screen can be pressed.
    const auto press = [&](const std::string& row, const std::string& act, int step = 1) {
        require(find(row, act), ("No button " + row + " " + act).c_str());
        const auto hint = board.hint(game, row, act);
        require(!hint.isEmpty() && !hint.contains('$'), ("No explanation for " + act).c_str());
        return board.act(game, row, act, step);
    };
    const auto man = [&](int i) { return SquadBoard::key("settler", crew[i]->id()); };
    const auto text = [&](const std::string& row, const std::string& act) { const auto* cell = find(row, act); return cell ? cell->text : std::string("?"); };

    require(press(man(0), "move").contains("Add a squad first") && !find(man(0), "role"), "A settler without a squad has squad buttons");
    press("foot", "squad_new"); press("foot", "squad_new");
    const auto a = mil->squads()[0].id, b = mil->squads()[1].id;
    const auto first = SquadBoard::key("squad", a), second = SquadBoard::key("squad", b);
    press(man(0), "move"); press(man(1), "move"); press(man(2), "move", -1);
    require(mil->getSquadForGnome(crew[0]->id())->id == a && mil->squad(a)->gnomes.size() == 2 && mil->getSquadForGnome(crew[2]->id())->id == b, "Settlers are in the wrong squads");
    require(SquadBoard::summary(game) == "3 of 4 settlers are in 2 squads.", "Wrong summary");
    // The role goes along to another squad, and nobody is ever in two.
    press(man(0), "role", -1);
    require(game->tactics()->post(*mil->squad(a), crew[0]->id()).role == SquadRole::MEDIC, "Right-click did not choose the last role");
    press(man(0), "row");
    const bool back = game->tactics()->post(*mil->squad(a), crew[0]->id()).back;
    press(man(0), "move");
    require(mil->squad(a)->gnomes.size() == 1 && mil->squad(b)->gnomes.count(crew[0]->id()) == 1 && game->tactics()->post(*mil->squad(b), crew[0]->id()).role == SquadRole::MEDIC &&
            game->tactics()->post(*mil->squad(b), crew[0]->id()).back == back, "The role was lost on the way");
    require(!mil->moveGnomeDown(crew[0]->id()) && mil->squad(a)->gnomes.size() == 1, "A settler ended up in two squads");
    press(man(0), "move");
    require(!mil->getSquadForGnome(crew[0]->id()), "Could not leave the squads");
    press(man(0), "move"); press(man(0), "role"); press(man(0), "lead");
    require(game->tactics()->leader(*mil->squad(a)) == crew[0]->id() && text(man(0), "lead").find("(leads)") != std::string::npos, "He does not lead");

    require(SquadBoard::health(crew[0]) == 100 && find(man(0), "lead")->style == SquadRows::On && find(man(1), "lead")->style == SquadRows::Button, "A healthy settler looks hurt");

    // Gear forwards and back, then for everyone.
    press(man(0), "weapon"); press(man(0), "armor", -1);
    require(Gear::kitOf(game, crew[0]) == Gear::Kit{"Sword", "HeavyPlate"} && text(man(0), "armor") == "Heavy plate", "Wrong gear");
    press(first, "gear_same");
    require(Gear::kitOf(game, crew[1]) == Gear::Kit{"Sword", "HeavyPlate"}, "The squad did not get the leader's gear");
    press(man(3), "weapon", -1);
    require(Gear::kitOf(game, crew[3]).weapon == "Crossbow", "A settler without a squad could not get a weapon");

    // Duties, places and the raid order in both directions.
    const auto post = mil->addPlace({Position(at.x + 2, at.y, at.z)}, false);
    const auto round = mil->addPlace({Position(at.x + 3, at.y, at.z), Position(at.x + 4, at.y, at.z)}, true);
    press(first, "duty_set", -1); require(mil->squad(a)->duty == SquadDuty{SquadDuty::PATROL, round}, "Wrong duty going back");
    press(first, "duty_set", -1); require(mil->squad(a)->duty == SquadDuty{SquadDuty::DEFEND, post}, "Wrong second duty going back");
    press(first, "duty_alert"); require(mil->squad(a)->ownAlert && mil->squad(a)->alert.kind == SquadDuty::OFF, "No own raid order");
    press(first, "duty_alert", -1); require(!mil->squad(a)->ownAlert, "Raid order did not go back to as usual");
    press(first, "duty_alert", -1); require(mil->squad(a)->alert == SquadDuty{SquadDuty::PATROL, round}, "Raid order did not start over");
    const auto spot = SquadBoard::key("place", post);
    press(spot, "place_turn", -1); require(mil->place(post)->facing == 3, "The position did not turn back");
    press(spot, "place_remove"); require(!mil->place(post) && mil->squad(a)->duty == SquadDuty(), "Removed place is still used");
    press(first, "squad_raiders"); require(CombatControls::attacksRaiders(mil->squad(a)), "The squad does not attack raiders");
    press(first, "combat_retreat"); require(mil->squad(a)->retreats, "The squad does not retreat");
    require(press(second, "gear_same").size() > 0, "No answer");

    // Rules unfold under the settler. Back undoes forward, whatever the condition.
    press(man(1), "rules");
    const auto rules = [&] { return game->tactics()->post(*mil->squad(a), crew[1]->id()).list(); };
    const auto rule = [&](int i) { return SquadBoard::key("rule", crew[1]->id(), i); };
    const auto end = [&] { return rule(int(rules().size()) - 1) + ":end"; };
    press(end(), "rule_add");
    const int added = int(rules().size()) - 1;
    for (int i = 0; i < 20; ++i) {
        const auto before = rules();
        press(rule(added), "rule_if"); press(rule(added), "rule_if", -1);
        const auto now = rules();
        require(now[added].condition == before[added].condition && now[added].who == before[added].who, "Right-click does not undo a click on a condition");
        press(rule(added), "rule_if");
        press(rule(added), "rule_then"); press(rule(added), "rule_then", -1);
        require(rules()[added].action == before[added].action, "Right-click does not undo a click on an action");
        if (find(rule(added), "rule_number")) { press(rule(added), "rule_number"); press(rule(added), "rule_number", -1); }
    }
    press(rule(added), "rule_toggle"); require(!rules()[added].enabled, "The rule is still on");
    press(rule(added), "rule_up"); require(!rules()[added - 1].enabled, "The rule did not move up");
    press(rule(added - 1), "rule_remove"); require(int(rules().size()) == added, "The rule was not removed");
    press(end(), "rule_reset");
    press(man(1), "rules"); require(!find(rule(0), "rule_if"), "The rules did not fold away");

    // Bell keeper: anyone, squads, settlers.
    press("bell", "bell_keeper"); require(game->bell()->keeperSquad() == a, "The squad does not ring");
    press("bell", "bell_keeper", -1); press("bell", "bell_keeper", -1); require(game->bell()->keeper() == crew[3]->id(), "The last settler does not ring");
    press("top", "combat_rules"); require(GameState::squadRules, "Rules are off");
    press("top", "combat_rules");
    press("top", "gear_make"); require(!Gear::makes(), "Gear is still made"); press("top", "gear_make");

    // Deleting asks first and lets everyone go.
    press(first, "squad_delete"); require(mil->squad(a), "Deleted without asking");
    press(first, "combat_retreat"); press(first, "squad_delete"); require(mil->squad(a), "Another click did not take the question back");
    press(first, "squad_delete");
    require(!mil->squad(a) && !mil->getSquadForGnome(crew[0]->id()) && !mil->getSquadForGnome(crew[1]->id()), "Members of a deleted squad are still in it");
    press(man(0), "move"); require(mil->getSquadForGnome(crew[0]->id())->id == b && mil->squad(b)->gnomes.size() == 2, "Could not join another squad after that");
    advance(manager, 200);

    // Every cell of every row adds up to the same width or less.
    for (const auto& line : board.rows(game)) { int width = 0; for (const auto& cell : line.cells) width += cell.width; require(width <= SquadRows::Units, ("Row too wide: " + line.key).c_str()); }
    std::printf("Squad screen: %d rows, every button works both ways\n", int(board.rows(game).size()));
}

static QString encounter(GameManager& manager, EventConnector* connector, bool features, int seed, int raiders = 5, bool exhaustion = false, bool rules = false) {
    auto* game = fresh(manager, connector, seed);
    const auto battle = setup(game, features, raiders);
    GameState::exhaustion = exhaustion;
    GameState::squadRules = rules;
    for (int i = 0; i < qEnvironmentVariableIntValue("KNOMIRA_SWORDS"); ++i) {
        auto* gnome = game->gm()->gnomes()[3 - i];
        auto* inv = game->inv();
        const auto here = gnome->getPos();
        gnome->setSkillLevel("Melee", 400);
        Gear::give(game, gnome, {"Sword", "None"});
        inv->createItem(here, "Sword", QList<unsigned int>{inv->createItem(here, "SwordBlade", "Iron"), inv->createItem(here, "Hilt", "Oak")});
        gnome->armNow();
        require(gnome->equipment().rightHandHeld.item == "Sword", "Could not hand out a sword");
        if (!i) std::printf("Strength %d %d %d %d\n", game->gm()->gnomes()[0]->attribute("Str"), game->gm()->gnomes()[1]->attribute("Str"), game->gm()->gnomes()[2]->attribute("Str"), game->gm()->gnomes()[3]->attribute("Str"));
    }
    // KNOMIRA_WEAPON gives everyone one kind of weapon.
    if (const auto kind = qEnvironmentVariable("KNOMIRA_WEAPON"); !kind.isEmpty()) for (auto* gnome : game->gm()->gnomes()) {
        auto* inv = game->inv();
        const auto here = gnome->getPos();
        QList<unsigned int> parts;
        for (const auto& row : DB::selectRows("Items_Components", "ID", kind)) parts << inv->createItem(here, row.value("ItemID").toString(), QString("Iron"));
        gnome->setSkillLevel("Melee", 400);
        Gear::give(game, gnome, {kind, "None"});
        inv->createItem(here, kind, parts);
        gnome->armNow();
        require(gnome->equipment().rightHandHeld.item == kind, "Could not hand out the weapon");
    }
    // KNOMIRA_CROSSBOWS arms that many of the squad with one instead of a sword.
    for (int i = 0; i < qEnvironmentVariableIntValue("KNOMIRA_CROSSBOWS"); ++i) {
        auto* gnome = game->gm()->gnomes()[3 - i];
        auto* inv = game->inv();
        const auto here = gnome->getPos();
        Gear::give(game, gnome, {"Crossbow", "None"});
        inv->createItem(here, "Crossbow", QList<unsigned int>{inv->createItem(here, "CrossbowBow", "Iron"), inv->createItem(here, "CrossbowStock", "Oak")});
        for (int k = 0; k < 20; ++k) inv->createItem(here, "CrossbowBolt", "Iron");
        // KNOMIRA_OLD_ARCHERS leaves out the other weapon and the limb shots, to compare.
        if (qEnvironmentVariableIsSet("KNOMIRA_OLD_ARCHERS")) game->combat()->limbShots = false;
        else inv->createItem(here, "Dagger", QList<unsigned int>{inv->createItem(here, "Bar", "Iron"), inv->createItem(here, "Hilt", "Oak")});
        gnome->armNow();
        require(gnome->bolts() == 20, "Could not hand out a crossbow");
        gnome->setSkillLevel("Crossbow", 400);
        if (rules) game->mil()->setPost(gnome->id(), SquadPost::of(SquadRole::RANGED));
    }
    if (rules && features) game->mil()->setPost(game->gm()->gnomes()[1]->id(), SquadPost::of(SquadRole::GUARD));
    const quint64 start = GameState::tick;
    const auto items = game->inv()->numItems();
    quint64 lastHit = GameState::tick, cursor = 0, fingerprint = 0;
    Global::logger().since(cursor);
    while (game->cm()->count("Goblin") && !game->gm()->gnomes().isEmpty()) {
        advance(manager, 1);
        for (const auto& e : Global::logger().since(cursor)) {
            if (e.type != LogType::COMBAT) continue;
            lastHit = e.tick;
            for (auto c : e.message) fingerprint = fingerprint * 1099511628211ull + c.unicode();
        }
        require(GameState::tick - start < 40000, "The raid never finished");
        if (GameState::tick - lastHit >= 3000) {
            for (auto* gnome : game->gm()->gnomes()) std::printf("Stuck: %s at %s hp %d dead %d faint %d weapon %s fight %d\n", qPrintable(gnome->name()), qPrintable(gnome->getPos().toString()), health(gnome), gnome->isDead(), gnome->isUnconscious(), qPrintable(gnome->equipment().rightHandHeld.item), saved(gnome).value("CurrentAttackTarget").toInt());
            for (auto* m : game->cm()->monsters()) std::printf("Stuck: goblin at %s hp %d dead %d\n", qPrintable(m->getPos().toString()), health(m), m->isDead());
        }
        require(GameState::tick - lastHit < 3000, "Squad and raiders got stuck");
        QSet<unsigned int> worn;
        for (auto* gnome : game->gm()->gnomes())
            for (auto id : gnome->equipment().wornItems()) if (id) { require(!worn.contains(id), "Two settlers wear the same item"); worn.insert(id); }
    }
    advance(manager, 5);
    const auto& s = game->combat()->stats;
    lastOutcome = {double(game->gm()->gnomes().size()), double(!game->cm()->count("Goblin")), double(GameState::tick - start), double(s.fallBacks)};
    if (!exhaustion) require(!s.fallBacks, "Settlers fell back while exhaustion was off");
    if (!features && !exhaustion) require(!s.casts && !s.heals && !s.intercepts && !game->cm()->animal(battle.yak)->combatState(), "A switched off feature took part");
    std::printf("Raid seed %d %s%s: %d settlers left, goblins %d, yak %s, %llu ticks, attacks %llu, casts %llu, heals %llu, guarded %llu, searches %llu, fell back %llu, shots %llu hits %llu\n",
                seed, features ? "on " : "off", exhaustion ? " tiring" : "", int(game->gm()->gnomes().size()), game->cm()->count("Goblin"),
                game->cm()->animal(battle.yak) ? "alive" : "dead", quint64(GameState::tick - start), s.status[0], s.casts, s.heals, s.intercepts, s.targetSearches, s.fallBacks, s.shots, s.shotHits);
    (void)items;
    return QString("%1 %2 %3 %4").arg(game->gm()->gnomes().size()).arg(GameState::tick - start).arg(s.status[0]).arg(fingerprint);
}

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    qputenv("ALSOFT_DRIVERS", "null");
    QHashSeed::setDeterministicGlobalSeed();
    QApplication app(argc, argv);
    const QString content = qEnvironmentVariable("KNOMIRA_TEST_CONTENT_DIR");
    if (qEnvironmentVariableIntValue("KNOMIRA_RUN_SQUAD_RAID") != 1 || content.isEmpty()) {
        qInfo("SKIP: set KNOMIRA_RUN_SQUAD_RAID=1 and authorized KNOMIRA_TEST_CONTENT_DIR");
        return 77;
    }
    try {
        require(QDir::isAbsolutePath(content) && QFileInfo::exists(content + "/tilesheet/default.png"),
                "Invalid authorized content directory");
        QTemporaryDir root;
        require(root.isValid(), "Could not allocate temporary root");
        QFile marker(root.filePath(".knomira-isolated-test-root"));
        require(marker.open(QIODevice::WriteOnly) && marker.write("squad-raid\n") > 0,
                "Could not mark temporary root");
        marker.close();
        const QString canonical = QDir(root.path()).canonicalPath();
        qputenv("KNOMIRA_TEST_DATA_ROOT", canonical.toLocal8Bit());
        require(Knomira::DataPaths::validateIsolatedTestRoot(canonical) == canonical &&
                IO::getDataFolder() == canonical, "Unsafe data root");
        Config config;
        require(config.valid(), "Config initialization failed");
        Global::cfg = &config;
        require(DB::init(), "Database initialization failed");
        DB::initStructs();
        require(Strings::gi().init(), "Strings initialization failed");
        config.set("dataPath", content);
        config.set("CurrentVersion", "0.9.0.0");
        GameManager manager;
        auto* connector = manager.eventConnector();
        QObject::connect(connector, &EventConnector::signalHeartbeat,
                         connector, &EventConnector::onHeartbeatResponse);
        auto* settings = Global::newGameSettings;
        settings->setSeed("120531");
        settings->setKingdomName("Squad Raid");
        settings->setWorldSize(64);
        settings->setZLevels(130);
        settings->setGround(100);
        settings->setNumGnomes(4);
        settings->setPeaceful(true);
        settings->setOceanSize(0);
        settings->setRivers(0);
        std::srand(120531);


        // Balance: many paired raids, KNOMIRA_COMBAT_SWEEP of each kind.
        if (const int sweep = qEnvironmentVariableIntValue("KNOMIRA_COMBAT_SWEEP")) {
            QStringList table;
            for (int raiders : {5, 7, 9, 12}) for (bool features : {false, true}) for (bool tiring : {false, true}) for (bool rules : {false, true}) {
                // KNOMIRA_SWEEP_ONLY picks rows, for example "7000,7001": raiders, features, tiring, rules.
                const auto only = qEnvironmentVariable("KNOMIRA_SWEEP_ONLY");
                if (!only.isEmpty() && !only.split(',').contains(QString("%1%2%3%4").arg(raiders).arg(features).arg(tiring).arg(rules))) continue;
                if (raiders > 7 && only.isEmpty()) continue;
                Outcome sum;
                for (int seed = 100; seed < 100 + sweep; ++seed) {
                    encounter(manager, connector, features, seed, raiders, tiring, rules);
                    sum.settlers += lastOutcome.settlers; sum.wins += lastOutcome.wins; sum.ticks += lastOutcome.ticks; sum.fallBacks += lastOutcome.fallBacks;
                }
                table << QString("Sweep raiders %1 features %2 tiring %3 rules %8: settlers %4 won %5 ticks %6 fell back %7").arg(raiders).arg(features).arg(tiring)
                    .arg(sum.settlers / sweep, 0, 'f', 2).arg(sum.wins / sweep, 0, 'f', 2).arg(sum.ticks / sweep, 0, 'f', 0).arg(sum.fallBacks / sweep, 0, 'f', 2).arg(rules);
            }
            std::puts(qPrintable(table.join('\n')));
            std::fflush(stdout);
            std::_Exit(0);
        }

        if (const int fights = qEnvironmentVariableIntValue("KNOMIRA_LEGENDS")) {
            for (const auto& kind : LegendKind::table()) if (*kind.look) for (const char* armor : {"None", "Leather", "Chainmail"}) {
                int won = 0, left = 0, ticks = 0;
                for (int i = 0; i < fights; ++i) { const auto one = hunt(manager, connector, kind.id, kind.might, 50 + i, armor); won += one.won; left += one.left; ticks += one.ticks; }
                std::printf("Legend %-16s %2d against 8 with swords, armor %-9s: won %d of %d, %.1f left, %d ticks\n", kind.id, kind.might, armor, won, fights, double(left) / fights, ticks / fights);
                std::fflush(stdout);
            }
            std::_Exit(0);
        }
        if (qEnvironmentVariableIsSet("KNOMIRA_ONLY_KINGDOMS")) { kingdoms(manager, connector, root.path()); std::puts("PASS: kingdoms"); std::fflush(stdout); std::_Exit(0); }
        if (qEnvironmentVariableIsSet("KNOMIRA_ONLY_FEASTS")) { festivals(manager, connector, root.path()); std::puts("PASS: feasts"); std::fflush(stdout); std::_Exit(0); }
        if (qEnvironmentVariableIsSet("KNOMIRA_ONLY_LEGENDS")) { legends(manager, connector, root.path()); std::puts("PASS: legends"); std::fflush(stdout); std::_Exit(0); }

        rules(manager, connector);
        healing(manager, connector);
        yakAndGuard(manager, connector);
        wounds(manager, connector);
        exhaustion(manager, connector);
        squadRules(manager, connector);
        squadDuties(manager, connector);
        saveAndLoad(manager, connector, root.path());
        gearAndControls(manager, connector);
        crossbows(manager, connector);
        limbs(manager, connector);
        duels(manager, connector);
        weapons(manager, connector);
        raiders(manager, connector);
        legends(manager, connector, root.path());
        festivals(manager, connector, root.path());
        kingdoms(manager, connector, root.path());
        sameMap(manager, connector);
        packBeasts(manager, connector, root.path());
        practice(manager, connector);
        handCarts(manager, connector, root.path());
        townBell(manager, connector);
        squadScreen(manager, connector);

        // The same raid with everything off, twice, then on, twice. Equal runs must match exactly.
        const auto plain = encounter(manager, connector, false, 7);
        require(plain == encounter(manager, connector, false, 7), "The same raid played out differently with features off");
        const auto magic = encounter(manager, connector, true, 7);
        require(magic == encounter(manager, connector, true, 7), "The same raid played out differently with features on");
        const auto tiring = encounter(manager, connector, true, 7, 7, true);
        require(tiring == encounter(manager, connector, true, 7, 7, true), "The same raid played out differently with exhaustion on");
        for (int seed = 8; seed < 12; ++seed) { encounter(manager, connector, false, seed); encounter(manager, connector, true, seed); }

        connector->onEndGame();
        Global::cfg = nullptr;
        qunsetenv("KNOMIRA_TEST_DATA_ROOT");
        std::puts("PASS: shared combat, spells, battle yak, guard, reload and raids.");
        std::fflush(stdout);
        return 0;
    } catch (const std::exception& error) {
        std::fflush(stdout);
        std::fprintf(stderr, "Squad raid: %s\n", error.what());
        std::fflush(stderr);
        std::_Exit(1);
    }
}
