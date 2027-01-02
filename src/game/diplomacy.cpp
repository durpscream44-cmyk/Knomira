#include "diplomacy.h"

#include "../base/db.h"
#include "families.h"
#include "../base/gamestate.h"
#include "../base/global.h"
#include "../base/logger.h"
#include "../base/util.h"
#include "caravans.h"
#include "creaturemanager.h"
#include "eventmanager.h"
#include "game.h"
#include "gnome.h"
#include "gnomemanager.h"
#include "inventory.h"
#include "monster.h"
#include "neighbormanager.h"
#include "overworld.h"
#include "stockpile.h"
#include "stockpilemanager.h"
#include "trade.h"
#include "workshop.h"

#include <algorithm>

const QList<RaidPlan>& RaidPlan::table()
{
	static const QList<RaidPlan> all {
		{ .id = "raid", .text = "They want a fight.", .weight = 10 },
		{ .id = "thieves", .text = "They came to steal, and will run with what they can carry.", .weight = 9, .dead = false, .size = .8, .gear = -1, .thieves = true },
		{ .id = "siege", .text = "They set up a siege for three days. If nobody comes out, they break the gates down.", .weight = 6, .temperMin = 60, .year = 3, .gear = 1, .days = 3 },
		{ .id = "war", .text = "This is an army with a captain. Without him most of them will run.", .weight = 8, .temperMin = 50, .year = 4, .dead = false, .anger = -70, .size = 1.3, .gear = 1, .days = 2, .captain = true },
	};
	return all;
}

const RaidPlan* RaidPlan::find( const QString& id )
{
	for ( const auto& one : table() )
		if ( id == one.id ) return &one;
	return nullptr;
}

static quint64 inDays( double days )
{
	return GameState::tick + quint64( days * Global::util->ticksPerDay );
}

// ---------------------------------------------------------------- who is who

QString Diplomacy::name( int realm ) const
{
	const auto& all = g->overworld()->realms();
	return realm >= 0 && realm < all.size() ? all.at( realm ).name : QString( "somebody" );
}

bool Diplomacy::hostile( int realm ) const
{
	const auto& all = g->overworld()->realms();
	return realm >= 0 && realm < all.size() && ( all.at( realm ).foe || all.at( realm ).toPlayer <= Enemy ) && !peace( realm );
}

// The dead want nothing that could be given to them.
bool Diplomacy::talks( int realm ) const
{
	const auto& all = g->overworld()->realms();
	return realm >= 0 && realm < all.size() && all.at( realm ).fell < 0 && all.at( realm ).folk != People::undead();
}

bool Diplomacy::fighting( int realm, int enemy ) const
{
	const auto& all = g->overworld()->realms();
	if ( realm < 0 || enemy < 0 || realm >= all.size() || enemy >= all.size() || all.at( enemy ).fell >= 0 ) return false;
	return g->overworld()->atWar( realm, enemy ) || all.at( enemy ).foe;
}

int Diplomacy::hours( int realm ) const
{
	for ( const auto& kingdom : g->nm()->kingdoms() )
		if ( kingdom.realm == realm ) return kingdom.distance;
	return -1;
}

void Diplomacy::like( int realm, int by )
{
	auto& all = g->overworld()->realms();
	if ( realm < 0 || realm >= all.size() ) return;
	all[realm].toPlayer = qBound( -100, all[realm].toPlayer + by, 100 );
	for ( auto& kingdom : g->nm()->kingdoms() )
		if ( kingdom.realm == realm ) kingdom.attitude = all[realm].toPlayer;
}

// Names of kingdoms begin with a small "the".
static QString begun( QString text )
{
	if ( !text.isEmpty() ) text[0] = text[0].toUpper();
	return text;
}

void Diplomacy::say( const QString& what, bool urgent )
{
	const auto text = begun( what );
	Global::logger().log( LogType::COLONY, text, 0 );
	m_news.append( { text, urgent } );
}

QString Diplomacy::takeNews( bool& urgent )
{
	if ( m_news.isEmpty() ) return QString();
	const auto next = m_news.takeFirst();
	urgent          = next.second;
	return next.first;
}

