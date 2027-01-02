/** @file families.cpp */
#include "families.h"

#include "../base/gamestate.h"
#include "diplomacy.h"
#include "chronicle.h"
#include "../base/global.h"
#include "../base/logger.h"
#include "../base/pathfinder.h"
#include "../base/util.h"
#include "farm.h"
#include "farmingmanager.h"
#include "festivals.h"
#include "game.h"
#include "gnome.h"
#include "gnomefactory.h"
#include "gnomemanager.h"
#include "inventory.h"
#include "militarymanager.h"
#include "room.h"
#include "roommanager.h"
#include "squadtactics.h"
#include "world.h"

#include <algorithm>
#include <cmath>

static double ticksPerYear()
{
	return Ages::TicksPerDay * Ages::DaysPerYear / Ages::PerYear;
}

// ---------------------------------------------------------------- what is known of somebody

QVariantMap Person::serialize() const
{
	return { { "ID", id }, { "Name", name }, { "Family", family }, { "Maiden", maiden }, { "Male", male }, { "Born", born }, { "Came", came }, { "Native", native }, { "Mother", mother }, { "Father", father }, { "Partner", partner }, { "Died", died }, { "Cause", cause }, { "Span", span }, { "Craft", craft }, { "Due", due }, { "LastChild", lastChild }, { "Expecting", expecting }, { "Care", care }, { "Neglected", neglected }, { "Crib", crib.toString() }, { "Lessons", lessons }, { "Path", path }, { "Master", master }, { "Stage", stage }, { "Story", story } };
}

Person Person::from( const QVariantMap& in )
{
	Person out;
	out.id        = in.value( "ID" ).toUInt();
	out.name      = in.value( "Name" ).toString();
	out.family    = in.value( "Family" ).toString();
	out.maiden    = in.value( "Maiden" ).toString();
	out.male      = in.value( "Male" ).toBool();
	out.born      = in.value( "Born" ).toLongLong();
	out.came      = in.value( "Came" ).toULongLong();
	out.native    = in.value( "Native" ).toBool();
	out.mother    = in.value( "Mother" ).toUInt();
	out.father    = in.value( "Father" ).toUInt();
	out.partner   = in.value( "Partner" ).toUInt();
	out.died      = in.value( "Died" ).toULongLong();
	out.cause     = in.value( "Cause" ).toString();
	out.span      = in.value( "Span", double( Ages::Life ) ).toDouble();
	out.craft     = in.value( "Craft" ).toString();
	out.due       = in.value( "Due" ).toULongLong();
	out.lastChild = in.value( "LastChild" ).toULongLong();
	out.expecting = in.value( "Expecting" ).toUInt();
	out.care      = in.value( "Care", 100 ).toFloat();
	out.neglected = in.value( "Neglected" ).toInt();
	if ( const auto crib = in.value( "Crib" ).toString(); !crib.isEmpty() ) out.crib = Position( crib );
	out.lessons   = in.value( "Lessons" ).toDouble();
	out.path      = in.value( "Path" ).toInt();
	out.master    = in.value( "Master" ).toUInt();
	out.stage     = in.value( "Stage", int( Families::Adult ) ).toInt();
	out.story     = in.value( "Story" ).toStringList();
	return out;
}

Person* Families::known( unsigned int id )
{
	const auto it = m_people.find( id );
	return it == m_people.end() ? nullptr : &*it;
}

const Person* Families::person( unsigned int id ) const
{
	const auto it = m_people.constFind( id );
	return it == m_people.cend() ? nullptr : &*it;
}

double Families::age( const Person& person ) const
{
	return double( qint64( person.died ? person.died : GameState::tick ) - person.born ) / ticksPerYear();
}

double Families::age( unsigned int id ) const
{
	const auto* one = person( id );
	return one ? age( *one ) : Ages::Adult;
}

Families::Stage Families::stage( unsigned int id ) const
{
	const auto* one = person( id );
	if ( !one ) return Adult;
	const double years = age( *one );
	return years < Ages::Child ? Baby : years < Ages::Youth ? Child : years < Ages::Adult ? Youth : years < Ages::Elder ? Adult : Elder;
}

QString Families::stageName( Stage stage )
{
	static const char* names[] = { "baby", "child", "youth", "grown up", "elder" };
	return names[stage];
}

double Families::size( unsigned int id ) const
{
	static const double sizes[] = { .5, .68, .84, 1, 1 };
	return sizes[stage( id )];
}

QString Families::fullName( unsigned int id ) const
{
	const auto* one = person( id );
	return !one ? QString() : one->family.isEmpty() ? one->name : one->name + " " + one->family;
}

QString Families::lineage( unsigned int id ) const
{
	const auto* one = person( id );
	if ( !one ) return QString();
	const auto* mother = person( one->mother );
	const auto* father = person( one->father );
	if ( !mother && !father ) return QString();
	const QString word = one->male ? "son of " : "daughter of ";
	if ( !mother || !father ) return word + fullName( mother ? one->mother : one->father );
	return word + ( mother->family == father->family ? mother->name + " and " + fullName( one->father ) : fullName( one->mother ) + " and " + fullName( one->father ) );
}

