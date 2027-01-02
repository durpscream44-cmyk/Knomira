/*
	This file is part of Ingnomia https://github.com/rschurade/Ingnomia
    Copyright (C) 2017-2020  Ralph Schurade, Ingnomia Team

    This program is free software: you can redistribute it and/or modify
    it under the terms of the GNU Affero General Public License as published by
    the Free Software Foundation, either version 3 of the License, or
    (at your option) any later version.

    This program is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
    GNU Affero General Public License for more details.

    You should have received a copy of the GNU Affero General Public License
    along with this program.  If not, see <https://www.gnu.org/licenses/>.
*/
#include "townbell.h"
#include "families.h"

#include "../base/gamestate.h"
#include "../base/global.h"
#include "../base/logger.h"
#include "../base/util.h"
#include "combat.h"
#include "creaturemanager.h"
#include "game.h"
#include "gnome.h"
#include "gnomemanager.h"
#include "militarymanager.h"
#include "monster.h"
#include "room.h"
#include "roommanager.h"
#include "squadtactics.h"
#include "world.h"

static bool fit( const Gnome* gnome )
{
	return gnome && !gnome->isDead() && !gnome->isUnconscious() && !gnome->isOnMission();
}

void TownBell::init()
{
	const auto in = GameState::townBell;
	automatic     = in.value( "Automatic", true ).toBool();
	m_place       = Position( in.value( "Place" ).toString() );
	m_keeper      = in.value( "Keeper" ).toUInt();
	m_squad       = in.value( "Squad" ).toUInt();
	m_state       = (State)qBound( 0, in.value( "State" ).toInt(), STATES - 1 );
	m_forRaid     = in.value( "ForRaid" ).toBool();
	m_silenced    = in.value( "Silenced" ).toBool();
	m_rungAt      = in.value( "RungAt" ).toULongLong();
	if ( !in.contains( "Place" ) ) m_place = Position();
	findBell();
	if ( m_bell.isZero() ) m_state = QUIET;
	findGround();
}

QVariantMap TownBell::serialize() const
{
	QVariantMap out { { "Automatic", automatic }, { "Keeper", m_keeper }, { "Squad", m_squad }, { "State", (int)m_state },
		{ "ForRaid", m_forRaid }, { "Silenced", m_silenced }, { "RungAt", m_rungAt } };
	if ( hasPlace() ) out.insert( "Place", m_place.toString() );
	return out;
}

void TownBell::findBell()
{
	const auto& built = g->w()->wallConstructions();
	const auto isBell = []( const QVariantMap& what ) { return what.value( "Group" ).toString() == "AlarmBell"; };
	if ( !m_bell.isZero() && isBell( built.value( m_bell.toInt() ) ) ) return;
	m_bell = Position();
	for ( auto it = built.constBegin(); it != built.constEnd(); ++it )
		if ( isBell( it.value() ) ) { m_bell = Position( it.key() ); return; }
}

/** @brief The tiles people gather on: a room, or the open ground around a tile. */
void TownBell::findGround()
{
	m_ground.clear();
	const auto center = hasPlace() ? m_place : m_bell;
	if ( center.isZero() ) return;
	if ( auto* room = g->rm()->getRoomAtPos( center ) )
	{
		for ( const auto* tile : room->getFields() )
			if ( g->w()->isWalkableGnome( tile->pos ) ) m_ground.insert( tile->pos.toInt() );
	}
	else
	{
		for ( int y = -Around; y <= Around; ++y )
			for ( int x = -Around; x <= Around; ++x )
				if ( const Position at( center.x + x, center.y + y, center.z ); at.valid() && g->w()->isWalkableGnome( at ) ) m_ground.insert( at.toInt() );
	}
}

QList<Position> TownBell::ground() const
{
	QList<Position> out;
	for ( auto id : m_ground ) out.append( Position( id ) );
	return out;
}

QString TownBell::setPlace( const Position& at )
{
	const auto before = m_place;
	m_place           = at;
	findGround();
	if ( !at.isZero() && m_ground.isEmpty() )
	{
		m_place = before;
		findGround();
		return "Nobody can stand there.";
	}
	if ( at.isZero() ) return "Everyone gathers at the bell.";
	return g->rm()->getRoomAtPos( at ) ? "Everyone gathers in this room." : "Everyone gathers around this tile.";
}

void TownBell::setKeeper( unsigned int gnomeID, unsigned int squadID )
{
	m_keeper = squadID ? 0 : gnomeID;
	m_squad  = squadID;
	m_ringer = 0;
}

