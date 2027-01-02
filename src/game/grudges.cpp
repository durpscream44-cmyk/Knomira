/** @file grudges.cpp */
#include "grudges.h"

#include "../base/gamestate.h"
#include "anatomy.h"
#include "../base/global.h"
#include "../base/logger.h"
#include "../base/util.h"
#include "animal.h"
#include "chronicle.h"
#include "combat.h"
#include "creaturemanager.h"
#include "diplomacy.h"
#include "families.h"
#include "game.h"
#include "gnome.h"
#include "gnomemanager.h"
#include "inventory.h"
#include "monster.h"
#include "overworld.h"
#include "peoples.h"
#include "trade.h"
#include "world.h"

#include <algorithm>

QVariantMap Foe::serialize() const
{
	QVariantList hate;
	for ( auto id : haters ) hate << id;
	return { { "Name", name }, { "Title", title }, { "Species", species }, { "Folk", folk }, { "Realm", realm }, { "Beast", beast }, { "Kills", kills }, { "Maims", maims }, { "Thefts", thefts }, { "Deeds", deeds }, { "Haters", hate }, { "Stolen", stolen }, { "Hostility", hostility }, { "Visits", visits }, { "Born", born }, { "Seen", seen }, { "Generation", generation }, { "State", state }, { "By", by } };
}

Foe Foe::from( const QVariantMap& in )
{
	Foe out;
	out.name    = in.value( "Name" ).toString();
	out.title   = in.value( "Title" ).toString();
	out.species = in.value( "Species" ).toString();
	out.folk    = in.value( "Folk" ).toString();
	out.realm   = in.value( "Realm", -1 ).toInt();
	out.beast   = in.value( "Beast" ).toBool();
	out.kills   = in.value( "Kills" ).toInt();
	out.maims   = in.value( "Maims" ).toInt();
	out.thefts  = in.value( "Thefts" ).toInt();
	out.deeds   = in.value( "Deeds" ).toStringList();
	for ( const auto& id : in.value( "Haters" ).toList() ) out.haters << id.toUInt();
	out.stolen     = in.value( "Stolen" ).toList();
	out.hostility  = in.value( "Hostility" ).toInt();
	out.visits     = in.value( "Visits" ).toInt();
	out.born       = in.value( "Born" ).toLongLong();
	out.seen       = in.value( "Seen" ).toULongLong();
	out.generation = in.value( "Generation", 1 ).toInt();
	out.state      = in.value( "State" ).toInt();
	out.by         = in.value( "By" ).toString();
	return out;
}

static double ticksPerYear()
{
	return Global::util->ticksPerDay * Ages::DaysPerYear / Ages::PerYear;
}

int Grudges::lifespan( const QString& species )
{
	// Everybody grows old by the clock of the gnomes. Beasts do so faster.
	static const QMap<QString, int> years { { "Goblin", 60 }, { "Orc", 70 }, { "Ogre", 80 }, { "Skeleton", 100000 }, { "Zombie", 100000 }, { "Wraith", 100000 } };
	return years.value( species, 75 );
}

double Grudges::age( const Foe& foe )
{
	return double( qint64( GameState::tick ) - foe.born ) / ticksPerYear();
}

void Grudges::say( const QString& text )
{
	Global::logger().log( LogType::RAID, text, 0 );
	m_news << text;
}

QString Grudges::takeNews()
{
	return m_news.isEmpty() ? QString() : m_news.takeFirst();
}