QList<unsigned int> Families::childrenOf( unsigned int id ) const
{
	QList<unsigned int> out;
	if ( id )
		for ( const auto& one : m_people )
			if ( one.mother == id || one.father == id ) out << one.id;
	std::stable_sort( out.begin(), out.end(), [this]( unsigned int a, unsigned int b ) { return person( a )->born < person( b )->born; } );
	return out;
}

QString Families::craftName( const QString& skill )
{
	QString out;
	for ( const auto c : skill )
	{
		if ( c.isUpper() && !out.isEmpty() ) out += ' ';
		out += c.toLower();
	}
	return out;
}

int Families::generations( unsigned int id, const QString& craft ) const
{
	const auto* one = person( id );
	if ( !one || craft.isEmpty() || one->craft != craft ) return 0;
	return 1 + qMax( generations( one->mother, craft ), generations( one->father, craft ) );
}

QString Families::title( unsigned int id ) const
{
	const auto* one = person( id );
	if ( !one || one->family.isEmpty() || generations( id, one->craft ) < 3 ) return QString();
	return QString( "the %1 family, masters of %2" ).arg( one->family, craftName( one->craft ) );
}

bool Families::related( unsigned int a, unsigned int b ) const
{
	// Common parents or grandparents, or one is an ancestor of the other.
	const auto line = [this]( unsigned int id ) {
		QSet<unsigned int> out { id };
		QList<unsigned int> now { id };
		for ( int depth = 0; depth < 2; ++depth )
		{
			QList<unsigned int> next;
			for ( auto one : now )
				if ( const auto* who = person( one ) )
					for ( auto parent : { who->mother, who->father } )
						if ( parent ) { out.insert( parent ); next << parent; }
			now = next;
		}
		return out;
	};
	return line( a ).intersects( line( b ) );
}

// ---------------------------------------------------------------- telling

QString Families::date()
{
	return QString( "Year %1, %2 %3" ).arg( GameState::year ).arg( GameState::seasonString ).arg( GameState::day );
}

void Families::say( const QString& text )
{
	Global::logger().log( LogType::COLONY, text, 0 );
	m_news << text;
}

QString Families::takeNews()
{
	return m_news.isEmpty() ? QString() : m_news.takeFirst();
}

void Families::remember( unsigned int id, const QString& text )
{
	auto* one = known( id );
	if ( !one ) return;
	one->story << date() + ": " + text;
	// How it began is never forgotten.
	while ( one->story.size() > StoryLines ) one->story.removeAt( 1 );
}

// The same day gives the same answer, and nobody else's dice are touched.
int Families::roll( unsigned int a, unsigned int b, int sides ) const
{
	quint64 x = GameState::tick * 0x9E3779B97F4A7C15ull + a * 0xBF58476D1CE4E5B9ull + b * 0x94D049BB133111EBull;
	x = ( x ^ ( x >> 30 ) ) * 0xBF58476D1CE4E5B9ull;
	x = ( x ^ ( x >> 27 ) ) * 0x94D049BB133111EBull;
	x ^= x >> 31;
	return int( x % quint64( sides ) );
}

QString Families::freshName() const
{
	static const QStringList names = QString( "Smith Copperkettle Brewer Mossback Thimble Underhill Oakbarrel Flint Cobble Pennywhistle Ashford Tinker Greenbottle Stonewell Applewood Hearthside "
		"Quickhammer Barleymow Candlewick Deepdelve Fernsby Goldleaf Honeycomb Ironpot Juniper Kettlewell Lanternlight Millstone Nettlebed Orchard Pebble Quillfeather Ravenshaw Saltmarsh "
		"Tallow Umberfoot Vinegar Willowby Yarrow Bramble Cartwright Dustybeard Embers Foxglove Gearling Hazelnut Inkwell Jollyboots Larder Merrymeadow Nimblefinger Oxbow Pickering "
		"Roundtable Shortstack Turnip Warmstone Woolsey Bellweather Clayborn Drumble Fiddlewood Gravel Hillock Mudd Rushlight Sorrel Thatcher Wagstaff Wren" ).split( ' ' );
	QSet<QString> taken;
	for ( const auto& one : m_people ) taken << one.family << one.maiden;
	const int start = roll( m_people.size(), 7, names.size() );
	for ( int i = 0; i < names.size(); ++i )
		if ( const auto& name = names.at( ( start + i ) % names.size() ); !taken.contains( name ) ) return name;
	return names.at( start );
}

void Families::enroll( Gnome& gnome )
{
	Person one;
	one.id     = gnome.id();
	one.name   = gnome.name();
	one.male   = gnome.gender() == Gender::MALE;
	one.came   = GameState::tick;
	one.family = freshName();
	one.born   = qint64( GameState::tick ) - qint64( ( 18 + roll( one.id, 1, 420 ) / 10. ) * ticksPerYear() );
	one.span   = Ages::Life - Ages::LifeSpread + roll( one.id, 2, 2 * Ages::LifeSpread * 10 ) / 10.;
	one.stage  = Adult;
	one.story << date() + ": came to the colony.";
	m_people.insert( one.id, one );
}

// ---------------------------------------------------------------- weddings and births