// ---------------------------------------------------------------- money and goods

// Food the colony can do without: the plainest, beyond ten pieces for everybody.
QList<unsigned int> Diplomacy::spare() const
{
	auto out = free( "food" );
	return out.mid( 0, qMax( 0, int( out.size() ) - SpareFood * int( g->gm()->gnomes().size() ) ) );
}

int Diplomacy::foodValue( unsigned int id ) const
{
	return qMax( 1, int( g->inv()->getTradeValue( g->inv()->itemSID( id ), g->inv()->materialSID( id ), 2 ) ) );
}

int Diplomacy::means() const
{
	int out = g->trade()->credit();
	for ( const auto& good : g->trade()->goods() )
		if ( good.trade ) out += good.count * g->inv()->getTradeValue( good.item, good.material, good.quality );
	for ( const auto id : spare() ) out += foodValue( id );
	return out;
}

// Credit first, then goods made for sale, the cheapest first so that little is given away for nothing, then food.
bool Diplomacy::pay( int amount )
{
	if ( means() < amount ) return false;
	const int cash = qMin( amount, g->trade()->credit() );
	g->trade()->book( -cash );
	amount -= cash;
	QList<QPair<int, unsigned int>> goods;
	for ( const auto& good : g->trade()->goods() )
		if ( good.trade )
			for ( auto id : g->trade()->pieces( good.item, good.material ) )
				if ( DB::select( "HasQuality", "Items", good.item ).toBool() ? g->inv()->quality( id ) == good.quality : true ) goods.append( { g->inv()->getTradeValue( good.item, good.material, good.quality ), id } );
	std::sort( goods.begin(), goods.end() );
	for ( const auto id : spare() ) goods.append( { foodValue( id ), id } );
	for ( const auto& one : goods )
	{
		if ( amount <= 0 ) break;
		g->inv()->pickUpItem( one.second, 1 );
		g->inv()->destroyObject( one.second );
		amount -= one.first;
	}
	return true;
}

QList<unsigned int> Diplomacy::free( const QString& word ) const
{
	QList<QPair<int, unsigned int>> found;
	auto* inv = g->inv();
	for ( const auto& row : DB::selectRows( "Items" ) )
	{
		const auto item = row.value( "ID" ).toString();
		if ( Trade::goodOf( item ) != word ) continue;
		const bool graded = row.value( "HasQuality" ).toBool();
		for ( const auto& material : inv->materials( row.value( "Category" ).toString(), row.value( "ItemGroup" ).toString(), item ) )
			for ( auto id : g->trade()->pieces( item, material ) ) found.append( { inv->getTradeValue( item, material, graded ? inv->quality( id ) : 2 ), id } );
	}
	std::sort( found.begin(), found.end() );
	QList<unsigned int> out;
	for ( const auto& one : found ) out << one.second;
	return out;
}

Position Diplomacy::store() const
{
	if ( auto* stall = g->trade()->stall() ) return stall->outputPos();
	for ( auto id : g->spm()->allStockpilesOrdered() )
		if ( auto* pile = g->spm()->getStockpile( id ); pile && !pile->getFields().isEmpty() ) return pile->getFields().first()->pos;
	for ( const auto* gnome : g->gm()->gnomes() )
		if ( !gnome->isOnMission() ) return gnome->getPos();
	return Position();
}

// ---------------------------------------------------------------- raids

const RaidPlan& Diplomacy::plan( int realm ) const
{
	const auto& all = g->overworld()->realms();
	QList<QPair<const RaidPlan*, int>> open;
	int sum = 0;
	if ( realm >= 0 && realm < all.size() )
		for ( const auto& one : RaidPlan::table() )
		{
			const auto& from = all.at( realm );
			if ( GameState::year < one.year || from.temper < one.temperMin || from.temper > one.temperMax || from.toPlayer > one.anger || ( !one.dead && from.folk == People::undead() ) ) continue;
			sum += one.weight;
			open.append( { &one, sum } );
		}
	if ( open.isEmpty() ) return RaidPlan::table().first();
	const int point = rand() % sum;
	for ( const auto& one : open )
		if ( point < one.second ) return *one.first;
	return RaidPlan::table().first();
}

