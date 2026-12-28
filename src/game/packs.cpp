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
#include "packs.h"

#include "../base/gamestate.h"
#include "../game/game.h"
#include "animal.h"
#include "combat.h"
#include "creaturemanager.h"
#include "farmingmanager.h"
#include "gnome.h"
#include "gnomemanager.h"
#include "inventory.h"
#include "militarymanager.h"
#include "pasture.h"
#include "squadtactics.h"
#include "world.h"

namespace
{
const char* const Carts[] = { "Cart", "MineCart" };

int tiles( const Position& a, const Position& b )
{
	return a.z == b.z ? qMax( abs( a.x - b.x ), abs( a.y - b.y ) ) : 1000;
}
} // namespace

bool Packs::canTake( unsigned int animalID ) const
{
	auto* animal = g->cm()->animal( animalID );
	if ( !animal || animal->isDead() || animal->toDestroy() || has( animalID ) ) return false;
	const auto species = animal->species();
	return ( species == "Yak" || species == "Llama" || species == "Cow" ) && animal->isTame() && animal->isAdult() && !animal->isPregnant() &&
		   !animal->inJob() && !animal->toButcher() && !animal->isBattleBeast();
}

bool Packs::take( unsigned int animalID, unsigned int squadID )
{
	if ( !canTake( animalID ) || ( squadID && ( !g->mil()->squad( squadID ) || beastOf( squadID ) || cartOf( squadID ) ) ) ) return false;
	auto* animal = g->cm()->animal( animalID );
	Duty duty;
	duty.squadID = squadID;
	duty.pasture = animal->pastureID();
	duty.last    = animal->getPos();
	if ( auto* from = g->fm()->getPasture( duty.pasture ) ) from->removeAnimal( animalID );
	animal->setPastureID( 0 );
	animal->beginBattleDuty(); // stops whatever it was doing
	m_duty.insert( animalID, duty );
	return true;
}

bool Packs::takeCart( unsigned int squadID )
{
	const auto* squad = g->mil()->squad( squadID );
	if ( !squad || squad->gnomes.isEmpty() || beastOf( squadID ) || cartOf( squadID ) ) return false;
	const auto* gnome = g->gm()->gnome( squad->gnomes.first() );
	const auto cart   = gnome ? g->inv()->getClosestItem( gnome->m_position, true, Carts[0], "any" ) : 0;
	if ( !cart ) return false;
	Duty duty;
	duty.wheels  = true;
	duty.squadID = squadID;
	duty.home    = g->inv()->getItemPos( cart );
	duty.last    = duty.home;
	g->inv()->setIsUsedBy( cart, squadID ); // no hauler takes it
	m_duty.insert( cart, duty );
	return true;
}

bool Packs::release( unsigned int animalID )
{
	auto it = m_duty.find( animalID );
	if ( it == m_duty.end() ) return false;
	if ( it->wheels )
	{
		const bool there = g->inv()->itemExists( animalID );
		drop( *it, there ? g->inv()->getItemPos( animalID ) : it->last );
		if ( there ) g->inv()->setIsUsedBy( animalID, 0 );
		m_duty.erase( it );
		return true;
	}
	auto* animal = g->cm()->animal( animalID );
	drop( *it, animal ? animal->getPos() : it->last );
	const auto pasture = it->pasture;
	m_duty.erase( it );
	if ( !animal || animal->isDead() ) return true;
	animal->setFollowID( 0 );
	animal->setFollowPosition( Position() );
	animal->endBattleDuty();
	// If its old pasture is gone or full, any other one can pick it up as usual.
	if ( auto* home = g->fm()->getPasture( pasture ) ) home->addAnimal( animalID );
	return true;
}

const Packs::Duty* Packs::duty( unsigned int animalID ) const
{
	const auto it = m_duty.constFind( animalID );
	return it == m_duty.constEnd() ? nullptr : &*it;
}

