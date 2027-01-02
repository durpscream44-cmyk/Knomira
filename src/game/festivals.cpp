#include "festivals.h"

#include "../base/db.h"
#include "chronicle.h"
#include "families.h"
#include "../base/gamestate.h"
#include "../base/global.h"
#include "../base/logger.h"
#include "../base/util.h"
#include "creaturemanager.h"
#include "eventmanager.h"
#include "game.h"
#include "gnome.h"
#include "gnomemanager.h"
#include "inventory.h"
#include "monster.h"
#include "overworld.h"
#include "room.h"
#include "roommanager.h"
#include "stockpile.h"
#include "stockpilemanager.h"
#include "townbell.h"
#include "world.h"

#include <algorithm>

const QList<Occasion>& Occasion::table()
{
	// The last ones win if two fall together.
	static const QList<Occasion> all {
		{ "wish", "A feast", "You asked for it", 3 },
		{ "wedding", "The wedding feast", "Two of them got married", 4 },
		{ "harvest", "The harvest feast", "The harvest was good", 5 },
		{ "victory", "The victory feast", "The raiders are beaten", 3 },
		{ "legend", "The feast of heroes", "A legend is slain", 5 },
	};
	return all;
}

const Occasion* Occasion::find( const QString& id )
{
	for ( const auto& one : table() )
		if ( id == one.id ) return &one;
	return nullptr;
}

QString Festivals::key( const Gnome& gnome )
{
	return QString::number( gnome.id() );
}

void Festivals::say( const QString& text )
{
	Global::logger().log( LogType::COLONY, text, 0 );
	m_news << text;
}

QString Festivals::takeNews()
{
	return m_news.isEmpty() ? QString() : m_news.takeFirst();
}

// ---------------------------------------------------------------- planning

void Festivals::suggest( const QString& id )
{
	const auto* next = Occasion::find( id );
	if ( !next || on() || ( !automatic && id != "wish" ) ) return;
	const auto* now = Occasion::find( m_planned );
	if ( now && now >= next ) return;
	m_planned = id;
	m_putOff  = 0;
	if ( id != "wish" ) say( QString( "%1. The colony plans %2." ).arg( next->reason, QString( next->title ).replace( 0, 1, QString( next->title ).left( 1 ).toLower() ) ) );
}

QString Festivals::hold()
{
	if ( on() ) return "They are celebrating already.";
	m_asked = true;
	if ( m_planned.isEmpty() ) m_planned = "wish";
	m_putOff = 0;
	const auto no = obstacle();
	return no.isEmpty() ? QString( "They will celebrate %1." ).arg( GameState::hour < Begins + 1 ? "this evening" : "tomorrow evening" ) : "They would like to, but " + no + ".";
}

void Festivals::cancel()
{
	if ( on() ) end( "You sent everybody back to work." );
	m_planned.clear();
	m_asked = false;
}

QString Festivals::obstacle() const
{
	const auto& people = g->gm()->gnomes();
	if ( people.size() < 2 ) return "one alone does not make a feast";
	if ( m_raid || GameState::alarm || g->bell()->state() != TownBell::QUIET ) return "there is danger";
	if ( const auto raid = g->em()->nextRaid(); raid && raid < GameState::tick + quint64( Global::util->ticksPerDay ) ) return "raiders are on the way";
	if ( g->inv()->numFoodItems() < FoodEach * people.size() ) return "there is not enough food";
	if ( g->inv()->numDrinkItems() < DrinkEach * people.size() ) return "there is not enough to drink";
	return {};
}

QString Festivals::status() const
{
	if ( on() )
	{
		const auto* what = Occasion::find( m_planned );
		int here = 0;
		for ( const auto* gnome : g->gm()->gnomes() ) here += !gnome->isOnMission() && there( gnome->getPos() );
		return QString( "%1: %2 are there." ).arg( what ? what->title : "A feast" ).arg( here );
	}
	const auto* what = Occasion::find( m_planned );
	if ( !what ) return automatic ? "They celebrate a good harvest, a won battle or a slain legend." : "No feasts unless you ask for one.";
	const auto no = obstacle();
	return QString( "%1 is planned. " ).arg( what->title ) + ( no.isEmpty() ? QString( "It begins at %1:00." ).arg( Begins ) : "Not yet: " + no + "." );
}

// ---------------------------------------------------------------- the place