double Diplomacy::pause( int realm ) const
{
	int wars = 0;
	for ( const auto& war : g->overworld()->wars() ) wars += war.a == realm || war.b == realm;
	return 1 + .25 * qMin( 3, wars );
}

int Diplomacy::tribute( int realm ) const
{
	int might = 2;
	for ( const auto& kingdom : g->nm()->kingdoms() )
		if ( kingdom.realm == realm ) might = int( kingdom.military );
	return qRound( ( 40 + 40 * qMin( 10, int( GameState::year ) ) ) * ( .7 + .15 * might ) / 10 ) * 10;
}

bool Diplomacy::demands( int realm )
{
	if ( !talks( realm ) || GameState::year < 2 || peace( realm ) ) return false;
	for ( const auto& message : m_messages )
		if ( message.realm == realm ) return message.kind == DEMAND;
	// They asked, nobody paid, now they come.
	if ( m_told.contains( realm ) )
	{
		m_told.remove( realm );
		return false;
	}
	if ( rand() % 100 >= 35 ) return false;
	Message message;
	message.kind   = DEMAND;
	message.realm  = realm;
	message.amount = tribute( realm );
	message.until  = inDays( 1 );
	m_told.insert( realm, message.until );
	add( message );
	return true;
}

int Diplomacy::arriving( int realm, int amount )
{
	const int called = m_helper;
	m_helper         = -1;
	if ( amount < 2 ) return amount;
	// Whoever was called comes. Good friends come by themselves now and then.
	int who = -1, best = 0;
	const auto& all = g->overworld()->realms();
	for ( const auto& kingdom : g->nm()->kingdoms() )
	{
		if ( kingdom.realm < 0 || kingdom.realm == realm || hostile( kingdom.realm ) || kingdom.distance > Near || all.at( kingdom.realm ).hub ) continue;
		const int liked = all.at( kingdom.realm ).toPlayer + ( kingdom.realm == called ? 1000 : 0 );
		if ( liked >= Ally && liked > best && ( kingdom.realm == called || rand() % 100 < liked - 40 ) ) { best = liked; who = kingdom.realm; }
	}
	if ( who < 0 ) return amount;
	const int left = qMax( 1, amount - qMax( 1, amount * ( 35 + rand() % 26 ) / 100 ) );
	say( QString( "Fighters from %1 met the raiders on the road. %2 of %3 got through." ).arg( name( who ) ).arg( left ).arg( amount ) );
	g->overworld()->note( Overworld::Battle, 1, QString( "%1 fought the raiders of %2 to protect %3." ).arg( name( who ), name( realm ), g->overworld()->homeName() ) );
	return left;
}

void Diplomacy::announce( int realm, const RaidPlan& plan )
{
	say( QString( "These are raiders of %1. %2" ).arg( name( realm ), plan.text ) );
}

void Diplomacy::fell( const Monster& monster )
{
	if ( !monster.isRaider() || monster.legend() >= 0 ) return;
	++m_killed;
	if ( !monster.isCaptain() ) return;
	int run = 0;
	for ( auto* other : g->cm()->monsters() )
		if ( other != &monster && other->isRaider() && other->legend() < 0 && !other->isDead() && !other->isLeaving() && rand() % 100 < 70 )
		{
			other->giveUp();
			++run;
		}
	say( QString( "%1, their captain, is dead." ).arg( monster.name().section( " in ", 0, 0 ) ) + ( run ? QString( " %1 of them run." ).arg( run ) : QString() ) );
}

int Diplomacy::adults() const
{
	int out = 0;
	for ( const auto* gnome : g->gm()->gnomes() ) out += !gnome->isDead() && g->families()->adult( gnome->id() );
	return out;
}

void Diplomacy::arrived( int realm, int amount )
{
	m_raid   = realm;
	m_came   = amount;
	m_killed = 0;
	m_stood  = adults();
	m_fallen.clear();
	m_calm = GameState::tick + quint64( Pause ) * Global::util->ticksPerDay;
}

