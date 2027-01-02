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
#include "combat.h"

#include "../base/gamestate.h"
#include "grudges.h"
#include "../base/global.h"
#include "../base/logger.h"
#include "../game/animal.h"
#include "../game/creature.h"
#include "../game/creaturemanager.h"
#include "../game/farmingmanager.h"
#include "../game/game.h"
#include "../game/packs.h"
#include "../game/gnome.h"
#include "../game/gnomemanager.h"
#include "../game/militarymanager.h"
#include "../game/pasture.h"
#include "../game/room.h"
#include "../game/roommanager.h"
#include "../game/world.h"

namespace
{
bool alive( const Creature* creature )
{
	return creature && !creature->isDead() && !creature->toDestroy();
}
}

void CombatPool::settle( quint64 now, int gain, int interval )
{
	if ( now > lastTick )
	{
		const quint64 total = ( now - lastTick ) * gain + remainder;
		value               = int( qMin<quint64>( capacity, value + total / interval ) );
		remainder           = value == capacity ? 0 : int( total % interval );
	}
	lastTick = now;
}

quint64 CombatPool::readyFor( int cost, int gain, int interval ) const
{
	if ( capacity < cost ) return 0;
	const int need = qMax( 0, ( cost - value ) * interval - remainder );
	return lastTick + ( need + gain - 1 ) / gain;
}

QVariantMap CombatPool::serialize() const
{
	return { { "Value", value }, { "Capacity", capacity }, { "Remainder", remainder }, { "Tick", lastTick } };
}

void CombatPool::load( const QVariantMap& in )
{
	capacity  = qMax( 0, in.value( "Capacity", 100 ).toInt() );
	value     = qBound( 0, in.value( "Value", capacity ).toInt(), capacity );
	remainder = qMax( 0, in.value( "Remainder" ).toInt() );
	lastTick  = in.value( "Tick" ).value<quint64>();
}

int CombatState::beastRank() const
{
	int rank = 0;
	while ( rank < 100 && 5 * ( rank + 1 ) * ( rank + 2 ) <= beastXP ) ++rank;
	return rank;
}

QVariantMap CombatState::serialize() const
{
	QVariantMap out { { "Version", 1 } };
	if ( regenUntil )
	{
		out.insert( "RegenUntil", regenUntil );
		out.insert( "RegenNext", regenNext );
	}
	if ( stamina.lastTick )
	{
		out.insert( "Endurance", endurance );
		out.insert( "RecoveryInterval", recoveryInterval );
		out.insert( "Stamina", stamina.serialize() );
		if ( fallBack != FallBack::NO ) out.insert( "FallBack", (int)fallBack );
		out.insert( "NextFallBack", nextFallBack );
	}
	if ( caster() )
	{
		out.insert( "Missile", missile );
		out.insert( "Healer", healer );
		out.insert( "NextHealCheck", nextHealCheck );
		out.insert( "Casting", casting );
		out.insert( "ManaControl", manaControl );
		out.insert( "NextCast", nextCast );
		out.insert( "Mana", mana.serialize() );
	}
	if ( squadID || beastXP )
	{
		out.insert( "Squad", squadID );
		out.insert( "Guards", guardedID );
		out.insert( "FormerPasture", formerPasture );
		out.insert( "BeastXP", beastXP );
		out.insert( "GuardReady", guardReady );
	}
	return out;
}

void CombatState::load( const QVariantMap& in )
{
	missile          = in.value( "Missile" ).toBool();
	healer           = in.value( "Healer" ).toBool();
	nextHealCheck    = in.value( "NextHealCheck" ).value<quint64>();
	regenUntil       = in.value( "RegenUntil" ).value<quint64>();
	regenNext        = in.value( "RegenNext" ).value<quint64>();
	casting          = in.value( "Casting", 10 ).toInt();
	manaControl      = in.value( "ManaControl" ).toInt();
	endurance        = in.value( "Endurance" ).toInt();
	recoveryInterval = qMax( 1, in.value( "RecoveryInterval", 10 ).toInt() );
	nextCast         = in.value( "NextCast" ).value<quint64>();
	mana.load( in.value( "Mana" ).toMap() );
	stamina.load( in.value( "Stamina" ).toMap() );
	fallBack     = (FallBack)qBound( 0, in.value( "FallBack" ).toInt(), 2 );
	nextFallBack = in.value( "NextFallBack" ).value<quint64>();
	squadID       = in.value( "Squad" ).toUInt();
	guardedID     = in.value( "Guards" ).toUInt();
	formerPasture = in.value( "FormerPasture" ).toUInt();
	beastXP       = qBound( 0, in.value( "BeastXP" ).toInt(), 50500 );
	guardReady    = in.value( "GuardReady" ).value<quint64>();
}