QString Festivals::setPlace( const Position& at )
{
	const auto before = m_place;
	m_place           = at;
	findGround();
	if ( !at.isZero() && m_ground.size() < 4 )
	{
		m_place = before;
		findGround();
		return "There is no room for a feast.";
	}
	return at.isZero() ? "They celebrate in the largest dining room, or in the open." : g->rm()->getRoomAtPos( at ) ? "They celebrate in this room." : "They celebrate here.";
}

void Festivals::findGround()
{
	m_ground.clear();
	const auto& people = g->gm()->gnomes();
	if ( people.isEmpty() ) return;
	// Where most of them can go.
	Position from;
	int most = 0;
	for ( const auto* one : people )
	{
		if ( one->isOnMission() || one->isDead() ) continue;
		int with = 0;
		for ( const auto* other : people ) with += !other->isOnMission() && g->w()->regionMap().checkConnectedRegions( one->getPos(), other->getPos() );
		if ( with > most ) { most = with; from = one->getPos(); }
	}
	if ( from.isZero() ) return;
	const auto open = [&]( const Position& at ) { return at.valid() && g->w()->isWalkableGnome( at ) && g->w()->regionMap().checkConnectedRegions( from, at ); };
	const auto inside = [&]( Room* room ) {
		QSet<unsigned int> out;
		for ( const auto* tile : room->getFields() )
			if ( open( tile->pos ) ) out.insert( tile->pos.toInt() );
		return out;
	};
	const auto around = [&]( const Position& center ) {
		QSet<unsigned int> out;
		for ( int y = -Around; y <= Around; ++y )
			for ( int x = -Around; x <= Around; ++x )
				if ( const Position at( center.x + x, center.y + y, center.z ); open( at ) ) out.insert( at.toInt() );
		return out;
	};
	if ( !m_place.isZero() )
	{
		auto* room = g->rm()->getRoomAtPos( m_place );
		m_ground   = room ? inside( room ) : around( m_place );
		if ( m_ground.size() >= 4 ) return;
	}
	for ( const auto id : g->rm()->getDinings() )
		if ( auto* room = g->rm()->getRoom( id ) )
			if ( const auto tiles = inside( room ); tiles.size() > m_ground.size() && tiles.size() * 2 >= people.size() ) m_ground = tiles;
	if ( !m_ground.isEmpty() ) return;
	QList<Position> centers;
	if ( !g->bell()->ground().isEmpty() ) centers << g->bell()->ground().first();
	for ( const auto id : g->spm()->allStockpiles() )
		if ( auto* pile = g->spm()->getStockpile( id ); pile && !pile->getFields().isEmpty() ) centers << Position( pile->getFields().firstKey() );
	centers << from;
	for ( const auto& center : centers )
		if ( m_ground = around( center ); m_ground.size() >= qMax( 4, int( people.size() ) ) ) return;
}

Position Festivals::spot( const Gnome& gnome ) const
{
	Q_UNUSED( gnome );
	if ( m_ground.isEmpty() ) return Position();
	return Position( *std::next( m_ground.constBegin(), rand() % m_ground.size() ) );
}

// ---------------------------------------------------------------- the evening

bool Festivals::invites( const Gnome& gnome ) const
{
	if ( !m_start || gnome.isDead() || gnome.isOnMission() || gnome.isUnconscious() || m_ground.isEmpty() ) return false;
	return g->w()->regionMap().checkConnectedRegions( gnome.getPos(), Position( *m_ground.constBegin() ) );
}

void Festivals::ate( const Gnome& gnome, bool something )
{
	if ( !on() || m_ate.contains( key( gnome ) ) ) return;
	m_ate.insert( key( gnome ) );
	m_served += something;
}

void Festivals::drank( const Gnome& gnome, bool something )
{
	if ( !on() || m_drank.contains( key( gnome ) ) ) return;
	m_drank.insert( key( gnome ) );
	m_served += something;
}

bool Festivals::late() const
{
	return GameState::tick > m_start + Stay;
}

void Festivals::attend( const Gnome& gnome )
{
	if ( on() ) ++m_guests[key( gnome )];
}

void Festivals::begin()
{
	findGround();
	if ( m_ground.isEmpty() ) return;
	m_start = GameState::tick;
	m_guests.clear();
	m_ate.clear();
	m_drank.clear();
	m_served         = 0;
	const auto* what = Occasion::find( m_planned );
	say( QString( "%1 begins. %2, and everybody is invited." ).arg( what->title, what->reason ) );
}

