#include "diplomacy.h"
#include "families.h"
#include "caravans.h"

#include "../base/db.h"
#include "../base/gamestate.h"
#include "../base/global.h"
#include "../base/logger.h"
#include "../base/util.h"
#include "animal.h"
#include "creaturemanager.h"
#include "eventmanager.h"
#include "farmingmanager.h"
#include "game.h"
#include "gnome.h"
#include "gnomemanager.h"
#include "inventory.h"
#include "neighbormanager.h"
#include "packs.h"
#include "squadtactics.h"
#include "stockpile.h"
#include "stockpilemanager.h"
#include "trade.h"
#include "legends.h"
#include "workshop.h"
#include "world.h"

#include <algorithm>
#include <cmath>

namespace
{
constexpr int Hour = 600; // ticks

QVariantList saved( const QList<Caravans::Load>& load )
{
	QVariantList out;
	for ( const auto& one : load ) out << QVariant( QVariantList { one.item, one.material, one.quality, one.count, one.each } );
	return out;
}
QList<Caravans::Load> loaded( const QVariant& in )
{
	QList<Caravans::Load> out;
	for ( const auto& one : in.toList() )
		if ( const auto v = one.toList(); v.size() >= 5 ) out.append( { v[0].toString(), v[1].toString(), v[2].toInt(), v[3].toInt(), v[4].toInt() } );
	return out;
}
bool isBeast( const QString& species )
{
	return !DB::selectRow( "Animals", species ).isEmpty();
}
bool hasQuality( const QString& item )
{
	return DB::select( "HasQuality", "Items", item ).toBool();
}
} // namespace

// ---------------------------------------------------------------- what is there

Gnome* Caravans::member( unsigned int id ) const
{
	auto* gnome = g->gm()->gnome( id );
	return gnome && !gnome->isDead() ? gnome : nullptr;
}

bool Caravans::free( const Gnome& gnome ) const
{
	return !gnome.isDead() && !gnome.isOnMission() && !gnome.goneOffMap() && !gnome.isUnconscious() && g->families()->adult( gnome.id() );
}

QList<unsigned int> Caravans::beasts() const
{
	QList<unsigned int> out;
	for ( auto* animal : g->cm()->animals() )
		if ( animal->species() != "Cow" && g->packs()->canTake( animal->id() ) ) out << animal->id();
	std::sort( out.begin(), out.end() );
	return out;
}

QList<unsigned int> Caravans::carts() const
{
	// They stand about where they were last used, not always in a stockpile.
	QList<unsigned int> out;
	auto* inv = g->inv();
	Position from;
	for ( auto* gnome : g->gm()->gnomes() )
		if ( from.isZero() && free( *gnome ) ) from = gnome->getPos();
	if ( from.isZero() || !inv->itemCount( "Cart", "any" ) ) return out;
	for ( auto id : inv->getClosestItems( from, true, QString( "Cart" ), QString( "any" ), 100 ) )
		if ( !inv->isHeldBy( id ) && !inv->isUsedBy( id ) && !inv->isInJob( id ) ) out << id;
	std::sort( out.begin(), out.end() );
	return out;
}

int Caravans::freeBeasts() const
{
	return int( beasts().size() );
}

int Caravans::freeCarts() const
{
	return int( carts().size() );
}

int Caravans::pieces( const QList<Load>& load )
{
	int out = 0;
	for ( const auto& one : load ) out += isBeast( one.item ) ? 0 : one.count; // animals walk
	return out;
}

Overworld::Journey Caravans::journey( int town ) const
{
	const auto& world = *g->overworld();
	if ( !world.settled() || town < 0 || town >= world.towns().size() ) return {};
	return world.journeys( world.homeX(), world.homeY() ).at( town );
}

QString Caravans::closed( int town ) const
{
	const auto& world = *g->overworld();
	if ( !world.settled() || town < 0 || town >= world.towns().size() ) return "Choose a town first.";
	const auto& place = world.towns().at( town );
	if ( place.ruined >= 0 ) return place.name + " lies in ruins.";
	const auto& realm = world.realms().at( place.realm );
	if ( realm.foe && !g->diplomacy()->lasting( place.realm ) ) return "The people of " + place.name + " are your enemies.";
	if ( realm.toPlayer <= -60 ) return "They would not let you in at " + place.name + ".";
	return QString();
}

QList<int> Caravans::towns() const
{
	const auto& world = *g->overworld();
	QList<QPair<int, int>> near;
	if ( !world.settled() ) return {};
	const auto ways = world.journeys( world.homeX(), world.homeY() );
	for ( int t = 0; t < world.towns().size(); ++t )
		if ( closed( t ).isEmpty() && ways.at( t ).hours < 1 << 20 ) near.append( { ways.at( t ).hours, t } );
	std::sort( near.begin(), near.end() );
	QList<int> out;
	for ( const auto& one : near ) out << one.second;
	return out;
}

