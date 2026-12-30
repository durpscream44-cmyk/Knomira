/** @file legends.h @brief The history of the world comes to the colony: monsters on the march, relics that can be won. */
#pragma once
#include "../base/position.h"

#include <QString>
#include <QStringList>
#include <QVariantMap>

class Game;
class Monster;

/**
 * @brief Now and then a monster of the world leaves its lair, or breaks its seal, and comes for the colony.
 *
 * It is announced days ahead and arrives like a raid, so the gates, the squads and the bell know what to do. Behind closed
 * gates it goes away again after a day. Whoever kills it wins what lay in its hoard. Relics are real items, the best of their
 * kind. They also come with the leaders of raids, and caravans find some that were lost.
 */
class Legends
{
public:
	Legends( Game* game ) : g( game ) {}

	static constexpr int FirstYear = 3;
	static constexpr int Quiet     = 60;       // days at least between two of them
	static constexpr int Soonest = 4, Latest = 9; // days from the news to the gates
	static constexpr int Champion  = 25;       // percent of raids led by somebody with a relic, if his kingdom has one
	static constexpr int Found     = 12;       // percent for a caravan that passes a lost relic
	static constexpr double Power  = 1.25;     // times the damage of an ordinary weapon

	/** @brief Once a season: does something set out? */
	void season();
	/** @brief Sends this one. For the season and for tests. False if it cannot come. */
	bool send( int beast, quint64 arrival );
	/** @brief The one that is on its way or here, or -1. */
	int coming() const { return m_coming; }
	quint64 arrival() const { return m_arrival; }
	/** @brief "Zethkesh the Pale, a troll", or empty. */
	QString announcement() const;
	/** @brief What can be won from it, and that waiting behind the gates wins nothing. */
	QString stake() const;

	/** @brief Puts it on the map, with its following. Called by the raid that carries it. */
	bool arrive( int beast, Position at );
	/** @brief A raider of this kingdom takes a relic along. Returns what is told about it. */
	QString lead( Monster& raider, int relic );
	/** @brief A relic somebody of this kingdom might carry into a raid, or -1. */
	int carried( int realm ) const;

	/** @brief One of them died here. */
	void slain( Monster& monster );
	/** @brief It gave up and went home. */
	void left( Monster& monster );
	/** @brief The colony has it now. Returns the item. */
	unsigned int win( int relic, Position at, const QString& how );
	/** @brief One that was lost near this place, or -1. */
	int lostNear( double x, double y, double reach ) const;

	bool isRelic( unsigned int item ) const;
	/** @brief "Dawnbringer, a sword of steel". */
	QString title( int relic ) const;
	/** @brief Who carries it here, or where it lies. */
	QString keeper( int relic ) const;
	int owned() const;

	/** @brief What was won or lost last, for the alerts. Taken once. */
	QString takeNews();

	void onTick( bool dayChanged );
	QVariantMap serialize() const;
	void load( const QVariantMap& in );

private:
	int hoard( int beast );
	void tell( int weight, const QString& text, int beast = -1 );
	Game* g;
	int m_coming      = -1;
	quint64 m_arrival = 0;
	quint64 m_quiet   = 0; // nothing sets out before this tick
	QStringList m_news;
};