void Diplomacy::lost( unsigned int gnome )
{
	if ( m_raid < 0 ) return;
	m_fallen << gnome;
	if ( m_fallen.size() < qMax( 2, ( m_stood + Enough - 1 ) / Enough ) ) return;
	// A colony is worth more to them alive.
	int run = 0;
	for ( auto* raider : g->cm()->monsters() )
		if ( raider->isRaider() && raider->legend() < 0 && !raider->isDead() && !raider->isLeaving() )
		{
			raider->giveUp();
			++run;
		}
	m_calm = GameState::tick + quint64( Mourning ) * Global::util->ticksPerDay;
	if ( run ) say( QString( "The raiders have had enough blood and go home. %1 of us are dead. Nobody will come for a while." ).arg( m_fallen.size() ), true );
}

void Diplomacy::stolen( const QString& what, int pieces, int worth )
{
	m_stolen += pieces;
	m_stolenWorth += worth;
	if ( !m_loot.contains( what ) ) m_loot << what;
}

void Diplomacy::helped( int realm, int enemy, int liked, int battles )
{
	like( realm, liked );
	like( enemy, -10 );
	if ( battles ) g->overworld()->support( realm, enemy, battles );
	if ( peace( enemy ) ) breakPeace( enemy );
}

// ---------------------------------------------------------------- messengers

void Diplomacy::add( Message message )
{
	message.id = ++m_lastID;
	m_messages.append( message );
	say( text( message ) + " See Resources, Kingdoms.", message.kind == DEMAND );
}

QString Diplomacy::text( const Message& message ) const
{
	const auto from = begun( name( message.realm ) );
	switch ( message.kind )
	{
		case DEMAND:
			return QString( "%1 wants %2 for leaving you alone for half a year. Otherwise their raiders come." ).arg( from ).arg( message.amount );
		case GOODS:
			return QString( "%1 fights %2 and asks for %3 pieces of %4." ).arg( from, name( message.enemy ) ).arg( message.amount ).arg( message.good );
		case FIGHTERS:
			return QString( "%1 fights %2 and asks for fighters." ).arg( from, name( message.enemy ) );
		case OFFER:
			return QString( "%1 has lost enough people here and offers a truce for a year." ).arg( from );
	}
	return QString();
}

static QList<Gnome*> warriors( Game* g )
{
	QList<Gnome*> out;
	for ( auto* gnome : g->gm()->gnomes() )
		if ( g->caravans()->free( *gnome ) && gnome->worstPart() > .7f && !gnome->equipment().rightHandHeld.item.isEmpty() ) out << gnome;
	const auto skill = []( Gnome* gnome ) { return qMax( gnome->getSkillLevel( "Melee" ), gnome->getSkillLevel( "Ranged" ) ); };
	std::stable_sort( out.begin(), out.end(), [&]( Gnome* a, Gnome* b ) { return skill( a ) > skill( b ); } );
	return out;
}

static Caravans::Plan march( Game* g, const Diplomacy::Message& message, int fighters )
{
	Caravans::Plan plan;
	plan.against = message.enemy;
	for ( const int town : g->caravans()->towns() )
		if ( plan.town < 0 && g->overworld()->towns().at( town ).realm == message.realm ) plan.town = town;
	const auto best = warriors( g );
	for ( int i = 0; i < qMin( fighters, int( best.size() ) ); ++i ) plan.people << best.at( i )->id();
	return plan;
}

QString Diplomacy::obstacle( const Message& message, int fighters ) const
{
	switch ( message.kind )
	{
		case DEMAND:
			if ( const int have = means(); have < message.amount ) return QString( "You have only %1 in credit, goods for sale and spare food." ).arg( have );
			break;
		case GOODS:
			if ( const int have = int( free( message.good ).size() ); have < message.amount ) return QString( "You have only %1 pieces of %2 to spare." ).arg( have ).arg( message.good );
			break;
		case FIGHTERS:
		{
			if ( const int have = int( warriors( g ).size() ); have < fighters ) return QString( "Only %1 healthy settlers with a weapon are free." ).arg( have );
			int home = 0;
			for ( auto* gnome : g->gm()->gnomes() ) home += g->caravans()->free( *gnome );
			if ( home - fighters < StayHome ) return "Too few would stay at home.";
			return g->caravans()->refusal( march( g, message, fighters ) );
		}
		case OFFER:
			break;
	}
	return QString();
}

