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
/** @file squadtactics.cpp
 *  The look at a fight, the choice of the shared target and the rules of each member.
 */
#include "squadtactics.h"

#include "../base/gamestate.h"
#include "../base/logger.h"
#include "../base/pathfinder.h"
#include "combat.h"
#include "creaturemanager.h"
#include "game.h"
#include "gnome.h"
#include "gnomemanager.h"
#include "medicine.h"
#include "militarymanager.h"
#include "monster.h"
#include "world.h"

#include <algorithm>
#include <limits>

QVariantMap SquadRule::serialize() const
{
	return { { "If", (int)condition }, { "Then", (int)action }, { "Number", number }, { "Who", (int)who }, { "On", enabled } };
}

SquadRule SquadRule::load( const QVariantMap& in )
{
	SquadRule rule;
	rule.condition = (Condition)qBound( 0, in.value( "If" ).toInt(), CONDITIONS - 1 );
	rule.action    = (Action)qBound( 0, in.value( "Then" ).toInt(), ACTIONS - 1 );
	rule.number    = qBound( 0, in.value( "Number" ).toInt(), 100 );
	rule.who       = (Who)qBound( 0, in.value( "Who" ).toInt(), (int)LEADER );
	rule.enabled   = in.value( "On", true ).toBool();
	return rule;
}

QString SquadRule::text() const
{
	const QString ally = who == BACK_ROW ? "an ally in the back row" : who == LEADER ? "the leader" : "an ally";
	QString when, then;
	switch ( condition )
	{
		case ALWAYS: when = "Always"; break;
		case HAS_TARGET: when = "If the squad has a target"; break;
		case ENEMY_ADJACENT: when = "If an enemy is next to me"; break;
		case NO_ENEMY_NEAR: when = QString( "If no enemy is within %1 tiles" ).arg( number ); break;
		case ALLY_HIT: when = "If an enemy is hitting " + ally; break;
		case ALLY_BLEEDING: when = "If " + ally + " is bleeding"; break;
		case ALLY_BELOW: when = QString( "If %1 is below %2% health" ).arg( ally ).arg( number ); break;
		case BLEEDING: when = "If I'm bleeding"; break;
		case BELOW: when = QString( "If I'm below %1% health" ).arg( number ); break;
		case WORN_OUT: when = "If I'm worn out"; break;
		case OUTNUMBERED: when = "If we are outnumbered"; break;
		case CONDITIONS: break;
	}
	switch ( action )
	{
		case ATTACK_TARGET: then = "attack the squad target"; break;
		case ATTACK_NEAREST: then = "attack the nearest enemy"; break;
		case ATTACK_HITTER: then = "attack that enemy"; break;
		case HEAL: then = "heal them"; break;
		case REGENERATE: then = "regenerate them"; break;
		case BANDAGE: then = "bandage them"; break;
		case TEND: then = "tend myself"; break;
		case STEP_BACK: then = "step back"; break;
		case HOLD: then = "hold position"; break;
		case FALL_BACK: then = "fall back"; break;
		case NEAR_LEADER: then = "stay near the leader"; break;
		case ACTIONS: break;
	}
	return when + ( condition == ALWAYS ? ": " : ", " ) + then + ".";
}

QString SquadPost::roleName( SquadRole role )
{
	switch ( role )
	{
		case SquadRole::GUARD: return "Guard";
		case SquadRole::RANGED: return "Ranged";
		case SquadRole::MAGE_SUPPORT: return "Mage (support)";
		case SquadRole::MAGE_ATTACK: return "Mage (attack)";
		case SquadRole::MEDIC: return "Medic";
		default: return "Fighter";
	}
}

SquadPost SquadPost::of( SquadRole role )
{
	return { role, role != SquadRole::FIGHTER && role != SquadRole::GUARD, {} };
}