unsigned int Packs::beastOf( unsigned int squadID ) const
{
	for ( auto it = m_duty.cbegin(); squadID && it != m_duty.cend(); ++it )
		if ( it->squadID == squadID && !it->wheels ) return it.key();
	return 0;
}

unsigned int Packs::cartOf( unsigned int squadID ) const
{
	for ( auto it = m_duty.cbegin(); squadID && it != m_duty.cend(); ++it )
		if ( it->squadID == squadID && it->wheels ) return it.key();
	return 0;
}

const Packs::Duty* Packs::storeDuty( unsigned int squadID ) const
{
	const auto beast = beastOf( squadID );
	return duty( beast ? beast : cartOf( squadID ) );
}

Position Packs::storeOf( unsigned int squadID ) const
{
	if ( const auto* animal = g->cm()->animal( beastOf( squadID ) ) ) return animal->isDead() ? Position() : animal->getPos();
	const auto cart = cartOf( squadID );
	return cart && g->inv()->itemExists( cart ) ? g->inv()->getItemPos( cart ) : Position();
}

int Packs::squadCarts() const
{
	return std::count_if( m_duty.cbegin(), m_duty.cend(), []( const Duty& duty ) { return duty.wheels; } );
}

int Packs::carters() const
{
	return std::count_if( m_duty.cbegin(), m_duty.cend(), []( const Duty& duty ) { return !duty.squadID; } );
}

bool Packs::pulled( unsigned int gnomeID ) const
{
	return std::any_of( m_duty.cbegin(), m_duty.cend(), [gnomeID]( const Duty& duty ) { return !duty.wheels && duty.puller == gnomeID; } );
}

bool Packs::tows( unsigned int gnomeID ) const
{
	return std::any_of( m_duty.cbegin(), m_duty.cend(), [gnomeID]( const Duty& duty ) { return duty.wheels && duty.puller == gnomeID; } );
}

bool Packs::waitsAt( unsigned int cart ) const
{
	return std::any_of( m_duty.cbegin(), m_duty.cend(), [cart]( const Duty& duty ) { return !duty.squadID && !duty.puller && duty.cart == cart; } );
}

Packs::Supply Packs::kindOf( unsigned int item ) const
{
	const auto sid = g->inv()->itemSID( item );
	if ( sid == "CrossbowBolt" ) return BOLTS;
	if ( sid == "Bandage" ) return BANDAGES;
	return g->inv()->drinkValue( item ) > 0 ? DRINK : FOOD;
}

int Packs::carried( unsigned int squadID, Supply kind ) const
{
	const auto* mine = storeDuty( squadID );
	return mine ? std::count_if( mine->load.cbegin(), mine->load.cend(), [&]( unsigned int item ) { return kindOf( item ) == kind; } ) : 0;
}

bool Packs::isMedic( const Gnome& gnome ) const
{
	const auto* squad = g->mil()->getSquadForGnome( gnome.m_id );
	return squad && g->tactics()->post( *squad, gnome.m_id ).role == SquadRole::MEDIC;
}

int Packs::lacks( const Gnome& gnome, Supply kind ) const
{
	if ( kind == BOLTS )
	{
		return gnome.m_equipment.rightHandHeld.item == "Crossbow" ? qMax( 0, Combat::BoltsCarried - gnome.m_carriedBolts ) : 0;
	}
	if ( kind == BANDAGES )
	{
		return isMedic( gnome ) ? qMax( 0, MedicKit - gnome.m_carriedBandages ) : 0;
	}
	return 0;
}

void Packs::noCartWay( unsigned int stockpileID )
{
	m_noWay.insert( stockpileID, GameState::tick + 14400 );
}

bool Packs::cartWay( unsigned int stockpileID ) const
{
	return m_noWay.value( stockpileID ) <= GameState::tick;
}

void Packs::drop( Duty& duty, const Position& at )
{
	for ( auto item : duty.load )
		if ( g->inv()->itemExists( item ) ) g->inv()->putDownItem( item, at );
	duty.load.clear();
}