QString Diplomacy::accept( int id, int fighters )
{
	for ( int i = 0; i < m_messages.size(); ++i )
	{
		if ( m_messages.at( i ).id != id ) continue;
		const auto message = m_messages.at( i );
		if ( const auto why = obstacle( message, fighters ); !why.isEmpty() ) return why;
		switch ( message.kind )
		{
			case DEMAND:
				if ( !pay( message.amount ) ) return "You cannot pay that.";
				agree( message.realm, Year / 2 );
				m_told.remove( message.realm );
				break;
			case GOODS:
			{
				const auto items = free( message.good );
				for ( int n = 0; n < message.amount; ++n )
				{
					g->inv()->pickUpItem( items.at( n ), 1 );
					g->inv()->destroyObject( items.at( n ) );
				}
				helped( message.realm, message.enemy, 15, 1 );
				g->overworld()->note( Overworld::Pact, 1, QString( "%1 sent %2 to %3 in the war against %4." ).arg( g->overworld()->homeName(), message.good, name( message.realm ), name( message.enemy ) ) );
				say( QString( "%1 thanks you for the %2." ).arg( name( message.realm ), message.good ) );
				break;
			}
			case FIGHTERS:
				if ( !g->caravans()->send( march( g, message, fighters ) ) ) return "They cannot leave now.";
				break;
			case OFFER:
				agree( message.realm, Year );
				break;
		}
		m_messages.removeIf( [id]( const Message& one ) { return one.id == id; } );
		return message.kind == FIGHTERS ? QString( "%1 settlers go to war for %2." ).arg( fighters ).arg( name( message.realm ) ) : message.kind == GOODS ? QString( "The goods are on their way." ) : QString( "There is a truce with %1." ).arg( name( message.realm ) );
	}
	return "That messenger is gone.";
}

QString Diplomacy::refuse( int id )
{
	for ( int i = 0; i < m_messages.size(); ++i )
		if ( m_messages.at( i ).id == id )
		{
			const auto message = m_messages.takeAt( i );
			if ( message.kind == GOODS || message.kind == FIGHTERS ) like( message.realm, -3 );
			return message.kind == DEMAND ? "Then they will come." : message.kind == OFFER ? "The fighting goes on." : begun( name( message.realm ) ) + " is disappointed.";
		}
	return "That messenger is gone.";
}

// ---------------------------------------------------------------- peace

void Diplomacy::agree( int realm, int days )
{
	const bool lasts = days >= Year && ( m_kept.value( realm ) >= 2 || ( m_kept.value( realm ) && m_beaten.value( realm ) >= 2 ) );
	m_truce.insert( realm, lasts ? Forever : inDays( days ) );
	like( realm, lasts ? qMax( 5, -10 - g->overworld()->realms().at( realm ).toPlayer ) : 5 ); // old grudges end with the war
	m_refused.remove( realm );
	say( lasts ? QString( "%1 and %2 made peace for good. Their merchants may come now." ).arg( name( realm ), g->overworld()->homeName() ) : QString( "There is a truce with %1 for %2 days." ).arg( name( realm ) ).arg( days ) );
	g->overworld()->note( Overworld::Peace, lasts ? 2 : 1, QString( "%1 and %2 agreed on %3." ).arg( name( realm ), g->overworld()->homeName(), lasts ? "peace" : "a truce" ) );
	// Raiders who have not arrived yet turn around.
	if ( g->em()->recallRaid( realm ) ) say( "The raiders who were on the way turned around." );
}

void Diplomacy::breakPeace( int realm )
{
	m_truce.remove( realm );
	m_kept.remove( realm );
	like( realm, -20 );
	for ( auto& kingdom : g->nm()->kingdoms() )
		if ( kingdom.realm == realm ) kingdom.nextRaid = inDays( 4 + rand() % 6 );
	say( QString( "%1 heard that you help their enemies. The peace is over." ).arg( name( realm ) ), true );
}