/** @brief The entry of somebody who just did his first deed here. Most raiders never get one. */
int Grudges::foeOf( Creature& creature )
{
	if ( creature.sworn() >= 0 && creature.sworn() < m_foes.size() ) return creature.sworn();
	Foe out;
	auto* raider = dynamic_cast<Monster*>( &creature );
	out.beast    = !raider;
	out.species  = creature.species();
	out.folk     = creature.species().toLower();
	if ( raider )
	{
		// Who leads has a name already, and so has whoever stands in the history of the world.
		out.name  = raider->isCaptain() || raider->relic() >= 0 ? raider->name() : QString( Overworld::someone( qMax( 0, People::find( "goblins" ) ) ) ).section( ' ', 0, 0 );
		out.realm = raider->realm();
		if ( out.realm >= 0 && out.realm < g->overworld()->realms().size() ) out.folk = People::table().at( g->overworld()->realms().at( out.realm ).folk ).one;
	}
	else
	{
		static const QStringList names { "Old Scar", "Grimtooth", "Redclaw", "Longfang", "Ashmane", "One-Eye", "Gnasher", "Blackpaw", "Stonehide", "Nightjaw", "Bonecruncher", "Rustfur" };
		out.name = names.at( rand() % names.size() );
	}
	out.born = qint64( GameState::tick ) - qint64( ( out.beast ? 4 + rand() % 8 : 20 + rand() % 20 ) * ticksPerYear() );
	out.seen = GameState::tick;
	m_foes << out;
	creature.setSworn( int( m_foes.size() ) - 1 );
	return creature.sworn();
}

void Grudges::title( Foe& foe ) const
{
	if ( foe.beast ) foe.title = foe.kills > 2 ? "the Gnome Eater" : foe.kills ? "the Man-Eater" : "the Maimer";
	else foe.title = foe.kills > 3 ? "the Butcher" : foe.kills > 1 ? "the Slayer" : foe.kills ? "the Killer" : foe.maims ? "the Maimer" : "the Plunderer";
}

void Grudges::hate( Foe& foe, unsigned int gnome )
{
	QSet<unsigned int> who { gnome };
	if ( const auto* one = g->families()->person( gnome ) )
	{
		who << one->partner << one->mother << one->father;
		for ( auto id : g->families()->childrenOf( gnome ) ) who << id;
	}
	for ( auto id : who )
		if ( id && !foe.haters.contains( id ) ) foe.haters << id;
}

void Grudges::struck( Creature& attacker, Creature& target, const AttackResult& result )
{
	if ( !result.hit ) return;
	// A wounded raider with blood on its hands has reason to save its skin.
	if ( auto* hurt = dynamic_cast<Monster*>( &target ); hurt && hurt->sworn() >= 0 && hurt->isRaider() && !hurt->isLeaving() && hurt->legend() < 0 && !result.killed && hurt->worstPart() < .45f && !hurt->lostHeart )
	{
		hurt->lostHeart = true; // decided once
		if ( rand() % 100 < Flees )
		{
			hurt->giveUp();
			say( m_foes.at( hurt->sworn() ).full() + " is wounded and runs!" );
		}
	}
	auto* victim = dynamic_cast<Gnome*>( &target );
	if ( !victim || !g->families()->person( victim->id() ) || ( !attacker.isMonster() && !attacker.isAnimal() ) ) return;
	if ( auto* raider = dynamic_cast<Monster*>( &attacker ); raider && raider->legend() >= 0 ) return; // the history of the world keeps those
	const bool maimed = !result.killed && result.part != KCP_NONE && !victim->usable( result.part );
	if ( !result.killed && !maimed ) return;
	auto& foe = m_foes[foeOf( attacker )];
	foe.state = Foe::Here;
	const auto who = g->families()->fullName( victim->id() );
	if ( result.killed )
	{
		++foe.kills;
		foe.hostility = qMin( 100, foe.hostility + 30 );
		foe.deeds << "killed " + who + " (" + Families::date() + ")";
	}
	else
	{
		const auto deed = "maimed " + who + " (" + Families::date() + ")";
		if ( foe.deeds.contains( deed ) ) return; // told already today
		++foe.maims;
		foe.hostility = qMin( 100, foe.hostility + 15 );
		foe.deeds << deed;
	}
	title( foe );
	attacker.setName( foe.full() );
	hate( foe, victim->id() );
	const auto text = QString( "%1, %2 %3, %4 %5." ).arg( foe.full(), QString( "aeiou" ).contains( foe.folk.left( 1 ).toLower() ) ? "an" : "a", foe.folk, result.killed ? "killed" : "maimed", who );
	g->chronicle()->tell( result.killed ? "fell" : "maimed", result.killed ? 7 : 5, text, { victim->id() }, result.killed ? QString( "fell against %1." ).arg( foe.full() ) : QString( "was maimed by %1." ).arg( foe.full() ) );
	Global::logger().log( LogType::RAID, text, attacker.id() );
}

