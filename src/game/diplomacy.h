/** @file diplomacy.h @brief What the kingdoms want from the colony: tribute, help in their wars, or peace. */
#pragma once

#include "../base/position.h"

#include <QList>
#include <QMap>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVariantMap>

class Game;
class Monster;

/** @brief One way to come to the colony with weapons. A new line in the table in diplomacy.cpp adds one. */
struct RaidPlan
{
	const char* id   = "";
	const char* text = ""; // "They came to steal."
	int weight       = 10;
	int temperMin    = 0, temperMax = 100;
	int year         = 1;  // not before
	bool dead        = true; // whether the undead do it
	int anger        = 100;  // only from those who like the colony this little or less
	double size      = 1;
	int gear         = 0;  // steps better or worse armor
	int days         = 1;  // they wait before closed gates
	bool thieves     = false; // take goods and run
	bool captain     = false; // when he falls, most of them run

	static const QList<RaidPlan>& table();
	static const RaidPlan* find( const QString& id );
};

/**
 * @brief Messengers, truces and the wars of others.
 *
 * Everything is an offer: whoever does not answer loses nothing but the chance. How a kingdom feels about the colony is
 * Realm::toPlayer in the overworld, from -100 to 100.
 */
class Diplomacy
{
public:
	Diplomacy( Game* game ) : g( game ) {}

	enum Kind
	{
		DEMAND,   // pay, or raiders come
		GOODS,    // a friend at war needs something
		FIGHTERS, // a friend at war needs people
		OFFER     // an enemy has had enough
	};
	struct Message
	{
		int id = 0;
		Kind kind = DEMAND;
		int realm = -1, enemy = -1;
		quint64 until = 0;
		int amount = 0; // money or pieces
		QString good;   // a word from traits.h
	};

	static constexpr int Season = 12, Year = 48; // days
	static constexpr int Friend = 40, Ally = 60, Enemy = -60; // of liking
	static constexpr int Near = 120;  // hours, for help against raiders
	static constexpr int Favor = 10; // liking it costs to call them
	static constexpr int MostFighters = 4, StayHome = 3;

	const QList<Message>& messages() const { return m_messages; }
	/** @brief What a messenger wants, in one sentence. */
	QString text( const Message& message ) const;
	/** @brief Why it cannot be done now, or empty. */
	QString obstacle( const Message& message, int fighters = 2 ) const;
	/** @brief Both return what is said about it. */
	QString accept( int id, int fighters = 2 );
	QString refuse( int id );

	/** @brief Raids the colony, unless there is peace. */
	bool hostile( int realm ) const;
	bool peace( int realm ) const { return m_truce.contains( realm ); }
	bool lasting( int realm ) const { return m_truce.value( realm ) == Forever; }
	quint64 truceEnds( int realm ) const { return m_truce.value( realm ); }
	/** @brief A messenger of ours is on the way to them. */
	bool asked( int realm ) const { return m_envoys.contains( realm ); }

	/** @brief What they ask for being left alone for half a year, and for a year of truce. */
	int tribute( int realm ) const;
	int price( int realm ) const { return tribute( realm ) * 2; }
	/** @brief Percent, whether they would agree to a truce. */
	int odds( int realm ) const;
	/** @brief Sends an offer of peace with money. */
	QString askPeace( int realm );
	/** @brief Asks a friend to meet the raiders who are on the way. */
	QString askHelp( int realm );
	int helper() const { return m_helper; }

	/** @brief At war, or troubled by the same raiders. */
	bool fighting( int realm, int enemy ) const;
	static constexpr int SpareFood = 10; // pieces for each settler that nobody gives away
	/** @brief Credit, goods made for sale and spare food. */
	int means() const;

	/** @brief Before raiders set out: true if they send a messenger first, and wait. */
	bool demands( int realm );
	/** @brief How they come this time. */
	const RaidPlan& plan( int realm ) const;
	/** @brief Times the usual pause between raids. Who fights elsewhere has less time. */
	double pause( int realm ) const;
	/** @brief They are at the edge of the map. Returns how many are left after friends met them on the road. */
	int arriving( int realm, int amount );
	void arrived( int realm, int amount );
	static constexpr int Pause = 8, Mourning = 24; // days without raiders after a raid, and after a bitter one
	static constexpr int Each = 3; // grown settlers for one raider more
	static constexpr int Enough = 3; // once one in so many of us has fallen, they have what they came for
	/** @brief The most raiders that come to a colony of this size. */
	int most() const { return 1 + adults() / Each; }
	/** @brief Raiders on the road wait until then. */
	quint64 calmUntil() const { return m_calm; }
	void announce( int realm, const RaidPlan& plan );
	void fell( const Monster& monster );
	/** @brief One of us died in battle. */
	void lost( unsigned int gnome );
	/** @brief Goods that left the map with a thief. */
	void stolen( const QString& what, int pieces, int worth );
	/** @brief Settlers fought at the side of a friend. */
	void helped( int realm, int enemy, int liked, int battles );

	void like( int realm, int by );

	void season();
	void onTick( quint64 tick );
	/** @brief The next thing to tell. Urgent ones are worth a stop. */
	QString takeNews( bool& urgent );

	QVariantMap serialize() const;
	void load( const QVariantMap& in );

private:
	static constexpr quint64 Forever = 1ULL << 62;
	struct Envoy { quint64 back = 0; int money = 0; };
	void say( const QString& what, bool urgent = false );
	void add( Message message );
	void agree( int realm, int days );
	void breakPeace( int realm );
	bool pay( int amount );
	QList<unsigned int> spare() const;
	int foodValue( unsigned int id ) const;
	QString name( int realm ) const;
	bool talks( int realm ) const;
	int hours( int realm ) const; // on foot, or -1 if they are no neighbors
	QList<unsigned int> free( const QString& good ) const; // the plainest first
	Position store() const;

	Game* g;
	QList<Message> m_messages;
	int m_lastID = 0;
	QMap<int, quint64> m_truce;
	QMap<int, Envoy> m_envoys;
	QMap<int, quint64> m_refused; // not asked again before
	QMap<int, quint64> m_told;    // sent a messenger, who was not heard, until
	QMap<int, int> m_beaten, m_kept;
	int m_helper = -1;
	int m_raid = -1, m_came = 0, m_killed = 0;
	int adults() const;
	int m_stood = 0;       // settlers when they came
	QSet<unsigned int> m_fallen;
	quint64 m_calm = 0;
	int m_stolen = 0, m_stolenWorth = 0;
	QStringList m_loot;
	QList<QPair<QString, bool>> m_news;
};