int Diplomacy::odds( int realm ) const
{
	if ( !talks( realm ) ) return 0;
	const auto& from = g->overworld()->realms().at( realm );
	int wars         = 0;
	for ( const auto& war : g->overworld()->wars() ) wars += war.a == realm || war.b == realm;
	return qBound( 5, 55 - from.temper / 2 + 18 * m_beaten.value( realm ) + 15 * m_kept.value( realm ) + 8 * wars, 95 );
}

QString Diplomacy::askPeace( int realm )
{
	if ( !hostile( realm ) ) return "They are not your enemies.";
	if ( !talks( realm ) ) return "The dead do not talk.";
	if ( asked( realm ) ) return "Your messenger is on the way already.";
	if ( m_refused.value( realm ) > GameState::tick ) return QString( "They sent your last messenger away. Try again in %1 days." ).arg( ( m_refused.value( realm ) - GameState::tick ) / Global::util->ticksPerDay + 1 );
	const int way = hours( realm );
	if ( way < 0 ) return "They live too far away.";
	const int money = price( realm );
	if ( !pay( money ) ) return QString( "It takes %1. You have %2 in credit, goods for sale and spare food." ).arg( money ).arg( means() );
	m_envoys.insert( realm, { GameState::tick + quint64( 2 * way ) * Global::util->ticksPerDay / 24, money } );
	return QString( "A messenger left with %1. He is back in about %2 days." ).arg( money ).arg( qMax( 1, qRound( way / 12. ) ) );
}

QString Diplomacy::askHelp( int realm )
{
	const auto& all = g->overworld()->realms();
	if ( realm < 0 || realm >= all.size() || hostile( realm ) ) return "They will not help you.";
	if ( all.at( realm ).hub ) return "A trade city fights nobody.";
	const int enemy = g->em()->raidFrom();
	if ( enemy < 0 ) return "No raiders of a kingdom are on the way.";
	if ( m_helper >= 0 ) return begun( name( m_helper ) ) + " is on the way already.";
	if ( all.at( realm ).toPlayer < Friend ) return QString( "They do not know you well enough. That takes %1, and they are at %2." ).arg( Friend ).arg( all.at( realm ).toPlayer );
	if ( const int way = hours( realm ); way < 0 || way > Near ) return "They are too far away.";
	m_helper = realm;
	like( realm, -Favor );
	return QString( "%1 sends fighters to meet them on the road." ).arg( begun( name( realm ) ) );
}

// ---------------------------------------------------------------- time

