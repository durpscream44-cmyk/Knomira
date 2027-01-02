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
#include "diplomacy.h"
#include "siege.h"
#include "chronicle.h"
#include "grudges.h"
#include "families.h"
#include "festivals.h"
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
#include "overworld.h"
#include "caravans.h"
#include "legends.h"
#include "../gui/strings.h"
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

QString Trade::inWords( const QStringList& goods )
{
	return goods.size() < 2 ? goods.join( QString() ) : goods.mid( 0, goods.size() - 1 ).join( ", " ) + " and " + goods.last();
}

QString Trade::kindOf( const GnomeTrader& merchant )
{
	const auto& kind = merchant.kind();
	return kind == "WoodTrader" ? "wood" : kind == "OreTrader" ? "ore" : kind == "AnimalTrader" ? "animals" : kind == "SeedTrader" ? "seeds" : kind == "GoodsTrader" || kind.isEmpty() ? "goods of all kinds" : inWords( kind.split( ' ' ) );
}

QString Trade::label( const QString& item, const QString& material )
{
	QString out;
	if ( DB::selectRow( "Items", item ).isEmpty() ) out = material + " " + S::s( "$CreatureName_" + item ).toLower();
	else
	{
		const auto of = S::s( "$MaterialName_" + material ), what = S::s( "$ItemName_" + item );
		out           = what.contains( of, Qt::CaseInsensitive ) ? what : of.contains( what, Qt::CaseInsensitive ) ? of : of + " " + what;
	}
	if ( !out.isEmpty() ) out[0] = out[0].toUpper();
	return out;
}

QString Trade::origin() const
{
	const auto& world = *g->overworld();
	if ( m_town < 0 || m_town >= world.towns().size() ) return QString();
	const auto& town = world.towns().at( m_town );
	if ( world.isHub( m_town ) ) return QString( "%1, %2" ).arg( town.name, world.realms().at( town.realm ).name );
	const auto tier  = Overworld::tierName( world.tier( m_town ) ).toLower();
	return QString( "%1, a %2 of %3" ).arg( town.name, tier, world.realms().at( town.realm ).name );
}

QString Trade::goodOf( const QString& itemSID )
{
	static QHash<QString, QString> known;
	if ( const auto it = known.constFind( itemSID ); it != known.constEnd() ) return *it;
	const auto row = DB::selectRow( "Items", itemSID );
	const auto category = row.value( "Category" ).toString(), group = row.value( "ItemGroup" ).toString();
	QString out;
	if ( isTradeGood( itemSID ) || category == "Jewelry" ) out = "trinkets";
	else if ( itemSID == "Backpack" || itemSID == "LeatherArmorPanel" || itemSID == "LeatherStrap" || group == "Hides" ) out = "leather";
	else if ( category == "Food" ) out = "food";
	else if ( category == "Drinks" ) out = "drink";
	else if ( itemSID == "Seed" ) out = "seeds";
	else if ( group == "Wood" ) out = "wood";
	else if ( group == "Stone" || group == "Soil" ) out = "stone";
	else if ( itemSID == "RawOre" ) out = "ore";
	else if ( group == "Metal" ) out = "metal";
	else if ( group == "Gem" ) out = "gems";
	else if ( group == "Bones" ) out = "bones";
	else if ( category == "Cloth" ) out = "cloth";
	else if ( category == "Weapons" ) out = "weapons";
	else if ( category == "Armor" ) out = "armor";
	else if ( group == "Tools" ) out = "tools";
	known.insert( itemSID, out );
	return out;
}

QList<QVariantMap> Trade::shelf( const QString& good )
{
	// These were there before.
	static const QHash<QString, QString> older { { "seeds", "SeedTrader" }, { "animals", "AnimalTrader" }, { "wood", "WoodTrader" }, { "ore", "OreTrader" } };
	return DB::selectRows( "Traders_Items", older.value( good, good ) );
}