Creature* Combat::find( unsigned int id ) const
{
	if ( Creature* creature = g->cm()->creature( id ) ) return creature;
	return g->gm()->gnome( id );
}

bool Combat::adjacent( const Position& a, const Position& b )
{
	return a.z == b.z && abs( a.x - b.x ) < 2 && abs( a.y - b.y ) < 2;
}

/** @brief Settlers, traders, automatons and enlisted beasts. */
bool Combat::ownSide( const Creature& creature )
{
	return creature.isBattleBeast() || ( creature.type() != CreatureType::ANIMAL && creature.type() != CreatureType::MONSTER );
}

/** @brief Stamina gained per swing interval. Resting away from the fight is quicker. */
static int breath( const CombatState& state )
{
	return state.fallBack == CombatState::FallBack::NO ? 3 : 15;
}

bool Combat::pinned( const Creature& creature )
{
	return GameState::tick < creature.m_pinnedUntil;
}

bool Combat::weakened( const Creature& creature )
{
	return GameState::tick < creature.m_weakUntil;
}

/// @brief Side effects of a blow that hurt. All of them are over within a few seconds.
void Combat::hinder( const AttackRequest& request, Creature& target, const AttackResult& result )
{
	if ( !result.hit || result.killed || result.damage <= 0 ) return;
	const auto note = [&]( const QString& text ) { Global::logger().log( LogType::COMBAT, target.name() + text, target.id() ); };
	if ( request.slot == AttackSlot::SHOT && limbShots && rand() % 100 < LimbChance )
	{
		const auto part = result.part;
		const bool leg  = part == CP_LEFT_LEG || part == CP_RIGHT_LEG || part == CP_LEFT_FOOT || part == CP_RIGHT_FOOT;
		const bool arm  = part == CP_LEFT_ARM || part == CP_RIGHT_ARM || part == CP_LEFT_HAND || part == CP_RIGHT_HAND;
		if ( leg && GameState::tick >= target.m_pinnedUntil + PinPause )
		{
			target.m_pinnedUntil = GameState::tick + PinTicks;
			++stats.pins;
			note( " is pinned by a bolt in the leg." );
		}
		else if ( leg || arm )
		{
			target.m_weakUntil = GameState::tick + WeakTicks;
			++stats.weakened;
			note( " can hardly strike back." );
		}
	}
	if ( request.stagger && rand() % 100 < request.stagger )
	{
		target.m_globalCooldown = qMax( 0, target.m_globalCooldown ) + StaggerTicks;
		++stats.staggers;
		note( " staggers." );
	}
}