void Grudges::robbed( Monster& thief, unsigned int maker, const QString& item, const QString& material, int quality )
{
	if ( quality < 6 ) return; // only a masterpiece makes an enemy for life
	auto& foe = m_foes[foeOf( thief )];
	++foe.thefts;
	foe.hostility = qMin( 100, foe.hostility + 20 );
	const auto what = Trade::label( item, material );
	const auto* who = g->families()->person( maker );
	foe.deeds << "stole the legendary " + what + ( who ? " of " + g->families()->fullName( maker ) : QString() ) + " (" + Families::date() + ")";
	foe.stolen << QVariant( QVariantList { item, material, quality, maker } );
	if ( foe.title.isEmpty() || foe.title == "the Plunderer" ) title( foe );
	thief.setName( foe.full() );
	if ( who ) hate( foe, maker );
	const auto text = QString( "%1 stole a legendary %2%3." ).arg( foe.full(), what, who ? ", made by " + g->families()->fullName( maker ) : QString() );
	g->chronicle()->tell( "robbed", 6, text, who ? QList<unsigned int> { maker } : QList<unsigned int>(), QString( "was robbed of a masterpiece by %1." ).arg( foe.full() ) );
	m_news << text;
}

// ---------------------------------------------------------------- coming back

int Grudges::pick( int realm ) const
{
	int best = -1;
	for ( int i = 0; i < m_foes.size(); ++i )
	{
		const auto& foe = m_foes.at( i );
		if ( foe.beast || foe.state != Foe::Away || foe.realm != realm || GameState::tick < foe.seen + quint64( Rest ) * Global::util->ticksPerDay ) continue;
		if ( best < 0 || foe.hostility > m_foes.at( best ).hostility ) best = i;
	}
	return best;
}

int Grudges::chance( int realm ) const
{
	const int who = pick( realm );
	if ( who < 0 ) return 0;
	int out = Base + Hatred * m_foes.at( who ).hostility / 100;
	const auto& world = *g->overworld();
	if ( realm >= 0 && realm < world.realms().size() )
	{
		if ( world.realms().at( realm ).foe || world.realms().at( realm ).toPlayer <= -50 ) out += AtWar;
		for ( const auto& town : world.towns() )
			if ( town.realm == realm && town.ruined < 0 && qMax( qAbs( town.x - world.homeX() ), qAbs( town.y - world.homeY() ) ) <= 12 ) { out += Near; break; }
	}
	return qMin( out, Most );
}

void Grudges::join( Monster& raider, int number )
{
	if ( number < 0 || number >= m_foes.size() ) return;
	auto& foe = m_foes[number];
	foe.state = Foe::Here;
	foe.seen  = GameState::tick;
	++foe.visits;
	raider.setSworn( number );
	raider.setVeteran( foe.visits, foe.full() );
	auto text = QString( "%1 is back with the raiders." ).arg( foe.full() );
	if ( !foe.deeds.isEmpty() ) text += " This one " + foe.deeds.last() + ".";
	say( text );
	for ( auto id : std::as_const( foe.haters ) )
		if ( auto* gnome = g->gm()->gnome( id ); gnome && !gnome->isDead() ) gnome->feel( "grudge" );
}

bool Grudges::comeBack( int number )
{
	if ( number < 0 || number >= m_foes.size() || !m_foes.at( number ).beast || m_foes.at( number ).state != Foe::Away ) return false;
	bool found    = false;
	const auto at = Global::util->borderPos( found );
	if ( !found ) return false;
	auto& foe     = m_foes[number];
	auto* beast   = g->cm()->animal( g->cm()->addCreature( CreatureType::ANIMAL, foe.species, at, Gender::MALE, true, false ) );
	if ( !beast ) return false;
	foe.state = Foe::Here;
	foe.seen  = GameState::tick;
	++foe.visits;
	beast->setSworn( number );
	beast->setName( foe.full() );
	beast->toughen( 1 + .25 * qMin( 4, foe.visits ) );
	say( QString( "%1 the %2 has returned. This one %3." ).arg( foe.full(), foe.folk, foe.deeds.isEmpty() ? QString( "has a bad name" ) : foe.deeds.last() ) );
	for ( auto id : std::as_const( foe.haters ) )
		if ( auto* gnome = g->gm()->gnome( id ); gnome && !gnome->isDead() ) gnome->feel( "grudge" );
	return true;
}