int Trade::value( const QString& item, const QString& material, int quality ) const
{
	const int base = g->inv()->getTradeValue( item, material, quality );
	return merchant() && m_needs.contains( goodOf( item ) ) ? int( base * Wanted + .5 ) : base;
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
	// Nobody sells a relic by mistake.
	if ( g->legends()->owned() ) out.removeIf( [this]( unsigned int id ) { return g->legends()->isRelic( id ); } );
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
	auto* inv       = g->inv();
	const bool here = merchant();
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
						const int worth = value( item, material, it.key() );
						if ( worth > 0 ) out.append( { item, material, it.key(), it.value(), worth, isTradeGood( item ), here && m_needs.contains( goodOf( item ) ) } );
					}
				}
			}
	std::stable_sort( out.begin(), out.end(), []( const Good& a, const Good& b ) {
		if ( a.trade != b.trade ) return a.trade;
		if ( a.wanted != b.wanted ) return a.wanted;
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
	return qMax( entry.value, int( value( entry.itemSID, entry.materialSID, entry.quality ? entry.quality : 2 ) * 5 / 4 ) + 1 );
}

int Trade::sell( const QString& item, const QString& material, int quality, int amount )
{
	if ( !merchant() || amount <= 0 ) return 0;
	auto* inv         = g->inv();
	const bool graded = DB::select( "HasQuality", "Items", item ).toBool();
	const int value   = this->value( item, material, graded ? quality : 2 );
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
		{
			const auto id = g->inv()->createItem( shop->outputPos(), entry.itemSID, entry.materialSID );
			if ( id && entry.quality ) g->inv()->setQuality( id, entry.quality );
		}
	}
	entry.amount -= qMax( 0, got );
	m_credit -= qMax( 0, got ) * one;
	// He can spend again what he took in.
	m_purse += qMax( 0, got ) * one;
	return qMax( 0, got );
}

int Trade::choose( int& via, int& hours ) const
{
	via = -1;
	const auto& world = *g->overworld();
	if ( world.isEmpty() || !world.settled() ) return -1;
	const auto ways = world.journeys( world.homeX(), world.homeY() );
	QList<QPair<int, int>> open;
	int sum = 0;
	for ( int t = 0; t < world.towns().size(); ++t )
	{
		const auto& town = world.towns().at( t );
		if ( town.ruined >= 0 || t == m_lastTown ) continue;
		const auto& realm = world.realms().at( town.realm );
		const int away    = ways.at( t ).hours;
		if ( ( realm.foe && !g->diplomacy()->lasting( town.realm ) ) || realm.toPlayer <= -60 || away > FarthestHours ) continue;
		// A trade city lives on this, so it comes more often than its neighbors.
		sum += qMax( 1, int( world.market( t ).volume * ( realm.hub ? 15000 : 6000 ) / ( 24 + away ) ) );
		open.append( { t, sum } );
	}
	if ( open.isEmpty() ) return -1;
	const int point = rand() % sum;
	for ( const auto& one : open )
		if ( point < one.second )
		{
			via   = ways.at( one.first ).hub;
			hours = ways.at( one.first ).hours;
			return one.first;
		}
	return -1;
}

// Who comes next is known as soon as the caravan leaves: near towns are here sooner.
void Trade::plan()
{
	const int day = Global::util->ticksPerDay;
	int hours     = 0;
	m_coming      = choose( m_comingVia, hours );
	if ( m_coming < 0 )
	{
		m_next = GameState::tick + ( Every - 3 + rand() % 7 ) * day;
		return;
	}
	m_next = GameState::tick + quint64( qBound( Soonest * 24, ( Loading + rand() % 3 ) * 24 + hours, Latest * 24 ) ) * day / 24;
}

bool Trade::arrive( const QString& type )
{
	const auto& world = *g->overworld();
	const bool planned = type.isEmpty() && m_coming >= 0 && m_coming < world.towns().size() && world.towns().at( m_coming ).ruined < 0;
	int hours = 0, via = m_comingVia, town = planned ? m_coming : -1;
	if ( type.isEmpty() && !planned ) town = choose( via, hours );
	const auto before = m_via;
	m_via = town < 0 || via < 0 || via >= world.towns().size() || world.towns().at( via ).ruined >= 0 ? -1 : via;
	if ( send( type, town ) ) return true;
	m_via = before;
	return false;
}

bool Trade::arriveFrom( int town )
{
	m_coming    = town;
	m_comingVia = -1;
	if ( town >= 0 && town < g->overworld()->towns().size() ) m_comingVia = g->overworld()->journeys( g->overworld()->homeX(), g->overworld()->homeY() ).at( town ).hub;
	return town >= 0 && town < g->overworld()->towns().size() && g->overworld()->towns().at( town ).ruined < 0 && arrive();
}