AttackResult Combat::request( const AttackRequest& request )
{
	++stats.requests;
	AttackResult result;
	const auto reject = [&]( AttackStatus status ) {
		++stats.status[(int)status];
		result.status = status;
		return result;
	};
	const quint64 now = GameState::tick;
	const bool spell  = request.slot == AttackSlot::SPELL;
	const bool shot   = request.slot == AttackSlot::SHOT;

	Creature* attacker = find( request.attackerID );
	if ( !alive( attacker ) || attacker->m_anatomy.status() & AS_DEAD ) return reject( AttackStatus::INVALID_ATTACKER );
	Creature* target = find( request.targetID );
	// A target killed earlier this tick is still listed until its own turn.
	if ( !alive( target ) || target->goneOffMap() || target->m_anatomy.status() & AS_DEAD ) return reject( AttackStatus::NO_TARGET );
	if ( attacker == target || ( ownSide( *attacker ) && ownSide( *target ) ) || ( attacker->isMonster() && target->isMonster() ) )
		return reject( AttackStatus::NOT_HOSTILE );

	CombatState* state = attacker->m_combat.get();
	if ( spell || shot )
	{
		if ( spell ? !canCast( *attacker ) : !canShoot( *attacker ) ) return reject( AttackStatus::DISABLED );
		const auto from = attacker->getPos(), to = target->getPos();
		const int range = spell ? MissileRange : ShotRange;
		if ( from.z != to.z || from.distSquare( to ) > range * range ) return reject( AttackStatus::OUT_OF_RANGE );
		if ( !g->w()->isLineOfSight( from, to ) ) return reject( AttackStatus::NO_SIGHT );
	}
	else if ( !adjacent( attacker->getPos(), target->getPos() ) )
	{
		return reject( AttackStatus::OUT_OF_RANGE );
	}

	int* cooldown = nullptr;
	switch ( request.slot )
	{
		case AttackSlot::SHOT:
		case AttackSlot::MAIN_HAND: cooldown = &attacker->m_rightHandCooldown; break;
		case AttackSlot::OFF_HAND: cooldown = &attacker->m_leftHandCooldown; break;
		case AttackSlot::NATURAL: cooldown = &attacker->m_biteCooldown; break;
		case AttackSlot::SPELL: break;
	}
	if ( attacker->m_globalCooldown > 0 || ( cooldown && *cooldown > 0 ) ) return reject( AttackStatus::NOT_READY );
	if ( spell )
	{
		state->mana.settle( now, state->manaPerInterval(), CombatState::ManaInterval );
		if ( state->mana.value < MissileCost ) return reject( AttackStatus::NO_MANA );
	}

	if ( GameState::exhaustion )
	{
		if ( fainted( *attacker ) ) return reject( AttackStatus::EXHAUSTED );
		if ( !state )
		{
			attacker->m_combat = std::make_unique<CombatState>();
			state              = attacker->m_combat.get();
		}
		if ( !state->stamina.lastTick )
		{
			state->endurance        = qMax( 0, attacker->getSkillLevel( "Endurance" ) );
			state->recoveryInterval = qMax( 1, request.interval );
			state->stamina          = {};
			state->stamina.lastTick = now;
		}
		state->stamina.settle( now, breath( *state ), state->recoveryInterval );
		if ( state->stamina.value < staminaCost( *state, request ) ) return reject( AttackStatus::EXHAUSTED );
	}

	// Committed. From here on everything is spent exactly once, hit or miss.
	++stats.status[(int)AttackStatus::COMMITTED];
	result.status = AttackStatus::COMMITTED;
	int skill     = request.skill;
	if ( state && ( GameState::exhaustion || state->caster() ) )
	{
		// Who meets the one he hates does not tire as fast.
		const int cost = staminaCost( *state, request );
		const bool hate = g->grudges()->hates( *attacker, *target );
		spendStamina( *attacker, hate ? cost * 100 - cost * Grudges::Saved > rand() % 100 + ( cost - 1 ) * 100 ? cost : cost - 1 : cost, request.interval, skill );
	}
	if ( spell )
	{
		++stats.casts;
		spendMana( *attacker, MissileCost, request.interval );
	}
	else
	{
		*cooldown = request.interval;
		if ( request.recovery ) attacker->m_globalCooldown = request.recovery;
	}
	result.readyTick = now + request.interval;
	Global::logger().log( LogType::COMBAT, attacker->name() + request.verb + target->name(), attacker->id() );

	if ( !spell && !shot )
	{
		if ( Animal* beast = guardFor( *target, *attacker ) )
		{
			++stats.intercepts;
			result.guarded              = true;
			beast->m_combat->guardReady = now + GuardInterval;
			beast->m_biteCooldown       = qMax( 0, beast->m_biteCooldown ) + beast->battleInterval();
			Global::logger().log( LogType::COMBAT, beast->name() + " guards " + target->name(), beast->id() );
			// The ally still knows who came for them, so the squad reacts as usual.
			target->noteAttacker( attacker->id(), request.damage );
			target = beast;
		}
	}

	result.targetID = target->id();
	const auto height = request.lowOnly ? AH_LOW : attacker->m_anatomy.randomAttackHeight();
	int damage = request.damage;
	if ( !spell && !shot && weakened( *attacker ) )
	{
		damage                = ( damage + 1 ) / 2;
		attacker->m_weakUntil = 0;
	}
	target->attack( request.type, height, skill, damage, attacker->getPos(), attacker->id(), &result, spell ? MissilePenetration : shot ? ShotPenetration : request.penetration );
	hinder( request, *target, result );
	g->grudges()->struck( *attacker, *target, result );
	if ( shot )
	{
		++stats.shots;
		stats.shotHits += result.hit;
		static_cast<Gnome*>( attacker )->spendBolt( target->getPos(), result.hit );
	}

	if ( attacker->isBattleBeast() ) state->beastXP = qMin( 50500, state->beastXP + 3 );
	return result;
}