void Families::wed( unsigned int a, unsigned int b )
{
	auto *one = known( a ), *two = known( b );
	if ( !one || !two || a == b ) return;
	one->partner = b;
	two->partner = a;
	m_wed        = GameState::tick;
	// The name with more bearers goes on, then the older one.
	const auto bearers = [this]( const QString& family ) { return std::count_if( m_people.begin(), m_people.end(), [&]( const Person& p ) { return p.alive() && p.family == family; } ); };
	const auto first = bearers( one->family ), second = bearers( two->family );
	const bool keep  = first != second ? first > second : one->born <= two->born;
	auto* changes    = keep ? two : one;
	if ( changes->family != ( keep ? one : two )->family )
	{
		if ( changes->maiden.isEmpty() ) changes->maiden = changes->family;
		changes->family = ( keep ? one : two )->family;
	}
	say( QString( "%1 and %2 are married. They are the %3 family now." ).arg( one->name, two->name, one->family ) );
	remember( a, "married " + two->name + "." );
	remember( b, "married " + one->name + "." );
	g->chronicle()->tell( "wed", 3, one->name + " and " + two->name + " were married." );
	for ( auto id : { a, b } )
		if ( auto* gnome = g->gm()->gnome( id ) ) gnome->feel( "wed" );
	g->festivals()->suggest( "wedding" );
}

void Families::expect( unsigned int mother, quint64 due )
{
	auto* one = known( mother );
	if ( !one || !one->partner ) return;
	one->due       = due;
	one->expecting = one->partner;
	say( QString( "%1 and %2 are expecting a child." ).arg( one->name, person( one->partner )->name ) );
}

Gnome* Families::birth( unsigned int motherID )
{
	auto* mother = known( motherID );
	auto* gnome  = g->gm()->gnome( motherID );
	if ( !mother || !gnome ) return nullptr;
	const auto father = mother->expecting;
	mother->due       = 0;
	mother->expecting = 0;
	mother->lastChild = GameState::tick;
	auto* baby = g->gm()->addChild( gnome->getPos() );
	if ( !baby ) return nullptr;
	// It takes after both of them, with a little of its own.
	auto* dad = g->gm()->gnome( father );
	for ( const QString id : { "Str", "Dex", "Con", "Int", "Wis", "Cha" } )
	{
		const int sum = gnome->attribute( id ) + ( dad ? dad : gnome )->attribute( id );
		baby->addAttribute( id, qBound( 1, ( sum + roll( baby->id(), qHash( id, 1 ), 2 ) ) / 2 + roll( baby->id(), qHash( id, 2 ), 3 ) - 1, 10 ) );
	}
	Person one;
	one.id     = baby->id();
	one.name   = baby->name();
	one.family = mother->family;
	one.male   = baby->gender() == Gender::MALE;
	one.born   = qint64( GameState::tick );
	one.came   = GameState::tick;
	one.native = true;
	one.mother = motherID;
	one.father = father;
	one.span   = Ages::Life - Ages::LifeSpread + roll( one.id, 2, 2 * Ages::LifeSpread * 10 ) / 10.;
	one.stage  = Baby;
	const auto motherName = mother->name;
	m_people.insert( one.id, one );
	remember( one.id, "born, " + lineage( one.id ) + "." );
	g->chronicle()->tell( "born", 3, fullName( one.id ) + " was born, " + lineage( one.id ) + "." );
	baby->updateSprite();
	say( QString( "%1 was born, %2." ).arg( fullName( one.id ), lineage( one.id ) ) );
	const QString word = one.male ? "a son" : "a daughter";
	for ( auto id : { motherID, father } )
	{
		remember( id, QString( "had %1, %2." ).arg( word, one.name ) );
		if ( auto* parent = g->gm()->gnome( id ) ) parent->feel( "born" );
	}
	return baby;
}

void Families::setAge( unsigned int id, double years )
{
	if ( auto* one = known( id ) ) one->born = qint64( GameState::tick ) - qint64( std::ceil( years * ticksPerYear() ) );
}

void Families::court()
{
	QList<Person*> single;
	for ( auto* gnome : g->gm()->gnomes() )
		if ( auto* one = known( gnome->id() ); one && !gnome->isDead() && !gnome->isOnMission() && !one->partner && age( *one ) >= Ages::Marries && age( *one ) < Ages::Elder ) single << one;
	// One wedding at a time leaves something to look forward to.
	if ( !m_wed || GameState::tick > m_wed + 4ull * Global::util->ticksPerDay )
		for ( auto* one : single )
		{
			if ( roll( one->id, 11, 100 ) >= Courting ) continue;
			Person* best = nullptr;
			for ( auto* other : single )
				if ( other->male != one->male && std::abs( age( *other ) - age( *one ) ) <= 25 && !related( one->id, other->id ) && ( !best || std::abs( age( *other ) - age( *one ) ) < std::abs( age( *best ) - age( *one ) ) ) ) best = other;
			if ( !best ) continue;
			wed( one->id, best->id );
			break;
		}
	if ( !children || g->festivals()->raid() ) return;
	if ( !room() ) return;
	for ( auto* gnome : g->gm()->gnomes() )
	{
		auto* one = known( gnome->id() );
		if ( !one || one->male || one->due || !one->partner || gnome->isDead() || gnome->isOnMission() || age( *one ) >= Ages::LastChild ) continue;
		auto* partner = g->gm()->gnome( one->partner );
		if ( !partner || partner->isDead() || partner->isOnMission() || gnome->need( "Happiness" ) < 40 ) continue;
		if ( one->lastChild && GameState::tick < one->lastChild + quint64( Ages::Between * ticksPerYear() ) ) continue;
		if ( childrenOf( one->id ).size() >= MostChildren || roll( one->id, 12, 100 ) >= Conceiving ) continue;
		expect( one->id, GameState::tick + quint64( Ages::Pregnancy * ticksPerYear() ) );
	}
}

