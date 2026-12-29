#include "forest.h"

#include "../base/gamestate.h"
#include "../base/global.h"
#include "../base/tile.h"
#include "../base/util.h"
#include "game.h"
#include "jobmanager.h"
#include "plant.h"
#include "world.h"

#include <QRandomGenerator>

namespace
{
int roll( int sides ) { return QRandomGenerator::global()->bounded( sides ); }

const TileFlag Marked = TileFlag::TF_STOCKPILE + TileFlag::TF_GROVE + TileFlag::TF_FARM + TileFlag::TF_TILLED + TileFlag::TF_WORKSHOP +
	TileFlag::TF_ROOM + TileFlag::TF_PASTURE + TileFlag::TF_DOOR + TileFlag::TF_NOPASS;
} // namespace

int Forest::count( const Kinds& kinds )
{
	int sum = 0;
	for ( int number : kinds ) sum += number;
	return sum;
}

QString Forest::pick( const Kinds& kinds )
{
	int at = roll( qMax( 1, count( kinds ) ) );
	for ( auto kind = kinds.begin(); kind != kinds.end(); ++kind )
		if ( ( at -= kind.value() ) < 0 ) return kind.key();
	return QString();
}

QHash<int, Forest::Kinds> Forest::standing() const
{
	QHash<int, Kinds> out;
	for ( auto& plant : g->w()->plants() )
	{
		const auto pos = plant.getPos();
		if ( plant.isTree() && !( g->w()->getTile( pos ).flags & TileFlag::TF_GROVE ) ) ++out[part( pos )][plant.plantID()];
	}
	return out;
}

void Forest::init()
{
	m_full.clear();
	m_all.clear();
	const auto parts = GameState::forest.value( "Parts" ).toMap();
	for ( auto one = parts.begin(); one != parts.end(); ++one )
	{
		const auto kinds = one.value().toMap();
		for ( auto kind = kinds.begin(); kind != kinds.end(); ++kind ) m_full[one.key().toInt()][kind.key()] = kind.value().toInt();
	}
	const bool saved = GameState::forest.contains( "Parts" );
	if ( !saved ) m_full = standing();
	for ( const auto& kinds : m_full )
		for ( auto kind = kinds.begin(); kind != kinds.end(); ++kind ) m_all[kind.key()] += kind.value();
	if ( saved || GameState::tick < quint64( Global::util->ticksPerDay ) || m_all.isEmpty() ) return;

	// A colony from before this may have felled a good deal. Every part gets at least what is usual on this map.
	const int across = ( Global::dimX + Part - 1 ) / Part, down = ( Global::dimY + Part - 1 ) / Part;
	const int usual  = count( m_all ) / qMax( 1, across * down );
	for ( int y = 0; y < down; ++y )
		for ( int x = 0; x < across; ++x )
			for ( auto& kinds = m_full[x + y * 1000]; count( kinds ) < usual; ) ++kinds[pick( m_all )];
}

QVariantMap Forest::serialize() const
{
	QVariantMap parts;
	for ( auto one = m_full.begin(); one != m_full.end(); ++one )
	{
		QVariantMap kinds;
		for ( auto kind = one->begin(); kind != one->end(); ++kind ) kinds.insert( kind.key(), kind.value() );
		parts.insert( QString::number( one.key() ), kinds );
	}
	return { { "Parts", parts } };
}

int Forest::full() const
{
	int sum = 0;
	for ( const auto& kinds : m_full ) sum += count( kinds );
	return sum;
}

void Forest::onTick( bool dayChanged )
{
	if ( dayChanged && GameState::seasonString != "Winter" ) sprout();
}

bool Forest::canRoot( const Position& pos ) const
{
	auto* w = g->w();
	if ( pos.x < 3 || pos.y < 3 || pos.x > Global::dimX - 4 || pos.y > Global::dimY - 4 ) return false;
	const auto& ground = w->getTile( pos );
	if ( !( ground.floorType & FloorType::FT_SOLIDFLOOR ) || ground.wallType != WallType::WT_NOWALL || ( ground.flags & TileFlag::TF_WATER ) ||
		 !( ground.flags & TileFlag::TF_SUNLIGHT ) || ( ground.floorMaterial != Global::dirtUID && !( ground.flags & TileFlag::TF_GRASS ) ) || w->plants().contains( pos.toInt() ) )
		return false;
	// A grown trunk is an obstacle. With open ground all around it closes no way.
	for ( int y = -1; y <= 1; ++y )
		for ( int x = -1; x <= 1; ++x )
			if ( !w->isWalkable( Position( pos.x + x, pos.y + y, pos.z ) ) ) return false;
	if ( !w->noTree( pos, Apart, Apart ) ) return false;
	for ( int z = -1; z <= 1; ++z )
		for ( int y = -Clear; y <= Clear; ++y )
			for ( int x = -Clear; x <= Clear; ++x )
			{
				Position at( pos.x + x, pos.y + y, pos.z + z );
				if ( !at.valid() ) continue;
				if ( ( w->getTile( at ).flags & Marked ) || w->wallConstructions().contains( at.toInt() ) || w->floorConstructions().contains( at.toInt() ) ||
					 !g->jm()->getJobAtPos( at ).isNull() )
					return false;
			}
	return true;
}

int Forest::sprout()
{
	// Under the crown of another tree a sapling would stay small for ever.
	QList<Position> crowded;
	for ( auto& plant : g->w()->plants() )
	{
		const auto pos = plant.getPos();
		if ( plant.isTree() && !plant.matureWood() && !( g->w()->getTile( pos ).flags & TileFlag::TF_GROVE ) && !Plant::testLayoutMulti( plant.plantID(), pos, g ) ) crowded.append( pos );
	}
	for ( const auto& pos : crowded ) g->w()->removePlant( pos );

	const auto now = standing();
	int born       = 0;
	for ( auto one = m_full.begin(); one != m_full.end(); ++one )
	{
		const auto here   = now.value( one.key() );
		const int missing = count( *one ) - count( here );
		if ( missing <= 0 || roll( Days ) >= missing ) continue;
		Kinds gap;
		for ( auto kind = one->begin(); kind != one->end(); ++kind )
			if ( const int short_ = kind.value() - here.value( kind.key() ); short_ > 0 ) gap[kind.key()] = short_;
		const auto kind = pick( gap );
		if ( kind.isEmpty() ) continue;
		const int x0 = one.key() % 1000 * Part, y0 = one.key() / 1000 * Part;
		for ( int i = 0; i < 12; ++i )
		{
			Position pos( qMin( x0 + roll( Part ), Global::dimX - 1 ), qMin( y0 + roll( Part ), Global::dimY - 1 ), Global::dimZ - 2 );
			g->w()->getFloorLevelBelow( pos, false );
			if ( !canRoot( pos ) || !Plant::testLayoutMulti( kind, pos, g ) ) continue;
			g->w()->plantTree( pos, kind, false );
			++born;
			break;
		}
	}
	return born;
}
