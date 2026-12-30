/** @file overworld.h @brief The world around the colony: land, kingdoms, towns, legends, and the history that made them. */
#pragma once

#include "peoples.h"
#include "traits.h"

#include <QHash>
#include <QMap>
#include <QList>
#include <QString>
#include <QStringList>
#include <QVariantMap>
#include <QVector>

/**
 * @brief A generated world that keeps living.
 *
 * Land comes from height, rain and warmth. Then history runs, four steps a year, on towns and kingdoms instead of single
 * people: towns grow, trade and found others, kingdoms ally, fight, split and fall, rulers follow one another, monsters
 * ravage and are slain or sealed, relics are made and lost. The same step goes on while the colony is played.
 *
 * Knows nothing of the running game, so a world can be made and looked at before there is one.
 * The same settings always give the same world.
 */
class Overworld
{
public:
	enum Land : char
	{
		Sea      = '~',
		Plain    = '.',
		Forest   = 'f',
		Swamp    = 's',
		Hills    = 'h',
		Mountain = '^',
		Desert   = 'd',
		Tundra   = 't'
	};
	using Folk = int; // place in the table in peoples.cpp
	enum Kind
	{
		Founding,
		Growth,
		War,
		Battle,
		Peace,
		Pact,
		Fall,
		Ruler,
		Hero,
		Monster,
		Relic,
		Age,
		Plague,
		Turn // what a place is like changed
	};

	struct Settings
	{
		quint32 seed = 120531;
		int size     = 1;   // 0 small, 1 medium, 2 large, 3 huge, 4 tiny
		int kingdoms = 8;   // MinKingdoms to MaxKingdoms
		int years    = 250; // of history, 0 to MaxYears
		int monsters = 1;   // 0 few, 1 some, 2 many, 3 none
		int people   = 1;   // 0 sparse, 1 normal, 2 crowded
		int threat   = 2;   // 0 peaceful, 1 calm, 2 balanced, 3 dangerous, 4 brutal
		int wildlife = 2;   // 0 none, 1 sparse, 2 normal, 3 abundant
		QMap<QString, int> folks; // 0 left out, 1 rare, 3 common. Everyone else is 2, as usual
		int folk( int people ) const { return folks.value( People::table().at( people ).id, 2 ); }
		bool operator==( const Settings& ) const = default;
	};
	static constexpr int MinKingdoms = 2, MaxKingdoms = 24, MaxYears = 2000;

	/** @brief Everything that makes a world, and a place in it, in a few letters that can be sent to somebody else. */
	struct Code
	{
		Settings settings;
		int x = -1, y = -1;
		int recipe = 0;
	};
	static QString encode( const Settings& settings, int x, int y );
	/** @brief False if it is no such code or has a typing error. */
	static bool decode( const QString& text, Code& out );
	/** @brief A number as it is, anything else as the number its letters make. */
	static quint32 seedOf( const QString& word );
	/** @brief Goes up whenever the same settings give another world than before: other rules, or changes in the tables. */
	static constexpr int Recipe = 2;
	/** @brief Share of kingdoms that are hostile, and how that changes their raids. */
	static double foes( int threat ) { static const double share[] = { 0, .2, .4, .6, .8 }; return share[qBound( 0, threat, 4 )]; }
	/** @brief Times the usual time between two raids. */
	static double calm( int threat ) { static const double pause[] = { 1, 1.4, 1, .85, .7 }; return pause[qBound( 0, threat, 4 )]; }
	static constexpr int MaxEvents = 1600; // the least important old ones go first
	static constexpr int MaxNeighbors = 10;