Position TownBell::rope( const Gnome& gnome ) const
{
	if ( m_bell.isZero() ) return Position();
	if ( gnome.getPos() == m_bell || Combat::adjacent( gnome.getPos(), m_bell ) ) return gnome.getPos();
	Position best;
	for ( int y = -1; y <= 1; ++y )
		for ( int x = -1; x <= 1; ++x )
		{
			const Position at( m_bell.x + x, m_bell.y + y, m_bell.z );
			if ( !at.valid() || !g->w()->isWalkableGnome( at ) || !g->w()->regionMap().checkConnectedRegions( gnome.getPos(), at ) ) continue;
			if ( best.isZero() || gnome.getPos().distSquare( at ) < gnome.getPos().distSquare( best ) ) best = at;
		}
	return best;
}

/** @brief The keeper, or the nearest of the bell squad. Anyone if none of them can. */
unsigned int TownBell::chooseRinger() const
{
	unsigned int best = 0;
	int least         = 0;
	for ( const auto* gnome : g->gm()->gnomes() )
	{
		if ( !fit( gnome ) || !g->families()->adult( gnome->id() ) || rope( *gnome ).isZero() ) continue;
		int rank = 1;
		if ( m_keeper ) rank = gnome->id() == m_keeper ? 0 : 1;
		if ( m_squad )
		{
			const auto* squad = g->mil()->getSquadForGnome( gnome->id() );
			rank              = squad && squad->id == m_squad ? 0 : 1;
		}
		// Someone with an enemy at his throat comes last.
		for ( const auto* monster : g->cm()->monsters() )
			if ( !monster->isDead() && Combat::adjacent( monster->getPos(), gnome->getPos() ) ) { rank += 2; break; }
		const int cost = rank * 1000000 + gnome->getPos().distSquare( m_bell );
		if ( !best || cost < least )
		{
			best  = gnome->id();
			least = cost;
		}
	}
	return best;
}

QString TownBell::order()
{
	findBell();
	if ( m_bell.isZero() ) return "Build an alarm bell first. A blacksmith makes it, then place it anywhere.";
	if ( m_state != QUIET ) return {};
	m_ringer = chooseRinger();
	if ( !m_ringer ) return "Nobody can reach the bell.";
	m_state   = ORDERED;
	m_pulled  = 0;
	m_forRaid = m_raid;
	return {};
}

void TownBell::allClear()
{
	if ( m_state == QUIET ) return;
	const bool rung = m_state == RUNG;
	m_state         = QUIET;
	m_ringer        = 0;
	m_silenced      = m_raid;
	if ( rung ) say( "All clear. Everyone goes back to work." );
}

void TownBell::pull( const Gnome& gnome )
{
	if ( m_state != ORDERED || gnome.id() != m_ringer || ++m_pulled < RingTicks ) return;
	m_state  = RUNG;
	m_rungAt = GameState::tick;
	m_ringer = 0;
	findGround();
	say( gnome.name() + " rings the bell. " + ( m_forRaid ? "Everyone who does not fight gathers." : "Everyone gathers." ) );
}

void TownBell::onTick( quint64 tick )
{
	if ( tick % CheckEvery ) return;
	findBell();
	m_raid = false;
	for ( const auto* monster : g->cm()->monsters() ) m_raid |= monster->isRaider() && !monster->isDead() && !monster->isLeaving();
	if ( !m_raid ) m_silenced = false;

	if ( m_bell.isZero() )
	{
		m_state  = QUIET;
		m_ringer = 0;
		m_ground.clear();
		return;
	}
	if ( m_state != RUNG || !( tick % ( 10 * CheckEvery ) ) ) findGround();
	switch ( m_state )
	{
		case QUIET:
			if ( m_raid && automatic && !m_silenced && !sheltered ) order();
			break;
		case ORDERED:
			if ( m_forRaid && !m_raid )
			{
				m_state  = QUIET;
				m_ringer = 0;
			}
			else if ( const auto* gnome = g->gm()->gnome( m_ringer ); !fit( gnome ) || rope( *gnome ).isZero() )
			{
				m_ringer = chooseRinger();
				m_pulled = 0;
			}
			break;
		case RUNG:
			// Raiders came while everyone was gathered: from now on it is about them.
			if ( m_raid ) m_forRaid = true;
			if ( m_forRaid && !m_raid )
			{
				m_state = QUIET;
				say( "The raid is over. Everyone goes back to work." );
			}
			else if ( !m_forRaid && tick - m_rungAt > quint64( PeaceHours ) * Global::util->ticksPerMinute * Global::util->minutesPerHour )
			{
				m_state = QUIET;
				say( "Nothing happened for a while. Everyone goes back to work." );
			}
			break;
		case STATES: break;
	}
}

