/*
	This file is part of Ingnomia https://github.com/rschurade/Ingnomia
    Copyright (C) 2017-2020  Ralph Schurade, Ingnomia Team

    This program is free software: you can redistribute it and/or modify
    it under the terms of the GNU Affero General Public License as published by
    the Free Software Foundation, either version 3 of the License, or
    (at your option) any later version.

    This program is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
    GNU Affero General Public License for more details.

    You should have received a copy of the GNU Affero General Public License
    along with this program.  If not, see <https://www.gnu.org/licenses/>.
*/
/** @file townbell.h
 *  A bell that calls the settlers together, rung by hand or when raiders come.
 */
#pragma once

#include "../base/position.h"

#include <QList>
#include <QSet>
#include <QString>
#include <QVariantMap>

class Game;
class Gnome;

class TownBell
{
public:
	enum State
	{
		QUIET,
		ORDERED, // somebody is on the way to ring it
		RUNG,
		STATES
	};
	static constexpr int CheckEvery = 30, RingTicks = 30, Around = 2;
	static constexpr int PeaceHours = 12; // a call without raiders ends by itself after this

	TownBell( Game* game ) : g( game ) {}
	void init();
	QVariantMap serialize() const;

	void onTick( quint64 tick );
	/** @brief Sends someone to ring. Returns why not, or nothing. */
	QString order();
	void allClear();

	/** @brief Whether this settler should drop everything and come. */
	bool calls( const Gnome& gnome ) const;
	bool gathered( const Position& at ) const { return m_ground.contains( at.toInt() ); }
	Position spot( const Gnome& gnome ) const;

	State state() const { return m_state; }
	unsigned int ringer() const { return m_ringer; }
	/** @brief The bell in use, zero without one. */
	Position bell() const { return m_bell; }
	/** @brief Where to stand for ringing it. */
	Position rope( const Gnome& gnome ) const;
	/** @brief The ringer stood at the rope for one more tick. */
	void pull( const Gnome& gnome );

	/** @brief Gathers at a room or around a tile. Zero is around the bell. */
	QString setPlace( const Position& at );
	bool hasPlace() const { return !m_place.isZero(); }
	Position place() const { return m_place; }
	QList<Position> ground() const;

	void setKeeper( unsigned int gnomeID, unsigned int squadID );
	unsigned int keeper() const { return m_keeper; }
	unsigned int keeperSquad() const { return m_squad; }

	bool automatic = true; // ring when raiders arrive
	// Set by the shelter.
	bool sheltered = false; // the gates are handled for this raid, so the bell need not ring by itself
	bool closing   = false; // everyone is needed until the gates are shut
	QString status() const;

private:
	Game* g;
	State m_state = QUIET;
	Position m_bell, m_place;
	unsigned int m_keeper = 0, m_squad = 0, m_ringer = 0;
	int m_pulled     = 0;
	bool m_raid      = false; // raiders are on the map
	bool m_forRaid   = false; // this call ends with the raid and leaves the fighters alone
	bool m_silenced  = false; // the player ended the call during this raid
	quint64 m_rungAt = 0;
	QSet<unsigned int> m_ground;

	void findBell();
	void findGround();
	unsigned int chooseRinger() const;
	bool fights( const Gnome& gnome ) const;
	void say( const QString& text ) const;
};