int Caravans::provisions( int town, int people ) const
{
	const int hours = journey( town ).hours;
	return hours >= 1 << 20 ? 0 : people * qMax( 1, ( 2 * hours + 23 ) / 24 );
}

// Free pieces in the stockpiles that can be eaten or drunk, the plainest first.
static QList<unsigned int> larder( Game* g, bool food )
{
	static const auto listed = []( const char* column ) {
		QList<QVariantMap> out;
		for ( const auto& row : DB::selectRows( "Items" ) )
			if ( row.value( column ).toInt() > 0 ) out << row;
		std::stable_sort( out.begin(), out.end(), []( const QVariantMap& a, const QVariantMap& b ) { return a.value( "Value" ).toDouble() < b.value( "Value" ).toDouble(); } );
		return out;
	};
	static const auto meals = listed( "EatValue" ), drinks = listed( "DrinkValue" );
	QList<unsigned int> out;
	for ( const auto& row : food ? meals : drinks )
	{
		const auto item = row.value( "ID" ).toString();
		for ( const auto& material : g->inv()->materials( row.value( "Category" ).toString(), row.value( "ItemGroup" ).toString(), item ) ) out += g->inv()->tradeInventory( item, material );
	}
	return out;
}

int Caravans::stored( bool food ) const
{
	return int( larder( g, food ).size() );
}

int Caravans::eat( bool food, int count )
{
	int eaten = 0;
	for ( auto id : larder( g, food ) )
	{
		if ( eaten >= count ) break;
		g->inv()->pickUpItem( id, 1 );
		g->inv()->destroyObject( id );
		++eaten;
	}
	return eaten;
}

int Caravans::take( const Load& load, int most )
{
	int got           = 0;
	auto* inv         = g->inv();
	const bool graded = hasQuality( load.item );
	for ( auto id : g->trade()->pieces( load.item, load.material ) )
	{
		if ( got >= most ) break;
		if ( graded && inv->quality( id ) != load.quality ) continue;
		inv->pickUpItem( id, 1 );
		inv->destroyObject( id );
		++got;
	}
	return got;
}

// ---------------------------------------------------------------- prices

int Caravans::offer( int town, const QString& item, const QString& material, int quality ) const
{
	const int base    = g->inv()->getTradeValue( item, material, hasQuality( item ) ? quality : 2 );
	const auto good   = Trade::goodOf( item );
	const auto market = g->overworld()->market( town );
	if ( base <= 0 ) return 0;
	return qMax( 1, int( base * ( market.needs.contains( good ) ? Trade::Wanted : market.sells.contains( good ) ? Plenty : 1. ) + .5 ) );
}

int Caravans::asks( const QVariantMap& ware ) const
{
	const auto item = ware.value( "Item" ).toString();
	int price       = ware.value( "Value_" ).toInt();
	if ( ware.value( "Type" ).toString() != "Animal" ) price = qMax( price, int( g->inv()->getTradeValue( item, ware.value( "Material" ).toString(), 2 ) * 5 / 4 ) + 1 );
	return qMax( 1, int( price * Source + .5 ) );
}

int Caravans::purse( int town ) const
{
	return qRound( ( Trade::PurseBase + Trade::PurseYear * qMax( 0, GameState::year - 1 ) ) * g->overworld()->market( town ).purse * TownPurse );
}

// ---------------------------------------------------------------- leaving

QString Caravans::refusal( const Plan& plan ) const
{
	if ( const auto why = closed( plan.town ); !why.isEmpty() ) return why;
	if ( journey( plan.town ).hours >= 1 << 20 ) return "There is no way to that town.";
	if ( g->tactics()->raidAlert() ) return "Nobody leaves while raiders are about.";
	if ( plan.people.isEmpty() ) return "Choose who goes.";
	int stay = 0;
	for ( auto* gnome : g->gm()->gnomes() ) stay += free( *gnome ) && !plan.people.contains( gnome->id() );
	for ( auto id : plan.people )
	{
		const auto* gnome = member( id );
		if ( !gnome || !free( *gnome ) ) return ( gnome ? gnome->name() : QString( "One of them" ) ) + " cannot go now.";
	}
	if ( !stay ) return "Somebody has to stay at home.";
	if ( plan.beasts > freeBeasts() ) return "There are not enough free pack animals.";
	if ( plan.carts > freeCarts() ) return "There are not enough free carts.";
	if ( plan.carts > plan.people.size() + plan.beasts ) return "Every cart needs somebody to pull it.";
	const int room = capacity( int( plan.people.size() ), plan.beasts, plan.carts ), load = pieces( plan.cargo );
	if ( load > room ) return QString( "Too much to carry: %1 pieces, there is room for %2." ).arg( load ).arg( room );
	const int food = provisions( plan.town, int( plan.people.size() ) ), meals = stored( true ), drinks = stored( false );
	if ( meals < food ) return QString( "Not enough food for the way: %1 in your stockpiles, they need %2." ).arg( meals ).arg( food );
	if ( drinks < food ) return QString( "Not enough to drink for the way: %1 in your stockpiles, they need %2." ).arg( drinks ).arg( food );
	return QString();
}