/** @brief Squads with a post or with orders to attack raiders. */
bool TownBell::fights( const Gnome& gnome ) const
{
	if ( g->tactics()->onDuty( gnome.id() ) ) return true;
	const auto* squad = g->mil()->getSquadForGnome( gnome.id() );
	if ( !squad ) return false;
	for ( const auto& prio : squad->priorities )
		if ( prio.type == "Goblin" ) return prio.attitude == MilAttitude::ATTACK || prio.attitude == MilAttitude::HUNT;
	return false;
}

bool TownBell::calls( const Gnome& gnome ) const
{
	if ( g->families()->baby( gnome.id() ) ) return false;
	if ( m_state != RUNG || closing || m_ground.isEmpty() || ( m_forRaid && fights( gnome ) ) ) return false;
	// Shut away somewhere else he is no use here, and walls keep raiders off him too.
	return g->w()->regionMap().checkConnectedRegions( gnome.getPos(), Position( *m_ground.constBegin() ) );
}

Position TownBell::spot( const Gnome& gnome ) const
{
	Q_UNUSED( gnome );
	if ( m_ground.isEmpty() ) return Position();
	return Position( *std::next( m_ground.constBegin(), rand() % m_ground.size() ) );
}

void TownBell::say( const QString& text ) const
{
	Global::logger().log( LogType::COLONY, "Bell: " + text, 0 );
}

QString TownBell::status() const
{
	if ( m_bell.isZero() ) return "Build an alarm bell first. A blacksmith makes it, then place it anywhere.";
	if ( m_state == ORDERED )
	{
		const auto* gnome = g->gm()->gnome( m_ringer );
		return gnome ? gnome->name() + " runs to the bell." : QString( "Nobody can reach the bell." );
	}
	if ( m_state == QUIET ) return "The bell is quiet.";
	int here = 0, called = 0;
	for ( const auto* gnome : g->gm()->gnomes() )
	{
		if ( !fit( gnome ) || !calls( *gnome ) ) continue;
		++called;
		here += gathered( gnome->getPos() );
	}
	return QString( "The bell has rung. %1 of %2 are here." ).arg( here ).arg( called );
}

/// @brief Returns SUCCESS while this settler was sent to ring the bell.
BT_RESULT Gnome::conditionRingsBell( bool halt )
{
	Q_UNUSED( halt );
	return g->bell()->state() == TownBell::ORDERED && g->bell()->ringer() == m_id ? BT_RESULT::SUCCESS : BT_RESULT::FAILURE;
}

/// @brief BT action: runs to the bell and rings it.
BT_RESULT Gnome::actionRingBell( bool halt )
{
	if ( halt )
	{
		m_currentPath.clear();
		return BT_RESULT::IDLE;
	}
	if ( conditionRingsBell( false ) == BT_RESULT::FAILURE ) return BT_RESULT::SUCCESS;
	const auto to = g->bell()->rope( *this );
	if ( to.isZero() ) return BT_RESULT::FAILURE;
	if ( m_position == to )
	{
		m_currentPath.clear();
		m_facing = getFacing( m_position, g->bell()->bell() );
		g->bell()->pull( *this );
		return BT_RESULT::RUNNING;
	}
	m_currentAttackTarget = 0;
	if ( currentTarget() != to )
	{
		m_currentPath.clear();
		setCurrentTarget( to );
	}
	actionMove( false );
	return BT_RESULT::RUNNING;
}

/// @brief The meeting place of whoever called: the shelter's room, or that of the bell.
BT_RESULT Gnome::conditionIsInSafeRoom( bool halt )
{
	if ( GameState::alarm == 2 ) return Creature::conditionIsInSafeRoom( halt );
	return g->bell()->gathered( m_position ) ? BT_RESULT::SUCCESS : BT_RESULT::FAILURE;
}

BT_RESULT Gnome::actionGetSafeRoomPosition( bool halt )
{
	if ( GameState::alarm == 2 ) return Creature::actionGetSafeRoomPosition( halt );
	const auto to = g->bell()->spot( *this );
	if ( to.isZero() ) return BT_RESULT::FAILURE;
	setCurrentTarget( to );
	m_thoughtBubble = "";
	return BT_RESULT::SUCCESS;
}