/** @brief Pays for a cast and works out when the next missile is affordable. */
void Combat::spendMana( Creature& caster, int cost, int interval )
{
	auto& state = *caster.m_combat;
	state.mana.value -= cost;
	caster.m_globalCooldown = interval;
	state.nextCast          = qMax( GameState::tick + interval, state.mana.readyFor( MissileCost, state.manaPerInterval(), CombatState::ManaInterval ) );
}

int Combat::staminaCost( const CombatState& state, const AttackRequest& request )
{
	const bool spell = request.slot == AttackSlot::SPELL;
	if ( !GameState::exhaustion ) return qMax( 3, ( spell ? 8 : 6 ) - state.endurance / 5 );
	return qMax( 1, ( spell ? 8 : request.slot == AttackSlot::OFF_HAND ? 2 : 5 ) - state.endurance / 5 );
}

int Combat::stamina( const Creature& creature )
{
	const CombatState* state = creature.m_combat.get();
	if ( !state || !state->stamina.lastTick ) return 100;
	auto pool = state->stamina;
	pool.settle( GameState::tick, breath( *state ), state->recoveryInterval );
	return pool.value;
}

bool Combat::fainted( const Creature& creature )
{
	return GameState::exhaustion && creature.m_anatomy.status() & AS_UNCONSCIOUS;
}

int Combat::dodge( const Creature& creature )
{
	return fainted( creature ) ? 0 : creature.getSkillLevel( "Dodge" );
}

bool Combat::fallenBack( const Creature& creature )
{
	return GameState::exhaustion && creature.m_combat && creature.m_combat->fallBack != CombatState::FallBack::NO;
}

/** @brief True while those left standing nearby still match the enemy and nobody adjacent is left without an opponent. */
bool Combat::canFallBack( const Gnome& gnome ) const
{
	const auto at = gnome.getPos();
	int enemies = 0, allies = 0;
	QVarLengthArray<const Creature*, 16> adjacentEnemies, line;
	for ( const auto* enemy : g->cm()->monsters() )
	{
		if ( enemy->isDead() || fainted( *enemy ) || at.distSquare( enemy->getPos() ) > FightRange * FightRange ) continue;
		++enemies;
		if ( adjacent( at, enemy->getPos() ) ) adjacentEnemies.append( enemy );
	}
	const auto join = [&]( const Creature* ally ) {
		if ( ally->id() == gnome.id() || ally->isDead() || fallenBack( *ally ) || fainted( *ally ) ||
			 at.distSquare( ally->getPos() ) > FightRange * FightRange ) return;
		++allies;
		line.append( ally );
	};
	for ( const auto* ally : g->gm()->gnomes() )
		if ( ally->m_currentAttackTarget ) join( ally );
	if ( GameState::battleBeasts )
		for ( const auto* animal : g->cm()->animals() ) if ( animal->isBattleBeast() ) join( animal );
	// Once someone is out, only a line facing two to one calls them back early.
	if ( fallenBack( gnome ) ? 2 * allies < enemies : allies < enemies ) return false;
	for ( const auto* enemy : adjacentEnemies )
		if ( std::none_of( line.begin(), line.end(), [&]( const Creature* ally ) { return adjacent( ally->getPos(), enemy->getPos() ); } ) ) return false;
	return true;
}

bool Combat::enemyWithin( const Position& at, int range ) const
{
	for ( const auto* enemy : g->cm()->monsters() )
		if ( !enemy->isDead() && at.distSquare( enemy->getPos() ) <= range * range ) return true;
	return false;
}