bool Caravans::send( const Plan& plan )
{
	if ( !refusal( plan ).isEmpty() ) return false;
	const auto way = journey( plan.town );
	Caravan caravan;
	Mission mission;
	mission.id            = GameState::createID();
	mission.type          = MissionType::CARAVAN;
	mission.step          = MissionStep::LEAVE_MAP;
	mission.action        = MissionAction::NONE;
	mission.gnomes        = plan.people;
	mission.distance      = way.hours;
	mission.startTick     = GameState::tick;
	mission.nextCheckTick = GameState::tick;
	g->em()->addMission( mission );
	caravan.id         = mission.id;
	caravan.town       = plan.town;
	caravan.via        = way.hub;
	caravan.hours      = way.hours;
	caravan.name       = g->overworld()->towns().at( plan.town ).name;
	caravan.people     = plan.people;
	caravan.wantBeasts = plan.beasts;
	caravan.wantCarts  = plan.carts;
	caravan.cargo      = plan.cargo;
	caravan.wishes     = plan.wishes;
	caravan.against    = plan.against;
	caravan.began      = GameState::tick;
	m_all.append( caravan );
	for ( auto id : plan.people ) g->gm()->setInMission( id, mission.id );
	Global::logger().log( LogType::COLONY, names( caravan ) + ( plan.people.size() == 1 ? " leaves for " : " leave for " ) + caravan.name + ".", 0 );
	return true;
}

QString Caravans::names( const Caravan& caravan ) const
{
	QStringList out;
	for ( auto id : caravan.people )
		if ( const auto* gnome = member( id ) ) out << gnome->name();
	return out.size() > 4 ? QString( "%1 settlers" ).arg( out.size() ) : Trade::inWords( out );
}

void Caravans::dissolve( Caravan& caravan, unsigned int gnomeID )
{
	caravan.people.removeAll( gnomeID );
	auto* gnome = g->gm()->gnome( gnomeID );
	if ( !gnome || gnome->goneOffMap() ) return;
	gnome->setMission( 0 );
	gnome->setOnMission( false );
}

bool Caravans::callBack( unsigned int id )
{
	for ( int i = 0; i < m_all.size(); ++i )
	{
		auto& caravan = m_all[i];
		if ( caravan.id != id || caravan.state != LEAVING ) continue;
		// Those who are over the edge already come in again at once, with nothing taken and nothing sold.
		for ( const auto who : QList<unsigned int>( caravan.people ) )
			if ( const auto* gnome = member( who ); !gnome || !gnome->goneOffMap() ) dissolve( caravan, who );
		caravan.cargo.clear();
		caravan.diary << "Called back.";
		caravan.state = caravan.people.isEmpty() ? ENTERING : WAITING;
		caravan.next  = GameState::tick;
		return true;
	}
	return false;
}

bool Caravans::ready( const Caravan& caravan ) const
{
	if ( freeCarts() < qMin( caravan.wantCarts, int( caravan.people.size() ) + caravan.wantBeasts ) || freeBeasts() < caravan.wantBeasts ) return false;
	for ( const auto& load : caravan.cargo )
	{
		const bool graded = hasQuality( load.item );
		int there         = 0;
		for ( auto id : g->trade()->pieces( load.item, load.material ) ) there += !graded || g->inv()->quality( id ) == load.quality;
		if ( there < load.count ) return false;
	}
	return true;
}