QList<SquadRule> SquadPost::preset( SquadRole role )
{
	using R = SquadRule;
	const R worn { R::WORN_OUT, R::FALL_BACK }, target { R::HAS_TARGET, R::ATTACK_TARGET }, nearest { R::ALWAYS, R::ATTACK_NEAREST };
	const R close { R::ENEMY_ADJACENT, R::STEP_BACK }, tend { R::BLEEDING, R::TEND };
	switch ( role )
	{
		case SquadRole::GUARD: return { { R::ALLY_HIT, R::ATTACK_HITTER, 0, R::BACK_ROW }, worn, target, tend };
		case SquadRole::RANGED: return { close, target, nearest, tend };
		case SquadRole::MAGE_SUPPORT: return { { R::ALLY_BLEEDING, R::HEAL }, { R::ALLY_BELOW, R::HEAL, 50 }, { R::ALLY_BELOW, R::REGENERATE, 100 }, close, target, tend };
		case SquadRole::MAGE_ATTACK: return { { R::ALLY_BLEEDING, R::HEAL }, close, target, nearest, tend };
		case SquadRole::MEDIC: return { { R::ALLY_BLEEDING, R::BANDAGE }, close, { R::ALWAYS, R::NEAR_LEADER }, tend };
		default: return { worn, target, nearest, tend };
	}
}

QVariantMap SquadPost::serialize() const
{
	QVariantList lines;
	for ( const auto& rule : rules ) lines.append( rule.serialize() );
	return { { "Role", (int)role }, { "Back", back }, { "Rules", lines } };
}

SquadPost SquadPost::load( const QVariantMap& in )
{
	SquadPost post;
	post.role = (SquadRole)qBound( 0, in.value( "Role" ).toInt(), (int)SquadRole::COUNT - 1 );
	post.back = in.value( "Back" ).toBool();
	for ( const auto& line : in.value( "Rules" ).toList() )
		if ( post.rules.size() < MaxRules ) post.rules.append( SquadRule::load( line.toMap() ) );
	return post;
}

static bool able( const Gnome* gnome )
{
	return gnome && !gnome->isDead() && !gnome->isUnconscious() && !gnome->isOnMission();
}

static int tiles( const Position& a, const Position& b )
{
	return qMax( abs( a.x - b.x ), abs( a.y - b.y ) ) + 3 * abs( a.z - b.z );
}

SquadPost SquadTactics::post( const Squad& squad, unsigned int gnomeID ) const
{
	if ( const auto it = squad.posts.constFind( gnomeID ); it != squad.posts.constEnd() ) return *it;
	const auto* gnome = g->gm()->gnome( gnomeID );
	const auto* state = gnome ? gnome->combatState() : nullptr;
	return SquadPost::of( state && state->healer ? SquadRole::MAGE_SUPPORT : state && state->missile ? SquadRole::MAGE_ATTACK : SquadRole::FIGHTER );
}

unsigned int SquadTactics::leader( const Squad& squad ) const
{
	for ( auto id : squad.gnomes )
		if ( const auto* gnome = g->gm()->gnome( id ); able( gnome ) && !Combat::fallenBack( *gnome ) ) return id;
	return 0;
}

void SquadTactics::onTick( quint64 tick )
{
	if ( !GameState::squadRules )
	{
		if ( !m_fights.isEmpty() ) { m_fights.clear(); m_minds.clear(); }
		return;
	}
	int turn = 0;
	for ( const auto& squad : g->mil()->squads() )
		if ( ( tick + 7 * turn++ ) % LookEvery == 0 ) look( squad );
}

/** @brief True if the squad's attitude list lets it start on this enemy. */
bool SquadTactics::wanted( const Squad& squad, const Creature& enemy, const Gnome& from ) const
{
	for ( const auto& prio : squad.priorities )
	{
		if ( prio.type != enemy.species() ) continue;
		const auto dist = from.getPos().distSquare( enemy.getPos() );
		switch ( prio.attitude )
		{
			case MilAttitude::HUNT: return true;
			case MilAttitude::ATTACK: return dist < 100 && g->cm()->hasLineOfSightTo( from.getPos(), enemy.id() );
			case MilAttitude::DEFEND: return dist < 4 && g->cm()->hasLineOfSightTo( from.getPos(), enemy.id() );
			default: return false;
		}
	}
	return false;
}