/// @brief Walks the beast closer. True once it is near enough.
bool Packs::walk( Animal& animal, const Position& to, int near )
{
	if ( tiles( animal.m_position, to ) <= near )
	{
		animal.m_currentPath.clear();
		return true;
	}
	// Keep the current path until the goal has moved well away from its end.
	if ( animal.m_currentPath.empty() || ( near ? tiles( animal.currentTarget(), to ) > near : animal.currentTarget() != to ) )
	{
		animal.m_currentPath.clear();
		animal.setCurrentTarget( to );
	}
	animal.actionMove( false );
	return false;
}

void Packs::tick( Animal& animal )
{
	auto it = m_duty.find( animal.m_id );
	if ( it == m_duty.end() ) return;
	animal.m_currentAttackTarget = 0;
	if ( it->wheels ) return;
	if ( it->squadID )
		supply( animal, *it );
	else
		pull( animal, *it );
}

void Packs::pull( Animal& animal, Duty& duty )
{
	if ( duty.puller ) return;
	if ( GameState::tick >= duty.nextLook )
	{
		duty.nextLook = GameState::tick + 10;
		for ( const auto* gnome : g->gm()->gnomes() )
		{
			if ( !gnome->pullsCart() || tiles( gnome->m_position, animal.m_position ) > Reach || pulled( gnome->m_id ) ) continue;
			duty.puller = gnome->m_id;
			duty.last   = gnome->m_position;
			animal.m_currentPath.clear();
			animal.setFollowID( gnome->m_id );
			return;
		}
	}
	if ( GameState::tick >= duty.nextFetch || ( duty.cart && !g->inv()->itemExists( duty.cart ) ) )
	{
		duty.nextFetch = GameState::tick + 100;
		duty.cart = 0;
		int nearest = 0;
		for ( const auto* kind : Carts )
			for ( auto cart : g->inv()->getClosestItems( animal.m_position, true, QString( kind ), QString( "any" ), 1 + carters() ) )
			{
				const int away = animal.m_position.distSquare( g->inv()->getItemPos( cart ) );
				if ( waitsAt( cart ) || ( duty.cart && away >= nearest ) ) continue;
				duty.cart = cart;
				nearest   = away;
			}
	}
	if ( duty.cart && !g->inv()->isHeldBy( duty.cart ) ) walk( animal, g->inv()->getItemPos( duty.cart ), 1 );
}

void Packs::supply( Animal& animal, Duty& duty )
{
	const auto* squad = g->mil()->squad( duty.squadID );
	if ( !squad ) return; // released in onTick
	if ( GameState::tick >= duty.nextLook )
	{
		duty.nextLook = GameState::tick + 20;
		handOut( animal.m_position, duty, *squad );
	}

	// Out with the squad: behind the last one of the back row, or behind the leader if there is none.
	const Gnome *back = nullptr, *any = nullptr;
	const bool fights = g->tactics()->fighting( squad->id );
	for ( auto id : squad->gnomes )
	{
		const auto* gnome = g->gm()->gnome( id );
		if ( !gnome || gnome->isDead() || gnome->goneOffMap() || gnome->isOnMission() ) continue;
		if ( !fights && !g->tactics()->onDuty( id ) ) continue;
		if ( !any ) any = gnome;
		if ( g->tactics()->post( *squad, id ).back ) back = gnome;
	}
	if ( const auto* with = back ? back : any )
	{
		walk( animal, with->getPos(), Reach );
		return;
	}
	if ( !g->tactics()->raidAlert() && restock( animal, duty, *squad ) ) return;
	// Nothing to do. It waits on its pasture.
	auto* home = g->fm()->getPasture( duty.pasture );
	if ( home && home->countTiles() > 0 && !home->covers( animal.m_position ) )
	{
		if ( animal.m_currentPath.empty() && ( animal.currentTarget().isZero() || !home->covers( animal.currentTarget() ) ) )
			animal.setCurrentTarget( home->randomFieldPos() );
		animal.actionMove( false );
	}
}

