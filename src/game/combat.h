/*	
	This file is part of Ingnomia https://github.com/rschurade/Ingnomia
    Copyright (C) 2017-2020  Ralph Schurade, Ingnomia Team

    This program is free software: you can redistribute it and/or modify
    it under the terms of the GNU Affero General Public License as
    published by the Free Software Foundation, either version 3 of the
    License, or (at your option) any later version.

    This program is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
    GNU Affero General Public License for more details.

    You should have received a copy of the GNU Affero General Public License
    along with this program.  If not, see <https://www.gnu.org/licenses/>.
*/
#pragma once
#define KNOMIRA_EXHAUSTION // lets the benchmark build against older versions

#include "../base/enums.h"
#include "../base/position.h"

#include <QHash>
#include <QList>
#include <QMap>
#include <QString>

class Animal;
class Creature;
class Game;
class Gnome;
struct Uniform;
struct CombatState;

/** @brief Which cooldown an attack uses and how it reaches its target. */
enum class AttackSlot : unsigned char
{
	MAIN_HAND,
	OFF_HAND,
	NATURAL,
	SPELL,
	SHOT
};

enum class AttackStatus : unsigned char
{
	COMMITTED,
	INVALID_ATTACKER,
	NO_TARGET,
	NOT_HOSTILE,
	OUT_OF_RANGE,
	NO_SIGHT,
	NOT_READY,
	NO_MANA,
	EXHAUSTED,
	DISABLED,
	COUNT
};

/** @brief One attack that a unit would like to make. The caller has already chosen the target. */
struct AttackRequest
{
	unsigned int attackerID = 0;
	unsigned int targetID   = 0;
	AttackSlot slot         = AttackSlot::MAIN_HAND;
	DamageType type         = DT_BLUNT;
	int skill               = 0;
	int damage              = 0;
	int interval            = 20; // ticks until this slot is ready again
	int recovery            = 0;  // ticks until any slot may be used
	bool lowOnly            = false;
	int stagger             = 0;  // chance in percent to delay the target's next blow
	int penetration        = 0; // armor the blow ignores
	const char* verb        = " attacks ";
};

/** @brief What happened. Only COMMITTED attacks spend anything. */
struct AttackResult
{
	AttackStatus status   = AttackStatus::NO_TARGET;
	unsigned int targetID = 0; // who took the blow, differs from the request when guarded
	bool guarded          = false;
	bool hit              = false;
	CreaturePart part     = KCP_NONE;
	int damage            = 0; // after armor
	bool bleeding         = false;
	bool killed           = false;
	quint64 readyTick     = 0;

	bool committed() const { return status == AttackStatus::COMMITTED; }
};

/** @brief Counters for tests and benchmarks. */
struct CombatStats
{
	quint64 targetSearches = 0;
	quint64 requests       = 0;
	quint64 intercepts     = 0;
	quint64 casts          = 0;
	quint64 shots          = 0;
	quint64 shotHits       = 0;
	quint64 heals          = 0;
	quint64 pins           = 0;
	quint64 weakened       = 0;
	quint64 staggers       = 0;
	quint64 stabs          = 0;
	quint64 fallBacks      = 0;
	quint64 status[(int)AttackStatus::COUNT] = {};
};

/** @brief Shared attack boundary for squads, raiders and animals.
 *
 *  Squads and raids keep choosing targets and moving. An attack goes through request(),
 *  which validates first, then spends, then resolves the blow exactly once with the
 *  creature's own hit rules. Magic Missile, battle beasts and Guard are separate
 *  switches in GameState and are off unless a colony turns them on.
 */
class Combat
{
public:
	Combat( Game* game ) : g( game ) {}

	AttackResult request( const AttackRequest& request );

	/** @brief Chance to hit in percent: 75 at equal skill, 5 more or less per level, never below 5. */
	static int hitChance( int skill, int dodge ) { return qBound( 5, 75 + 5 * ( skill - dodge ), 100 ); }

	static bool adjacent( const Position& a, const Position& b );

	// Exhaustion: 100 stamina. A swing costs 5, the off hand 2 and a cast 8, less with Endurance.
	// Per swing interval 3 return in a fight and 15 at rest. Tuned with KNOMIRA_COMBAT_SWEEP.
	static constexpr int TiredAt      = 20; // falls back if the others can hold the line
	static constexpr int RecoveredAt  = 50; // and returns
	static constexpr float HurtBelow  = 0.4f; // worst body part, falls back to stay out
	static constexpr int SleepBelow   = 5;  // too sleepy to go on
	static constexpr int SleptEnough  = 50;
	static constexpr int FightRange   = 8;  // tiles that count as the same fight
	static constexpr int StandPause   = 200; // ticks before anyone falls back again
	/** @brief Stamina right now. Units that never fought are fresh. */
	static int stamina( const Creature& creature );
	/** @brief Out cold from blood loss. Never true while the rule is off. */
	static bool fainted( const Creature& creature );
	static int dodge( const Creature& creature );
	/** @brief Decides whether a tired settler falls back, stays out or returns. */
	void updateFallBack( Gnome& gnome );
	static bool fallenBack( const Creature& creature );
	bool enemyWithin( const Position& at, int range ) const;
	/** @brief Somewhere to catch breath: the dorm, or ground away from the enemy. Zero if there is nowhere. */
	Position refuge( const Gnome& gnome );

