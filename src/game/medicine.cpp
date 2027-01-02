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
/** @file medicine.cpp
 *  Chooses medics for wounded settlers and lets them walk there, stop the bleeding and dress the wound.
 */
#include "medicine.h"
#include "families.h"

#include "../base/global.h"
#include "../base/logger.h"
#include "../base/pathfinder.h"
#include "../base/gamestate.h"
#include "combat.h"
#include "game.h"
#include "gnome.h"
#include "gnomemanager.h"
#include "inventory.h"

#include <limits>

// Sleeping has no flag of its own, only the bubble.
static bool asleep( const QString& bubble )
{
	return bubble == "Sleeping";
}

Treatment* Medicine::treatment( unsigned int medic )
{
	auto it = m_byMedic.find( medic );
	return it == m_byMedic.end() ? nullptr : &it.value();
}

int Medicine::duration( int level, bool self, bool bandaged )
{
	const int ticks = qMax( 20, 60 - 3 * qMax( 0, level ) );
	return ticks * ( self ? 2 : 1 ) * ( bandaged ? 1 : 2 );
}

bool Medicine::treatable( Gnome& patient, bool bandage, bool dress ) const
{
	const float bleeding = patient.m_anatomy.bleeding();
	if ( bleeding >= ( bandage ? Urgent : ByHand ) ) return true;
	return bandage && dress && !patient.m_anatomy.dressed() && patient.m_anatomy.worstPart() < DressBelow;
}

bool Medicine::waits( Gnome& patient ) const
{
	for ( auto it = m_byMedic.begin(); it != m_byMedic.end(); ++it )
	{
		if ( it->patient != patient.id() || it.key() == patient.id() ) continue;
		auto* medic = g->gm()->gnome( it.key() );
		// Whoever sleeps lies still anyway and should not be woken.
		return medic && !asleep( patient.m_thoughtBubble ) && ( it->done || medic->getPos().distSquare( patient.getPos() ) <= 144 ) &&
			   !g->combat()->enemyWithin( patient.getPos(), EnemyDistance );
	}
	return false;
}

void Medicine::onTick( quint64 tick )
{
	if ( tick % 20 ) return;
	for ( auto it = m_byMedic.begin(); it != m_byMedic.end(); )
	{
		auto* medic = g->gm()->gnome( it.key() );
		// A medic that never got to act, for example on a mission, must not block its patient.
		if ( !medic || medic->isDead() || tick > it->until + 60 ) it = m_byMedic.erase( it );
		else ++it;
	}
	const bool hourly = tick % 600 == 0;
	for ( auto* patient : g->gm()->gnomes() )
	{
		if ( patient->isDead() || patient->isOnMission() ) continue;
		const bool urgent = patient->m_anatomy.bleeding() >= Urgent;
		if ( !urgent && !( hourly && treatable( *patient, true, true ) ) ) continue;
		bool taken = false;
		for ( const auto& t : m_byMedic ) taken |= t.patient == patient->id();
		if ( taken || g->combat()->enemyWithin( patient->getPos(), EnemyDistance ) ) continue;
		assign( *patient, urgent );
	}
}

void Medicine::assign( Gnome& patient, bool urgent )
{
	Gnome* best  = nullptr;
	int bestCost = std::numeric_limits<int>::max();
	for ( auto* medic : g->gm()->gnomes() )
	{
		const bool self = medic == &patient;
		if ( !g->families()->adult( medic->id() ) || medic->isDead() || medic->isUnconscious() || medic->isOnMission() || m_byMedic.contains( medic->id() ) || !medic->aggroList().isEmpty() ) continue;
		// Whoever loses blood gets help first.
		if ( !self && medic->m_anatomy.bleeding() >= Urgent ) continue;
		const bool trained  = medic->skillPrios().contains( "Medic" );
		const bool sleeping = asleep( medic->m_thoughtBubble );
		if ( !urgent && ( self || !trained || sleeping || medic->need( "Hunger" ) < 20 || medic->need( "Thirst" ) < 20 ) ) continue;
		const auto& from = medic->getPos();
		const auto& to   = patient.getPos();
		int cost = abs( from.x - to.x ) + abs( from.y - to.y ) + 3 * abs( from.z - to.z ) - 2 * medic->getSkillLevel( "Medic" );
		if ( !trained ) cost += 20;
		if ( sleeping ) cost += 20;
		if ( self ) cost += 10;
		if ( cost >= bestCost || Combat::fallenBack( *medic ) || medic->conditionHasHuntTarget() == BT_RESULT::SUCCESS ) continue;
		if ( !self && !g->pf()->checkConnectedRegions( from, to ) ) continue;
		best     = medic;
		bestCost = cost;
	}
	if ( best ) start( *best, patient, urgent, false );
}