/// @brief Fetches what is missing, one kind after the other. True while there is something to fetch.
bool Packs::restock( Animal& animal, Duty& duty, const Squad& squad )
{
	auto* inv = g->inv();
	if ( duty.cart ) // here the item it walks to
	{
		const bool there = inv->itemExists( duty.cart ) && !inv->isHeldBy( duty.cart ) && !inv->isInJob( duty.cart );
		if ( there )
		{
			const auto at = inv->getItemPos( duty.cart );
			if ( !g->w()->regionMap().checkConnectedRegions( animal.m_position, at ) )
			{
				duty.cart = 0;
				return false;
			}
			if ( !walk( animal, at, 0 ) ) return true;
			load( animal.m_id, duty, squad );
		}
		duty.cart = 0;
	}
	return findSupply( animal.m_position, duty, squad );
}

/// @brief Takes what the squad lacks from the tile where the item to fetch lies.
void Packs::load( unsigned int holder, Duty& duty, const Squad& squad )
{
	auto* inv       = g->inv();
	const auto at   = inv->getItemPos( duty.cart );
	const auto kind = kindOf( duty.cart );
	int missing     = Keeps[kind] - carried( squad.id, kind );
	for ( auto item : inv->getClosestItems( at, true, inv->itemSID( duty.cart ), QString( "any" ), qMax( 1, missing ) ) )
	{
		if ( missing <= 0 ) break;
		if ( inv->getItemPos( item ) != at ) continue;
		inv->pickUpItem( item, holder );
		duty.load.append( item );
		--missing;
	}
	duty.cart = 0;
}

/// @brief Looks for the next thing to fetch. True if there is one.
bool Packs::findSupply( Position from, Duty& duty, const Squad& squad )
{
	auto* inv = g->inv();
	if ( GameState::tick < duty.nextFetch ) return false;
	duty.nextFetch = GameState::tick + 60;
	bool bows = false, medics = false;
	for ( auto id : squad.gnomes )
	{
		const auto* gnome = g->gm()->gnome( id );
		if ( !gnome ) continue;
		bows |= gnome->m_equipment.rightHandHeld.item == "Crossbow";
		medics |= g->tactics()->post( squad, id ).role == SquadRole::MEDIC;
	}
	for ( int kind = 0; kind < SUPPLIES && !squad.gnomes.isEmpty(); ++kind )
	{
		const int have = carried( squad.id, (Supply)kind );
		// A few used up are not worth a walk.
		if ( have > Keeps[kind] * 2 / 3 || ( kind == BOLTS && !bows ) || ( kind == BANDAGES && !medics ) ) continue;
		if ( kind == BOLTS || kind == BANDAGES ) duty.cart = inv->getClosestItem( from, true, kind == BOLTS ? "CrossbowBolt" : "Bandage", "any" );
		else duty.cart = kind == FOOD ? inv->getFoodItem( from ) : inv->getDrinkItem( from );
		if ( duty.cart ) return true;
	}
	return false;
}

/// @brief Who pulls the hand cart in quiet times: a member with that rule, else the last of the back row or of the squad.
Gnome* Packs::hand( const Duty& duty, const Squad& squad ) const
{
	const auto fit = [&]( unsigned int id ) {
		auto* gnome = g->gm()->gnome( id );
		return gnome && !gnome->isDead() && !gnome->isUnconscious() && !gnome->isOnMission() && !gnome->goneOffMap() && !gnome->pullsCart() ? gnome : nullptr;
	};
	if ( duty.puller && squad.gnomes.contains( duty.puller ) ) return fit( duty.puller );
	Gnome *last = nullptr, *back = nullptr;
	for ( auto id : squad.gnomes )
	{
		auto* gnome = fit( id );
		if ( !gnome ) continue;
		const auto post = g->tactics()->post( squad, id );
		for ( const auto& rule : post.list() )
			if ( rule.enabled && rule.action == SquadRule::PULL_CART ) return gnome;
		last = gnome;
		if ( post.back ) back = gnome;
	}
	return back ? back : last;
}