void Festivals::end( const QString& because )
{
	const auto* what  = Occasion::find( m_planned );
	int people = 0, came = 0;
	for ( const auto* gnome : g->gm()->gnomes() ) people += !gnome->isOnMission();
	const int away = int( g->gm()->gnomes().size() ) - people;
	for ( const auto* gnome : g->gm()->gnomes() ) came += !gnome->isOnMission() && m_guests.value( key( *gnome ) ) >= Stay;
	// Most of the colony at a full table makes a feast, anything less a nice evening.
	const bool great = came * 3 >= people * 2 && m_served >= came * 3 / 2;
	for ( auto* gnome : g->gm()->gnomes() )
		if ( m_guests.value( key( *gnome ) ) >= Stay ) gnome->feel( great ? "feast" : "supper" );
	const auto text = QString( "%1 is over. " ).arg( what ? what->title : "The feast" ) + ( because.isEmpty() ? QString() : because + " " )
		+ ( came ? QString( "%1 of %2 settlers %3celebrated%4." ).arg( came ).arg( people ).arg( away ? "at home " : "" ).arg( great ? ", and nobody will forget it soon" : "" ) : QString( "Nobody had time for it." ) );
	say( text );
	if ( great ) g->chronicle()->tell( "feast", 4, QString( "%1 brought %2 settlers to one table." ).arg( what ? what->title : "A feast" ).arg( came ) );
	if ( great ) g->overworld()->note( Overworld::Growth, 1, QString( "%1 of %2 brought %3 settlers to one table." ).arg( what ? what->title : "A feast", g->overworld()->homeName() ).arg( came ) );
	m_start = 0;
	m_last  = GameState::tick;
	m_asked = false;
	m_planned.clear();
	m_ground.clear();
}

void Festivals::slain( const Monster& monster )
{
	if ( monster.isRaider() ) ++m_killed;
	if ( monster.legend() < 0 ) return;
	for ( auto* gnome : g->gm()->gnomes() ) gnome->feel( "legend" );
	suggest( "legend" );
}

void Festivals::died()
{
	++m_lost;
	for ( auto* gnome : g->gm()->gnomes() )
		if ( !gnome->isDead() ) gnome->feel( "loss" );
}

void Festivals::onTick( quint64 tick )
{
	if ( tick % 30 ) return;
	const bool before = m_raid;
	m_raid            = false;
	for ( const auto* monster : g->cm()->monsters() ) m_raid |= monster->isRaider() && !monster->isDead() && !monster->isLeaving();
	if ( m_raid && !before ) m_killed = m_lost = 0;
	if ( before && !m_raid )
	{
		if ( m_killed + m_lost >= Battle )
		{
			const auto name = "Battle of " + Families::date();
			g->chronicle()->tell( "battle", qMin( 8, 2 + ( m_killed + 2 * m_lost ) / 3 ), QString( "The %1: %2 raiders and %3 of us fell." ).arg( name ).arg( m_killed ).arg( m_lost ) );
		}
		// Waiting behind the gates is no victory, and nobody dances on a grave.
		if ( m_killed >= Battle && !m_lost )
		{
			for ( auto* gnome : g->gm()->gnomes() ) gnome->feel( "victory" );
			suggest( "victory" );
		}
		m_killed = m_lost = 0;
	}
	if ( on() )
	{
		if ( m_ground.isEmpty() || tick % 600 == 0 ) findGround();
		if ( m_raid || GameState::alarm || g->bell()->state() != TownBell::QUIET ) end( "Danger drove them apart." );
		else if ( tick >= m_start + quint64( Hours ) * Global::util->ticksPerDay / 24 ) end();
		return;
	}
	if ( GameState::hourChanged || tick % 600 == 0 )
	{
		// Late in autumn the barns are as full as they get.
		if ( GameState::seasonString == "Autumn" && GameState::day >= 9 && m_crops )
		{
			const bool good = m_crops >= Harvest * qMax( 1, int( g->gm()->gnomes().size() ) );
			m_crops         = 0;
			if ( good ) suggest( "harvest" );
		}
	}
	if ( m_planned.isEmpty() || GameState::hour != Begins || tick % 600 >= 30 ) return;
	if ( !m_asked && m_last && tick < m_last + quint64( Between ) * Global::util->ticksPerDay ) return;
	const auto no = obstacle();
	if ( no.isEmpty() ) { begin(); return; }
	const auto* what = Occasion::find( m_planned );
	if ( !what || ++m_putOff < what->patience ) return;
	say( QString( "%1 was called off: %2." ).arg( what ? what->title : "The feast", no ) );
	m_planned.clear();
	m_asked = false;
}