// ---------------------------------------------------------------- growing up and growing old

void Families::grow( Person& one, Gnome& gnome )
{
	const int now = stage( one.id );
	if ( now == one.stage ) return;
	const int before = one.stage;
	one.stage        = now;
	gnome.updateSprite();
	if ( before < Child && now >= Child )
	{
		one.crib = Position();
		gnome.addNeed( "Hunger", 80 );
		gnome.addNeed( "Thirst", 80 );
		gnome.addNeed( "Sleep", 80 );
		remember( one.id, "took the first steps." );
	}
	// What the lessons were good for. A whole time at school with a good teacher makes the most of it.
	const auto graduate = [&]( double hours, int most, const QString& from ) {
		const int points = int( std::lround( qMin( 1., one.lessons / hours ) * most ) );
		const QStringList all { "Str", "Dex", "Con", "Int", "Wis", "Cha" };
		const int start = roll( one.id, 21, all.size() );
		for ( int i = 0; i < points; ++i ) gnome.addAttribute( all.at( ( start + i ) % all.size() ), gnome.attribute( all.at( ( start + i ) % all.size() ) ) + 1 );
		if ( points ) remember( one.id, QString( "did well at %1." ).arg( from ) );
		one.lessons = 0;
	};
	if ( before < Youth && now >= Youth ) graduate( 360, 4, "the preschool" );
	if ( before < Adult && now >= Adult )
	{
		graduate( 240, 2, "school" );
		one.path   = Parents;
		one.master = 0;
		m_duties.remove( one.id );
		say( QString( "%1 is grown up and joins the work." ).arg( fullName( one.id ) ) );
		remember( one.id, "came of age." );
	}
	if ( before < Elder && now == Elder ) remember( one.id, "became an elder of the colony." );
}

void Families::day()
{
	const auto gnomes = g->gm()->gnomes();
	for ( auto* gnome : gnomes )
	{
		auto* one = known( gnome->id() );
		if ( !one || gnome->isDead() ) continue;
		grow( *one, *gnome );
		if ( one->stage >= Youth )
		{
			// What he is best at is his craft. Carrying things is none.
			static const QSet<QString> none { "Hauling", "Unarmed", "Dodge", "Block", "Armor", "Medic", "Caretaking", "MagicNature", "MagicGeomancy", "Thrown", "Gun" };
			int most = one->craft.isEmpty() ? 0 : gnome->getSkillXP( one->craft ) + 50; // nobody changes it every other day
			for ( const auto& skill : gnome->skillPrios() )
				if ( const int xp = gnome->getSkillXP( skill ); xp > most && !none.contains( skill ) )
				{
					most       = xp;
					one->craft = skill;
				}
		}
		if ( one->stage == Youth && one->path == Parents )
		{
			// At home he watches whoever of his parents is better at something.
			const Person* best = nullptr;
			int level          = -1;
			for ( auto id : { one->mother, one->father } )
				if ( const auto* parent = person( id ); parent && !parent->craft.isEmpty() )
				{
					auto* there  = g->gm()->gnome( id );
					const int xp = there ? there->getSkillXP( parent->craft ) : 0;
					if ( xp > level ) { level = xp; best = parent; }
				}
			if ( best ) gnome->gainSkill( best->craft, generations( best->id, best->craft ) >= 2 ? 14 : 12 );
		}
		if ( one->stage == Elder && !gnome->isOnMission() && age( *one ) >= one->span ) end( *gnome, " died of old age" );
	}
	court();
}

void Families::end( Gnome& gnome, const QString& reason )
{
	m_dying  = gnome.id();
	m_reason = reason;
	gnome.die();
	m_dying = 0;
}

void Families::died( const Gnome& gnome, const QString& cause )
{
	auto* one = known( gnome.id() );
	if ( !one || one->died ) return;
	const auto years = int( age( *one ) );
	one->died        = GameState::tick;
	one->cause       = cause.trimmed();
	one->due         = 0;
	one->crib        = Position();
	one->story << QString( "%1: %2, %3 years old." ).arg( date(), one->cause ).arg( years );
	if ( one->cause.contains( "battle" ) ) g->diplomacy()->lost( one->id );
	m_duties.remove( one->id );
	if ( auto* partner = known( one->partner ) )
	{
		partner->partner = 0;
		remember( partner->id, "lost " + one->name + "." );
	}
	QSet<unsigned int> kin { one->partner, one->mother, one->father };
	for ( auto id : childrenOf( one->id ) ) kin << id;
	for ( auto id : kin )
		if ( auto* left = g->gm()->gnome( id ); left && !left->isDead() ) left->feel( "kin" );
	for ( auto& other : m_people )
		if ( other.master == one->id ) { other.master = 0; other.path = Parents; }
	m_news << QString( "%1 %2, %3 years old." ).arg( fullName( one->id ), one->cause ).arg( years );
	g->chronicle()->tell( one->cause.contains( "old age" ) ? "elder died" : "died", one->cause.contains( "battle" ) ? 2 : 4, m_news.last() );
}

// ---------------------------------------------------------------- babies

