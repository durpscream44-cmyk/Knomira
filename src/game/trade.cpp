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
#include "trade.h"

#include "../base/db.h"
#include "../base/gamestate.h"
#include "../base/global.h"
#include "../base/logger.h"
#include "../base/util.h"
#include "creaturemanager.h"
#include "game.h"
#include "gnomemanager.h"
#include "gnometrader.h"
#include "inventory.h"
#include "squadtactics.h"
#include "workshop.h"
#include "workshopmanager.h"

#include <algorithm>

Workshop* Trade::stall() const
{
	for ( auto* shop : g->wsm()->workshops() )
		if ( shop->type() == "MarketStall" ) return shop;
	return nullptr;
}

GnomeTrader* Trade::visitor() const
{
	for ( auto* gnome : g->gm()->specialGnomes() )
		if ( auto* trader = dynamic_cast<GnomeTrader*>( gnome ); trader && !trader->isDead() ) return trader;
	return nullptr;
}

GnomeTrader* Trade::merchant() const
{
	auto* trader     = visitor();
	auto* shop       = trader ? g->wsm()->workshop( trader->marketStall() ) : nullptr;
	return shop && !trader->leaving() && trader->getPos().distSquare( shop->pos() ) <= 9 ? trader : nullptr;
}

QString Trade::kindOf( const GnomeTrader& merchant )
{
	const auto& kind = merchant.kind();
	return kind == "WoodTrader" ? "wood" : kind == "OreTrader" ? "ore" : kind == "AnimalTrader" ? "animals" : kind == "SeedTrader" ? "seeds" : "goods of all kinds";
}

const QSet<QString>& Trade::tradeGoods()
{
	static const QSet<QString> goods { "Statue", "Statuette", "PetRock", "PuzzleBox", "Painting", "Coin", "Ring", "Necklace", "GemmedRing", "GemmedNecklace", "RagDoll", "LeatherPurse", "JewelryBox" };
	return goods;
}

bool Trade::isTradeGood( const QString& itemSID )
{
	return tradeGoods().contains( itemSID );
}

QList<unsigned int> Trade::pieces( const QString& item, const QString& material ) const
{
	auto* inv = g->inv();
	auto out  = inv->tradeInventory( item, material );
	if ( !isTradeGood( item ) ) return out;
	// What nobody has a pile for stays on the bench it was made at.
	for ( auto* shop : g->wsm()->workshops() )
	{
		PositionEntry there;
		if ( !inv->getObjectsAtPosition( shop->outputPos(), there ) ) continue;
		for ( auto id : there )
			if ( !out.contains( id ) && inv->itemSID( id ) == item && inv->materialSID( id ) == material && !inv->isHeldBy( id ) && !inv->isInJob( id ) && !inv->isInStockpile( id ) && !inv->isInContainer( id ) ) out.append( id );
	}
	return out;
}

QList<Trade::Good> Trade::goods() const
{
	QList<Good> out;
	auto* inv = g->inv();
	for ( const auto& category : inv->categories() )
		for ( const auto& group : inv->groups( category ) )
			for ( const auto& item : inv->items( category, group ) )
			{
				const auto row = DB::selectRow( "Items", item );
				if ( row.value( "Value" ).toFloat() <= 0 ) continue;
				const bool graded = row.value( "HasQuality" ).toBool();
				for ( const auto& material : inv->materials( category, group, item ) )
				{
					// Rank 2 is average and worth exactly the listed value.
					QMap<int, int> counts;
					for ( auto id : pieces( item, material ) ) ++counts[graded ? inv->quality( id ) : 2];
					for ( auto it = counts.cbegin(); it != counts.cend(); ++it )
					{
						const int value = inv->getTradeValue( item, material, it.key() );
						if ( value > 0 ) out.append( { item, material, it.key(), it.value(), value, isTradeGood( item ) } );
					}
				}
			}
	std::stable_sort( out.begin(), out.end(), []( const Good& a, const Good& b ) {
		if ( a.trade != b.trade ) return a.trade;
		return a.value * a.count > b.value * b.count;
	} );
	return out;
}