void Combat::updateFallBack( Gnome& gnome )
{
	using FallBack    = CombatState::FallBack;
	CombatState* state = gnome.m_combat.get();
	// A few times a second is enough, spread over the settlers.
	if ( !state || !state->stamina.lastTick || ( GameState::tick + gnome.m_id ) % 5 ) return;
	const int left    = stamina( gnome );
	const float sleep = gnome.need( "Sleep" );
	if ( state->fallBack == FallBack::NO )
	{
		if ( !gnome.m_currentAttackTarget && gnome.m_aggroList.isEmpty() ) return;
		if ( GameState::tick < state->nextFallBack ) return;
		const bool sleepy = sleep < SleepBelow;
		if ( ( left >= TiredAt && !sleepy && gnome.m_anatomy.worstPart() >= HurtBelow ) || !canFallBack( gnome ) ) return;
		state->stamina.settle( GameState::tick, breath( *state ), state->recoveryInterval );
		state->fallBack             = sleepy ? FallBack::SLEEP : FallBack::BREATHE;
		gnome.m_currentAttackTarget = 0;
		gnome.m_currentPath.clear();
		gnome.setCurrentTarget( Position() );
		++stats.fallBacks;
		Global::logger().log( LogType::COMBAT, gnome.name() + ( sleepy ? " leaves the fight to sleep." : left >= TiredAt ? " falls back, badly hurt." : " falls back to catch breath." ), gnome.id() );
		return;
	}
	const bool rested = state->fallBack == FallBack::SLEEP ? sleep >= SleptEnough : ( ( left >= RecoveredAt && gnome.m_anatomy.worstPart() >= HurtBelow ) || !enemyWithin( gnome.getPos(), FightRange + 4 ) );
	if ( rested || !canFallBack( gnome ) )
	{
		state->stamina.settle( GameState::tick, breath( *state ), state->recoveryInterval );
		state->fallBack     = FallBack::NO;
		state->nextFallBack = GameState::tick + StandPause;
		gnome.m_currentPath.clear();
		if ( rested ) Global::logger().log( LogType::COMBAT, gnome.name() + " is ready to fight again.", gnome.id() );
	}
}

Position Combat::refuge( const Gnome& gnome )
{
	const auto at = gnome.getPos();
	const Creature* nearest = nullptr;
	for ( const auto* enemy : g->cm()->monsters() )
		if ( !enemy->isDead() && ( !nearest || at.distSquare( enemy->getPos() ) < at.distSquare( nearest->getPos() ) ) ) nearest = enemy;
	const auto reachable = [&]( const Position& to ) {
		return g->w()->isWalkableGnome( to ) && g->w()->regionMap().checkConnectedRegions( at, to );
	};
	const auto distance = [&]( const Position& to ) { return nearest ? (int)to.distSquare( nearest->getPos() ) : 1000; };
	// To catch breath, out of reach behind the line is enough. The hurt and sleepy go farther, to the dorm if they can.
	const bool hurt = gnome.m_anatomy.worstPart() < HurtBelow || ( gnome.m_combat && gnome.m_combat->fallBack == CombatState::FallBack::SLEEP );
	const int step  = hurt ? 4 : 2, safe = hurt ? 64 : 9;
	Position best;
	int farthest = distance( at );
	if ( farthest >= safe ) return at; // nobody is close, rest here
	if ( hurt ) for ( const auto id : g->rm()->getDorms() )
	{
		Room* dorm    = g->rm()->getRoom( id );
		const auto to = dorm ? dorm->randomTilePos() : Position();
		if ( !to.isZero() && distance( to ) >= safe && reachable( to ) ) return to;
	}
	for ( int y = -2 * step; y <= 2 * step; y += step )
	{
		for ( int x = -2 * step; x <= 2 * step; x += step )
		{
			const Position to( at.x + x, at.y + y, at.z );
			if ( to.valid() && distance( to ) > farthest && reachable( to ) )
			{
				farthest = distance( to );
				best     = to;
			}
		}
	}
	return best;
}

/** @brief Pays for one swing or cast. A tired unit is slightly less accurate. */
void Combat::spendStamina( Creature& creature, int cost, int interval, int& skill )
{
	auto& state = *creature.m_combat;
	state.stamina.settle( GameState::tick, breath( state ), state.recoveryInterval );
	state.recoveryInterval = qMax( 1, interval );
	if ( state.stamina.value * 100 < state.stamina.capacity * 30 ) --skill;
	state.stamina.value = qMax( 0, state.stamina.value - cost );
}

bool Combat::canCast( const Creature& caster ) const
{
	return GameState::magicMissile && caster.m_combat && caster.m_combat->missile && caster.m_combat->mana.capacity >= MissileCost;
}

bool Combat::inCastRange( const Creature& caster, const Creature& target ) const
{
	if ( !canCast( caster ) ) return false;
	const auto from = caster.getPos(), to = target.getPos();
	return from.z == to.z && from.distSquare( to ) <= MissileRange * MissileRange && g->w()->isLineOfSight( from, to );
}