bool Packs::cartFree( const Gnome& gnome, const Squad& squad ) const
{
	const auto cart  = cartOf( squad.id );
	const auto* mine = duty( cart );
	if ( !mine || ( mine->puller && mine->puller != gnome.m_id ) || GameState::tick < mine->nextPull || !g->inv()->itemExists( cart ) ) return false;
	const auto at = g->inv()->getItemPos( cart );
	return !mine->puller && !g->combat()->enemyWithin( at, LetGoAt + 1 ) && !g->combat()->enemyWithin( gnome.getPos(), LetGoAt + 1 ) &&
		   g->w()->regionMap().checkConnectedRegions( gnome.getPos(), at );
}

void Packs::leaveCart( unsigned int gnomeID )
{
	for ( auto& duty : m_duty )
	{
		if ( !duty.wheels || duty.puller != gnomeID ) continue;
		duty.puller   = 0;
		duty.cart     = 0;
		duty.nextPull = GameState::tick + 600;
	}
}

Position Packs::errand( Gnome& gnome )
{
	const auto* squad = g->mil()->getSquadForGnome( gnome.m_id );
	const auto cart   = squad ? cartOf( squad->id ) : 0;
	auto it           = m_duty.find( cart );
	if ( !cart || it == m_duty.end() || !g->inv()->itemExists( cart ) || GameState::tick < it->nextPull || hand( *it, *squad ) != &gnome ) return Position();
	const bool has = it->puller == gnome.m_id;
	const auto at  = g->inv()->getItemPos( cart );
	// Beside it he waits for the next step here, without asking for a path he will not walk.
	const auto to = [&]( const Position& goal ) { return tiles( gnome.m_position, goal ) <= 1 ? gnome.m_position : goal; };
	if ( !has && !g->w()->regionMap().checkConnectedRegions( gnome.m_position, at ) ) return Position();
	if ( g->tactics()->onDuty( gnome.m_id ) ) return has ? Position() : to( at );
	// Off duty he fills it from the stores and brings it back, unless he should rest or eat.
	if ( g->tactics()->raidAlert() ) return Position();
	if ( !has && qMin( gnome.need( "Sleep" ), qMin( gnome.need( "Hunger" ), gnome.need( "Thirst" ) ) ) < 40 ) return Position();
	auto* inv = g->inv();
	if ( it->cart && ( !inv->itemExists( it->cart ) || inv->isHeldBy( it->cart ) || inv->isInJob( it->cart ) || !g->w()->regionMap().checkConnectedRegions( at, inv->getItemPos( it->cart ) ) ) ) it->cart = 0;
	if ( !it->cart ) findSupply( at, *it, *squad );
	if ( it->cart ) return to( has ? inv->getItemPos( it->cart ) : at );
	if ( tiles( at, it->home ) <= Reach || !g->w()->regionMap().checkConnectedRegions( at, it->home ) ) return Position();
	return to( has ? it->home : at );
}