void Caravans::depart( Caravan& caravan )
{
	const int days = provisions( caravan.town, 1 );
	const int food = days * int( caravan.people.size() );
	const int ate = eat( true, food ), drunk = eat( false, food );
	if ( ate < food || drunk < food ) caravan.diary << "They left with less food than they wanted.";
	// Beasts and carts first, they decide how much goes along.
	auto* world = g->w();
	for ( auto id : beasts() )
	{
		if ( caravan.beasts.size() >= caravan.wantBeasts ) break;
		auto* animal         = g->cm()->animal( id );
		const auto pasture   = animal->pastureID();
		if ( auto* from = g->fm()->getPasture( pasture ) ) from->removeAnimal( id );
		animal->setPastureID( 0 );
		QVariantMap kept;
		animal->serialize( kept );
		world->removeCreatureFromPosition( animal->getPos(), id );
		g->cm()->removeCreature( id );
		caravan.beasts << kept;
		caravan.pastures << pasture;
	}
	for ( auto id : carts() )
	{
		if ( caravan.carts.size() >= qMin( caravan.wantCarts, int( caravan.people.size() + caravan.beasts.size() ) ) ) break;
		caravan.carts << QVariant( QVariantList { g->inv()->materialSID( id ), g->inv()->quality( id ) } );
		g->inv()->pickUpItem( id, 1 );
		g->inv()->destroyObject( id );
	}
	int room = capacity( int( caravan.people.size() ), int( caravan.beasts.size() ), int( caravan.carts.size() ) );
	int gone = 0;
	for ( auto& load : caravan.cargo )
	{
		const int wanted = load.count;
		load.count       = take( load, qMin( load.count, room ) );
		room -= load.count;
		gone += wanted - load.count;
	}
	caravan.cargo.removeIf( []( const Load& load ) { return load.count <= 0; } );
	if ( gone ) caravan.diary << QString( "%1 of the pieces you chose were not there any more." ).arg( gone );
	caravan.state   = OUTWARD;
	caravan.left    = GameState::tick;
	caravan.next    = GameState::tick + quint64( caravan.hours ) * Hour;
	const auto risk = danger( caravan.town );
	caravan.trouble = rand() % 1000 < risk * 1000 ? GameState::tick + quint64( rand() % qMax( 1, caravan.hours ) ) * Hour : 0;
	Global::logger().log( LogType::COLONY, "The caravan is on the road to " + caravan.name + QString( " with %1 pieces." ).arg( pieces( caravan.cargo ) ), 0 );
}

// ---------------------------------------------------------------- on the road

double Caravans::danger( int town ) const
{
	const auto& world = *g->overworld();
	const auto way    = journey( town );
	if ( way.hours >= 1 << 20 ) return 0;
	double out       = way.hours / 24. * .008 * world.settings().threat;
	const auto& goal = world.towns().at( town );
	// Monsters near the road, looked for at a few places along it.
	QList<QPair<double, double>> stops { { world.homeX(), world.homeY() } };
	if ( way.hub >= 0 ) stops.append( { world.towns().at( way.hub ).x, world.towns().at( way.hub ).y } );
	stops.append( { goal.x, goal.y } );
	for ( const auto& beast : world.beasts() )
	{
		if ( beast.state ) continue;
		bool near = false;
		for ( int leg = 1; leg < stops.size(); ++leg )
			for ( int i = 0; i <= 8; ++i )
			{
				const double x = stops[leg - 1].first + ( stops[leg].first - stops[leg - 1].first ) * i / 8., y = stops[leg - 1].second + ( stops[leg].second - stops[leg - 1].second ) * i / 8.;
				near |= qAbs( beast.x - x ) <= 2.5 && qAbs( beast.y - y ) <= 2.5;
			}
		if ( near ) out += .04;
	}
	return qMin( .3, out );
}

// Old roads lead past old battlefields.
void Caravans::search( Caravan& caravan )
{
	const auto& world = *g->overworld();
	if ( caravan.town >= world.towns().size() || rand() % 100 >= Legends::Found ) return;
	const auto& goal = world.towns().at( caravan.town );
	for ( int i = 0; i <= 10 && caravan.relic < 0; ++i )
		caravan.relic = g->legends()->lostNear( world.homeX() + ( goal.x - world.homeX() ) * i / 10., world.homeY() + ( goal.y - world.homeY() ) * i / 10., 2.5 );
	if ( caravan.relic >= 0 ) caravan.diary << "On the way home they found " + g->legends()->title( caravan.relic ) + ".";
}

void Caravans::meetTrouble( Caravan& caravan )
{
	caravan.trouble = 0;
	double guard    = 0;
	for ( auto id : caravan.people )
		if ( auto* gnome = member( id ) )
		{
			const bool armed = !gnome->equipment().rightHandHeld.item.isEmpty();
			guard += 1 + qMax( gnome->getSkillLevel( "Melee" ), gnome->getSkillLevel( "Ranged" ) ) / 6. + ( armed ? 1.5 : 0 );
		}
	const double robbers = 2 + qMin( 6., GameState::year * .5 );
	const auto where     = caravan.state == OUTWARD ? QString( "On the way there" ) : QString( "On the way home" );
	if ( rand() % 1000 < guard / ( guard + robbers ) * 1000 )
	{
		caravan.diary << where + " robbers tried their luck and were driven off.";
		Global::logger().log( LogType::COLONY, "The caravan to " + caravan.name + " drove off robbers.", 0 );
		return;
	}
	int lost      = 0;
	auto& load    = caravan.state == OUTWARD ? caravan.cargo : caravan.bought;
	const int bad = 25 + rand() % 26;
	for ( auto& one : load )
	{
		const int gone = isBeast( one.item ) ? 0 : ( one.count * bad + 99 ) / 100;
		one.count -= gone;
		lost += gone;
	}
	load.removeIf( []( const Load& one ) { return one.count <= 0; } );
	// Bruises, no more. Nobody dies where the player cannot help.
	if ( auto* hurt = member( caravan.people.at( rand() % caravan.people.size() ) ); hurt && hurt->worstPart() > .5f ) hurt->attack( DT_BLUNT, AH_LOW, 1000, 8 + rand() % 8, hurt->getPos(), 0 );
	caravan.diary << where + ( lost ? QString( " robbers took %1 pieces." ).arg( lost ) : QString( " robbers stopped them and found nothing." ) );
	Global::logger().log( LogType::COLONY, "Robbers fell upon the caravan to " + caravan.name + "." + ( lost ? QString( " %1 pieces are lost." ).arg( lost ) : QString() ), 0 );
}

