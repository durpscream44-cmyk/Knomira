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
/** @file producers.h @brief What every workshop and field made, and what held it up, day by day. */
#pragma once
#include <QList>
#include <QMap>
#include <QString>
#include <QVariantMap>

#include <array>

class Farm;
class Game;
class Gnome;
class Job;
class Workshop;

/** @brief Looks at each workshop and field a few times an hour, and counts what comes out of it. */
class Producers
{
public:
	Producers( Game* game ) : g( game ) {}

	enum State : unsigned char
	{
		WORKING,     // someone is on the job
		NO_WORKER,   // there is a job, nobody comes. For a field also a ripe crop.
		FULL,        // the output tile has no room. For a field: ripe, but picking is switched off because there is enough.
		NO_MATERIAL, // ordered, but something is missing. A field that stands empty.
		RESTING,     // grows by itself
		IDLE,        // nothing ordered
		PAUSED,
		STATES
	};
	static constexpr int LookEvery = 100; // ticks
	static constexpr int DaysKept  = 12;  // full days, one season

	struct Day
	{
		QMap<QString, int> made;
		std::array<int, STATES> seen {};
	};
	/** @brief The last full days and today, added up. */
	struct Report
	{
		QMap<QString, int> made;
		std::array<int, STATES> seen {};
		int looks   = 0;
		double days = 0; // with the part of today

		void add( const Report& other );
		int percent( State state ) const { return looks ? ( seen[state] * 100 + looks / 2 ) / looks : 0; }
		int total() const;
		/** @brief What came out most often, or nothing. */
		QString main() const;
	};

	/** @brief How the settlers spend their time, kept under this id with the names below. */
	static constexpr unsigned int Crew = 0;
	static constexpr State BUSY = WORKING, PRACTICE = FULL, NEEDS = RESTING, ON_DUTY = PAUSED; // and IDLE

	Report report( unsigned int id ) const;
	/** @brief Full days with numbers for this id. */
	int daysOf( unsigned int id ) const { return qMax( 0, int( m_days.value( id ).size() ) - 1 ); }

	State look( Workshop& shop ) const;
	State look( Farm& farm ) const;
	State look( Gnome& gnome ) const;

	/** @brief Everything created until the end of the scope belongs to the workshop or field of this job. */
	class Scope
	{
	public:
		Scope( Producers* producers, Job* job );
		~Scope() { m_producers->m_source = 0; }
		Scope( const Scope& )            = delete;
		Scope& operator=( const Scope& ) = delete;

	private:
		Producers* m_producers;
	};
	void made( const QString& itemSID );

	void onTick( quint64 tick, bool dayChanged );
	QVariantMap serialize() const;
	void init();

private:
	Game* g;
	QMap<unsigned int, QList<Day>> m_days; // oldest first, the last one is today
	unsigned int m_source = 0;

	unsigned int sourceOf( const Job& job ) const;
	Day& today( unsigned int id );
};