bool Trade::send( const QString& type, int town )
{
	auto* shop = stall();
	if ( !shop || visitor() ) return false;
	const auto kinds = DB::ids( "Traders" );
	if ( kinds.isEmpty() ) return false;
	bool found        = false;
	const auto border = Global::util->reachableBorderPos( shop->pos(), found );
	if ( !found ) return false;
	m_needs.clear();
	m_town = town;
	if ( town >= 0 )
	{
		const auto& world = *g->overworld();
		auto market       = world.market( town );
		m_lastTown        = town;
		m_needs           = market.needs;
		const auto id     = g->gm()->addTrader( border, shop->id(), "Town" );
		auto* trader      = g->gm()->trader( id );
		if ( !trader ) return false;
		// Whoever passes through a trade city takes something along from there.
		Overworld::Market extra;
		if ( m_via >= 0 ) extra = world.market( m_via );
		QStringList more;
		for ( const auto& good : extra.sells )
			if ( more.size() < FromHub && !market.sells.contains( good ) && !market.needs.contains( good ) ) more << good;
		trader->setTraderDefinition( { { "ID", ( market.sells + more ).join( ' ' ) } } );
		// Famous smiths make better arms, and a ragged kingdom worse ones.
		int skill = 0;
		for ( const auto& mark : g->overworld()->realms().at( g->overworld()->towns().at( town ).realm ).marks ) skill += Trait::table().at( mark.trait ).gear;
		const int grade = qBound( 1, 2 + skill, 4 );
		for ( const auto& good : market.sells + more )
		{
			auto rows = shelf( good );
			for ( int i = int( rows.size() ) - 1; i > 0; --i ) rows.swapItemsAt( i, rand() % ( i + 1 ) );
			const bool passing = more.contains( good );
			const auto& from   = passing ? extra.from : market.from;
			// The mixed load of a trade city has fewer of each.
			int left = passing || market.from.size() ? WaresMixed : good == "seeds" ? SeedsEach : WaresEach;
			for ( const auto& row : rows )
			{
				if ( !left-- ) break;
				const int most   = row.value( "Max_" ).toInt();
				const int amount = qMax( 1, qRound( most * ( passing ? .5 : qMin( 1.5, market.volume ) ) * ( 40 + rand() % 61 ) / 100. ) );
				const auto item  = row.value( "Item" ).toString();
				const bool made  = ( good == "weapons" || good == "armor" || good == "tools" ) && DB::select( "HasQuality", "Items", item ).toBool();
				const auto places = from.value( good );
				const auto maker  = places.isEmpty() ? QString() : world.towns().at( places.at( rand() % places.size() ) ).name;
				trader->inventory().append( TraderItem { row.value( "Type" ).toString(), item, row.value( "Material" ).toString(), row.value( "Gender" ).toString(), (unsigned char)( made ? grade : 0 ), row.value( "Value_" ).toInt(), amount, 0, maker } );
			}
		}
		shop->assignGnome( id );
		trader->setLeavesOn( GameState::tick + StaysFor * Global::util->ticksPerDay );
		m_purse = qRound( ( PurseBase + PurseYear * qMax( 0, GameState::year - 1 ) ) * market.purse );
		Global::logger().log( LogType::COLONY, "A merchant from " + origin() + ", is on his way to the market stall.", 0 );
		return true;
	}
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
	if ( !m_next )
	{
		// The first one was in the neighborhood when he heard of the stall.
		plan();
		m_next = tick + First * day;
	}
	if ( tick < m_next || visitor() ) return;
	// Nobody travels with raiders about.
	if ( g->tactics()->raidAlert() || !arrive() )
	{
		m_next = tick + day / 4;
		return;
	}
	plan();
}

QVariantMap Trade::serialize() const
{
	return { { "Credit", m_credit }, { "Purse", m_purse }, { "Next", m_next }, { "Kind", m_lastKind }, { "Town", m_town }, { "LastTown", m_lastTown }, { "Via", m_via }, { "Coming", m_coming }, { "ComingVia", m_comingVia }, { "Needs", m_needs }, { "Caravans", g->caravans()->serialize() }, { "Legends", g->legends()->serialize() }, { "Festivals", g->festivals()->serialize() }, { "Diplomacy", g->diplomacy()->serialize() }, { "Families", g->families()->serialize() }, { "Chronicle", g->chronicle()->serialize() }, { "Grudges", g->grudges()->serialize() }, { "Siege", g->siege()->serialize() } };
}

void Trade::init()
{
	const auto& in = GameState::trade;
	m_credit       = in.value( "Credit" ).toInt();
	m_purse        = in.value( "Purse" ).toInt();
	m_next         = in.value( "Next" ).value<quint64>();
	m_lastKind     = in.value( "Kind", -1 ).toInt();
	m_town         = in.value( "Town", -1 ).toInt();
	m_lastTown     = in.value( "LastTown", -1 ).toInt();
	m_via          = in.value( "Via", -1 ).toInt();
	m_coming       = in.value( "Coming", -1 ).toInt();
	m_comingVia    = in.value( "ComingVia", -1 ).toInt();
	m_needs        = in.value( "Needs" ).toStringList();
	g->caravans()->load( in.value( "Caravans" ).toMap() );
	g->legends()->load( in.value( "Legends" ).toMap() );
	g->festivals()->load( in.value( "Festivals" ).toMap() );
	g->diplomacy()->load( in.value( "Diplomacy" ).toMap() );
	g->families()->load( in.value( "Families" ).toMap() );
	g->chronicle()->load( in.value( "Chronicle" ).toMap() );
	g->siege()->load( in.value( "Siege" ).toMap() );
	g->grudges()->load( in.value( "Grudges" ).toMap() );
}