bool Combat::tryCast( Creature& caster, Creature& target )
{
	if ( !canCast( caster ) || GameState::tick < caster.m_combat->nextCast || caster.m_globalCooldown > 0 ) return false;
	AttackRequest cast;
	cast.attackerID = caster.id();
	cast.targetID   = target.id();
	cast.slot       = AttackSlot::SPELL;
	cast.type       = DT_BLUNT;
	cast.skill      = caster.m_combat->casting;
	cast.damage     = MissileDamage;
	cast.interval   = qMax( 5, 20 - caster.m_combat->casting );
	cast.verb       = " casts Magic Missile at ";
	return request( cast ).committed();
}

/** @brief Gives a unit full pools the first time it learns a spell. */
CombatState* Combat::prepareCaster( Creature* creature, int manaControl )
{
	if ( !alive( creature ) || creature->isAnimal() ) return nullptr;
	if ( !creature->m_combat ) creature->m_combat = std::make_unique<CombatState>();
	auto& state = *creature->m_combat;
	// Only once. Forgetting and learning again must not refill the pools.
	if ( !state.mana.lastTick )
	{
		state.manaControl   = qBound( 0, manaControl, 100 );
		state.endurance     = qMax( 0, creature->getSkillLevel( "Endurance" ) );
		state.mana          = {};
		state.mana.lastTick = GameState::tick;
		if ( !state.stamina.lastTick )
		{
			state.stamina          = {};
			state.stamina.lastTick = GameState::tick;
		}
		state.nextCast = state.nextHealCheck = GameState::tick;
	}
	return &state;
}

bool Combat::grantMissile( unsigned int creatureID, int manaControl )
{
	CombatState* state = GameState::magicMissile ? prepareCaster( find( creatureID ), manaControl ) : nullptr;
	if ( !state || state->missile ) return false;
	state->missile = true;
	return true;
}

bool Combat::revokeMissile( unsigned int creatureID )
{
	Creature* creature = find( creatureID );
	if ( !creature || !creature->m_combat || !creature->m_combat->missile ) return false;
	creature->m_combat->missile = false;
	return true;
}

bool Combat::grantHealing( unsigned int creatureID, int manaControl )
{
	CombatState* state = GameState::healingMagic ? prepareCaster( find( creatureID ), manaControl ) : nullptr;
	if ( !state || state->healer ) return false;
	state->healer = true;
	return true;
}

bool Combat::revokeHealing( unsigned int creatureID )
{
	Creature* creature = find( creatureID );
	if ( !creature || !creature->m_combat || !creature->m_combat->healer ) return false;
	creature->m_combat->healer = false;
	return true;
}

AttackStatus Combat::heal( unsigned int casterID, unsigned int targetID, HealSpell spell )
{
	const quint64 now = GameState::tick;
	Creature* caster  = find( casterID );
	if ( !alive( caster ) || caster->m_anatomy.status() & ( AS_DEAD | AS_UNCONSCIOUS ) ) return AttackStatus::INVALID_ATTACKER;
	if ( !GameState::healingMagic || !caster->m_combat || !caster->m_combat->healer ) return AttackStatus::DISABLED;
	Creature* target = find( targetID );
	const bool full  = spell == HealSpell::HEAL;
	if ( !alive( target ) || target->goneOffMap() || target->m_anatomy.status() & AS_DEAD ) return AttackStatus::NO_TARGET;
	if ( ownSide( *caster ) != ownSide( *target ) ) return AttackStatus::NOT_HOSTILE;
	if ( target->m_anatomy.worstPart() >= 1 && !( full && target->m_anatomy.isBleeding() ) ) return AttackStatus::NO_TARGET;
	const auto from = caster->getPos(), to = target->getPos();
	if ( from.z != to.z || from.distSquare( to ) > MissileRange * MissileRange ) return AttackStatus::OUT_OF_RANGE;
	if ( from != to && !g->w()->isLineOfSight( from, to ) ) return AttackStatus::NO_SIGHT;
	if ( caster->m_globalCooldown > 0 ) return AttackStatus::NOT_READY;
	auto& state = *caster->m_combat;
	state.mana.settle( now, state.manaPerInterval(), CombatState::ManaInterval );
	const int cost = full ? HealCost : RegenCost;
	if ( state.mana.value < cost ) return AttackStatus::NO_MANA;

	const int interval = qMax( 5, 20 - state.casting );
	int unused         = 0;
	spendStamina( *caster, 8 - state.endurance / 5, interval, unused );
	spendMana( *caster, cost, interval );
	++stats.heals;
	if ( full )
	{
		target->m_anatomy.stopBleeding();
		const int gained = target->m_anatomy.restore( HealAmount );
		Global::logger().log( LogType::COMBAT, caster->name() + " heals " + target->name() + " for " + QString::number( gained ) + ".", caster->id() );
	}
	else
	{
		if ( !target->m_combat ) target->m_combat = std::make_unique<CombatState>();
		target->m_combat->regenUntil = now + RegenDuration;
		target->m_combat->regenNext  = now + RegenInterval;
		Global::logger().log( LogType::COMBAT, caster->name() + " casts Regeneration on " + target->name() + ".", caster->id() );
	}
	return AttackStatus::COMMITTED;
}