	/** @brief A modifier from the table in traits.cpp, for good or until a year. */
	struct Mark
	{
		int trait = 0;
		int until = -1;
	};
	struct Town
	{
		QString name;
		int x = 0, y = 0;
		int realm      = -1; // who holds it
		int founded    = 0;
		int ruined     = -1; // year, or -1 while people live there
		double people  = 0;
		double wealth  = 0;
		QList<Mark> marks = {};
	};
	/** @brief Goods a trade city brought home. */
	struct Ware
	{
		QString good; // a word from traits.h
		int from      = -1; // town
		double amount = 0; // 1 is what a merchant from an ordinary town would bring
	};
	struct Realm
	{
		QString name;
		QString people; // short name for texts, such as "Elmar"
		Folk folk      = 0;
		int capital    = -1;
		int ruler      = -1;
		int founded    = 0;
		int fell       = -1;
		int temper     = 50; // 0 peaceful to 100 warlike
		int craft      = 0;  // what it lives on, as KingdomEconomy
		int rest       = 0;  // steps until it can stand another war
		double before  = 0;  // wealth a year ago, for the trend
		double trend   = 0;  // change over the last year, 0.1 is ten percent up
		int toPlayer   = 0;  // -100 to 100
		int rank       = 0;  // the highest it ever had: 0 a free town, 1 a duchy, 2 a kingdom, 3 an empire
		QList<Mark> marks = {};
		// A trade city: one town that trades with everybody around, whoever they are, and fights nobody.
		bool hub = false;
		QList<Ware> stock = {};
		QList<int> route = {}; // towns its caravans go to
		bool foe = false; // toward the colony and its friends
	};
	struct Figure
	{
		QString name;
		int realm = -1;
		int born  = 0;
		int died  = -1;
		int life  = 70;
		int role  = 0; // 0 ruler, 1 hero, 2 villain
		int deeds = 0;
		QString by; // how it ended
	};
	struct Beast
	{
		QString name;
		QString kind;
		int x = 0, y = 0; // lair
		int strength = 0; // 1 to 10
		int state    = 0; // 0 awake, 1 sealed, 2 dead
		int since    = 0; // year of that state
		int kills    = 0;
		QString by; // who sealed or slew it
	};
	struct Artifact
	{
		QString name;
		QString item, material; // of the game
		QString maker;
		int made  = 0;
		int town  = -1; // where it is kept
		int beast = -1; // in whose hoard
		int x = 0, y = 0; // where it was lost, if neither
		unsigned int held = 0; // the item, once the colony has it
	};
	struct Strife
	{
		QString name;
		int a = -1, b = -1;
		int began = 0;
		int steps = 0;
		int wonA = 0, wonB = 0;
	};
	struct Event
	{
		int year   = 0;
		Kind kind  = Founding;
		int weight = 1; // 1 local, 2 of note, 3 changed the world
		int a = -1, b = -1; // realms
		int town = -1, beast = -1;
		QString text;
	};
	/** @brief A kingdom as the colony sees it. */
	struct Neighbor
	{
		int realm    = -1;
		int town     = -1; // the nearest one
		int hours    = 0;  // on foot
		int wealth   = 0;  // 0 very poor to 4 very rich
		int military = 0;  // 0 very weak to 4 very strong
	};

	/** @brief What a merchant from a town brings and is after. The words are explained in traits.h. */
	struct Market
	{
		QStringList sells, needs; // nothing is in both
		double volume = 1;        // how much of it
		double purse  = 1;
		QHash<QString, QList<int>> from; // for a trade city: the towns each of the goods came from
	};
	/** @brief How merchants travel: by way of a trade city, unless that is much farther. */
	struct Journey
	{
		int hours = 1 << 28;
		int hub   = -1; // town
	};
	QList<Journey> journeys( int x, int y ) const; // from each town to this place
	bool isHub( int town ) const { return m_realms.at( m_towns.at( town ).realm ).hub; }
	/** @brief What a kingdom sends when it raids. */
	struct Host
	{
		QStringList species;
		double size = 1; // times the usual number
		int gear    = 0; // steps better or worse armor
		QStringList loot; // goods they may have on them
	};
	static constexpr int MostWares = 5;
	Market market( int town ) const;
	Host host( int realm ) const;
	/** @brief 0 hamlet to 4 great city, and the word for it. */
	int tier( int town ) const;
	static QString tierName( int tier );
	static QString folkName( Folk folk ) { return People::table().at( folk ).many; }

	/** @brief Makes the land, the first kingdoms and all of the history. */
	void generate( const Settings& settings );
	/** @brief Whether there is a world at all. */
	bool isEmpty() const { return m_land.isEmpty(); }

	/** @brief Three months. Returns what happened. */
	QList<Event> step();

	/** @brief Empty if a colony can be founded there, else why not. */
	QString refusal( int x, int y ) const;
	/** @brief A good place: fertile, a few days from a friendly town, not next to a monster. Another one for each number. */
	QPair<int, int> suggest( int number = 0 ) const;
	/** @brief Founds the colony. Kingdoms take their first view of it. */
	void settle( int x, int y, const QString& name );
	bool settled() const { return m_homeX >= 0; }
	int homeX() const { return m_homeX; }
	int homeY() const { return m_homeY; }
	QString homeName() const { return m_homeName; }

	/** @brief Living kingdoms, the nearest first. Travel is counted from the colony or from the given place. */
	QList<Neighbor> neighbors( int x = -1, int y = -1 ) const;
	/** @brief Hours on foot from one place to every other. */
	QVector<int> travel( int x, int y ) const;

	int width() const { return m_width; }
	int height() const { return m_height; }
	int year() const { return m_year; }
	const Settings& settings() const { return m_settings; }
	/** @brief The code of this world, with the place of the colony if there is one. */
	QString code( int x = -1, int y = -1 ) const { return encode( m_settings, settled() ? m_homeX : x, settled() ? m_homeY : y ); }
	Land land( int x, int y ) const { return Land( m_land.at( at( x, y ) ) ); }
	bool river( int x, int y ) const { return m_river.at( at( x, y ) ); }
	bool inside( int x, int y ) const { return x >= 0 && y >= 0 && x < m_width && y < m_height; }
	/** @brief The realm a place belongs to, by the nearest town, or -1. */
	int owner( int x, int y ) const { return m_owner.value( at( x, y ), -1 ); }
	int townAt( int x, int y ) const;
	int beastAt( int x, int y ) const;

