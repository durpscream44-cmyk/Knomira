/** @file overworld.h @brief The world around the colony: land, kingdoms, towns, legends, and the history that made them. */
#pragma once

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
	enum Folk
	{
		Gnomes,
		Goblins
	};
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
		Plague
	};

	struct Settings
	{
		quint32 seed = 120531;
		int size     = 1;   // 0 small, 1 medium, 2 large
		int kingdoms = 8;   // MinKingdoms to MaxKingdoms
		int years    = 250; // of history, 0 to MaxYears
		int monsters = 1;   // 0 few, 1 some, 2 many
		int people   = 1;   // 0 sparse, 1 normal, 2 crowded
	};
	static constexpr int MinKingdoms = 2, MaxKingdoms = 16, MaxYears = 1000;
	static constexpr int MaxEvents = 1600; // the least important old ones go first
	static constexpr int MaxNeighbors = 10;

	struct Town
	{
		QString name;
		int x = 0, y = 0;
		int realm      = -1; // who holds it
		int founded    = 0;
		int ruined     = -1; // year, or -1 while people live there
		double people  = 0;
		double wealth  = 0;
	};
	struct Realm
	{
		QString name;
		QString people; // short name for texts, such as "Elmar"
		Folk folk      = Gnomes;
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
	QString age() const;
	int relation( int a, int b ) const { return a == b ? 100 : m_relations.value( pair( a, b ), 0 ); }
	bool atWar( int a, int b ) const;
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

	int found( Folk folk, int x, int y );
	int build( int realm, int x, int y, double people );
	int crown( int realm, const QString& house = QString() );
	bool newTribe( Folk folk );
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
	QString realmName( Folk folk, QString& people );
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
