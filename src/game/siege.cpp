/** @file siege.cpp */
#include "siege.h"

#include "../base/db.h"
#include "../base/dbhelper.h"
#include "../base/gamestate.h"
#include "../base/global.h"
#include "../base/logger.h"
#include "../base/regionmap.h"
#include "../base/util.h"
#include "chronicle.h"
#include "creaturemanager.h"
#include "game.h"
#include "gnome.h"
#include "gnomemanager.h"
#include "jobmanager.h"
#include "monster.h"
#include "world.h"

static QString where( const Position& at )
{
	return QString( "%1 %2" ).arg( at.x ).arg( at.y );
}

static int steps( const Position& a, const Position& b )
{
	return qMax( qAbs( a.x - b.x ), qAbs( a.y - b.y ) ) + 3 * qAbs( a.z - b.z );
}

void Siege::say( const QString& text )
{
	Global::logger().log( LogType::RAID, text, 0 );
	m_news << text;
}

bool Siege::standing( const Position& wall ) const
{
	if ( wall.isZero() || !g->w()->wallConstructions().contains( wall.toInt() ) ) return false;
	const auto type = g->w()->getTile( wall ).wallType;
	return ( type & WallType::WT_CONSTRUCTED ) && ( type & WallType::WT_MOVEBLOCKING );
}

bool Siege::gate( const Position& wall ) const
{
	return GameState::colonyPlan.value( "Gates" ).toStringList().contains( wall.toString() );
}

int Siege::toughness( const Position& wall, Game* game )
{
	const auto type = DB::select( "Type", "Materials", DBH::materialSID( game->w()->getTile( wall ).wallMaterial ) ).toString();
	return type == "Wood" ? Wood : type == "Metal" ? Metal : Stone;
}

int Siege::strength( const Position& wall ) const
{
	const auto it = m_damage.constFind( wall.toInt() );
	return it == m_damage.cend() ? 100 : qBound( 1, 100 - int( 100ll * *it / toughness( wall, g ) ), 100 );
}

bool Siege::battering() const
{
	return m_lastBlow && GameState::tick < m_lastBlow + 600 && standing( m_target );
}

/** @brief Ground next to the wall that somebody who stands at from can walk to. */
QList<Position> Siege::outside( const Position& wall, const Position& from ) const
{
	QList<Position> out;
	for ( const auto& at : { wall.northOf(), wall.eastOf(), wall.southOf(), wall.westOf() } )
		if ( at.valid() && g->w()->isWalkableGnome( at ) && g->w()->regionMap().checkConnectedRegions( from, at ) ) out << at;
	return out;
}

/** @brief A gate before a wall, a worn one before a whole one, a near one before a far one. */
void Siege::choose( const Position& from )
{
	m_target = Position();
	QList<Position> people;
	for ( const auto* gnome : g->gm()->gnomes() )
		if ( !gnome->isDead() && !gnome->goneOffMap() && !g->w()->regionMap().checkConnectedRegions( from, gnome->getPos() ) ) people << gnome->getPos();
	if ( people.isEmpty() ) return;
	qint64 best = std::numeric_limits<qint64>::max();
	for ( auto it = g->w()->wallConstructions().cbegin(); it != g->w()->wallConstructions().cend(); ++it )
	{
		const Position wall( it.key() );
		if ( !standing( wall ) || outside( wall, from ).isEmpty() ) continue;
		int near = 10000;
		for ( const auto& one : people ) near = qMin( near, steps( wall, one ) );
		// Behind a thick wall there is only the next one, so that comes last but still counts.
		bool opens = false;
		for ( const auto& at : { wall.northOf(), wall.eastOf(), wall.southOf(), wall.westOf() } )
			opens |= at.valid() && g->w()->isWalkableGnome( at ) && !g->w()->regionMap().checkConnectedRegions( from, at ) &&
					 g->w()->regionMap().checkConnectedRegions( people.first(), at );
		const qint64 worth = ( opens ? 0 : 1000000000 ) + ( gate( wall ) ? 0 : 1000000 ) + qint64( toughness( wall, g ) - m_damage.value( it.key() ) ) + 20 * ( near + steps( wall, from ) );
		if ( worth >= best ) continue;
		best     = worth;
		m_target = wall;
	}
	m_half = strength( m_target ) < 50;
}