void SquadTactics::look( const Squad& squad )
{
	auto& fight = m_fights[squad.id];
	fight.leader = leader( squad );
	const Gnome* head = fight.leader ? g->gm()->gnome( fight.leader ) : nullptr;
	if ( !head )
	{
		fight = {};
		return;
	}
	++looks;
	QList<Gnome*> members;
	for ( auto id : squad.gnomes )
		if ( auto* gnome = g->gm()->gnome( id ); gnome && !gnome->isDead() && !gnome->isOnMission() ) members.append( gnome );

	// Everything hostile around the squad, and whatever the player wants hunted.
	fight.enemies.clear();
	fight.hits.clear();
	QList<QPair<int, unsigned int>> found;
	const auto consider = [&]( Creature* enemy ) {
		if ( !enemy || enemy->isDead() || enemy->goneOffMap() || Gnome::isLivestock( enemy ) || enemy->isBattleBeast() ) return;
		bool near = false, hostile = false;
		for ( auto* member : members )
		{
			near |= tiles( member->getPos(), enemy->getPos() ) <= Range;
			for ( const auto& entry : member->m_aggroList ) hostile |= entry.id == enemy->id();
		}
		if ( enemy->m_currentAttackTarget && squad.gnomes.contains( enemy->m_currentAttackTarget ) )
		{
			hostile = true;
			if ( near && Combat::adjacent( enemy->getPos(), g->gm()->gnome( enemy->m_currentAttackTarget ) ? g->gm()->gnome( enemy->m_currentAttackTarget )->getPos() : Position() ) )
				fight.hits.append( { enemy->id(), enemy->m_currentAttackTarget } );
		}
		if ( !( near && hostile ) && !wanted( squad, *enemy, *head ) ) return;
		if ( !g->cm()->hasPathTo( head->getPos(), enemy->id() ) ) return;
		found.append( { (int)head->getPos().distSquare( enemy->getPos() ), enemy->id() } );
	};
	for ( auto* monster : g->cm()->monsters() ) consider( monster );
	for ( const auto& prio : squad.priorities )
	{
		if ( prio.attitude == MilAttitude::FLEE ) continue;
		auto ids = g->cm()->animalsByType( prio.type );
		std::sort( ids.begin(), ids.end() );
		for ( auto id : ids ) if ( auto* animal = g->cm()->animal( id ) ) consider( animal );
	}
	std::sort( found.begin(), found.end() );
	for ( const auto& entry : found ) fight.enemies.append( entry.second );

	if ( fight.enemies.isEmpty() )
	{
		fight.active = fight.retreat = false;
		fight.retreatEnd             = 0;
		fight.target                 = 0;
		return;
	}
	if ( !fight.active )
	{
		fight.active   = true;
		fight.strength = members.size();
	}

	int standing = 0;
	for ( auto* member : members )
		standing += able( member ) && !Combat::fallenBack( *member ) && member->m_anatomy.worstPart() >= Combat::HurtBelow;
	fight.allies = standing;
	if ( fight.retreat && GameState::tick >= fight.retreatEnd ) fight.retreat = false;
	if ( squad.retreats && !fight.retreatEnd && 2 * standing < fight.strength )
	{
		fight.retreat    = true;
		fight.retreatEnd = GameState::tick + RetreatTime;
		++retreats;
		Global::logger().log( LogType::COMBAT, squad.name + " retreats. More than half are down.", fight.leader );
	}

	// Stay on the target while it is part of the fight. Otherwise whoever hits a member, then the nearest.
	if ( fight.target && fight.enemies.contains( fight.target ) )
	{
		// One that ran off is dropped as soon as somebody closer attacks us.
		const auto* now = g->cm()->creature( fight.target );
		if ( now && ( fight.hits.isEmpty() || tiles( head->getPos(), now->getPos() ) <= Range ) ) return;
	}
	fight.target = fight.enemies.first();
	for ( auto id : fight.enemies )
	{
		if ( std::any_of( fight.hits.begin(), fight.hits.end(), [id]( const auto& hit ) { return hit.first == id; } ) )
		{
			fight.target = id;
			break;
		}
	}
}

bool SquadTactics::isMove( const Order* order )
{
	return order && ( order->action == SquadRule::STEP_BACK || order->action == SquadRule::HOLD || order->action == SquadRule::FALL_BACK || order->action == SquadRule::NEAR_LEADER );
}

const SquadTactics::Order* SquadTactics::order( Gnome& gnome )
{
	if ( !GameState::squadRules || m_fights.isEmpty() ) return nullptr;
	const auto* squad = g->mil()->getSquadForGnome( gnome.id() );
	if ( !squad ) return nullptr;
	const auto fight = m_fights.constFind( squad->id );
	if ( fight == m_fights.constEnd() || !fight->active || !able( &gnome ) || Combat::fallenBack( gnome ) ) return nullptr;
	auto& mind = m_minds[gnome.id()];
	if ( GameState::tick >= mind.nextThink )
	{
		mind.nextThink = GameState::tick + ThinkEvery;
		mind.order     = think( gnome, *squad, *fight, mind );
	}
	else if ( mind.order.target && ( !g->cm()->creature( mind.order.target ) || g->cm()->creature( mind.order.target )->isDead() ) )
	{
		mind.order = {}; // killed since, think again next tick
		mind.nextThink = 0;
	}
	return mind.order.action == SquadRule::ACTIONS ? nullptr : &mind.order;
}

