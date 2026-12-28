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
// Crossbows: fetching them and their bolts, and shooting.
#include "gnome.h"

#include "../base/gamestate.h"
#include "../game/game.h"
#include "combat.h"
#include "inventory.h"
#include "militarymanager.h"
#include "squadtactics.h"
#include "world.h"

namespace
{
const char* const Crossbow = "Crossbow";
const char* const Bolt     = "CrossbowBolt";
constexpr int CheckEvery = 60, AfterNothing = 300;
} // namespace

const QMap<QString, Combat::Sidearm>& Combat::sidearms()
{
	// Weight counts against Strength together with the armor. A dagger is always light enough.
	static const QMap<QString, Sidearm> all { { "Dagger", { 0, 14, 0, DT_PIERCING } }, { "Sword", { 3, 20, 0, DT_SLASH } }, { "HandAxe", { 3, 20, 0, DT_SLASH } }, { "Hammer", { 4, 20, 25, DT_BLUNT } } };
	return all;
}

/// @brief What a uniform with a crossbow has beside it. Uniforms from before there was a choice get a dagger.
QString Combat::sidearmOf( const Uniform* uniform )
{
	if ( !uniform || uniform->parts.value( "RightHandHeld" ).item != Crossbow ) return QString();
	if ( !uniform->parts.contains( "Sidearm" ) ) return "Dagger";
	const auto item = uniform->parts.value( "Sidearm" ).item;
	return sidearms().contains( item ) ? item : QString();
}

bool Combat::canShoot( const Creature& shooter ) const
{
	return shooter.bolts() > 0;
}

bool Combat::fightsFromAfar( const Creature& creature ) const
{
	return canCast( creature ) || canShoot( creature );
}

bool Combat::inShotRange( const Creature& shooter, const Creature& target ) const
{
	if ( !canShoot( shooter ) ) return false;
	const auto from = shooter.getPos(), to = target.getPos();
	return from.z == to.z && from.distSquare( to ) <= ShotRange * ShotRange && g->w()->isLineOfSight( from, to );
}

bool Combat::tryShoot( Creature& shooter, Creature& target )
{
	if ( !canShoot( shooter ) || shooter.m_globalCooldown > 0 || shooter.m_rightHandCooldown > 0 ) return false;
	AttackRequest shot;
	shot.attackerID = shooter.id();
	shot.targetID   = target.id();
	shot.slot       = AttackSlot::SHOT;
	shot.type       = DT_PIERCING;
	shot.skill      = qMax( 0, shooter.getSkillLevel( "Crossbow" ) );
	shot.damage     = ShotDamage;
	// Reloading takes half as long again with an enemy in reach.
	shot.interval   = qMax( 15, ShotInterval - shot.skill )  * ( adjacent( shooter.getPos(), target.getPos() ) ? 3 : 2 ) / 2;
	shot.recovery   = 5;
	shot.verb       = " shoots at ";
	return request( shot ).committed();
}

int Gnome::bolts() const
{
	return m_carriedBolts && m_equipment.rightHandHeld.item == Crossbow ? m_carriedBolts : 0;
}

/// @brief Takes one bolt out of the quiver. A bolt that missed lies near the target and can be used again.
void Gnome::spendBolt( const Position& landed, bool broken )
{
	for ( auto item : m_inventoryItems )
	{
		if ( g->inv()->itemSID( item ) != Bolt ) continue;
		m_inventoryItems.removeOne( item );
		m_carriedBolts = qMax( 0, m_carriedBolts - 1 );
		if ( broken )
			g->inv()->destroyObject( item );
		else
			g->inv()->putDownItem( item, landed );
		return;
	}
	m_carriedBolts = 0;
}

void Gnome::dropBolts()
{
	const auto items = m_inventoryItems;
	for ( auto item : items )
	{
		if ( g->inv()->itemSID( item ) != Bolt ) continue;
		m_inventoryItems.removeOne( item );
		g->inv()->putDownItem( item, m_position );
	}
	m_carriedBolts = 0;
}

void Gnome::dropSidearm()
{
	if ( !m_sidearm ) return;
	if ( m_inventoryItems.removeOne( m_sidearm ) ) g->inv()->putDownItem( m_sidearm, m_position );
	m_sidearm      = 0;
	m_sidearmDrawn = false;
}