QVariantMap Festivals::serialize() const
{
	QVariantMap guests;
	for ( auto it = m_guests.begin(); it != m_guests.end(); ++it ) guests.insert( it.key(), it.value() );
	QStringList ate( m_ate.begin(), m_ate.end() ), drank( m_drank.begin(), m_drank.end() );
	ate.sort();
	drank.sort();
	QVariantMap out { { "Auto", automatic }, { "Planned", m_planned }, { "PutOff", m_putOff }, { "Start", m_start }, { "Last", m_last }, { "Asked", m_asked },
		{ "Guests", guests }, { "Ate", ate }, { "Drank", drank }, { "Served", m_served }, { "Crops", m_crops }, { "Killed", m_killed }, { "Lost", m_lost }, { "Raid", m_raid } };
	if ( hasPlace() ) out.insert( "Place", m_place.toString() );
	return out;
}

void Festivals::load( const QVariantMap& in )
{
	automatic = in.value( "Auto", true ).toBool();
	m_planned = in.value( "Planned" ).toString();
	m_putOff  = in.value( "PutOff" ).toInt();
	m_start   = in.value( "Start" ).toULongLong();
	m_last    = in.value( "Last" ).toULongLong();
	m_asked   = in.value( "Asked" ).toBool();
	m_place   = in.contains( "Place" ) ? Position( in.value( "Place" ).toString() ) : Position();
	m_served  = in.value( "Served" ).toInt();
	m_crops   = in.value( "Crops" ).toInt();
	m_killed  = in.value( "Killed" ).toInt();
	m_lost    = in.value( "Lost" ).toInt();
	m_raid    = in.value( "Raid" ).toBool();
	m_guests.clear();
	const auto guests = in.value( "Guests" ).toMap();
	for ( auto it = guests.begin(); it != guests.end(); ++it ) m_guests.insert( it.key(), it.value().toInt() );
	const auto ate = in.value( "Ate" ).toStringList(), drank = in.value( "Drank" ).toStringList();
	m_ate   = QSet<QString>( ate.begin(), ate.end() );
	m_drank = QSet<QString>( drank.begin(), drank.end() );
	m_news.clear();
	m_ground.clear();
}

// ---------------------------------------------------------------- settlers

void Gnome::feel( const QString& id )
{
	m_mood.feel( id, GameState::tick, Global::util->ticksPerDay );
}

bool Gnome::freeForFeast() const
{
	return !m_job || g->festivals()->late();
}

/// @brief Returns SUCCESS while there is a feast he can go to.
BT_RESULT Gnome::conditionCelebrates( bool halt )
{
	Q_UNUSED( halt );
	return g->festivals()->invites( *this ) && freeForFeast() ? BT_RESULT::SUCCESS : BT_RESULT::FAILURE;
}

/// @brief BT action: goes to the feast, stands with the others, dances, and finds other company after a while.
BT_RESULT Gnome::actionCelebrate( bool halt )
{
	if ( halt )
	{
		m_currentPath.clear();
		m_mingle = 0;
		return BT_RESULT::IDLE;
	}
	auto* feast = g->festivals();
	if ( !feast->invites( *this ) )
	{
		m_mingle = 0;
		return BT_RESULT::SUCCESS;
	}
	const bool there = feast->there( m_position );
	if ( there ) feast->attend( *this );
	if ( m_mingle && there && m_position == currentTarget() )
	{
		m_currentPath.clear();
		m_currentAction = "celebrating";
		if ( ( GameState::tick + m_id ) % 25 == 0 ) m_facing = ( m_facing + 1 ) % 4;
		if ( GameState::tick >= m_mingle ) m_mingle = 0;
		return BT_RESULT::RUNNING;
	}
	if ( !m_mingle || !feast->there( currentTarget() ) )
	{
		const auto to = feast->spot( *this );
		if ( to.isZero() ) return BT_RESULT::FAILURE;
		m_currentPath.clear();
		setCurrentTarget( to );
		setThoughtBubble( "" );
		m_mingle = GameState::tick + 200 + rand() % 300;
	}
	if ( actionMove( false ) == BT_RESULT::FAILURE ) m_mingle = 0;
	return BT_RESULT::RUNNING;
}