/// @brief The hand cart: who holds it, where it stands, and what goes in and out.
void Packs::roll( unsigned int cart, Duty& duty, const Squad& squad )
{
	auto* inv     = g->inv();
	const auto at = inv->getItemPos( cart );
	const auto holds = [&]( Gnome& gnome ) {
		if ( g->combat()->enemyWithin( gnome.m_position, LetGoAt ) ) return false;
		const auto* order = g->tactics()->order( gnome );
		if ( order ) return order->action == SquadRule::PULL_CART || order->action == SquadRule::NEAR_LEADER || order->action == SquadRule::HOLD || order->action == SquadRule::RESTOCK;
		return g->tactics()->fighting( squad.id ) || g->tactics()->onDuty( gnome.m_id ) || !errand( gnome ).isZero();
	};
	if ( duty.puller )
	{
		auto* gnome = hand( duty, squad );
		if ( !gnome || !squad.gnomes.contains( duty.puller ) || !holds( *gnome ) ) duty.puller = 0;
		else if ( gnome->m_position != duty.last )
		{
			inv->moveItemToPos( cart, duty.last ); // right behind him
			duty.last = gnome->m_position;
		}
	}
	else if ( GameState::tick >= duty.nextPull )
	{
		Gnome* next = nullptr;
		if ( g->tactics()->fighting( squad.id ) )
		{
			for ( auto id : squad.gnomes )
				if ( auto* gnome = g->gm()->gnome( id ); gnome && !next )
					if ( const auto* order = g->tactics()->order( *gnome ); order && order->action == SquadRule::PULL_CART ) next = gnome;
		}
		else if ( auto* gnome = hand( duty, squad ); gnome && !errand( *gnome ).isZero() ) next = gnome;
		if ( next && tiles( next->m_position, at ) <= 1 && !g->combat()->enemyWithin( next->m_position, LetGoAt ) )
		{
			duty.puller = next->m_id;
			duty.last   = next->m_position;
		}
	}
	if ( duty.puller && duty.cart && inv->itemExists( duty.cart ) && !inv->isHeldBy( duty.cart ) && tiles( g->gm()->gnome( duty.puller )->m_position, inv->getItemPos( duty.cart ) ) <= 1 )
		load( cart, duty, squad );
	if ( GameState::tick < duty.nextLook ) return;
	duty.nextLook = GameState::tick + 20;
	handOut( at, duty, squad );
}

void Packs::handOut( const Position& at, Duty& duty, const Squad& squad )
{
	const auto next = [&]( Supply kind ) {
		for ( auto item : duty.load )
			if ( kindOf( item ) == kind ) return item;
		return 0u;
	};
	duty.load.removeIf( [&]( unsigned int item ) { return !g->inv()->itemExists( item ); } );
	for ( auto id : squad.gnomes )
	{
		auto* gnome = g->gm()->gnome( id );
		if ( !gnome || gnome->isDead() || tiles( gnome->getPos(), at ) > Reach ) continue;
		for ( const auto kind : { BOLTS, BANDAGES } )
		{
			for ( int missing = lacks( *gnome, kind ); missing > 0; --missing )
			{
				const auto item = next( kind );
				if ( !item ) break;
				duty.load.removeOne( item );
				g->inv()->pickUpItem( item, id );
				gnome->m_inventoryItems.append( item );
				if ( kind == BOLTS ) ++gnome->m_carriedBolts;
				else ++gnome->m_carriedBandages;
				++handedOut;
			}
		}
		// Meals only while on duty and nobody is in reach. At home everyone eats at the table.
		if ( !g->tactics()->onDuty( id ) || g->combat()->enemyWithin( gnome->getPos(), 3 ) ) continue;
		for ( const auto kind : { FOOD, DRINK } )
		{
			const QString need = kind == FOOD ? "Hunger" : "Thirst";
			const auto item    = gnome->need( need ) < FeedBelow ? next( kind ) : 0;
			if ( !item ) continue;
			const int value = kind == FOOD ? g->inv()->nutritionalValue( item ) : g->inv()->drinkValue( item );
			gnome->addNeed( need, qMin( 150, gnome->need( need ) + value ) );
			duty.load.removeOne( item );
			g->inv()->destroyObject( item );
			++handedOut;
		}
	}
}

/// @brief One beast for each cart, as long as every herd keeps two females and a male to breed.
void Packs::findCarters()
{
	int carts = automatic ? -squadCarts() : 0;
	if ( automatic ) for ( const auto* kind : Carts ) carts += g->inv()->itemCountWithInJob( kind, "any" );
	while ( carters() > carts )
	{
		// First one that walks behind nobody.
		unsigned int spare = 0;
		for ( auto it = m_duty.cbegin(); it != m_duty.cend(); ++it )
			if ( !it->squadID && ( !spare || !it->puller ) ) spare = it.key();
		release( spare );
	}
	if ( carters() >= carts ) return;
	QMap<QString, int> males, females;
	for ( auto* animal : g->cm()->animals() )
	{
		if ( !animal->isTame() || !animal->isAdult() || animal->isDead() || animal->toButcher() || animal->isBattleBeast() || has( animal->id() ) ) continue;
		++( animal->gender() == Gender::MALE ? males : females )[animal->species()];
	}
	for ( auto* animal : g->cm()->animals() )
	{
		auto& kept = animal->gender() == Gender::MALE ? males : females;
		if ( kept.value( animal->species() ) <= ( animal->gender() == Gender::MALE ? 1 : 2 ) || !take( animal->id(), 0 ) ) continue;
		--kept[animal->species()];
		if ( carters() >= carts ) return;
	}
}