void Grudges::escaped( Monster& raider )
{
	if ( raider.sworn() < 0 || raider.sworn() >= m_foes.size() ) return;
	auto& foe = m_foes[raider.sworn()];
	foe.state = Foe::Away;
	foe.seen  = GameState::tick;
	foe.hostility = qMin( 100, foe.hostility + 10 );
	const auto text = QString( "%1 got away%2." ).arg( foe.full(), foe.stolen.isEmpty() ? QString() : QString( " with what was not his" ) );
	g->chronicle()->tell( "escaped", 4, text );
	say( text + " We may see this one again." );
	prune();
}

void Grudges::slain( Creature& creature )
{
	const int number = creature.sworn();
	if ( number < 0 || number >= m_foes.size() ) return;
	auto& foe = m_foes[number];
	foe.state = Foe::Slain;
	foe.seen  = GameState::tick;
	// Whoever it hated most and stood beside it, as with the legends.
	Gnome* victor = nullptr;
	int most      = -1;
	for ( const auto& entry : creature.aggroList() )
		if ( auto* gnome = g->gm()->gnome( entry.id ); gnome && entry.aggro > most && Combat::adjacent( gnome->getPos(), creature.getPos() ) ) { most = entry.aggro; victor = gnome; }
	const bool revenge = victor && foe.haters.contains( victor->id() );
	foe.by = victor ? g->families()->fullName( victor->id() ) : g->overworld()->homeName();
	QString past;
	if ( !foe.deeds.isEmpty() )
	{
		// What it did to the victor comes first.
		auto deed = foe.deeds.last();
		for ( const auto& one : std::as_const( foe.deeds ) )
			if ( victor && one.contains( foe.by ) ) deed = one;
		past = ", who " + deed.section( " (", 0, 0 );
	}
	// Somebody struck down in the same raid is no legend yet.
	const bool great = foe.visits || foe.beast || foe.kills > 1 || foe.generation > 1;
	const auto text = QString( "%1 %2slew %3%4." ).arg( foe.by, revenge ? "took revenge and " : "", foe.full(), past );
	g->chronicle()->tell( great ? "foe slain" : "raider slain", great ? 8 : 3, text, victor ? QList<unsigned int> { victor->id() } : QList<unsigned int>(), QString( "slew %1%2." ).arg( foe.full(), revenge ? " in revenge" : "" ) );
	if ( great ) say( text );
	else Global::logger().log( LogType::RAID, text, 0 );
	for ( auto id : std::as_const( foe.haters ) )
		if ( auto* gnome = g->gm()->gnome( id ); gnome && !gnome->isDead() ) gnome->feel( "revenge" );
	Trophy trophy;
	static const QStringList arms { "axe", "sword", "mace", "knife", "spear" };
	trophy.what   = foe.beast ? "the head of " + foe.full() + ", a " + foe.folk : "the " + arms.at( number % arms.size() ) + " of " + foe.full();
	trophy.deed   = QString( "In year %1 %2 slew %3%4." ).arg( GameState::year ).arg( foe.by, foe.full(), past );
	trophy.victor = victor ? victor->id() : 0;
	trophy.beast  = foe.beast;
	if ( great ) g->chronicle()->won( trophy );
	// What it carried home from here comes back.
	for ( const auto& one : std::as_const( foe.stolen ) )
	{
		const auto v = one.toList();
		if ( const auto id = g->inv()->createItem( creature.getPos(), v.value( 0 ).toString(), v.value( 1 ).toString() ) ) g->inv()->setQuality( id, v.value( 2 ).toInt() );
	}
	foe.stolen.clear();
}

bool Grudges::named( const Creature& enemy ) const
{
	return enemy.sworn() >= 0 && enemy.sworn() < m_foes.size();
}

bool Grudges::hates( const Creature& gnome, const Creature& enemy ) const
{
	return named( enemy ) && m_foes.at( enemy.sworn() ).haters.contains( gnome.id() );
}