bool Families::free( Gnome& gnome ) const
{
	return !gnome.isDead() && !gnome.isOnMission() && !gnome.goneOffMap() && !gnome.isUnconscious() && adult( gnome.id() ) && !m_duties.contains( gnome.id() ) && gnome.aggroList().isEmpty();
}

Position Families::beside( const Position& at ) const
{
	if ( at.isZero() || g->w()->isWalkableGnome( at ) ) return at;
	for ( const auto& next : { at.northOf(), at.southOf(), at.eastOf(), at.westOf() } )
		if ( g->w()->isWalkableGnome( next ) ) return next;
	return Position();
}

/** @brief Who carries a baby that has no crib: a parent, or else the nearest soul. */
Gnome* Families::holder( const Person& baby ) const
{
	const auto fit = []( Gnome* gnome ) { return gnome && !gnome->isDead() && !gnome->isOnMission() && !gnome->goneOffMap(); };
	for ( auto id : { baby.mother, baby.father } )
		if ( auto* parent = g->gm()->gnome( id ); fit( parent ) ) return parent;
	auto* self    = g->gm()->gnome( baby.id );
	Gnome* best   = nullptr;
	for ( auto* gnome : g->gm()->gnomes() )
		if ( fit( gnome ) && adult( gnome->id() ) && ( !best || self->getPos().distSquare( gnome->getPos() ) < self->getPos().distSquare( best->getPos() ) ) ) best = gnome;
	return best;
}

Gnome* Families::carer( const Position& to, unsigned int babyID ) const
{
	const auto* baby  = person( babyID );
	const bool urgent = baby->care < 20;
	if ( !urgent && ( GameState::alarm || g->tactics()->raidAlert() ) ) return nullptr;
	Gnome* best = nullptr;
	int least   = 0;
	for ( auto* gnome : g->gm()->gnomes() )
	{
		if ( !free( *gnome ) || !g->pf()->checkConnectedRegions( gnome->getPos(), to ) ) continue;
		if ( !urgent && ( gnome->need( "Hunger" ) < 15 || gnome->need( "Thirst" ) < 15 || gnome->need( "Sleep" ) < 10 ) ) continue;
		const auto& from = gnome->getPos();
		int cost = abs( from.x - to.x ) + abs( from.y - to.y ) + 3 * abs( from.z - to.z ) - 2 * gnome->getSkillLevel( "Caretaking" );
		if ( gnome->m_job ) cost += 25;
		if ( gnome->id() == baby->mother || gnome->id() == baby->father ) cost -= 30;
		if ( g->mil()->getSquadForGnome( gnome->id() ) ) cost += 40;
		if ( !best || cost < least ) { best = gnome; least = cost; }
	}
	return best;
}

void Families::carry()
{
	for ( auto& one : m_people )
	{
		if ( !one.alive() || one.stage != Baby || !one.crib.isZero() ) continue;
		auto* baby = g->gm()->gnome( one.id );
		auto* who  = baby ? holder( one ) : nullptr;
		if ( !who || baby->getPos() == who->getPos() ) continue;
		const auto before = baby->getPos();
		baby->forceMove( who->getPos() );
		g->w()->addToUpdateList( before );
		g->w()->addToUpdateList( who->getPos() );
	}
}

void Families::nurse()
{
	// Cribs of all rooms, those of a nursery first.
	QList<Position> cribs;
	for ( int pass = 0; pass < 2; ++pass )
		for ( auto* room : g->rm()->allRooms() )
			if ( isNursery( room ) == !pass )
				for ( const auto* tile : room->getFields() )
					if ( tile->furniture.itemSID == "Crib" ) cribs << tile->pos;
	const auto tick = GameState::tick;
	for ( auto& one : m_people )
		if ( one.alive() && one.stage == Baby && !one.crib.isZero() )
		{
			if ( !cribs.contains( one.crib ) ) one.crib = Position(); // somebody took it away
			else cribs.removeAll( one.crib );
		}
	for ( auto& one : m_people )
	{
		if ( !one.alive() || one.stage != Baby ) continue;
		auto* baby = g->gm()->gnome( one.id );
		if ( !baby || baby->isDead() ) continue;
		bool served = false;
		for ( const auto& duty : std::as_const( m_duties ) ) served |= duty.target == one.id && ( duty.kind == FamilyDuty::Care || duty.kind == FamilyDuty::Carry );
		if ( served ) continue;
		if ( one.crib.isZero() && !cribs.isEmpty() )
			if ( auto* who = holder( one ); who && free( *who ) && !GameState::alarm )
			{
				for ( const auto& crib : std::as_const( cribs ) )
					if ( const auto to = beside( crib ); !to.isZero() && g->pf()->checkConnectedRegions( who->getPos(), to ) )
					{
						FamilyDuty duty { FamilyDuty::Carry, one.id, to, tick + 3000 };
						m_duties.insert( who->id(), duty );
						cribs.removeAll( crib );
						served = true;
						break;
					}
				if ( served ) continue;
			}
		if ( one.care >= Hungry ) continue;
		Position to;
		Gnome* who = nullptr;
		if ( one.crib.isZero() )
		{
			// On somebody's back: he takes a rest himself.
			who = holder( one );
			if ( who && !free( *who ) ) who = nullptr;
			if ( who ) to = who->getPos();
		}
		else
		{
			to = beside( one.crib );
			if ( !to.isZero() ) who = carer( to, one.id );
		}
		if ( who ) m_duties.insert( who->id(), { FamilyDuty::Care, one.id, to, tick + 2400 } );
	}
}