void Caravans::trade( Caravan& caravan )
{
	auto& world = *g->overworld();
	if ( const auto why = closed( caravan.town ); !why.isEmpty() )
	{
		caravan.diary << why + " They turned back with everything.";
		return;
	}
	auto* books       = g->trade();
	const auto market = world.market( caravan.town );
	int money         = purse( caravan.town );
	// What they need most first, then what is worth most.
	for ( auto& load : caravan.cargo ) load.each = offer( caravan.town, load.item, load.material, load.quality );
	std::stable_sort( caravan.cargo.begin(), caravan.cargo.end(), [&]( const Load& a, const Load& b ) {
		const bool x = market.needs.contains( Trade::goodOf( a.item ) ), y = market.needs.contains( Trade::goodOf( b.item ) );
		return x != y ? x : a.each > b.each;
	} );
	int sold = 0;
	for ( auto& load : caravan.cargo )
	{
		if ( load.each <= 0 ) continue;
		const int amount = qMin( load.count, money / load.each );
		load.count -= amount;
		money -= amount * load.each;
		caravan.earned += amount * load.each;
		sold += amount;
	}
	caravan.cargo.removeIf( []( const Load& load ) { return load.count <= 0; } );
	books->book( caravan.earned );
	if ( sold ) caravan.diary << QString( "Sold %1 pieces for %2." ).arg( sold ).arg( caravan.earned );
	if ( const int left = pieces( caravan.cargo ) ) caravan.diary << QString( "%1 pieces were not sold, the town had no money left." ).arg( left );

	int room = capacity( int( caravan.people.size() ), int( caravan.beasts.size() ), int( caravan.carts.size() ) ) - pieces( caravan.cargo );
	QStringList missed;
	for ( const auto& wish : caravan.wishes )
	{
		const bool beast = isBeast( wish.item );
		QVariantMap ware;
		for ( const auto& good : market.sells )
			for ( const auto& row : Trade::shelf( good ) )
				if ( row.value( "Item" ).toString() == wish.item && ( beast ? row.value( "Gender" ) : row.value( "Material" ) ).toString() == wish.material ) ware = row;
		const int price = ware.isEmpty() ? 0 : asks( ware );
		const int there = ware.isEmpty() ? 0 : qMax( 1, qRound( ware.value( "Max_" ).toInt() * market.volume * ( 60 + rand() % 61 ) / 100. ) );
		int amount      = price ? qMin( wish.count, qMin( there, books->credit() / price ) ) : 0;
		if ( !beast ) amount = qMin( amount, room );
		if ( amount < wish.count ) missed << Trade::label( wish.item, wish.material );
		if ( amount <= 0 ) continue;
		if ( !beast ) room -= amount;
		books->book( -amount * price );
		caravan.spent += amount * price;
		caravan.bought.append( { wish.item, wish.material, hasQuality( wish.item ) ? 2 : 0, amount, price } );
	}
	if ( caravan.spent ) caravan.diary << QString( "Bought %1 for %2." ).arg( [&] { QStringList all; for ( const auto& one : caravan.bought ) all << QString::number( one.count ) + " " + Trade::label( one.item, one.material ); return Trade::inWords( all ); }() ).arg( caravan.spent );
	if ( !missed.isEmpty() ) caravan.diary << "Not as much as you wanted: " + Trade::inWords( missed ) + ".";

	// Whoever comes in person is remembered.
	const int realm = world.towns().at( caravan.town ).realm;
	const int liked = 2 + qMin( 8, ( caravan.earned + caravan.spent ) / 400 );
	world.realms()[realm].toPlayer = qMin( 100, world.realms()[realm].toPlayer + liked );
	for ( auto& kingdom : g->nm()->kingdoms() )
		if ( kingdom.realm == realm )
		{
			kingdom.attitude   = qMin( 100.f, kingdom.attitude + liked );
			kingdom.discovered = true;
		}
	Global::logger().log( LogType::COLONY, "The caravan traded in " + caravan.name + ". " + caravan.diary.join( " " ), 0 );
}

