#include "legends.h"

#include "../base/db.h"
#include "chronicle.h"
#include "../base/gamestate.h"
#include "../base/global.h"
#include "../base/logger.h"
#include "../base/util.h"
#include "combat.h"
#include "creaturemanager.h"
#include "eventmanager.h"
#include "game.h"
#include "gnome.h"
#include "gnomemanager.h"
#include "inventory.h"
#include "legendkinds.h"
#include "monster.h"
#include "neighbormanager.h"
#include "overworld.h"

#include <algorithm>

void Legends::tell( int weight, const QString& text, int beast )
{
	g->overworld()->note( beast >= 0 ? Overworld::Monster : Overworld::Relic, weight, text, beast );
	Global::logger().log( LogType::COLONY, text, 0 );
	m_news << text;
}

QString Legends::takeNews()
{
	return m_news.isEmpty() ? QString() : m_news.takeFirst();
}

QString Legends::announcement() const
{
	const auto& world = *g->overworld();
	if ( m_coming < 0 || m_coming >= world.beasts().size() ) return QString();
	const auto& beast = world.beasts().at( m_coming );
	return beast.name + ", " + LegendKind::one( beast.kind );
}

QString Legends::stake() const
{
	const auto& all = g->overworld()->artifacts();
	QStringList hoard;
	for ( int i = 0; i < all.size(); ++i )
		if ( m_coming >= 0 && all.at( i ).beast == m_coming ) hoard << title( i );
	return hoard.isEmpty() ? QString() : " Kill it to win " + hoard.join( " and " ) + ". Behind closed gates it leaves after a day.";
}

// ---------------------------------------------------------------- setting out

void Legends::season()
{
	const auto& world = *g->overworld();
	const int threat  = world.settings().threat;
	if ( GameState::peaceful || !threat || !world.settled() || m_coming >= 0 || GameState::year < FirstYear || GameState::tick < m_quiet ) return;
	static const int chance[] = { 0, 12, 22, 30, 40 };
	Global::reseedRandom();
	if ( rand() % 100 >= chance[threat] ) return;
	// What a colony of this age can hope to beat. The great old ones come late.
	QList<QPair<int, int>> open;
	int sum = 0;
	for ( int i = 0; i < world.beasts().size(); ++i )
	{
		const auto& beast = world.beasts().at( i );
		const auto* kind  = LegendKind::find( beast.kind );
		if ( beast.state > 1 || !kind || !*kind->look || beast.strength > GameState::year + 1 ) continue;
		const int away = qMax( qAbs( beast.x - world.homeX() ), qAbs( beast.y - world.homeY() ) );
		sum += 1 + 400 / ( 8 + away ) * ( beast.state == 1 ? 2 : 1 ); // a seal that breaks makes the better story
		open.append( { i, sum } );
	}
	if ( open.isEmpty() ) return;
	const int point = rand() % sum;
	for ( const auto& one : open )
		if ( point < one.second )
		{
			const auto& beast = world.beasts().at( one.first );
			const int hours   = world.travel( world.homeX(), world.homeY() ).at( beast.x + beast.y * world.width() );
			send( one.first, GameState::tick + quint64( qBound( Soonest * 24, hours, Latest * 24 ) ) * Global::util->ticksPerDay / 24 );
			return;
		}
}

bool Legends::send( int number, quint64 arrival )
{
	auto& world = *g->overworld();
	if ( m_coming >= 0 || number < 0 || number >= world.beasts().size() ) return false;
	auto& beast      = world.beast( number );
	const auto* kind = LegendKind::find( beast.kind );
	if ( beast.state > 1 || !kind || !*kind->look ) return false;
	const auto place = world.whereabouts( beast.x, beast.y );
	QString text;
	if ( beast.state == 1 )
	{
		text        = QString( "The seal beneath %1 broke. %2, %3, sealed %4 years ago by %5, walks again" ).arg( place, beast.name, LegendKind::one( beast.kind ) ).arg( qMax( 1, world.year() - beast.since ) ).arg( beast.by );
		beast.state = 0;
		beast.since = world.year();
		beast.by.clear();
	}
	else text = QString( "%1, %2, left its lair in %3" ).arg( beast.name, LegendKind::one( beast.kind ), place );
	const int days = qMax( 1, int( ( arrival - qMin( arrival, quint64( GameState::tick ) ) + Global::util->ticksPerDay / 2 ) / Global::util->ticksPerDay ) );
	m_coming       = number;
	m_arrival      = arrival;
	hoard( number );
	tell( 3, text + QString( " and is coming for %1. It will be here in about %2." ).arg( world.homeName(), days == 1 ? QString( "a day" ) : QString( "%1 days" ).arg( days ) ), number );
	g->em()->addLegendEvent( number, arrival );
	return true;
}