void Packs::onTick( quint64 tick )
{
	for ( auto id : m_duty.keys() )
	{
		auto& duty   = m_duty[id];
		if ( duty.wheels )
		{
			const auto* squad = g->mil()->squad( duty.squadID );
			if ( !squad || !g->inv()->itemExists( id ) ) release( id );
			else roll( id, duty, *squad );
			continue;
		}
		auto* animal = g->cm()->animal( id );
		if ( !animal || animal->isDead() || animal->toDestroy() || ( duty.squadID && !g->mil()->squad( duty.squadID ) ) )
		{
			release( id );
			continue;
		}
		if ( duty.squadID ) duty.last = animal->getPos();
		if ( !duty.puller ) continue;
		const auto* gnome = g->gm()->gnome( duty.puller );
		if ( !gnome || gnome->isDead() || !gnome->pullsCart() )
		{
			duty.puller = 0;
			animal->setFollowID( 0 );
			animal->setFollowPosition( Position() );
		}
		else if ( gnome->getPos() != duty.last )
		{
			animal->setFollowPosition( duty.last );
			duty.last = gnome->getPos();
		}
	}
	if ( tick % 600 == 0 ) findCarters();
}

QVariantMap Packs::serialize() const
{
	QVariantList beasts;
	for ( auto it = m_duty.cbegin(); it != m_duty.cend(); ++it )
	{
		QVariantList load;
		for ( auto item : it->load ) load.append( item );
		const auto at = it->wheels ? g->inv()->getItemPos( it.key() ) : it->last;
		beasts.append( QVariantMap { { "ID", it.key() }, { "Squad", it->squadID }, { "Pasture", it->pasture }, { "Last", at.toString() }, { "Load", load }, { "Wheels", it->wheels }, { "Home", it->home.toString() } } );
	}
	return { { "Automatic", automatic }, { "Beasts", beasts } };
}

void Packs::init()
{
	m_duty.clear();
	m_noWay.clear();
	automatic = GameState::packs.value( "Automatic", true ).toBool();
	for ( const auto& entry : GameState::packs.value( "Beasts" ).toList() )
	{
		const auto in  = entry.toMap();
		const auto id  = in.value( "ID" ).toUInt();
		auto* animal   = g->cm()->animal( id );
		Duty duty;
		duty.squadID = in.value( "Squad" ).toUInt();
		duty.pasture = in.value( "Pasture" ).toUInt();
		duty.last    = Position( in.value( "Last" ).toString() );
		for ( const auto& item : in.value( "Load" ).toList() )
			if ( g->inv()->itemExists( item.toUInt() ) && g->inv()->isHeldBy( item.toUInt() ) == id ) duty.load.append( item.toUInt() );
		duty.wheels = in.value( "Wheels" ).toBool();
		if ( duty.wheels && g->inv()->itemExists( id ) )
		{
			duty.home = Position( in.value( "Home" ).toString() );
			g->inv()->setIsUsedBy( id, duty.squadID );
			m_duty.insert( id, duty );
			continue;
		}
		if ( !animal )
		{
			drop( duty, duty.last );
			continue;
		}
		// Whoever still holds a cart is found again within a moment.
		animal->setFollowID( 0 );
		animal->setFollowPosition( Position() );
		m_duty.insert( id, duty );
	}
}