void Diplomacy::season()
{
	auto& world = *g->overworld();
	if ( !world.settled() ) return;
	const auto kingdoms = g->nm()->kingdoms();
	const int people    = int( g->gm()->gnomes().size() );

	// An enemy who was beaten again and again wants it to end.
	for ( const auto& kingdom : kingdoms )
	{
		const int realm = kingdom.realm;
		if ( realm < 0 || !hostile( realm ) || !talks( realm ) || m_beaten.value( realm ) < 2 || asked( realm ) || rand() % 100 >= 40 ) continue;
		if ( std::any_of( m_messages.begin(), m_messages.end(), [realm]( const Message& one ) { return one.realm == realm; } ) ) continue;
		add( { .kind = OFFER, .realm = realm, .until = inDays( 6 ) } );
		break;
	}

	// One friend at a time asks for help.
	if ( !std::any_of( m_messages.begin(), m_messages.end(), []( const Message& one ) { return one.kind == GOODS || one.kind == FIGHTERS; } ) )
	{
		QList<QPair<int, int>> wars;
		for ( const auto& kingdom : kingdoms )
			if ( kingdom.realm >= 0 && !hostile( kingdom.realm ) && !world.realms().at( kingdom.realm ).foe && world.realms().at( kingdom.realm ).toPlayer >= 0 )
				for ( const auto& war : world.wars() )
					if ( war.a == kingdom.realm || war.b == kingdom.realm ) wars.append( { kingdom.realm, war.a == kingdom.realm ? war.b : war.a } );
		int chance = 60;
		if ( wars.isEmpty() )
		{
			// Without a war there are still the raiders who come to all of them.
			chance = 30;
			for ( const auto& kingdom : kingdoms )
				if ( kingdom.realm >= 0 && !hostile( kingdom.realm ) && !world.realms().at( kingdom.realm ).foe && !world.realms().at( kingdom.realm ).hub && world.realms().at( kingdom.realm ).toPlayer >= 0 )
					for ( const auto& other : kingdoms )
						if ( other.realm >= 0 && hostile( other.realm ) && world.realms().at( other.realm ).foe ) wars.append( { kingdom.realm, other.realm } );
		}
		if ( !wars.isEmpty() && rand() % 100 < chance )
		{
			const auto pick = wars.at( rand() % wars.size() );
			Message message { .kind = GOODS, .realm = pick.first, .enemy = pick.second, .until = inDays( 6 ) };
			if ( GameState::year >= 2 && people >= 7 && rand() % 100 < 40 ) message.kind = FIGHTERS;
			else
			{
				static const QList<QPair<const char*, int>> wanted { { "food", 25 }, { "drink", 20 }, { "weapons", 3 }, { "armor", 3 }, { "leather", 8 }, { "tools", 3 } };
				// What the colony has, if it has anything of use.
				QList<QPair<const char*, int>> have;
				for ( const auto& one : wanted )
					if ( int( free( one.first ).size() ) >= one.second * 2 ) have << one;
				const auto one  = have.isEmpty() ? wanted.first() : have.at( rand() % have.size() );
				message.good    = one.first;
				message.amount  = one.second + one.second * qMin( 6, int( GameState::year ) - 1 ) / 4;
			}
			add( message );
		}
	}

	// Friends do not let anybody starve.
	if ( g->inv()->numFoodItems() < 4 * people )
		for ( const auto& kingdom : kingdoms )
		{
			if ( kingdom.realm < 0 || hostile( kingdom.realm ) || world.realms().at( kingdom.realm ).toPlayer < Friend || kingdom.distance > Near * 2 ) continue;
			const auto at = store();
			if ( at.isZero() ) break;
			const int amount = 4 * people;
			for ( int i = 0; i < amount; ++i ) g->inv()->createItem( at, "Bread", "Wheat" );
			like( kingdom.realm, -5 );
			say( QString( "%1 heard that you are short of food and sent %2 loaves of bread." ).arg( kingdom.name ).arg( amount ) );
			break;
		}
}

void Diplomacy::onTick( quint64 tick )
{
	if ( tick % 50 ) return;
	// How the raid went.
	if ( m_raid >= 0 )
	{
		bool here = false;
		for ( const auto* monster : g->cm()->monsters() ) here |= monster->isRaider() && monster->legend() < 0 && !monster->isDead();
		if ( !here )
		{
			if ( m_killed * 2 >= m_came ) ++m_beaten[m_raid];
			if ( m_stolen ) say( QString( "The raiders of %1 got away with %2 pieces worth %3: %4." ).arg( name( m_raid ) ).arg( m_stolen ).arg( m_stolenWorth ).arg( Trade::inWords( m_loot.mid( 0, 4 ) ) ) );
			m_raid = -1;
			m_came = m_killed = m_stolen = m_stolenWorth = 0;
			m_loot.clear();
		}
	}
	for ( int i = int( m_messages.size() ) - 1; i >= 0; --i )
	{
		const auto& message = m_messages.at( i );
		const bool pointless = !talks( message.realm ) || ( message.enemy >= 0 && !fighting( message.realm, message.enemy ) );
		if ( tick < message.until && !pointless ) continue;
		m_messages.removeAt( i ); // no answer is an answer, and nobody holds it against the colony
	}
	for ( const int realm : m_envoys.keys() )
	{
		const auto envoy = m_envoys.value( realm );
		if ( tick < envoy.back ) continue;
		m_envoys.remove( realm );
		if ( rand() % 100 < odds( realm ) ) agree( realm, Year );
		else
		{
			g->trade()->book( envoy.money );
			m_refused.insert( realm, inDays( Season ) );
			say( QString( "%1 wants no truce. Your messenger brought the %2 back." ).arg( name( realm ) ).arg( envoy.money ) );
		}
	}
	for ( const int realm : m_truce.keys() )
	{
		const bool gone = realm >= g->overworld()->realms().size() || g->overworld()->realms().at( realm ).fell >= 0;
		if ( !gone && tick < m_truce.value( realm ) ) continue;
		m_truce.remove( realm );
		if ( gone ) continue;
		++m_kept[realm];
		m_beaten[realm] /= 2;
		say( QString( "The truce with %1 is over." ).arg( name( realm ) ) );
	}
}