// ---------------------------------------------------------------- rooms

static int furniture( Room* room, const QString& item )
{
	int count = 0;
	for ( const auto* tile : room->getFields() ) count += tile->furniture.itemSID == item;
	return count;
}

QString Families::lacks( Room* room )
{
	QStringList out;
	const auto needs = [&]( int have, int want, const QString& one, const QString& many ) {
		if ( have < want ) out << ( want - have == 1 ? one : QString( "%1 %2" ).arg( want - have ).arg( many ) );
	};
	if ( room->type() == RoomType::Nursery )
	{
		needs( furniture( room, "Crib" ), Cribs, "a crib", "cribs" );
		needs( furniture( room, "CareDesk" ), 1, "a caretaker's desk", "" );
	}
	else if ( room->type() == RoomType::Preschool || room->type() == RoomType::School )
	{
		needs( room->numChairs(), Chairs, "a chair", "chairs" );
		needs( furniture( room, "TeachDesk" ), 1, "a teacher's desk", "" );
	}
	return out.join( " and " );
}

bool Families::isNursery( Room* room )
{
	return room->type() == RoomType::Nursery && lacks( room ).isEmpty();
}

bool Families::isClassroom( Room* room )
{
	return ( room->type() == RoomType::Preschool || room->type() == RoomType::School ) && lacks( room ).isEmpty();
}

void Families::school()
{
	m_desk = false;
	for ( auto* room : g->rm()->allRooms() ) m_desk |= furniture( room, "PlacementDesk" ) > 0;
	const auto tick = GameState::tick;
	if ( GameState::hour < Begins || GameState::hour >= Ends || GameState::alarm || g->tactics()->raidAlert() ) return;
	const auto until = tick + quint64( Ends - GameState::hour ) * Global::util->ticksPerDay / 24;
	for ( auto* room : g->rm()->allRooms() )
	{
		if ( !isClassroom( room ) ) continue;
		QList<Position> seats;
		Position desk;
		for ( const auto* tile : room->getFields() )
		{
			if ( tile->isChair ) seats << tile->pos;
			if ( tile->furniture.itemSID == "TeachDesk" ) desk = beside( tile->pos );
		}
		if ( desk.isZero() ) continue;
		bool taught = false;
		int here    = 0;
		for ( const auto& duty : std::as_const( m_duties ) )
			if ( duty.target == room->id() )
			{
				taught |= duty.kind == FamilyDuty::Teach;
				if ( duty.kind == FamilyDuty::Learn ) { ++here; seats.removeAll( duty.to ); }
			}
		const bool young = room->type() == RoomType::Preschool;
		for ( auto* gnome : g->gm()->gnomes() )
		{
			if ( here >= Pupils || seats.isEmpty() ) break;
			const auto* one = person( gnome->id() );
			if ( !one || gnome->isDead() || m_duties.contains( one->id ) || ( young ? one->stage != Child : one->stage != Youth || one->path != School ) ) continue;
			if ( !g->pf()->checkConnectedRegions( gnome->getPos(), seats.first() ) ) continue;
			m_duties.insert( one->id, { FamilyDuty::Learn, room->id(), seats.takeFirst(), until } );
			++here;
		}
		if ( taught || !here ) continue;
		Gnome* best = g->gm()->gnome( m_teachers.value( room->id() ) );
		if ( best && ( !free( *best ) || !g->pf()->checkConnectedRegions( best->getPos(), desk ) ) ) best = nullptr;
		if ( !best )
			for ( auto* gnome : g->gm()->gnomes() )
				if ( free( *gnome ) && !g->mil()->getSquadForGnome( gnome->id() ) && g->pf()->checkConnectedRegions( gnome->getPos(), desk ) &&
					 ( !best || gnome->attribute( "Wis" ) > best->attribute( "Wis" ) ) ) best = gnome;
		if ( !best ) continue;
		m_teachers.insert( room->id(), best->id() );
		m_duties.insert( best->id(), { FamilyDuty::Teach, room->id(), desk, until } );
	}
}

void Families::follow()
{
	for ( auto* gnome : g->gm()->gnomes() )
	{
		const auto* one = person( gnome->id() );
		if ( !one || one->path != Apprentice || one->stage != Youth || gnome->isDead() ) continue;
		auto* master   = g->gm()->gnome( one->master );
		const bool now = master && !master->isDead() && !master->isOnMission() && master->m_job && GameState::hour >= 7 && GameState::hour < 19 && !GameState::alarm && !g->tactics()->raidAlert() &&
						 g->pf()->checkConnectedRegions( gnome->getPos(), master->getPos() );
		if ( !now )
		{
			if ( const auto it = m_duties.find( one->id ); it != m_duties.end() && it->kind == FamilyDuty::Follow ) m_duties.erase( it );
			continue;
		}
		auto& duty = m_duties[one->id];
		// He does not run after every step.
		if ( duty.kind == FamilyDuty::Follow && duty.target == master->id() && duty.to.distSquare( master->getPos() ) <= 9 ) { duty.until = GameState::tick + 300; continue; }
		duty = { FamilyDuty::Follow, master->id(), master->getPos(), GameState::tick + 300 };
	}
}

