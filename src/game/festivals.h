/** @file festivals.h @brief Feasts: why the colony holds one, who comes, and what they get out of it. */
#pragma once

#include "../base/position.h"

#include <QMap>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVariantMap>

class Game;
class Gnome;
class Monster;

/** @brief A reason for a feast. A new line in the table in festivals.cpp adds one. */
struct Occasion
{
	const char* id     = "";
	const char* title  = ""; // "The harvest feast"
	const char* reason = ""; // "The harvest was good"
	int patience       = 3;  // evenings it can be put off

	static const QList<Occasion>& table();
	static const Occasion* find( const QString& id );
};

/**
 * @brief In the evening everybody stops working, eats and drinks together and stays for a while.
 *
 * Settlers finish what they have in hand, take food and a drink from the stores and meet in the dining room, at the place
 * the player chose, or at the bell. Whoever was there for an hour remembers it for days. Raids, empty stores and closed
 * gates put it off to another evening.
 */
class Festivals
{
public:
	Festivals( Game* game ) : g( game ) {}

	static constexpr int Begins = 17, Hours = 4;  // of the day
	static constexpr int Stay     = 600;  // ticks, an hour, after which it counts
	static constexpr int Around   = 3;    // tiles around a place in the open
	static constexpr int Between  = 6;    // days from one to the next
	static constexpr int FoodEach = 6, DrinkEach = 3; // in store, or it is put off: two days are left after a feast
	static constexpr int Harvest  = 30;   // crops for each settler in a year that call for a feast
	static constexpr int Battle   = 3;    // raiders killed that make it a victory

	bool automatic = true;

	/** @brief There is a reason to celebrate. The next good evening will do. */
	void suggest( const QString& occasion );
	/** @brief The player wants one tonight. Returns what is said about it. */
	QString hold();
	void cancel();
	/** @brief Why not tonight, or empty. */
	QString obstacle() const;

	bool on() const { return m_start; }
	QString planned() const { return m_planned; }
	/** @brief One line for the screen. */
	QString status() const;
	/** @brief Zero lets the colony choose. Returns what is said about it. */
	QString setPlace( const Position& at );
	bool hasPlace() const { return !m_place.isZero(); }

	/** @brief Whether he should go there now. */
	bool invites( const Gnome& gnome ) const;
	bool hungry( const Gnome& gnome ) const { return invites( gnome ) && !m_ate.contains( key( gnome ) ); }
	bool thirsty( const Gnome& gnome ) const { return invites( gnome ) && !m_drank.contains( key( gnome ) ); }
	bool late() const;
	bool raid() const { return m_raid; }
	/** @brief He had his share, or there was nothing for him. */
	void ate( const Gnome& gnome, bool something );
	void drank( const Gnome& gnome, bool something );
	bool there( const Position& at ) const { return m_ground.contains( at.toInt() ); }
	Position spot( const Gnome& gnome ) const;
	/** @brief He is there for another tick. */
	void attend( const Gnome& gnome );

	void harvested() { ++m_crops; }
	int crops() const { return m_crops; }
	void slain( const Monster& monster );
	void died();

	/** @brief What was announced last. Taken once. */
	QString takeNews();

	void onTick( quint64 tick );
	QVariantMap serialize() const;
	void load( const QVariantMap& in );

private:
	static QString key( const Gnome& gnome );
	void begin();
	void end( const QString& because = QString() );
	void findGround();
	void say( const QString& text );
	Game* g;
	QString m_planned;    // id of the occasion
	int m_putOff      = 0;
	quint64 m_start   = 0; // while it lasts
	quint64 m_last    = 0;
	bool m_asked      = false; // by the player, who does not wait for the days between
	Position m_place;
	QSet<unsigned int> m_ground;
	QMap<QString, int> m_guests; // settler, ticks
	QSet<QString> m_ate, m_drank;
	int m_served = 0; // who really got something
	int m_crops = 0, m_killed = 0, m_lost = 0;
	bool m_raid = false;
	QStringList m_news;
};
