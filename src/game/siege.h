/** @file siege.h @brief Raiders who find no way in break one: gates first, then the weakest wall. */
#pragma once

#include "../base/position.h"

#include <QMap>
#include <QStringList>
#include <QVariantMap>

class Game;
class Monster;

class Siege
{
public:
	Siege( Game* game ) : g( game ) {}

	static constexpr int Wood = 2500, Stone = 8000, Metal = 20000; // blows a wall takes, by what it is made of
	static constexpr int Swing = 20;      // ticks between two blows, as in a fight
	static constexpr int Parley = 6;      // hours they wait before they begin, for each day of their patience
	static constexpr int Look = 300;      // ticks between two looks at the walls
	static constexpr int MendAfter = 2, Mend = 10; // quiet hours, then percent an hour

	/** @brief One raider does his part. False if there is nothing to break. */
	bool batter( Monster& raider );
	/** @brief The wall they work on, zero when there is none. */
	const Position& target() const { return m_target; }
	bool battering() const;
	/** @brief Percent that is left of a wall, 100 for one that nobody touched. */
	int strength( const Position& wall ) const;
	static int toughness( const Position& wall, Game* game );
	/** @brief A wall gave way in this raid. */
	bool breached() const { return m_breached; }

	QString takeNews() { return m_news.isEmpty() ? QString() : m_news.takeFirst(); }
	void onTick( bool hourChanged );
	QVariantMap serialize() const;
	void load( const QVariantMap& in );

private:
	bool standing( const Position& wall ) const;
	bool gate( const Position& wall ) const;
	QList<Position> outside( const Position& wall, const Position& from ) const;
	void choose( const Position& from );
	void fall( const Position& spot );
	void say( const QString& text );
	Game* g;
	Position m_target;
	QMap<unsigned int, int> m_damage;
	quint64 m_looked = 0, m_lastBlow = 0;
	bool m_half = false, m_breached = false;
	QStringList m_news;
};