void Families::worked( const Gnome& master, const QString& skill, int gain )
{
	if ( skill.isEmpty() ) return;
	for ( const auto& one : std::as_const( m_people ) )
	{
		if ( one.master != master.id() || one.path != Apprentice || one.stage != Youth || !one.alive() ) continue;
		auto* pupil = g->gm()->gnome( one.id );
		if ( pupil && !pupil->isDead() && pupil->getPos().distSquare( master.getPos() ) <= 36 ) pupil->gainSkill( skill, gain );
	}
}

QString Families::setPath( unsigned int child, int path, unsigned int master )
{
	auto* one = known( child );
	if ( !one || !one->alive() || stage( child ) == Adult || stage( child ) == Elder ) return "Only children can be sent to school or to a master.";
	if ( path == Apprentice )
	{
		if ( !m_desk ) return "Build an apprentice desk in any room first. Children sign up there.";
		if ( !adult( master ) || !person( master ) || !person( master )->alive() ) return "Choose a master first.";
	}
	one->path   = path;
	one->master = path == Apprentice ? master : 0;
	if ( const auto it = m_duties.find( child ); it != m_duties.end() ) m_duties.erase( it );
	const QString later = stage( child ) < Youth ? QString( " from the age of %1" ).arg( Ages::Youth ) : QString();
	if ( path == School ) return one->name + " goes to school" + later + ".";
	if ( path == Apprentice )
	{
		remember( child, "was promised to " + fullName( master ) + " as an apprentice." );
		return one->name + " learns from " + person( master )->name + later + ".";
	}
	return one->name + " learns the craft of the parents" + later + ".";
}

// ---------------------------------------------------------------- duties

FamilyDuty* Families::duty( unsigned int id )
{
	const auto it = m_duties.find( id );
	return it == m_duties.end() ? nullptr : &*it;
}

void Families::work( Gnome& gnome )
{
	auto* duty = this->duty( gnome.id() );
	if ( !duty ) return;
	if ( !duty->since ) duty->since = GameState::tick;
	if ( duty->kind == FamilyDuty::Carry )
	{
		if ( auto* one = known( duty->target ); one && one->alive() )
			if ( auto* baby = g->gm()->gnome( one->id ) )
			{
				for ( auto* room : g->rm()->allRooms() )
					for ( const auto* tile : room->getFields() )
						if ( tile->furniture.itemSID == "Crib" && beside( tile->pos ) == duty->to )
						{
							const bool taken = std::any_of( m_people.begin(), m_people.end(), [&]( const Person& p ) { return p.alive() && p.crib == tile->pos; } );
							if ( taken || !one->crib.isZero() ) continue;
							one->crib = tile->pos;
							baby->forceMove( tile->pos );
							g->w()->addToUpdateList( gnome.getPos() );
							g->w()->addToUpdateList( tile->pos );
						}
			}
		m_duties.remove( gnome.id() );
		return;
	}
	if ( duty->kind == FamilyDuty::Care && GameState::tick >= duty->since + CareTicks )
	{
		if ( auto* one = known( duty->target ); one && one->alive() )
		{
			one->care = 100;
			// In a nursery everything is at hand for all of them.
			if ( auto* room = one->crib.isZero() ? nullptr : g->rm()->getRoomAtPos( one->crib ); room && isNursery( room ) )
				for ( auto& other : m_people )
					if ( other.alive() && !other.crib.isZero() && g->rm()->getRoomAtPos( other.crib ) == room ) other.care = 100;
			gnome.gainSkill( "Caretaking", 10 );
		}
		m_duties.remove( gnome.id() );
	}
}

void Families::hour()
{
	const auto gnomes = g->gm()->gnomes();
	for ( auto* gnome : gnomes )
	{
		auto* one = known( gnome->id() );
		if ( !one || one->stage != Baby || gnome->isDead() ) continue;
		one->care = qMax( 0., one->care - CarePerHour );
		if ( one->care > 0 ) { one->neglected = qMax( 0, one->neglected - 2 ); continue; }
		++one->neglected;
		if ( one->neglected % 24 == 0 && one->neglected <= 72 )
		{
			// It stays weaker than it could be.
			const QStringList all { "Str", "Dex", "Con", "Int", "Wis", "Cha" };
			const auto id = all.at( roll( one->id, one->neglected, all.size() ) );
			gnome->addAttribute( id, qMax( 1, gnome->attribute( id ) - 1 ) );
			for ( auto parent : { one->mother, one->father } )
				if ( auto* who = g->gm()->gnome( parent ) ) who->feel( "neglect" );
		}
		if ( one->neglected == WarnAfter ) say( QString( "Nobody looks after %1. Babies need somebody twice a day." ).arg( fullName( one->id ) ) );
		if ( one->neglected == LostAfter - 48 ) say( QString( "%1 is very weak and will die if nobody comes within two days." ).arg( fullName( one->id ) ) );
		if ( one->neglected >= LostAfter ) end( *gnome, " died because nobody came" );
	}
	// An hour of lessons, if the teacher was there.
	for ( auto it = m_duties.cbegin(); it != m_duties.cend(); ++it )
	{
		if ( it->kind != FamilyDuty::Teach || !it->since ) continue;
		auto* teacher = g->gm()->gnome( it.key() );
		if ( !teacher || teacher->isDead() ) continue;
		const double good = .5 + .05 * qBound( 0, teacher->attribute( "Wis" ), 10 ) + ( teacher->need( "Happiness" ) >= Mood::Happy ? .25 : 0 );
		for ( auto pupil = m_duties.cbegin(); pupil != m_duties.cend(); ++pupil )
		{
			if ( pupil->kind != FamilyDuty::Learn || pupil->target != it->target || !pupil->since ) continue;
			auto* one   = known( pupil.key() );
			auto* gnome = g->gm()->gnome( pupil.key() );
			if ( !one || !gnome ) continue;
			one->lessons += good;
			if ( one->stage == Youth )
				for ( const auto& skill : gnome->skillPrios() ) gnome->gainSkill( skill, good >= 1 ? 2 : 1 );
		}
		teacher->feel( "taught" );
	}
}