void Combat::tryHeal( Creature& caster )
{
	const quint64 now = GameState::tick;
	auto& state       = *caster.m_combat;
	if ( !GameState::healingMagic || now < state.nextHealCheck || caster.m_globalCooldown > 0 ) return;
	// In a fight the healer's own rules decide.
	if ( GameState::squadRules )
		if ( const auto* own = g->mil()->getSquadForGnome( caster.id() ); own && g->tactics()->fighting( own->id ) ) return;
	state.nextHealCheck = now + 20;

	QList<unsigned int> patients { caster.id() };
	if ( const auto* squad = g->mil()->getSquadForGnome( caster.id() ) )
	{
		patients += squad->gnomes;
		patients += beasts( squad->id );
	}
	// Bleeding or badly hurt members first, then anyone wounded who is not regenerating yet.
	Creature* patient = nullptr;
	float worst       = 2;
	for ( auto id : patients )
	{
		Creature* member = find( id );
		if ( !alive( member ) || member->goneOffMap() || member->getPos().z != caster.getPos().z ||
			 member->getPos().distSquare( caster.getPos() ) > MissileRange * MissileRange ) continue;
		float health      = member->m_anatomy.worstPart();
		const bool urgent = member->m_anatomy.isBleeding() || health <= 0.5f;
		if ( !urgent && ( health >= 1 || ( member->m_combat && member->m_combat->regenUntil > now ) ) ) continue;
		if ( !urgent ) health += 1;
		if ( health < worst && ( member == &caster || g->w()->isLineOfSight( caster.getPos(), member->getPos() ) ) )
		{
			worst   = health;
			patient = member;
		}
	}
	if ( !patient ) return;
	const bool urgent = patient->m_anatomy.isBleeding() || patient->m_anatomy.worstPart() <= 0.5f;
	if ( heal( caster.id(), patient->id(), urgent ? HealSpell::HEAL : HealSpell::REGENERATION ) == AttackStatus::NO_MANA )
	{
		const quint64 affordable = state.mana.readyFor( urgent ? HealCost : RegenCost, state.manaPerInterval(), CombatState::ManaInterval );
		state.nextHealCheck      = affordable ? qMax( affordable, now + 20 ) : now + 1000;
	}
}

/** @brief Heals one point whenever it is due. Catches up if turns were skipped. */
void Combat::regenerate( Creature& creature )
{
	auto& state = *creature.m_combat;
	if ( !GameState::healingMagic ) state.regenUntil = 0;
	while ( state.regenUntil && state.regenNext <= GameState::tick )
	{
		if ( state.regenNext > state.regenUntil ) state.regenUntil = 0;
		else creature.m_anatomy.restore( 1 );
		state.regenNext += RegenInterval;
	}
}

/** @brief Only a tame adult yak that nobody is leading or about to butcher. */
bool Combat::canEnlist( unsigned int animalID ) const
{
	Animal* animal = g->cm()->animal( animalID );
	return GameState::battleBeasts && alive( animal ) && animal->species() == "Yak" && animal->isTame() && animal->isAdult() &&
		   !animal->inJob() && !animal->toButcher() && !animal->isBattleBeast() && !g->packs()->has( animalID );
}

bool Combat::enlist( unsigned int animalID, unsigned int squadID )
{
	if ( !canEnlist( animalID ) || !g->mil()->squad( squadID ) ) return false;
	buildIndex();
	Animal* animal     = g->cm()->animal( animalID );
	const auto pasture = animal->pastureID();
	if ( auto* from = g->fm()->getPasture( pasture ) ) from->removeAnimal( animalID );
	animal->setPastureID( 0 );
	if ( !animal->m_combat ) animal->m_combat = std::make_unique<CombatState>();
	animal->m_combat->squadID       = squadID;
	animal->m_combat->formerPasture = pasture;
	animal->m_combat->guardedID     = 0;
	animal->beginBattleDuty();
	m_beasts[squadID].append( animalID );
	return true;
}