	const QList<Town>& towns() const { return m_towns; }
	const QList<Realm>& realms() const { return m_realms; }
	QList<Realm>& realms() { return m_realms; }
	const QList<Figure>& figures() const { return m_figures; }
	const QList<Beast>& beasts() const { return m_beasts; }
	const QList<Artifact>& artifacts() const { return m_artifacts; }
	const QList<Strife>& wars() const { return m_wars; }
	const QList<Event>& events() const { return m_events; }
	Beast& beast( int i ) { return m_beasts[i]; }
	Artifact& relic( int i ) { return m_artifacts[i]; }
	/** @brief Writes something that happened in the colony into the history. */
	void note( Kind kind, int weight, const QString& text, int beast = -1 );
	/** @brief Makes a relic from a time nobody remembers. Returns its place in the list. */
	int forge();
	/** @brief "a sword of steel". */
	static QString relicKind( const Artifact& relic );
	/** @brief A name of this people, by the chance of the running game, not of the world. */
	static QString someone( Folk folk );
	QString age() const;
	int relation( int a, int b ) const { return a == b ? 100 : m_relations.value( pair( a, b ), 0 ); }
	bool atWar( int a, int b ) const;
	/** @brief Somebody from outside tips the scales in the war of these two. */
	void support( int friendly, int enemy, int battles );
	int townsOf( int realm ) const;
	double peopleOf( int realm ) const;
	double wealthOf( int realm ) const;

	static QString landName( Land land );
	/** @brief "in the forest north of Elmbrook", for texts. */
	QString whereabouts( int x, int y ) const;

	QVariantMap serialize() const;
	bool load( const QVariantMap& in );

	/** @brief World the next new game is founded in. Taken once. */
	static QVariantMap chosen;

private:
	// The same on every machine, which rand() is not.
	struct Dice
	{
		quint64 state = 1;
		quint64 next();
		int roll( int sides ) { return sides > 1 ? int( next() % quint64( sides ) ) : 0; }
		double unit() { return double( next() >> 11 ) / 9007199254740992.0; }
		bool chance( double p ) { return unit() < p; }
	};

	int at( int x, int y ) const { return x + y * m_width; }
	static int pair( int a, int b ) { return qMin( a, b ) * 10000 + qMax( a, b ); }
	void raise();
	void rivers();
	void populate();
	void claim();
	double fertility( int x, int y ) const;
	double room( const Town& town ) const;
	int gap( int x, int y ) const; // to the nearest town with people
	int realmGap( int a, int b, int* from = nullptr, int* to = nullptr ) const;
	double army( int realm ) const;

	// What the marks of a town and of its kingdom come to together.
	double all( const Town& town, double Trait::*what ) const;
	void roll( Dice& dice, Realm& realm );
	void roll( Dice& dice, Town& town );
	/** @brief One more from the table, of the given group or any. Returns its place there or -1. */
	int draw( Dice& dice, Trait::Scope scope, Folk folk, bool foe, const Town& place, const QList<Mark>& has, const char* group, bool passing );
	bool afflict( QList<Mark>& marks, const char* id ); // for a while, once
	void fortunes();
	bool newHub();
	void caravans();
	void rename( int realm, int rank );
	Folk some( bool foe ); // somebody for one side, or -1
	int great() const { return m_settings.monsters == 3 ? -1 : m_settings.monsters; }

	int found( Folk folk, bool foe, int x, int y );
	int build( int realm, int x, int y, double people );
	int crown( int realm, const QString& house = QString() );
	bool newTribe( bool foe );
	void lose( int town, int year );
	void checkFall( int realm, int by );

	void grow();
	void rule();
	void deal();
	void fight();
	void roam();
	void craft();
	void split();
	void turnAge();

	void addBeast( bool sealed );
	int hero( int realm, bool create );
	void bury( int figure, const QString& how );

	void tell( Kind kind, int weight, const QString& text, int a = -1, int b = -1, int town = -1, int beast = -1 );
	void trim();
	QString pick( const QStringList& words );
	QString townName( Folk folk );
	QString personName( Folk folk );
	static constexpr int HubReach = 13, HubTowns = 7; // cells, and towns on its route
	QString realmName( Folk folk, QString& people, int rank = 0 ); // draws a people unless there is one
	QString relicName();
	static QString named( const Realm& realm ) { return realm.name; }

	Settings m_settings;
	Dice m_dice;
	int m_width = 0, m_height = 0;
	int m_year   = 0;
	int m_season = 0;
	int m_age    = 0;
	int m_homeX = -1, m_homeY = -1;
	QString m_homeName;
	QByteArray m_land;
	QVector<bool> m_river;
	QVector<int> m_owner;
	QList<Town> m_towns;
	QList<Realm> m_realms;
	QList<Figure> m_figures;
	QList<Beast> m_beasts;
	QList<Artifact> m_artifacts;
	QList<Strife> m_wars;
	QList<Event> m_events;
	QMap<int, int> m_relations; // in order, so that a save is always the same
	int m_reported = 0; // events before this step
};