// They fight at the side of a friend. It costs blood, but nobody is lost where the player cannot help.
void Caravans::fight( Caravan& caravan )
{
	auto& world = *g->overworld();
	if ( const auto why = closed( caravan.town ); !why.isEmpty() || caravan.against >= world.realms().size() )
	{
		caravan.diary << why + " They turned back.";
		return;
	}
	const int realm = world.towns().at( caravan.town ).realm;
	const auto foe  = world.realms().at( caravan.against ).name;
	if ( !g->diplomacy()->fighting( realm, caravan.against ) )
	{
		caravan.diary << "The fighting was over when they came, but they were welcome.";
		g->diplomacy()->like( realm, 8 );
		return;
	}
	double guard = 0;
	for ( auto id : caravan.people )
		if ( auto* gnome = member( id ) )
			guard += 1 + qMax( gnome->getSkillLevel( "Melee" ), gnome->getSkillLevel( "Ranged" ) ) / 6. + ( gnome->equipment().rightHandHeld.item.isEmpty() ? 0 : 1.5 ) + ( gnome->equipment().chest.itemID ? 1 : 0 );
	const double others = 3 + qMin( 7., GameState::year * .6 );
	const bool won      = rand() % 1000 < guard / ( guard + others ) * 1000;
	for ( auto id : caravan.people )
		if ( auto* gnome = member( id ) )
		{
			gnome->practice( "Melee", won ? 60 : 40 );
			if ( rand() % 100 < ( won ? 35 : 70 ) && gnome->worstPart() > .5f ) gnome->attack( DT_BLUNT, AH_LOW, 1000, 8 + rand() % 8, gnome->getPos(), 0 );
		}
	g->diplomacy()->helped( realm, caravan.against, won ? 25 : 12, won ? 2 : 0 );
	if ( won )
	{
		caravan.earned = 80 * int( caravan.people.size() ) + 40 * GameState::year;
		g->trade()->book( caravan.earned );
		int room         = capacity( int( caravan.people.size() ), int( caravan.beasts.size() ), int( caravan.carts.size() ) );
		const auto goods = world.host( caravan.against ).loot + QStringList { "weapons", "armor" };
		for ( int i = 0; i < int( caravan.people.size() ) && room > 0; ++i )
		{
			const auto rows = Trade::shelf( goods.at( rand() % goods.size() ) );
			if ( rows.isEmpty() ) continue;
			const auto row = rows.at( rand() % rows.size() );
			if ( row.value( "Type" ).toString() == "Animal" ) continue;
			caravan.bought.append( { row.value( "Item" ).toString(), row.value( "Material" ).toString(), hasQuality( row.value( "Item" ).toString() ) ? 2 : 0, 1, 0 } );
			--room;
		}
	}
	const auto who = names( caravan );
	caravan.diary << ( won ? QString( "They beat %1 in battle and were given %2." ).arg( foe ).arg( caravan.earned ) : QString( "The battle against %1 was lost, but nobody will forget that they came." ).arg( foe ) );
	world.note( Overworld::Battle, 2, QString( "%1 of %2 fought for %3 against %4 and %5." ).arg( who, world.homeName(), world.realms().at( realm ).name, foe, won ? "won" : "lost" ) );
	Global::logger().log( LogType::COLONY, caravan.diary.last(), 0 );
}

// ---------------------------------------------------------------- coming home

bool Caravans::comeHome( Caravan& caravan )
{
	Position home;
	if ( auto* stall = g->trade()->stall() ) home = stall->pos();
	for ( auto* gnome : g->gm()->gnomes() )
		if ( home.isZero() && free( *gnome ) ) home = gnome->getPos();
	auto* mission = g->em()->getMission( caravan.id );
	if ( !mission ) return true; // the engine puts them back by itself
	bool found = home.isZero();
	for ( int i = 0; i < 60 && !found; ++i )
	{
		const auto at = Global::util->reachableBorderPos( home, found );
		if ( found ) mission->leavePos = at;
	}
	return found;
}

void Caravans::unload( const QList<Load>& load, Position at )
{
	for ( const auto& one : load )
		for ( int i = 0; i < one.count; ++i )
		{
			if ( isBeast( one.item ) )
			{
				g->cm()->addCreature( CreatureType::ANIMAL, one.item, at, one.material == "Male" ? Gender::MALE : Gender::FEMALE, true, true );
				continue;
			}
			const auto id = g->inv()->createItem( at, one.item, one.material );
			if ( id && hasQuality( one.item ) ) g->inv()->setQuality( id, one.quality );
		}
}

bool Caravans::released( unsigned int mission ) const
{
	for ( const auto& caravan : m_all )
		if ( caravan.id == mission ) return caravan.state == ENTERING;
	return true; // nobody waits for ever
}

void Caravans::hurry( quint64 ticks )
{
	for ( auto& caravan : m_all )
		if ( caravan.state == OUTWARD || caravan.state == HOMEWARD )
		{
			const auto left = caravan.next > GameState::tick ? caravan.next - GameState::tick : 0;
			caravan.next -= qMin( left, ticks );
			if ( caravan.trouble ) caravan.trouble = qMin( caravan.trouble, caravan.next );
		}
}

