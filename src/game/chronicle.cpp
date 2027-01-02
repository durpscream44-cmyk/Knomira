/** @file chronicle.cpp */
#include "chronicle.h"

#include "../base/gamestate.h"
#include "../base/global.h"
#include "families.h"
#include "game.h"
#include "gnome.h"
#include "gnomemanager.h"
#include "room.h"
#include "roommanager.h"
#include "world.h"

#include <algorithm>

int Chronicle::tell( const QString& kind, int worth, const QString& text, const QList<unsigned int>& people, const QString& theirs )
{
	// The hundredth legendary sandwich is no news any more.
	worth -= Repeated * m_lately.value( kind );
	if ( !m_ever.value( kind ) ) worth += First;
	++m_lately[kind];
	++m_ever[kind];
	worth = qBound( 0, worth, 10 );
	if ( worth >= Worthy - 1 )
		for ( auto id : people ) g->families()->remember( id, theirs.isEmpty() ? text : theirs );
	if ( worth < Worthy ) return worth;
	m_tales << Tale { int( GameState::year ), Families::date(), text, worth };
	// Only the best of a year stay, in the order they happened.
	int count = 0, least = -1;
	for ( int i = 0; i < m_tales.size(); ++i )
		if ( m_tales.at( i ).year == int( GameState::year ) )
		{
			++count;
			if ( least < 0 || m_tales.at( i ).worth < m_tales.at( least ).worth ) least = i;
		}
	if ( count > PerYear ) m_tales.removeAt( least );
	return worth;
}

QList<int> Chronicle::years() const
{
	QList<int> out;
	for ( const auto& one : m_tales )
		if ( !out.contains( one.year ) ) out << one.year;
	return out;
}

// ---------------------------------------------------------------- carved in stone

bool Chronicle::carved( const QString& item )
{
	return item == "Tomb" || item == "Monument" || item == "VictoryStatue" || item == "WeaponAltar" || item == "TrophyMount";
}

QString Chronicle::epitaph( unsigned int dead ) const
{
	const auto* all = g->families();
	const auto* one = all->person( dead );
	if ( !one ) return QString();
	QString out = all->fullName( dead );
	if ( const auto from = all->lineage( dead ); !from.isEmpty() ) out += ", " + from;
	out += ".";
	if ( const auto title = all->title( dead ); !title.isEmpty() ) out += " Of " + title + ".";
	else if ( !one->craft.isEmpty() ) out += " Known for " + Families::craftName( one->craft ) + ".";
	if ( const int children = int( all->childrenOf( dead ).size() ) ) out += children == 1 ? QString( " Parent of one." ) : QString( " Parent of %1." ).arg( children );
	out += QString( " %1 after %2 years." ).arg( QString( one->cause ).replace( 0, 1, one->cause.left( 1 ).toUpper() ) ).arg( int( all->age( *one ) ) );
	// The best line of this life, told by the chronicle.
	const Tale* best = nullptr;
	for ( const auto& tale : m_tales )
		if ( tale.text.contains( one->name ) && !tale.text.contains( one->cause ) && ( !best || tale.worth > best->worth ) ) best = &tale;
	if ( best ) out += " " + best->when + ": " + best->text;
	return out;
}

void Chronicle::built( const QString& item, const Position& at )
{
	if ( !carved( item ) ) return;
	QVariantMap stone { { "Item", item } };
	const unsigned int tile = at.toInt();
	if ( item == "Tomb" )
	{
		// The last one who died and has no tomb yet.
		const Person* dead = nullptr;
		QSet<unsigned int> rest;
		for ( const auto& one : std::as_const( m_carved ) ) rest << one.toMap().value( "Dead" ).toUInt();
		for ( const auto& one : g->families()->people() )
			if ( one.died && !rest.contains( one.id ) && ( !dead || one.died > dead->died ) ) dead = &one;
		if ( dead )
		{
			stone.insert( "Dead", dead->id );
			stone.insert( "Text", "Here lies " + epitaph( dead->id ) );
			if ( auto* body = g->gm()->gnome( dead->id ); body && body->isDead() )
			{
				const auto lay = body->getPos();
				body->forceMove( at );
				g->w()->addToUpdateList( lay );
			}
			QSet<unsigned int> kin { dead->partner, dead->mother, dead->father };
			for ( auto id : g->families()->childrenOf( dead->id ) ) kin << id;
			for ( auto id : kin )
				if ( auto* left = g->gm()->gnome( id ); left && !left->isDead() ) left->feel( "tomb" );
		}
		else stone.insert( "Text", "An empty tomb. May it stay so for long." );
	}
	else if ( item == "Monument" )
	{
		// Any of the great days that no other wall tells yet, the greater ones more often.
		QSet<QString> told;
		for ( const auto& one : std::as_const( m_carved ) ) told << one.toMap().value( "Text" ).toString();
		QList<const Tale*> open;
		for ( const auto& tale : m_tales )
			if ( !told.contains( tale.when + ": " + tale.text ) )
				for ( int i = Worthy; i <= tale.worth; ++i ) open << &tale;
		stone.insert( "Text", open.isEmpty() ? QString( "This wall is waiting for something to tell." ) : open.at( int( ( GameState::tick * 2654435761u + tile ) % open.size() ) )->when + ": " + open.at( int( ( GameState::tick * 2654435761u + tile ) % open.size() ) )->text );
	}
	else
	{
		Trophy* show = nullptr;
		const bool statue = item == "VictoryStatue";
		for ( auto& one : m_trophies )
			if ( statue ? !one.statue : !one.at && one.beast == ( item == "TrophyMount" ) ) show = &one; // the newest
		if ( show )
		{
			( statue ? show->statue : show->at ) = tile;
			stone.insert( "Text", statue ? show->deed : QString( show->what ).replace( 0, 1, show->what.left( 1 ).toUpper() ) + ". " + show->deed );
		}
		else stone.insert( "Text", statue ? "A statue for a hero still to come." : "Nothing to show here yet." );
	}
	m_carved.insert( tile, stone );
}