// ---------------------------------------------------------------- time

void Grudges::prune()
{
	// Numbers stay, or the creatures on the map would mean somebody else. The least hated are forgotten.
	for ( const bool beast : { false, true } )
		for ( ;; )
		{
			int count = 0, least = -1;
			for ( int i = 0; i < m_foes.size(); ++i )
				if ( const auto& foe = m_foes.at( i ); foe.beast == beast && foe.state == Foe::Away )
				{
					++count;
					if ( least < 0 || foe.hostility < m_foes.at( least ).hostility ) least = i;
				}
			if ( count <= ( beast ? Beasts : People ) ) break;
			m_foes[least].state = Foe::Gone;
		}
}

void Grudges::yearPassed()
{
	const int known = int( m_foes.size() );
	for ( int i = 0; i < known; ++i )
	{
		if ( m_foes.at( i ).state != Foe::Away || age( m_foes.at( i ) ) < ( m_foes.at( i ).beast ? 25 : lifespan( m_foes.at( i ).species ) ) ) continue;
		m_foes[i].state = Foe::Died;
		const auto old  = m_foes.at( i );
		const bool quiet = old.generation >= QuietLines && old.kills + old.maims + old.thefts == 0;
		if ( quiet || rand() % 100 >= Heir )
		{
			say( QString( "Word is that %1 died of old age." ).arg( old.full() ) );
			continue;
		}
		Foe child;
		child.name       = old.beast ? QString( "Whelp" ) : QString( Overworld::someone( qMax( 0, People::find( "goblins" ) ) ) ).section( ' ', 0, 0 );
		child.title      = QString( "child of %1" ).arg( old.full() );
		child.species    = old.species;
		child.folk       = old.folk;
		child.realm      = old.realm;
		child.beast      = old.beast;
		child.hostility  = old.hostility / 2;
		child.haters     = old.haters;
		child.stolen     = old.stolen;
		child.born       = qint64( GameState::tick ) - qint64( ( old.beast ? 4 : 20 ) * ticksPerYear() );
		child.seen       = GameState::tick;
		child.generation = old.generation + 1;
		child.state      = Foe::Away;
		m_foes << child;
		say( QString( "%1 is dead, but %2 has sworn to go on." ).arg( old.full(), child.full() ) );
	}
}

void Grudges::onTick( bool dayChanged, bool seasonChanged )
{
	if ( !dayChanged ) return;
	// Beasts that tasted blood slip away when nobody is near.
	QList<unsigned int> off;
	for ( auto* animal : g->cm()->animals() )
	{
		if ( animal->sworn() < 0 || animal->sworn() >= m_foes.size() || animal->isDead() || animal->isTame() ) continue;
		if ( GameState::tick < m_foes.at( animal->sworn() ).seen + 5ull * Global::util->ticksPerDay ) continue;
		bool near = false;
		for ( const auto* gnome : g->gm()->gnomes() ) near |= !gnome->isDead() && gnome->getPos().distSquare( animal->getPos() ) < 144;
		if ( near ) continue;
		auto& foe = m_foes[animal->sworn()];
		foe.state = Foe::Away;
		foe.seen  = GameState::tick;
		say( QString( "%1 the %2 slipped away into the wilds." ).arg( foe.full(), foe.folk ) );
		animal->destroy();
	}
	prune();
	if ( !seasonChanged ) return;
	if ( GameState::season == 0 ) yearPassed();
	if ( GameState::peaceful ) return;
	for ( int i = 0; i < m_foes.size(); ++i )
		if ( m_foes.at( i ).beast && m_foes.at( i ).state == Foe::Away && GameState::tick > m_foes.at( i ).seen + 12ull * Global::util->ticksPerDay && rand() % 100 < BeastBack && comeBack( i ) ) break;
}

QVariantMap Grudges::serialize() const
{
	QVariantList foes;
	for ( const auto& one : m_foes ) foes << one.serialize();
	return { { "Foes", foes } };
}

void Grudges::load( const QVariantMap& in )
{
	m_foes.clear();
	m_news.clear();
	for ( const auto& one : in.value( "Foes" ).toList() ) m_foes << Foe::from( one.toMap() );
}