// Every one of them guards something. If history gave it nothing, it has the nearest thing that was ever lost, or something nobody remembers.
int Legends::hoard( int number )
{
	auto& world = *g->overworld();
	for ( int i = 0; i < world.artifacts().size(); ++i )
		if ( world.artifacts().at( i ).beast == number ) return i;
	const auto& beast = world.beasts().at( number );
	int relic         = lostNear( beast.x, beast.y, 1000 );
	if ( relic < 0 ) relic = world.forge();
	world.relic( relic ).beast = number;
	return relic;
}

int Legends::lostNear( double x, double y, double reach ) const
{
	const auto& all = g->overworld()->artifacts();
	int best        = -1;
	double near     = reach;
	for ( int i = 0; i < all.size(); ++i )
	{
		const auto& relic = all.at( i );
		if ( relic.town >= 0 || relic.beast >= 0 || relic.held ) continue;
		const double away = qMax( qAbs( relic.x - x ), qAbs( relic.y - y ) );
		if ( away <= near ) { near = away; best = i; }
	}
	return best;
}

// ---------------------------------------------------------------- here

bool Legends::arrive( int number, Position at )
{
	const auto& world = *g->overworld();
	const auto* kind  = number >= 0 && number < world.beasts().size() ? LegendKind::find( world.beasts().at( number ).kind ) : nullptr;
	if ( !kind || world.beasts().at( number ).state )
	{
		// Somebody on the way was faster.
		if ( number >= 0 && number < world.beasts().size() ) tell( 2, QString( "%1 never came. Word is that %2 met it on the road." ).arg( world.beasts().at( number ).name, world.beasts().at( number ).by.isEmpty() ? QString( "somebody" ) : world.beasts().at( number ).by ), number );
		m_coming = -1;
		return false;
	}
	const auto& beast = world.beasts().at( number );
	const auto id     = g->cm()->addCreature( CreatureType::MONSTER, kind->look, at, Gender::MALE, true, false, beast.strength );
	auto* monster     = g->cm()->monster( id );
	if ( !monster ) return false;
	monster->setRaider();
	monster->setLegend( number, *kind, beast.strength, beast.name );
	for ( int i = 0; i < kind->escorts; ++i )
		if ( auto* follower = g->cm()->monster( g->cm()->addCreature( CreatureType::MONSTER, kind->escort, at, Gender::MALE, true, false, 1 ) ) )
		{
			follower->setRaider();
			follower->setArmor( Monster::raidArmor( GameState::year, i, kind->escorts ) );
		}
	m_coming = number;
	Global::logger().log( LogType::RAID, beast.name + ", " + LegendKind::one( beast.kind ) + ", is here.", id );
	return true;
}

QString Legends::lead( Monster& raider, int relic )
{
	const auto& world = *g->overworld();
	const int town    = world.artifacts().at( relic ).town;
	const auto name   = town >= 0 ? Overworld::someone( world.realms().at( world.towns().at( town ).realm ).folk ) : QString( "Somebody" );
	raider.setChampion( relic, name );
	m_news << name + " leads them and carries " + title( relic ) + ".";
	return m_news.last();
}

int Legends::carried( int realm ) const
{
	const auto& world = *g->overworld();
	if ( GameState::year < FirstYear || rand() % 100 >= Champion ) return -1;
	for ( int i = 0; i < world.artifacts().size(); ++i )
		if ( const int town = world.artifacts().at( i ).town; town >= 0 && world.towns().at( town ).realm == realm && world.towns().at( town ).ruined < 0 ) return i;
	return -1;
}