// ---------------------------------------------------------------- saving

template <class T>
static QVariantList saved( const QMap<int, T>& in )
{
	QVariantList out;
	for ( auto it = in.begin(); it != in.end(); ++it ) out << QVariant( QVariantList { it.key(), it.value() } );
	return out;
}

template <class T>
static QMap<int, T> loaded( const QVariant& in )
{
	QMap<int, T> out;
	for ( const auto& one : in.toList() )
		if ( const auto v = one.toList(); v.size() == 2 ) out.insert( v[0].toInt(), v[1].value<T>() );
	return out;
}

QVariantMap Diplomacy::serialize() const
{
	QVariantList messages, envoys;
	for ( const auto& m : m_messages ) messages << QVariant( QVariantList { m.id, int( m.kind ), m.realm, m.enemy, m.until, m.amount, m.good } );
	for ( auto it = m_envoys.begin(); it != m_envoys.end(); ++it ) envoys << QVariant( QVariantList { it.key(), it->back, it->money } );
	return { { "Messages", messages }, { "LastID", m_lastID }, { "Truce", saved( m_truce ) }, { "Envoys", envoys }, { "Refused", saved( m_refused ) }, { "Told", saved( m_told ) },
			 { "Beaten", saved( m_beaten ) }, { "Kept", saved( m_kept ) }, { "Helper", m_helper }, { "Raid", QVariantList { m_raid, m_came, m_killed, m_stolen, m_stolenWorth } }, { "Loot", m_loot }, { "Calm", m_calm }, { "Stood", m_stood }, { "Fallen", int( m_fallen.size() ) } };
}

void Diplomacy::load( const QVariantMap& in )
{
	m_messages.clear();
	m_envoys.clear();
	m_news.clear();
	for ( const auto& one : in.value( "Messages" ).toList() )
		if ( const auto v = one.toList(); v.size() == 7 ) m_messages.append( { v[0].toInt(), Kind( v[1].toInt() ), v[2].toInt(), v[3].toInt(), v[4].toULongLong(), v[5].toInt(), v[6].toString() } );
	for ( const auto& one : in.value( "Envoys" ).toList() )
		if ( const auto v = one.toList(); v.size() == 3 ) m_envoys.insert( v[0].toInt(), { v[1].toULongLong(), v[2].toInt() } );
	m_lastID  = in.value( "LastID" ).toInt();
	m_truce   = loaded<quint64>( in.value( "Truce" ) );
	m_refused = loaded<quint64>( in.value( "Refused" ) );
	m_told    = loaded<quint64>( in.value( "Told" ) );
	m_beaten  = loaded<int>( in.value( "Beaten" ) );
	m_kept    = loaded<int>( in.value( "Kept" ) );
	m_helper  = in.value( "Helper", -1 ).toInt();
	const auto raid = in.value( "Raid" ).toList();
	m_raid          = raid.value( 0, -1 ).toInt();
	m_came          = raid.value( 1 ).toInt();
	m_killed        = raid.value( 2 ).toInt();
	m_stolen        = raid.value( 3 ).toInt();
	m_stolenWorth   = raid.value( 4 ).toInt();
	m_loot          = in.value( "Loot" ).toStringList();
	m_calm          = in.value( "Calm" ).toULongLong();
	m_stood         = in.value( "Stood" ).toInt();
	m_fallen.clear();
	for ( int i = 0; i < in.value( "Fallen" ).toInt(); ++i ) m_fallen << i; // only how many counts
}