bool SquadTactics::adjacentEnemy( const Gnome& gnome, const Fight& fight, unsigned int& enemy ) const
{
	for ( auto id : fight.enemies )
	{
		const auto* creature = g->cm()->creature( id );
		if ( creature && !creature->isDead() && Combat::adjacent( gnome.getPos(), creature->getPos() ) )
		{
			enemy = id;
			return true;
		}
	}
	return false;
}

/** @brief The free tile within three steps that is farthest from every enemy. Zero if none is better than here. */
Position SquadTactics::away( const Gnome& gnome, const Fight& fight ) const
{
	const auto at = gnome.getPos();
	QList<Position> foes;
	for ( auto id : fight.enemies )
		if ( const auto* enemy = g->cm()->creature( id ); enemy && enemy->getPos().z == at.z && tiles( at, enemy->getPos() ) <= Range ) foes.append( enemy->getPos() );
	const auto room = [&]( const Position& to ) {
		int nearest = 100;
		for ( const auto& foe : foes ) nearest = qMin( nearest, (int)to.distSquare( foe ) );
		return nearest;
	};
	Position best;
	int most = room( at ) + 2;
	for ( int y = -3; y <= 3; ++y )
	{
		for ( int x = -3; x <= 3; ++x )
		{
			const Position to( at.x + x, at.y + y, at.z );
			if ( !to.valid() || room( to ) < most || !g->w()->isWalkableGnome( to ) || !g->w()->regionMap().checkConnectedRegions( at, to ) ) continue;
			// Of equal tiles the nearer one.
			if ( room( to ) == most && !best.isZero() && at.distSquare( best ) <= at.distSquare( to ) ) continue;
			most = room( to );
			best = to;
		}
	}
	return best;
}

bool SquadTactics::attack( Gnome& gnome, const SquadPost& post, unsigned int enemy, Order& order, Mind& mind, const Fight& fight )
{
	Q_UNUSED( mind );
	const auto* creature = enemy ? g->cm()->creature( enemy ) : nullptr;
	// Nobody turns his back on an enemy in reach to walk to another one.
	if ( unsigned int close = 0; creature && !Combat::adjacent( gnome.getPos(), creature->getPos() ) && !g->combat()->canCast( gnome ) && adjacentEnemy( gnome, fight, close ) )
	{
		enemy    = close;
		creature = g->cm()->creature( close );
	}
	if ( !creature || creature->isDead() || !g->cm()->hasPathTo( gnome.getPos(), enemy ) ) return false;
	// Without a spell the back row has nothing to fight with from afar, so it waits until someone comes close.
	if ( post.back && !g->combat()->canCast( gnome ) && tiles( gnome.getPos(), creature->getPos() ) > 2 )
	{
		order = { SquadRule::HOLD, 0, gnome.getPos() };
		return true;
	}
	order = { SquadRule::ATTACK_TARGET, enemy, creature->getPos() };
	return true;
}