bool Siege::batter( Monster& raider )
{
	if ( !standing( m_target ) )
	{
		if ( m_looked && GameState::tick < m_looked + Look ) return false;
		m_looked = GameState::tick;
		choose( raider.getPos() );
		if ( m_target.isZero() ) return false;
		say( QString( "The raiders are breaking down the %1 at %2!" ).arg( gate( m_target ) ? "gate" : "wall", where( m_target ) ) );
	}
	const auto spots = outside( m_target, raider.getPos() );
	if ( spots.isEmpty() ) return false;
	if ( !raider.goBatter( spots.at( raider.id() % spots.size() ), m_target ) ) return true; // on his way, or getting his breath

	m_lastBlow = GameState::tick;
	auto& done = m_damage[m_target.toInt()];
	done += raider.blow();
	const int full = toughness( m_target, g );
	if ( done >= full )
	{
		fall( raider.getPos() );
		return true;
	}
	if ( !m_half && done * 2 >= full )
	{
		m_half = true;
		say( QString( "The %1 at %2 is half broken!" ).arg( gate( m_target ) ? "gate" : "wall", where( m_target ) ) );
	}
	return true;
}

void Siege::fall( const Position& spot )
{
	const auto wall = m_target;
	const QString what = gate( wall ) ? "gate" : "wall";
	m_target = Position();
	m_damage.remove( wall.toInt() );
	m_half     = false;
	m_breached = true;
	g->jm()->cancelJob( wall );
	g->w()->deconstruct( wall, spot, true );
	const auto text = QString( "The %1 at %2 has fallen!" ).arg( what, where( wall ) );
	say( text );
	g->chronicle()->tell( "breach", 4, QString( "Raiders broke down our %1." ).arg( what ) );
}

void Siege::onTick( bool hourChanged )
{
	if ( !hourChanged ) return;
	bool here = false;
	for ( const auto* monster : g->cm()->monsters() ) here |= monster->isRaider() && !monster->isDead() && !monster->isLeaving();
	if ( !here )
	{
		m_breached = false;
		m_target   = Position();
	}
	const bool quiet = GameState::tick >= m_lastBlow + quint64( MendAfter ) * Global::util->ticksPerDay / 24;
	for ( auto it = m_damage.begin(); it != m_damage.end(); )
	{
		const Position wall( it.key() );
		if ( !standing( wall ) ) { it = m_damage.erase( it ); continue; }
		if ( quiet ) *it -= toughness( wall, g ) * Mend / 100;
		if ( *it <= 0 ) it = m_damage.erase( it );
		else ++it;
	}
}

QVariantMap Siege::serialize() const
{
	QVariantList damage;
	for ( auto it = m_damage.cbegin(); it != m_damage.cend(); ++it ) damage << QVariant( QVariantList { it.key(), *it } );
	return { { "Damage", damage }, { "Target", m_target.toInt() }, { "LastBlow", m_lastBlow }, { "Half", m_half }, { "Breached", m_breached } };
}

void Siege::load( const QVariantMap& in )
{
	m_damage.clear();
	m_news.clear();
	for ( const auto& one : in.value( "Damage" ).toList() )
		if ( const auto v = one.toList(); v.size() == 2 ) m_damage.insert( v.at( 0 ).toUInt(), v.at( 1 ).toInt() );
	const auto target = in.value( "Target" ).toUInt();
	m_target   = target ? Position( target ) : Position();
	m_looked   = 0;
	m_lastBlow = in.value( "LastBlow" ).toULongLong();
	m_half     = in.value( "Half" ).toBool();
	m_breached = in.value( "Breached" ).toBool();
}