bool Combat::retire( unsigned int animalID )
{
	Animal* animal = g->cm()->animal( animalID );
	if ( !animal || !animal->isBattleBeast() ) return false;
	buildIndex();
	auto& state = *animal->m_combat;
	m_guards.remove( state.guardedID );
	m_beasts[state.squadID].removeAll( animalID );
	const auto pasture  = state.formerPasture;
	state.squadID       = 0;
	state.guardedID     = 0;
	state.formerPasture = 0;
	animal->endBattleDuty();
	// Its old pasture may be gone or full. Any other pasture can then pick it up as usual.
	if ( auto* home = g->fm()->getPasture( pasture ) ) home->addAnimal( animalID );
	return true;
}

QList<unsigned int> Combat::beasts( unsigned int squadID )
{
	buildIndex();
	return m_beasts.value( squadID );
}

bool Combat::guard( unsigned int animalID, unsigned int allyID )
{
	Animal* animal = g->cm()->animal( animalID );
	if ( !alive( animal ) || !animal->isBattleBeast() ) return false;
	buildIndex();
	auto& state = *animal->m_combat;
	if ( allyID )
	{
		const auto* squad = g->mil()->getSquadForGnome( allyID );
		if ( !GameState::beastGuard || !alive( g->gm()->gnome( allyID ) ) || !squad || squad->id != state.squadID ) return false;
		if ( Animal* other = g->cm()->animal( m_guards.value( allyID ) ) )
			if ( other->m_combat ) other->m_combat->guardedID = 0;
	}
	m_guards.remove( state.guardedID );
	state.guardedID = allyID;
	if ( allyID ) m_guards.insert( allyID, animalID );
	return true;
}

void Combat::retireSquad( unsigned int squadID )
{
	for ( auto id : beasts( squadID ) ) retire( id );
	m_beasts.remove( squadID );
}

void Combat::forget( unsigned int id )
{
	buildIndex();
	if ( Animal* beast = g->cm()->animal( m_guards.take( id ) ) )
		if ( beast->m_combat ) beast->m_combat->guardedID = 0;
	if ( Animal* animal = g->cm()->animal( id ) )
		if ( animal->isBattleBeast() )
		{
			m_guards.remove( animal->m_combat->guardedID );
			m_beasts[animal->m_combat->squadID].removeAll( id );
		}
}

/** @brief The animals hold the assignment. Collect it once after a colony is started or loaded. */
void Combat::buildIndex()
{
	if ( m_indexed ) return;
	m_indexed = true;
	for ( auto* animal : g->cm()->animals() )
	{
		if ( !animal->isBattleBeast() ) continue;
		auto& state = *animal->m_combat;
		if ( !g->mil()->squad( state.squadID ) )
		{
			// The squad is gone. Return the animal to ordinary livestock.
			state.squadID = state.guardedID = 0;
			animal->endBattleDuty();
			continue;
		}
		m_beasts[state.squadID].append( animal->id() );
		if ( state.guardedID ) m_guards.insert( state.guardedID, animal->id() );
	}
}

/** @brief The beast that takes this blow, if one was ordered to and stands where it can. */
Animal* Combat::guardFor( const Creature& target, const Creature& attacker )
{
	if ( !GameState::beastGuard || !GameState::battleBeasts ) return nullptr;
	buildIndex();
	const auto it = m_guards.constFind( target.id() );
	if ( it == m_guards.constEnd() ) return nullptr;
	Animal* beast = g->cm()->animal( it.value() );
	if ( !alive( beast ) || !beast->isBattleBeast() || !beast->isTame() || beast->m_anatomy.status() & ( AS_DEAD | AS_UNCONSCIOUS ) ) return nullptr;
	const auto* squad = g->mil()->getSquadForGnome( target.id() );
	if ( !squad || squad->id != beast->m_combat->squadID || GameState::tick < beast->m_combat->guardReady ) return nullptr;
	// It must be next to the ally and within the attacker's reach.
	return adjacent( beast->getPos(), target.getPos() ) && adjacent( beast->getPos(), attacker.getPos() ) ? beast : nullptr;
}