void Legends::slain( Monster& monster )
{
	auto& world = *g->overworld();
	// Whoever it hated most was in its way the longest.
	QString by;
	unsigned int slayer = 0;
	int most = -1;
	for ( const auto& entry : monster.aggroList() )
		if ( const auto* gnome = g->gm()->gnome( entry.id ); gnome && entry.aggro > most && Combat::adjacent( gnome->getPos(), monster.getPos() ) ) { most = entry.aggro; by = gnome->name(); slayer = gnome->id(); }
	const auto who = by.isEmpty() ? world.homeName() : by + " of " + world.homeName();
	if ( const int number = monster.legend(); number >= 0 && number < world.beasts().size() )
	{
		auto& beast = world.beast( number );
		beast.state = 2;
		beast.since = world.year();
		beast.by    = who;
		m_coming    = -1;
		m_quiet     = GameState::tick + quint64( Quiet ) * Global::util->ticksPerDay;
		g->chronicle()->tell( "legend slain", 9, QString( "%1 slew %2, %3, before the gates." ).arg( who, beast.name, LegendKind::one( beast.kind ) ) );
		g->chronicle()->won( { "the head of " + beast.name, QString( "%1 slew %2 in year %3." ).arg( who, beast.name ).arg( GameState::year ), slayer, true } );
		tell( 3, QString( "%1 slew %2, %3, before the gates." ).arg( who, beast.name, LegendKind::one( beast.kind ) ), number );
		for ( auto& realm : world.realms() )
			if ( realm.fell < 0 && !realm.foe ) realm.toPlayer = qMin( 100, realm.toPlayer + 15 );
		for ( auto& kingdom : g->nm()->kingdoms() )
			if ( kingdom.type == KingdomType::GNOME ) kingdom.attitude = qMin( 100.f, kingdom.attitude + 15 );
		for ( int i = 0; i < world.artifacts().size(); ++i )
			if ( world.artifacts().at( i ).beast == number ) win( i, monster.getPos(), "It lay in the hoard of " + beast.name + "." );
	}
	else if ( const int relic = monster.relic(); relic >= 0 && relic < world.artifacts().size() && !world.artifacts().at( relic ).held )
		win( relic, monster.getPos(), who + " took it from " + monster.name() + "." );
}

void Legends::left( Monster& monster )
{
	const auto& world = *g->overworld();
	const int number  = monster.legend();
	if ( number < 0 || number >= world.beasts().size() ) return;
	m_coming = -1;
	m_quiet  = GameState::tick + quint64( Quiet ) * Global::util->ticksPerDay;
	tell( 2, QString( "%1 found no way in and went back to its lair. What it guards is still there." ).arg( world.beasts().at( number ).name ), number );
}

unsigned int Legends::win( int number, Position at, const QString& how )
{
	auto& world = *g->overworld();
	auto& relic = world.relic( number );
	const auto id = g->inv()->createItem( at, relic.item, relic.material );
	if ( !id ) return 0;
	if ( DB::select( "HasQuality", "Items", relic.item ).toBool() ) g->inv()->setQuality( id, 6 );
	relic.held  = id;
	relic.town  = -1;
	relic.beast = -1;
	relic.x     = world.homeX();
	relic.y     = world.homeY();
	tell( 3, QString( "%1 is yours: %2. %3" ).arg( relic.name, title( number ).section( ", ", 1 ), how ) );
	return id;
}

// ---------------------------------------------------------------- relics

bool Legends::isRelic( unsigned int item ) const
{
	if ( !item ) return false;
	const auto& all = g->overworld()->artifacts();
	return std::any_of( all.begin(), all.end(), [item]( const Overworld::Artifact& relic ) { return relic.held == item; } );
}

int Legends::owned() const
{
	const auto& all = g->overworld()->artifacts();
	return int( std::count_if( all.begin(), all.end(), []( const Overworld::Artifact& relic ) { return relic.held; } ) );
}

QString Legends::title( int number ) const
{
	const auto& relic = g->overworld()->artifacts().at( number );
	return relic.name + ", " + Overworld::relicKind( relic );
}

QString Legends::keeper( int number ) const
{
	const auto item = g->overworld()->artifacts().at( number ).held;
	if ( !item || !g->inv()->itemExists( item ) ) return QString();
	for ( const auto* gnome : g->gm()->gnomes() )
		if ( const_cast<Gnome*>( gnome )->equipment().wornItems().contains( item ) ) return "carried by " + gnome->name();
	return "kept in your colony";
}

void Legends::onTick( bool dayChanged )
{
	if ( !dayChanged ) return;
	auto& world = *g->overworld();
	for ( int i = 0; i < world.artifacts().size(); ++i )
		if ( auto& relic = world.relic( i ); relic.held && !g->inv()->itemExists( relic.held ) )
		{
			relic.held = 0; // melted, burned or lost in the depths
			tell( 2, relic.name + " is gone. Nobody knows where it went." );
		}
	// The road is empty although something should be on it: the event was lost with an older save.
	if ( m_coming >= 0 && GameState::tick > m_arrival + quint64( 5 ) * Global::util->ticksPerDay )
	{
		bool here = false;
		for ( const auto* monster : g->cm()->monsters() ) here |= monster->legend() == m_coming;
		if ( !here ) m_coming = -1;
	}
}

QVariantMap Legends::serialize() const
{
	return { { "Coming", m_coming }, { "Arrival", m_arrival }, { "Quiet", m_quiet } };
}

void Legends::load( const QVariantMap& in )
{
	m_coming  = in.value( "Coming", -1 ).toInt();
	m_arrival = in.value( "Arrival" ).value<quint64>();
	m_quiet   = in.value( "Quiet" ).value<quint64>();
	m_news.clear();
}