bool Medicine::order( Gnome& medic, Gnome& patient )
{
	if ( const auto* now = treatment( medic.id() ) ) return now->patient == patient.id();
	for ( const auto& t : m_byMedic )
		if ( t.patient == patient.id() ) return false;
	if ( g->combat()->enemyWithin( medic.getPos(), EnemyDistance ) || g->combat()->enemyWithin( patient.getPos(), EnemyDistance ) ) return false;
	if ( &medic != &patient && !g->pf()->checkConnectedRegions( medic.getPos(), patient.getPos() ) ) return false;
	return start( medic, patient, true, true );
}

/** @brief Finds a bandage and notes who treats whom. False if there is nothing to be done. */
bool Medicine::start( Gnome& medic, Gnome& patient, bool urgent, bool ordered )
{
	auto* best = &medic;
	Treatment t;
	t.ordered = ordered;
	t.patient = patient.id();
	t.until   = GameState::tick + GiveUp;
	bool packed = false;
	for ( auto item : best->inventoryItems() ) packed |= g->inv()->itemSID( item ) == "Bandage";
	if ( !packed )
	{
		// Medics claim their bandage when they set out, so skip those promised a moment ago.
		QSet<unsigned int> promised;
		for ( const auto& other : m_byMedic ) promised.insert( other.bandage );
		for ( auto item : g->inv()->getClosestItems( best->getPos(), true, "Bandage", "any", 1 + int( m_byMedic.size() ) ) )
		{
			if ( promised.contains( item ) ) continue;
			t.bandage = item;
			break;
		}
	}
	// Too far away: every step costs the patient blood.
	if ( t.bandage && urgent && best->getPos().distSquare( g->inv()->getItemPos( t.bandage ) ) > 900 ) t.bandage = 0;
	if ( !treatable( patient, packed || t.bandage, !urgent ) ) return false;
	m_byMedic.insert( best->id(), t );
	return true;
}

/// @brief Returns SUCCESS while this settler has a patient.
BT_RESULT Gnome::conditionHasPatient( bool halt )
{
	Q_UNUSED( halt );
	return g->medicine()->treatment( m_id ) ? BT_RESULT::SUCCESS : BT_RESULT::FAILURE;
}

/// @brief Returns SUCCESS while a medic is near and this settler should stand still.
BT_RESULT Gnome::conditionIsPatient( bool halt )
{
	Q_UNUSED( halt );
	return g->medicine()->waits( *this ) ? BT_RESULT::SUCCESS : BT_RESULT::FAILURE;
}

/// @brief BT action: stands still until the medic is done.
BT_RESULT Gnome::actionHoldStill( bool halt )
{
	if ( halt ) return BT_RESULT::IDLE;
	return g->medicine()->waits( *this ) ? BT_RESULT::RUNNING : BT_RESULT::SUCCESS;
}