void Chronicle::removed( const Position& at )
{
	const auto tile = at.toInt();
	if ( !m_carved.remove( tile ) ) return;
	for ( auto& one : m_trophies )
	{
		if ( one.at == tile ) one.at = 0;
		if ( one.statue == tile ) one.statue = 0;
	}
}

void Chronicle::onTick( bool dayChanged, bool seasonChanged )
{
	if ( seasonChanged )
		for ( auto it = m_lately.begin(); it != m_lately.end(); )
			if ( --*it <= 0 ) it = m_lately.erase( it );
			else ++it;
	if ( !dayChanged ) return;
	m_hall = 0;
	for ( auto* room : g->rm()->allRooms() )
	{
		if ( room->type() != RoomType::TrophyHall ) continue;
		int count = 0;
		for ( const auto& one : std::as_const( m_trophies ) ) count += ( one.at && room->getFields().contains( one.at ) ) + ( one.statue && room->getFields().contains( one.statue ) );
		m_hall = qMax( m_hall, count );
	}
	if ( m_hall >= HallNeeds )
		for ( auto* gnome : g->gm()->gnomes() ) gnome->feel( "hall" );
}

QVariantMap Chronicle::serialize() const
{
	QVariantList tales, trophies, stones;
	for ( const auto& one : m_tales ) tales << QVariantMap { { "Year", one.year }, { "When", one.when }, { "Text", one.text }, { "Worth", one.worth } };
	for ( const auto& one : m_trophies ) trophies << QVariantMap { { "What", one.what }, { "Deed", one.deed }, { "Victor", one.victor }, { "Beast", one.beast }, { "At", one.at }, { "Statue", one.statue } };
	for ( auto it = m_carved.cbegin(); it != m_carved.cend(); ++it )
	{
		auto stone = it->toMap();
		stone.insert( "At", it.key() );
		stones << stone;
	}
	QVariantMap lately, ever;
	for ( auto it = m_lately.cbegin(); it != m_lately.cend(); ++it ) lately.insert( it.key(), *it );
	for ( auto it = m_ever.cbegin(); it != m_ever.cend(); ++it ) ever.insert( it.key(), *it );
	return { { "Tales", tales }, { "Trophies", trophies }, { "Stones", stones }, { "Lately", lately }, { "Ever", ever }, { "Hall", m_hall } };
}

void Chronicle::load( const QVariantMap& in )
{
	m_tales.clear();
	m_trophies.clear();
	m_carved.clear();
	m_lately.clear();
	m_ever.clear();
	for ( const auto& v : in.value( "Tales" ).toList() )
	{
		const auto one = v.toMap();
		m_tales << Tale { one.value( "Year" ).toInt(), one.value( "When" ).toString(), one.value( "Text" ).toString(), one.value( "Worth" ).toInt() };
	}
	for ( const auto& v : in.value( "Trophies" ).toList() )
	{
		const auto one = v.toMap();
		m_trophies << Trophy { one.value( "What" ).toString(), one.value( "Deed" ).toString(), one.value( "Victor" ).toUInt(), one.value( "Beast" ).toBool(), one.value( "At" ).toUInt(), one.value( "Statue" ).toUInt() };
	}
	for ( const auto& v : in.value( "Stones" ).toList() )
	{
		auto one      = v.toMap();
		const auto at = one.take( "At" ).toUInt();
		m_carved.insert( at, one );
	}
	const auto lately = in.value( "Lately" ).toMap(), ever = in.value( "Ever" ).toMap();
	for ( auto it = lately.begin(); it != lately.end(); ++it ) m_lately.insert( it.key(), it->toInt() );
	for ( auto it = ever.begin(); it != ever.end(); ++it ) m_ever.insert( it.key(), it->toInt() );
	m_hall = in.value( "Hall" ).toInt();
}