SquadTactics::Order SquadTactics::think( Gnome& gnome, const Squad& squad, const Fight& fight, Mind& mind )
{
	Order order;
	const auto at = gnome.getPos();
	// Keep walking to the place chosen before, the search picks a random bed each time.
	const auto refuge = [&] {
		const bool onTheWay = mind.order.action == SquadRule::FALL_BACK && at != mind.order.to && GameState::tick < mind.nextStep;
		if ( onTheWay ) return mind.order.to;
		mind.nextStep = GameState::tick + 200;
		return g->combat()->refuge( gnome );
	};
	if ( fight.retreat )
	{
		const auto to = refuge();
		if ( !to.isZero() ) return { SquadRule::FALL_BACK, 0, to };
	}
	const int place = squad.gnomes.indexOf( gnome.id() );
	const auto mine = place < Positions ? post( squad, gnome.id() ) : SquadPost();

	// The worst wounded member the rule means. Healers also look after themselves and the squad's beasts.
	const auto ally = [&]( const SquadRule& rule, auto fits ) -> Creature* {
		const bool spell = rule.action == SquadRule::HEAL || rule.action == SquadRule::REGENERATE;
		auto members     = squad.gnomes;
		if ( spell && rule.who == SquadRule::ANYONE ) members += g->combat()->beasts( squad.id );
		Creature* worst = nullptr;
		for ( auto id : members )
		{
			Creature* member = g->gm()->gnome( id );
			if ( !member ) member = g->cm()->creature( id );
			if ( !member || member->isDead() || ( !spell && id == gnome.id() ) ) continue;
			if ( ( rule.who == SquadRule::LEADER && id != fight.leader ) || ( rule.who == SquadRule::BACK_ROW && !post( squad, id ).back ) || !fits( *member ) ) continue;
			// Already regenerating, the next one needs it more.
			if ( rule.action == SquadRule::REGENERATE && member->m_combat && member->m_combat->regenUntil > GameState::tick ) continue;
			if ( !worst || member->m_anatomy.worstPart() < worst->m_anatomy.worstPart() ) worst = member;
		}
		return worst;
	};

	for ( const auto& rule : mine.list() )
	{
		if ( !rule.enabled ) continue;
		Creature* friendly = nullptr;
		unsigned int enemy = 0;
		bool fits          = false;
		switch ( rule.condition )
		{
			case SquadRule::ALWAYS: fits = true; break;
			case SquadRule::HAS_TARGET: fits = fight.target; break;
			case SquadRule::ENEMY_ADJACENT: fits = adjacentEnemy( gnome, fight, enemy ); break;
			case SquadRule::NO_ENEMY_NEAR: fits = !g->combat()->enemyWithin( at, rule.number ); break;
			case SquadRule::ALLY_HIT:
				for ( const auto& hit : fight.hits )
				{
					if ( hit.second == gnome.id() || ( rule.who == SquadRule::LEADER && hit.second != fight.leader ) ||
						 ( rule.who == SquadRule::BACK_ROW && !post( squad, hit.second ).back ) ) continue;
					const auto* a = g->cm()->creature( hit.first );
					const auto* b = enemy ? g->cm()->creature( enemy ) : nullptr;
					if ( !a || a->isDead() || ( b && at.distSquare( b->getPos() ) <= at.distSquare( a->getPos() ) ) ) continue;
					enemy = hit.first;
					friendly = g->gm()->gnome( hit.second );
				}
				fits = enemy;
				break;
			case SquadRule::ALLY_BLEEDING: fits = friendly = ally( rule, []( Creature& a ) { return a.m_anatomy.isBleeding(); } ); break;
			case SquadRule::ALLY_BELOW: fits = friendly = ally( rule, [&]( Creature& a ) { return a.m_anatomy.worstPart() * 100 < rule.number; } ); break;
			case SquadRule::BLEEDING: fits = gnome.m_anatomy.isBleeding(); break;
			case SquadRule::BELOW: fits = gnome.m_anatomy.worstPart() * 100 < rule.number; break;
			case SquadRule::WORN_OUT:
				fits = gnome.m_anatomy.worstPart() < Combat::HurtBelow || gnome.need( "Sleep" ) < Combat::SleepBelow || ( GameState::exhaustion && Combat::stamina( gnome ) < Combat::TiredAt );
				break;
			case SquadRule::OUTNUMBERED: fits = fight.enemies.size() > fight.allies; break;
			case SquadRule::CONDITIONS: break;
		}
		if ( !fits ) continue;

		// An action that cannot happen counts as no match, so a list never gets stuck.
		switch ( rule.action )
		{
			case SquadRule::ATTACK_TARGET:
				if ( attack( gnome, mine, fight.target, order, mind, fight ) ) return order;
				break;
			case SquadRule::ATTACK_NEAREST:
			{
				unsigned int nearest = 0;
				int distance         = std::numeric_limits<int>::max();
				for ( auto id : fight.enemies )
				{
					const auto* creature = g->cm()->creature( id );
					if ( !creature || creature->isDead() || (int)at.distSquare( creature->getPos() ) >= distance ) continue;
					distance = at.distSquare( creature->getPos() );
					nearest  = id;
				}
				if ( attack( gnome, mine, nearest, order, mind, fight ) ) return order;
				break;
			}
			case SquadRule::ATTACK_HITTER:
				if ( attack( gnome, mine, enemy, order, mind, fight ) )
				{
					if ( mind.order.target != enemy ) ++rescues;
					return order;
				}
				break;
			case SquadRule::HEAL:
			case SquadRule::REGENERATE:
			{
				if ( !friendly ) friendly = &gnome;
				const auto status = g->combat()->heal( gnome.id(), friendly->id(), rule.action == SquadRule::HEAL ? Combat::HealSpell::HEAL : Combat::HealSpell::REGENERATION );
				// The cast is done. Go on with the list until the next one is ready.
				if ( status == AttackStatus::OUT_OF_RANGE || status == AttackStatus::NO_SIGHT ) return { SquadRule::NEAR_LEADER, 0, friendly->getPos() };
				break;
			}
			case SquadRule::BANDAGE:
				if ( auto* patient = friendly ? g->gm()->gnome( friendly->id() ) : nullptr; patient && g->medicine()->order( gnome, *patient ) ) return order;
				break;
			case SquadRule::TEND:
				if ( g->medicine()->order( gnome, gnome ) ) return order;
				break;
			case SquadRule::STEP_BACK:
			{
				// Finish a step before deciding again. Afterwards stand and fight for a while.
				if ( mind.order.action == SquadRule::STEP_BACK && at != mind.order.to && GameState::tick < mind.nextStep ) return mind.order;
				if ( GameState::tick < mind.nextStep ) break;
				const auto to = away( gnome, fight );
				if ( to.isZero() ) break;
				mind.nextStep = GameState::tick + StepPause;
				++steps;
				return { SquadRule::STEP_BACK, 0, to };
			}
			case SquadRule::HOLD:
				if ( adjacentEnemy( gnome, fight, enemy ) )
				{
					if ( attack( gnome, mine, enemy, order, mind, fight ) ) return order;
					break;
				}
				return { SquadRule::HOLD, 0, at };
			case SquadRule::FALL_BACK:
			{
				// With exhaustion on, that rule decides who may leave the line and when.
				if ( GameState::exhaustion ) break;
				// Never leave the others outnumbered or an enemy without an opponent.
				if ( !g->combat()->canFallBack( gnome ) ) break;
				const auto to = refuge();
				if ( to.isZero() ) break;
				return { SquadRule::FALL_BACK, 0, to };
			}
			case SquadRule::NEAR_LEADER:
			{
				const auto* head = fight.leader && fight.leader != gnome.id() ? g->gm()->gnome( fight.leader ) : nullptr;
				if ( !head ) break;
				if ( adjacentEnemy( gnome, fight, enemy ) && attack( gnome, mine, enemy, order, mind, fight ) ) return order;
				return { SquadRule::NEAR_LEADER, 0, tiles( at, head->getPos() ) <= 3 ? at : head->getPos() };
			}
			case SquadRule::ACTIONS: break;
		}
	}
	return order;
}