void Caravans::onTick( quint64 tick )
{
	if ( m_all.isEmpty() || tick % 50 ) return;
	for ( int i = int( m_all.size() ) - 1; i >= 0; --i )
	{
		auto& caravan = m_all[i];
		// Somebody who died or was lost on the way out is not waited for.
		caravan.people.removeIf( [&]( unsigned int id ) { return !member( id ); } );
		if ( caravan.trouble && tick >= caravan.trouble && ( caravan.state == OUTWARD || caravan.state == HOMEWARD ) && !caravan.people.isEmpty() ) meetTrouble( caravan );
		switch ( caravan.state )
		{
			case LEAVING:
			{
				const bool late = tick >= caravan.began + quint64( Leaves ) * Hour;
				int here        = 0;
				for ( auto id : caravan.people ) here += !member( id )->goneOffMap();
				if ( here && !late ) break;
				for ( const auto id : QList<unsigned int>( caravan.people ) )
					if ( !member( id )->goneOffMap() )
					{
						caravan.diary << member( id )->name() + " did not get off the map and stayed.";
						dissolve( caravan, id );
					}
				if ( caravan.people.isEmpty() ) caravan.state = ENTERING;
				else
				{
					// Somebody at home may just be tidying up what should go along. An hour is enough for that.
					if ( !caravan.next ) caravan.next = tick + Hour;
					if ( tick < caravan.next && !ready( caravan ) ) break;
					depart( caravan );
				}
				break;
			}
			case OUTWARD:
				if ( tick < caravan.next ) break;
				if ( caravan.against >= 0 ) fight( caravan );
				else
				{
					trade( caravan );
					search( caravan );
				}
				caravan.state   = HOMEWARD;
				caravan.next    = tick + quint64( caravan.hours ) * Hour;
				caravan.trouble = closed( caravan.town ).isEmpty() && rand() % 1000 < danger( caravan.town ) * 1000 ? tick + quint64( rand() % qMax( 1, caravan.hours ) ) * Hour : 0;
				break;
			case HOMEWARD:
				if ( tick >= caravan.next ) caravan.state = WAITING;
				break;
			case WAITING:
				if ( g->tactics()->raidAlert() || !comeHome( caravan ) ) break;
				caravan.state = ENTERING;
				break;
			case ENTERING:
			{
				Position at;
				bool all = true;
				for ( auto id : caravan.people )
				{
					all &= !member( id )->isOnMission();
					at = member( id )->getPos();
				}
				if ( !all ) break;
				for ( auto id : caravan.people )
					for ( const char* need : { "Hunger", "Thirst", "Sleep" } )
						if ( member( id )->need( need ) < 50 ) member( id )->addNeed( need, 50 );
				// Unloaded where the goods belong: at the stall, else at a stockpile, else where they came in.
				Position store;
				if ( auto* stall = g->trade()->stall() ) store = stall->outputPos();
				if ( store.isZero() )
					for ( auto id : g->spm()->allStockpilesOrdered() )
						if ( auto* pile = g->spm()->getStockpile( id ); pile && store.isZero() && !pile->getFields().isEmpty() ) store = pile->getFields().first()->pos;
				if ( store.isZero() ) store = at;
				if ( !store.isZero() )
				{
					unload( caravan.cargo, store );
					unload( caravan.bought, store );
					if ( caravan.relic >= 0 && caravan.relic < g->overworld()->artifacts().size() ) g->legends()->win( caravan.relic, store, "The caravan found it on the way back from " + caravan.name + "." );
					for ( const auto& cart : caravan.carts )
					{
						const auto v  = cart.toList();
						const auto id = g->inv()->createItem( store, "Cart", v.value( 0 ).toString() );
						if ( id ) g->inv()->setQuality( id, v.value( 1 ).toInt() );
					}
				}
				for ( int b = 0; b < caravan.beasts.size(); ++b )
				{
					auto kept = caravan.beasts[b].toMap();
					if ( !at.isZero() ) kept["Position"] = at.toString();
					const auto id = g->cm()->addCreature( CreatureType::ANIMAL, kept );
					if ( auto* pasture = g->fm()->getPasture( caravan.pastures.value( b ) ) ) pasture->addAnimal( id );
				}
				if ( caravan.left )
				{
					const auto text = QString( "%1 back from %2. " ).arg( names( caravan ) + ( caravan.people.size() == 1 ? " is" : " are" ), caravan.name ) + caravan.diary.join( " " );
					Global::logger().log( LogType::COLONY, text, 0 );
					m_reports.prepend( text );
					while ( m_reports.size() > 6 ) m_reports.removeLast();
				}
				g->em()->finishMission( caravan.id );
				m_all.removeAt( i );
				break;
			}
		}
	}
}