int Trade::price( int ware ) const
{
	auto* trader = merchant();
	if ( !trader || ware < 0 || ware >= trader->inventory().size() ) return 0;
	const auto& entry = trader->inventory().at( ware );
	if ( entry.type == "Animal" ) return entry.value;
	// Never below what he pays himself, or the same goods could be sold to him for ever.
	return qMax( entry.value, int( g->inv()->getTradeValue( entry.itemSID, entry.materialSID, 2 ) * 5 / 4 ) + 1 );
}

int Trade::sell( const QString& item, const QString& material, int quality, int amount )
{
	if ( !merchant() || amount <= 0 ) return 0;
	auto* inv         = g->inv();
	const bool graded = DB::select( "HasQuality", "Items", item ).toBool();
	const int value   = inv->getTradeValue( item, material, graded ? quality : 2 );
	if ( value <= 0 ) return 0;
	int sold = 0;
	for ( auto id : pieces( item, material ) )
	{
		if ( graded && inv->quality( id ) != quality ) continue;
		if ( sold >= amount || m_purse < value ) break;
		inv->pickUpItem( id, 1 );
		inv->destroyObject( id );
		m_purse -= value;
		m_credit += value;
		++sold;
	}
	return sold;
}

int Trade::buy( int ware, int amount )
{
	auto* trader  = merchant();
	const int one = price( ware );
	auto* shop    = trader ? g->wsm()->workshop( trader->marketStall() ) : nullptr;
	if ( !shop || one <= 0 ) return 0;
	auto& entry   = trader->inventory()[ware];
	const int got = qMin( amount, qMin( entry.amount, m_credit / one ) );
	for ( int i = 0; i < got; ++i )
	{
		if ( entry.type == "Animal" )
			g->cm()->addCreature( CreatureType::ANIMAL, entry.itemSID, shop->outputPos(), entry.gender == "Male" ? Gender::MALE : Gender::FEMALE, true, true );
		else
			g->inv()->createItem( shop->outputPos(), entry.itemSID, entry.materialSID );
	}
	entry.amount -= qMax( 0, got );
	m_credit -= qMax( 0, got ) * one;
	// He can spend again what he took in.
	m_purse += qMax( 0, got ) * one;
	return qMax( 0, got );
}

bool Trade::arrive( const QString& type )
{
	auto* shop = stall();
	if ( !shop || visitor() ) return false;
	const auto kinds = DB::ids( "Traders" );
	if ( kinds.isEmpty() ) return false;
	bool found        = false;
	const auto border = Global::util->reachableBorderPos( shop->pos(), found );
	if ( !found ) return false;
	// Not the same twice in a row.
	int kind = rand() % kinds.size();
	if ( kind == m_lastKind ) kind = ( kind + 1 ) % kinds.size();
	m_lastKind    = kind;
	const auto id = g->gm()->addTrader( border, shop->id(), type.isEmpty() ? kinds.at( kind ) : type );
	shop->assignGnome( id );
	if ( auto* trader = g->gm()->trader( id ) ) trader->setLeavesOn( GameState::tick + StaysFor * Global::util->ticksPerDay );
	m_purse = PurseBase + PurseYear * qMax( 0, GameState::year - 1 );
	Global::logger().log( LogType::COLONY, "A merchant is on his way to the market stall.", 0 );
	return true;
}

void Trade::onTick( quint64 tick )
{
	if ( tick % 100 ) return;
	if ( !stall() )
	{
		m_next = 0;
		return;
	}
	const int day = Global::util->ticksPerDay;
	if ( !m_next ) m_next = tick + First * day;
	if ( tick < m_next || visitor() ) return;
	// Nobody travels with raiders about.
	if ( g->tactics()->raidAlert() || !arrive() )
	{
		m_next = tick + day / 4;
		return;
	}
	m_next = tick + ( Every - 3 + rand() % 7 ) * day;
}

QVariantMap Trade::serialize() const
{
	return { { "Credit", m_credit }, { "Purse", m_purse }, { "Next", m_next }, { "Kind", m_lastKind } };
}

void Trade::init()
{
	const auto& in = GameState::trade;
	m_credit       = in.value( "Credit" ).toInt();
	m_purse        = in.value( "Purse" ).toInt();
	m_next         = in.value( "Next" ).value<quint64>();
	m_lastKind     = in.value( "Kind", -1 ).toInt();
}