/// @brief Returns SUCCESS while this settler treats someone on a squad rule.
BT_RESULT Gnome::conditionHasSquadPatient( bool halt )
{
	Q_UNUSED( halt );
	const auto* treatment = GameState::squadRules ? g->medicine()->treatment( m_id ) : nullptr;
	return treatment && treatment->ordered ? BT_RESULT::SUCCESS : BT_RESULT::FAILURE;
}

/// @brief Returns SUCCESS while the squad rules want this settler to move or wait instead of attacking.
BT_RESULT Gnome::conditionHasSquadMove( bool halt )
{
	Q_UNUSED( halt );
	return SquadTactics::isMove( g->tactics()->order( *this ) ) ? BT_RESULT::SUCCESS : BT_RESULT::FAILURE;
}

/// @brief BT action: carries out a move or wait. Ends as soon as the rules say something else.
BT_RESULT Gnome::actionSquadMove( bool halt )
{
	if ( halt )
	{
		m_currentPath.clear();
		return BT_RESULT::IDLE;
	}
	const auto* order = g->tactics()->order( *this );
	if ( !SquadTactics::isMove( order ) )
	{
		m_currentPath.clear();
		return BT_RESULT::SUCCESS;
	}
	m_currentAttackTarget = 0;
	setThoughtBubble( "Combat" );
	if ( m_position == order->to )
	{
		m_currentPath.clear();
		return BT_RESULT::RUNNING;
	}
	if ( currentTarget() != order->to )
	{
		m_currentPath.clear();
		setCurrentTarget( order->to );
	}
	actionMove( false );
	return BT_RESULT::RUNNING;
}
