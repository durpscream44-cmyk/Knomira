/*	
	This file is part of Ingnomia https://github.com/rschurade/Ingnomia
    Copyright (C) 2017-2020  Ralph Schurade, Ingnomia Team

    This program is free software: you can redistribute it and/or modify
    it under the terms of the GNU Affero General Public License as
    published by the Free Software Foundation, either version 3 of the
    License, or (at your option) any later version.

    This program is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
    GNU Affero General Public License for more details.

    You should have received a copy of the GNU Affero General Public License
    along with this program.  If not, see <https://www.gnu.org/licenses/>.
*/
#pragma once

#include <QVariantMap>

/** @brief A resource that refills with simulation time. Whole units plus a remainder, settled on use. */
struct CombatPool
{
	int value        = 100;
	int capacity     = 100;
	int remainder    = 0;
	quint64 lastTick = 0;

	/** @brief Adds everything recovered since the last call, at gain units per interval ticks. */
	void settle( quint64 now, int gain, int interval );
	/** @brief First tick at which the pool holds cost, or 0 if it never can. */
	quint64 readyFor( int cost, int gain, int interval ) const;

	QVariantMap serialize() const;
	void load( const QVariantMap& in );
};

/** @brief Optional combat data. Only configured casters and enlisted beasts have one. */
struct CombatState
{
	// Casters
	bool missile         = false;
	bool healer          = false;
	int casting          = 10;
	int manaControl      = 0;
	int endurance        = 0;
	int recoveryInterval = 10; // normal interval of the last action, stamina returns at 3 per interval
	quint64 nextCast     = 0;  // no cast is tried before this tick
	CombatPool mana;
	CombatPool stamina;
	quint64 nextHealCheck = 0;

	// Exhaustion. A settler that fell back stays out until it has recovered.
	enum class FallBack { NO, BREATHE, SLEEP };
	FallBack fallBack    = FallBack::NO;
	quint64 nextFallBack = 0;

	// Regeneration on whoever received it
	quint64 regenUntil = 0;
	quint64 regenNext  = 0;

	// Battle beast
	unsigned int squadID       = 0;
	unsigned int guardedID     = 0;
	unsigned int formerPasture = 0;
	int beastXP                = 0;
	quint64 guardReady         = 0;

	bool caster() const { return missile || healer; }
	static constexpr int ManaInterval = 100;
	int manaPerInterval() const { return 2 + qBound( 0, manaControl, 100 ) / 25; }
	int beastRank() const;

	QVariantMap serialize() const;
	void load( const QVariantMap& in );
};