/// @brief BT action: fetches a bandage, walks to the patient and treats it. The tree has dropped any job before.
BT_RESULT Gnome::actionTreat( bool halt )
{
	auto* medicine = g->medicine();
	if ( halt )
	{
		medicine->drop( m_id );
		m_currentPath.clear();
		return BT_RESULT::IDLE;
	}
	const auto stop = [&]( BT_RESULT result ) {
		medicine->drop( m_id );
		setThoughtBubble( "" );
		setCurrentTarget( Position() );
		cleanUpJob( false ); // puts down an unused bandage
		return result;
	};
	auto* t = medicine->treatment( m_id );
	if ( !t ) return stop( BT_RESULT::FAILURE );
	auto* patient   = t->patient == m_id ? this : g->gm()->gnome( t->patient );
	const bool self = patient == this;
	if ( !patient || patient->isDead() || patient->isOnMission() || GameState::tick > t->until ||
		 g->combat()->enemyWithin( m_position, Medicine::EnemyDistance ) || g->combat()->enemyWithin( patient->getPos(), Medicine::EnemyDistance ) )
	{
		return stop( BT_RESULT::FAILURE );
	}
	setThoughtBubble( "Medic" );
	m_currentAttackTarget = 0;
	const auto go = [&]( const Position& target ) {
		if ( currentTarget() != target )
		{
			m_currentPath.clear();
			setCurrentTarget( target );
		}
		return actionMove( false ) != BT_RESULT::FAILURE;
	};

	if ( t->bandage && !t->holding )
	{
		const auto at = g->inv()->getItemPos( t->bandage );
		if ( !claimedItems().contains( t->bandage ) )
		{
			if ( g->inv()->isInJob( t->bandage ) || g->inv()->isUsedBy( t->bandage ) || g->inv()->isHeldBy( t->bandage ) )
			{
				t->bandage = 0; // someone was faster
				return BT_RESULT::RUNNING;
			}
			addClaimedItem( t->bandage, m_id );
		}
		if ( m_position != at ) return go( at ) ? BT_RESULT::RUNNING : stop( BT_RESULT::FAILURE );
		m_btBlackBoard.remove( "ClaimedInventoryItem" );
		m_itemToPickUp = t->bandage;
		if ( actionPickUpItem( false ) != BT_RESULT::SUCCESS ) return stop( BT_RESULT::FAILURE );
		t->holding = true;
		return BT_RESULT::RUNNING;
	}

	if ( !self && !Combat::adjacent( m_position, patient->getPos() ) )
	{
		t->done = 0;
		// Follow a patient that walks, but do not search a new path for every step.
		const auto goal = GameState::tick % 20 == m_id % 20 || currentTarget().isZero() || m_currentPath.empty() ? patient->getPos() : currentTarget();
		return go( goal ) ? BT_RESULT::RUNNING : stop( BT_RESULT::FAILURE );
	}

	unsigned int bandage = t->holding ? t->bandage : 0;
	if ( !bandage )
	{
		for ( auto item : m_inventoryItems )
			if ( g->inv()->itemSID( item ) == "Bandage" ) bandage = item;
	}
	const QString skill = self ? "Caretaking" : "Medic";
	if ( !t->done )
	{
		m_currentPath.clear();
		t->done = GameState::tick + Medicine::duration( getSkillLevel( skill ), self, bandage );
	}
	if ( GameState::tick < t->done ) return BT_RESULT::RUNNING;

	if ( bandage )
	{
		patient->m_anatomy.stopBleeding();
		if ( !self ) patient->m_anatomy.dress();
		if ( m_inventoryItems.removeOne( bandage ) )
		{
			if ( m_carriedBandages ) --m_carriedBandages;
		}
		m_carriedItems.removeOne( bandage );
		m_claimedItems.removeOne( bandage );
		g->inv()->destroyObject( bandage );
		++medicine->bandages;
	}
	else
	{
		patient->m_anatomy.pressWound();
	}
	++medicine->treated;
	gainSkill( skill, Medicine::Experience );
	Global::logger().log( LogType::COMBAT, m_name + ( bandage ? ( self ? " puts on a bandage." : " bandages " + patient->name() + "." ) : ( self ? " presses on the wound." : " slows the bleeding of " + patient->name() + "." ) ), m_id );
	return stop( BT_RESULT::SUCCESS );
}