	// Magic Missile
	static constexpr int MissileCost        = 5;
	static constexpr int MissileDamage      = 8;
	static constexpr int MissilePenetration = 3;
	// Two tiles more than a crossbow.
	static constexpr int MissileRange = 10;
	bool canCast( const Creature& caster ) const;
	bool inCastRange( const Creature& caster, const Creature& target ) const;
	/** @brief Casts if the next affordable tick has come. */
	bool tryCast( Creature& caster, Creature& target );

	// Crossbow. Any settler who holds one and carries bolts shoots.
	static constexpr int ShotRange       = 8;
	static constexpr int ShotDamage      = 24;
	static constexpr int ShotPenetration = 2;
	// Armor a hammer blow goes through. Leather stops 2 damage, bone 3, chainmail 4, plate 6 and heavy plate 8.
	static constexpr int HammerPenetration    = 3;
	static constexpr int WarhammerPenetration = 4;
	static int penetration( const QString& weapon ) { return weapon == "Hammer" ? HammerPenetration : weapon == "Warhammer" ? WarhammerPenetration : 0; }
	static constexpr int ShotInterval    = 30; // ticks, one less per level of Crossbow
	static constexpr int BoltsCarried    = 20;

	// What a blow does besides its damage. A bolt in the leg pins, a bolt in the arm weakens the next blow,
	// a hammer throws off balance. Someone who was just pinned cannot be pinned again at once.
	static constexpr int LimbChance   = 50; // percent of the bolts that hurt a limb
	static constexpr int PinTicks     = 60;
	static constexpr int PinPause     = 60;
	static constexpr int WeakTicks    = 60;
	static constexpr int StaggerTicks = 15;
	static bool pinned( const Creature& creature );
	static bool weakened( const Creature& creature );
	bool limbShots = true; // off only to compare in tests

	// A one-handed weapon beside the crossbow, for whoever gets close.
	struct Sidearm
	{
		int weight   = 0;
		int interval = 20; // ticks, one less per level of Melee
		int stagger  = 0;
		DamageType type = DT_SLASH;
	};
	static const QMap<QString, Sidearm>& sidearms();
	static QString sidearmOf( const Uniform* uniform );
	static constexpr int DrawTicks    = 5;
	bool canShoot( const Creature& shooter ) const;
	bool inShotRange( const Creature& shooter, const Creature& target ) const;
	bool tryShoot( Creature& shooter, Creature& target );
	/** @brief Has a spell or a loaded crossbow. */
	bool fightsFromAfar( const Creature& creature ) const;

	bool grantMissile( unsigned int creatureID, int manaControl = 0 );
	bool revokeMissile( unsigned int creatureID );

	// Heal and Regeneration. Same range, sight and stamina rules as Magic Missile.
	enum class HealSpell { HEAL, REGENERATION };
	static constexpr int HealCost      = 10;
	static constexpr int HealAmount    = 15; // to the worst wound, and all bleeding stops
	static constexpr int RegenCost     = 8;
	static constexpr int RegenInterval = 10; // 1 HP each
	static constexpr int RegenDuration = 200;
	/** @brief Casts on one wounded member of the caster's own side. Spends nothing unless committed. */
	AttackStatus heal( unsigned int casterID, unsigned int targetID, HealSpell spell );
	/** @brief Lets a healer look after its squad and beasts. Checks at most every 20 ticks. */
	void tryHeal( Creature& caster );
	void regenerate( Creature& creature );
	bool grantHealing( unsigned int creatureID, int manaControl = 0 );
	bool revokeHealing( unsigned int creatureID );

	// Battle beasts
	static constexpr int GuardInterval = 60;
	bool canEnlist( unsigned int animalID ) const;
	bool enlist( unsigned int animalID, unsigned int squadID );
	bool retire( unsigned int animalID );
	QList<unsigned int> beasts( unsigned int squadID );
	/** @brief Orders a beast to protect one member of its squad, 0 to stop. */
	bool guard( unsigned int animalID, unsigned int allyID );
	void retireSquad( unsigned int squadID );
	/** @brief Clears references to a unit that died or left. */
	void forget( unsigned int id );

	CombatStats stats;

private:
	friend class SquadTactics;
	Game* g;
	bool m_indexed = false;
	QHash<unsigned int, unsigned int> m_guards; // ally to beast
	QHash<unsigned int, QList<unsigned int>> m_beasts; // squad to beasts

	Creature* find( unsigned int id ) const;
	static bool ownSide( const Creature& creature );
	Animal* guardFor( const Creature& target, const Creature& attacker );
	void buildIndex();
	CombatState* prepareCaster( Creature* creature, int manaControl );
	void spendMana( Creature& caster, int cost, int interval );
	void spendStamina( Creature& creature, int cost, int interval, int& skill );
	static int staminaCost( const CombatState& state, const AttackRequest& request );
	void hinder( const AttackRequest& request, Creature& target, const AttackResult& result );
	bool canFallBack( const Gnome& gnome ) const;
};