/// @brief Looks for the weapon of the uniform when duty calls, and for bolts whenever there is time.
///        Weapons in peace time are left to the uniform check, which runs between jobs.
BT_RESULT Gnome::conditionNeedsArms( bool halt )
{
	Q_UNUSED( halt );
	if ( GameState::tick < m_nextArmsCheck ) return m_armsItem ? BT_RESULT::SUCCESS : BT_RESULT::FAILURE;
	m_nextArmsCheck = GameState::tick + CheckEvery;
	m_armsItem      = 0;
	const auto* uniform = m_roleID ? g->mil()->uniform( m_roleID ) : nullptr;
	const auto wanted   = uniform ? uniform->parts.value( "RightHandHeld" ) : UniformItem();
	const bool urgent   = g->tactics()->onDuty( m_id );
	if ( m_carriedBolts && wanted.item != Crossbow ) dropBolts();
	const auto side = Combat::sidearmOf( uniform );
	if ( m_sidearm && g->inv()->itemSID( m_sidearm ) != side ) dropSidearm();
	const bool lacksSide = !m_sidearm && !side.isEmpty() && !urgent;
	if ( wanted.item.isEmpty() || wanted.item == "none" ) return BT_RESULT::FAILURE;

	if ( m_job && !urgent ) return BT_RESULT::FAILURE;
	const auto& held = m_equipment.rightHandHeld;
	if ( held.item != wanted.item || ( wanted.material != "any" && held.material != wanted.material ) )
	{
		if ( urgent ) m_armsItem = g->inv()->getClosestItem( m_position, true, wanted.item, wanted.material );
	}
	else if ( held.item == Crossbow && ( m_carriedBolts < ( urgent ? 5 : Combat::BoltsCarried ) || lacksSide ) )
	{
		if ( m_carriedBolts < ( urgent ? 5 : Combat::BoltsCarried ) ) m_armsItem = g->inv()->getClosestItem( m_position, true, Bolt, "any" );
		if ( !m_armsItem && lacksSide ) m_armsItem = g->inv()->getClosestItem( m_position, true, side, "any" );
	}
	else
	{
		return BT_RESULT::FAILURE;
	}
	if ( !m_armsItem ) m_nextArmsCheck = GameState::tick + AfterNothing;
	return m_armsItem ? BT_RESULT::SUCCESS : BT_RESULT::FAILURE;
}

/// @brief BT action: walks to the item found before and takes it, bolts by the handful.
BT_RESULT Gnome::actionArmUp( bool halt )
{
	const auto stop = [&]( BT_RESULT result, int pause ) {
		m_currentPath.clear();
		m_armsItem      = 0;
		m_nextArmsCheck = GameState::tick + pause;
		return result;
	};
	if ( halt ) return stop( BT_RESULT::IDLE, CheckEvery );
	// Nothing is reserved, so somebody else may have been faster.
	auto* inv = g->inv();
	if ( !m_armsItem || !inv->itemExists( m_armsItem ) || inv->isHeldBy( m_armsItem ) || inv->isInJob( m_armsItem ) ) return stop( BT_RESULT::FAILURE, 1 );
	const auto to = inv->getItemPos( m_armsItem );
	if ( m_position != to )
	{
		if ( currentTarget() != to )
		{
			m_currentPath.clear();
			setCurrentTarget( to );
		}
		if ( actionMove( false ) == BT_RESULT::FAILURE ) return stop( BT_RESULT::FAILURE, AfterNothing );
		return BT_RESULT::RUNNING;
	}
	if ( inv->itemSID( m_armsItem ) == Bolt )
	{
		for ( auto item : inv->getClosestItems( m_position, true, QString( Bolt ), QString( "any" ), 5 * Combat::BoltsCarried ) )
		{
			if ( m_carriedBolts >= Combat::BoltsCarried ) break;
			if ( inv->getItemPos( item ) != m_position ) continue;
			inv->pickUpItem( item, m_id );
			m_inventoryItems.append( item );
			++m_carriedBolts;
		}
		return stop( BT_RESULT::SUCCESS, 1 );
	}
	if ( m_equipment.rightHandHeld.item == Crossbow && inv->itemSID( m_armsItem ) != Crossbow )
	{
		inv->pickUpItem( m_armsItem, m_id );
		m_inventoryItems.append( m_armsItem );
		m_sidearm = m_armsItem;
		return stop( BT_RESULT::SUCCESS, 1 );
	}
	auto& held = m_equipment.rightHandHeld;
	if ( held.itemID )
	{
		inv->putDownItem( held.itemID, m_position );
		inv->setInJob( held.itemID, 0 );
		held = EquipmentItem();
	}
	m_btBlackBoard.insert( "ClaimedUniformItem", m_armsItem );
	m_btBlackBoard.insert( "ClaimedUniformItemSlot", "RightHandHeld" );
	equipItem();
	return stop( BT_RESULT::SUCCESS, 1 );
}

void Gnome::armNow()
{
	const auto* uniform = g->mil()->uniform( m_roleID );
	if ( !uniform ) return;
	const auto weapon = uniform->parts.value( "RightHandHeld" ).item;
	for ( const QString& sid : { weapon, QString( weapon == Crossbow ? Bolt : "" ), Combat::sidearmOf( uniform ) } )
	{
		if ( sid.isEmpty() || ( sid != weapon && m_equipment.rightHandHeld.item != Crossbow ) ) continue;
		for ( auto item : g->inv()->getClosestItems( m_position, true, sid, QString( "any" ), 50 ) )
		{
			if ( g->inv()->getItemPos( item ) != m_position || g->inv()->isHeldBy( item ) ) continue;
			m_armsItem = item;
			actionArmUp( false );
			break;
		}
	}
	m_armsItem = 0;
}