int Families::feeds() const
{
	int tiles = 0;
	for ( auto* farm : g->fm()->allFarms() ) tiles += farm->countTiles();
	return tiles / TilesEach;
}

bool Families::room() const
{
	int people = 0;
	for ( const auto& one : m_people ) people += one.alive() ? one.due ? 2 : 1 : 0;
	const int food = g->inv()->numFoodItems();
	return food >= 4 * people && ( people < feeds() || food >= 2 * StoreDays * people );
}

void Families::meet()
{
	for ( auto* gnome : g->gm()->gnomes() )
		if ( !m_people.contains( gnome->id() ) ) enroll( *gnome );
}

void Families::onTick( quint64 tick, bool dayChanged, bool hourChanged )
{
	if ( m_fresh )
	{
		m_fresh = false;
		for ( auto* gnome : g->gm()->gnomes() )
			if ( stage( gnome->id() ) < Adult ) gnome->updateSprite();
	}
	if ( tick % 10 == 0 ) meet();
	carry();
	if ( hourChanged ) hour();
	if ( dayChanged ) day();
	if ( tick % 50 ) return;
	for ( auto it = m_duties.begin(); it != m_duties.end(); )
	{
		const auto* gnome = g->gm()->gnome( it.key() );
		const bool over   = !gnome || gnome->isDead() || gnome->isOnMission() || tick > it->until;
		it = over ? m_duties.erase( it ) : std::next( it );
	}
	const auto gnomes = g->gm()->gnomes();
	for ( auto* gnome : gnomes )
		if ( const auto* one = person( gnome->id() ); one && one->due && tick >= one->due && !gnome->isDead() && !gnome->isOnMission() ) birth( one->id );
	nurse();
	school();
	follow();
}

QVariantMap Families::serialize() const
{
	QVariantList people;
	for ( const auto& one : m_people ) people << one.serialize();
	return { { "People", people }, { "Children", children }, { "Wed", m_wed } };
}

void Families::load( const QVariantMap& in )
{
	m_people.clear();
	m_duties.clear();
	m_teachers.clear();
	m_news.clear();
	for ( const auto& one : in.value( "People" ).toList() )
	{
		const auto person = Person::from( one.toMap() );
		if ( person.id ) m_people.insert( person.id, person );
	}
	children = in.value( "Children", true ).toBool();
	m_wed    = in.value( "Wed" ).toULongLong();
	m_fresh  = true;
}

// ---------------------------------------------------------------- settlers

BT_RESULT Gnome::conditionIsBaby( bool halt )
{
	Q_UNUSED( halt );
	return g->families()->baby( m_id ) ? BT_RESULT::SUCCESS : BT_RESULT::FAILURE;
}

BT_RESULT Gnome::actionBeBaby( bool halt )
{
	if ( halt ) return BT_RESULT::IDLE;
	m_currentPath.clear();
	if ( !g->families()->baby( m_id ) ) return BT_RESULT::SUCCESS;
	m_currentAction = "baby";
	const auto* one = g->families()->person( m_id );
	setThoughtBubble( one && one->care < 20 ? "Hungry" : "" );
	return BT_RESULT::RUNNING;
}

BT_RESULT Gnome::conditionHasFamilyDuty( bool halt )
{
	Q_UNUSED( halt );
	return g->families()->duty( m_id ) ? BT_RESULT::SUCCESS : BT_RESULT::FAILURE;
}

/// @brief BT action: goes where somebody small needs him, or to his lessons, and stays until it is done.
BT_RESULT Gnome::actionFamilyDuty( bool halt )
{
	if ( halt )
	{
		m_currentPath.clear();
		return BT_RESULT::IDLE;
	}
	auto* duty = g->families()->duty( m_id );
	if ( !duty )
	{
		m_currentPath.clear();
		return BT_RESULT::SUCCESS;
	}
	static const char* doing[] = { "carrying a baby", "caring for a baby", "teaching", "learning", "learning" };
	m_currentAction = doing[duty->kind];
	if ( m_position == duty->to || ( duty->kind == FamilyDuty::Follow && m_position.distSquare( duty->to ) <= 2 ) )
	{
		m_currentPath.clear();
		g->families()->work( *this );
		return BT_RESULT::RUNNING;
	}
	if ( currentTarget() != duty->to )
	{
		m_currentPath.clear();
		setCurrentTarget( duty->to );
	}
	if ( actionMove( false ) == BT_RESULT::FAILURE ) m_currentPath.clear();
	return BT_RESULT::RUNNING;
}