double Caravans::progress( const Caravan& caravan ) const
{
	const double way  = qMax( 1, caravan.hours ) * double( Hour );
	const double left = caravan.next > GameState::tick ? double( caravan.next - GameState::tick ) : 0;
	if ( caravan.state == OUTWARD ) return qBound( 0., 1 - left / way, 1. );
	if ( caravan.state == HOMEWARD ) return qBound( 0., left / way, 1. );
	return 0;
}

QList<QPair<double, double>> Caravans::places() const
{
	const auto& world = *g->overworld();
	QList<QPair<double, double>> out;
	for ( const auto& caravan : m_all )
	{
		if ( ( caravan.state != OUTWARD && caravan.state != HOMEWARD ) || caravan.town >= world.towns().size() ) continue;
		QList<QPair<double, double>> stops { { world.homeX(), world.homeY() } };
		if ( caravan.via >= 0 && caravan.via < world.towns().size() ) stops.append( { world.towns().at( caravan.via ).x, world.towns().at( caravan.via ).y } );
		stops.append( { world.towns().at( caravan.town ).x, world.towns().at( caravan.town ).y } );
		double all = 0;
		const auto far = [&]( int i ) { return std::hypot( stops[i].first - stops[i - 1].first, stops[i].second - stops[i - 1].second ); };
		for ( int i = 1; i < stops.size(); ++i ) all += far( i );
		double at = progress( caravan ) * all;
		for ( int i = 1; i < stops.size(); ++i )
		{
			const double leg = far( i );
			if ( at > leg && i + 1 < stops.size() ) { at -= leg; continue; }
			const double part = leg > 0 ? qMin( 1., at / leg ) : 0;
			out.append( { stops[i - 1].first + ( stops[i].first - stops[i - 1].first ) * part, stops[i - 1].second + ( stops[i].second - stops[i - 1].second ) * part } );
			break;
		}
	}
	return out;
}

// ---------------------------------------------------------------- saving

QVariantMap Caravans::serialize() const
{
	QVariantList all;
	for ( const auto& c : m_all )
	{
		QVariantList people, pastures;
		for ( auto id : c.people ) people << id;
		for ( auto id : c.pastures ) pastures << id;
		all << QVariantMap { { "ID", c.id }, { "State", int( c.state ) }, { "Town", c.town }, { "Via", c.via }, { "Hours", c.hours }, { "Name", c.name }, { "People", people }, { "WantBeasts", c.wantBeasts }, { "WantCarts", c.wantCarts },
							 { "Beasts", c.beasts }, { "Pastures", pastures }, { "Carts", c.carts }, { "Cargo", saved( c.cargo ) }, { "Wishes", saved( c.wishes ) }, { "Bought", saved( c.bought ) },
							 { "Began", c.began }, { "Left", c.left }, { "Next", c.next }, { "Trouble", c.trouble }, { "Earned", c.earned }, { "Spent", c.spent }, { "Diary", c.diary }, { "Relic", c.relic }, { "Against", c.against } };
	}
	return { { "All", all }, { "Reports", m_reports } };
}

void Caravans::load( const QVariantMap& in )
{
	m_all.clear();
	m_reports = in.value( "Reports" ).toStringList();
	for ( const auto& one : in.value( "All" ).toList() )
	{
		const auto v = one.toMap();
		Caravan c;
		c.id    = v.value( "ID" ).toUInt();
		c.state = State( qBound( 0, v.value( "State" ).toInt(), int( ENTERING ) ) );
		c.town  = v.value( "Town", -1 ).toInt();
		c.via   = v.value( "Via", -1 ).toInt();
		c.hours = v.value( "Hours" ).toInt();
		c.name  = v.value( "Name" ).toString();
		for ( const auto& id : v.value( "People" ).toList() ) c.people << id.toUInt();
		for ( const auto& id : v.value( "Pastures" ).toList() ) c.pastures << id.toUInt();
		c.wantBeasts = v.value( "WantBeasts" ).toInt();
		c.wantCarts  = v.value( "WantCarts" ).toInt();
		c.beasts     = v.value( "Beasts" ).toList();
		c.carts      = v.value( "Carts" ).toList();
		c.cargo      = loaded( v.value( "Cargo" ) );
		c.wishes     = loaded( v.value( "Wishes" ) );
		c.bought     = loaded( v.value( "Bought" ) );
		c.began      = v.value( "Began" ).value<quint64>();
		c.left       = v.value( "Left" ).value<quint64>();
		c.next       = v.value( "Next" ).value<quint64>();
		c.trouble    = v.value( "Trouble" ).value<quint64>();
		c.earned     = v.value( "Earned" ).toInt();
		c.spent      = v.value( "Spent" ).toInt();
		c.diary      = v.value( "Diary" ).toStringList();
		c.relic      = v.value( "Relic", -1 ).toInt();
		c.against    = v.value( "Against", -1 ).toInt();
		m_all.append( c );
	}
}
